#include "ServiceClient.h"

#include "session/Sse.h"

#include <juce_events/juce_events.h>

#include <map>
#include <mutex>
#include <set>

namespace flowstate::plugin {

namespace {

// One pool per plugin process, shared by every instance (docs/threading.md rule 3). Each running
// stream holds a thread while it waits on the network; a generate runs up to 4 variations.
struct NetworkPool {
    juce::ThreadPool pool{juce::ThreadPoolOptions{}.withThreadName("Flowstate network").withNumberOfThreads(8)};
};

// The service sends a keepalive comment every 15 s, so this much silence means it is gone.
constexpr int kIdleTimeoutMs = 45000;
constexpr int kHealthTimeoutMs = 5000;

fb::ErrorInfo error(fb::ErrorCode code, std::string message) { return fb::ErrorInfo{code, std::move(message)}; }

}  // namespace

struct ServiceClient::Shared {
    EventFn onEvent;
    EndFn onEnd;
    bool alive = true;  // message thread only

    std::mutex mutex;
    std::map<std::string, juce::WebInputStream*> open;  // streams being read, so cancel can abort them
    std::set<std::string> cancelled;

    bool isCancelled(const std::string& id) {
        const std::lock_guard lock(mutex);
        return cancelled.count(id) > 0;
    }

    // Posts to the message thread; dropped if the client is gone by then.
    static void post(std::shared_ptr<Shared> shared, std::function<void(Shared&)> fn) {
        juce::MessageManager::callAsync([shared = std::move(shared), fn = std::move(fn)] {
            if (shared->alive) fn(*shared);
        });
    }
};

struct ServiceClient::Pool {
    juce::SharedResourcePointer<NetworkPool> shared;
};

namespace {

class PlanJob final : public juce::ThreadPoolJob {
public:
    PlanJob(std::shared_ptr<ServiceClient::Shared> shared, std::string streamId, juce::URL url, juce::String headers)
        : juce::ThreadPoolJob("Flowstate plan " + streamId),
          shared_(std::move(shared)),
          streamId_(std::move(streamId)),
          url_(std::move(url)),
          headers_(std::move(headers)) {}

    JobStatus runJob() override {
        auto end = run();
        if (!shared_->isCancelled(streamId_))
            ServiceClient::Shared::post(shared_, [id = streamId_, end](ServiceClient::Shared& s) { s.onEnd(id, end); });
        const std::lock_guard lock(shared_->mutex);
        shared_->cancelled.erase(streamId_);
        return jobHasFinished;
    }

private:
    // Returns the error that ended the stream, or null if it closed normally.
    std::optional<fb::ErrorInfo> run() {
        juce::WebInputStream stream(url_, false);
        stream.withExtraHeaders(headers_);
        stream.withConnectionTimeout(kIdleTimeoutMs);
        {
            const std::lock_guard lock(shared_->mutex);
            if (shared_->cancelled.count(streamId_) > 0) return std::nullopt;
            shared_->open[streamId_] = &stream;
        }
        auto result = read(stream);
        const std::lock_guard lock(shared_->mutex);
        shared_->open.erase(streamId_);
        return result;
    }

    std::optional<fb::ErrorInfo> read(juce::WebInputStream& stream) {
        const auto unreachable = error(fb::ErrorCode::Unavailable,
                                       "Can't reach the agent service at " + ServiceClient::serviceUrl().toStdString() + ".");
        if (!stream.connect(nullptr) || stream.isError()) return unreachable;
        const int status = stream.getStatusCode();
        if (status == 0) return unreachable;

        // Before the stream starts, the service answers errors with HTTP 400 or 503 and a stream
        // holding one `error` event; read it the same way.
        SseParser parser;
        bool sawEnd = false;
        const auto deliver = [&](const std::vector<std::string>& payloads) -> std::optional<fb::ErrorInfo> {
            for (const auto& data : payloads) {
                fb::ServiceEvent event;
                try {
                    fb::from_json(nlohmann::json::parse(data), event);
                } catch (const std::exception& e) {
                    return error(fb::ErrorCode::Internal, std::string("The agent service sent an event this build can't read: ") + e.what());
                }
                sawEnd = std::holds_alternative<fb::ScoreDone>(event) || std::holds_alternative<fb::ServiceError>(event);
                ServiceClient::Shared::post(shared_, [id = streamId_, event](ServiceClient::Shared& s) { s.onEvent(id, event); });
                if (sawEnd) return std::nullopt;
            }
            return std::nullopt;
        };

        // WinINet's InternetReadFile, and JUCE's macOS stream (juce_Network_mac.mm, read() loops
        // until the buffer is full or the request ends), wait for the whole buffer, which would
        // hold events back; read byte by byte there. Linux's curl backend returns what has arrived.
#if JUCE_WINDOWS || JUCE_MAC
        constexpr int kChunk = 1;
#else
        constexpr int kChunk = 8192;
#endif
        char buffer[kChunk];
        auto lastData = juce::Time::getMillisecondCounter();
        while (!sawEnd && !shouldExit() && !shared_->isCancelled(streamId_)) {
            const int n = stream.read(buffer, kChunk);
            if (n > 0) {
                lastData = juce::Time::getMillisecondCounter();
                try {
                    if (auto e = deliver(parser.feed(buffer, static_cast<std::size_t>(n)))) return e;
                } catch (const std::length_error&) {
                    return error(fb::ErrorCode::Internal, "The agent service sent an event that is too large.");
                }
                continue;
            }
            if (stream.isExhausted() || stream.isError()) break;
            if (juce::Time::getMillisecondCounter() - lastData > static_cast<juce::uint32>(kIdleTimeoutMs))
                return error(fb::ErrorCode::Network, "The agent service stopped responding.");
            juce::Thread::sleep(5);
        }
        if (!sawEnd)
            if (auto e = deliver(parser.finish())) return e;
        if (!sawEnd && status != 200)
            return error(status >= 500 ? fb::ErrorCode::Unavailable : fb::ErrorCode::BadRequest,
                         "The agent service answered HTTP " + std::to_string(status) + ".");
        return std::nullopt;
    }

    std::shared_ptr<ServiceClient::Shared> shared_;
    std::string streamId_;
    juce::URL url_;
    juce::String headers_;
};

// GET /v1/health. Registered in `open` like a stream, so the client's destructor aborts it.
class HealthJob final : public juce::ThreadPoolJob {
public:
    HealthJob(std::shared_ptr<ServiceClient::Shared> shared, std::string id, juce::URL url, ServiceClient::HealthFn done)
        : juce::ThreadPoolJob("Flowstate health"),
          shared_(std::move(shared)),
          id_(std::move(id)),
          url_(std::move(url)),
          done_(std::move(done)) {}

    JobStatus runJob() override {
        std::optional<fb::Health> health;
        juce::WebInputStream stream(url_, false);
        stream.withConnectionTimeout(kHealthTimeoutMs);
        {
            const std::lock_guard lock(shared_->mutex);
            if (shared_->cancelled.count(id_) > 0) return jobHasFinished;
            shared_->open[id_] = &stream;
        }
        const bool connected = stream.connect(nullptr) && !stream.isError() && stream.getStatusCode() == 200;
        if (connected && !shouldExit() && !shared_->isCancelled(id_)) {
            try {
                fb::Health h;
                fb::from_json(nlohmann::json::parse(stream.readEntireStreamAsString().toStdString()), h);
                health = std::move(h);
            } catch (const std::exception&) {
                // An older or unknown service: its flags stay off.
            }
        }
        {
            const std::lock_guard lock(shared_->mutex);
            shared_->open.erase(id_);
            shared_->cancelled.erase(id_);
        }
        ServiceClient::Shared::post(shared_, [done = std::move(done_), health](ServiceClient::Shared&) { done(health); });
        return jobHasFinished;
    }

private:
    std::shared_ptr<ServiceClient::Shared> shared_;
    std::string id_;
    juce::URL url_;
    ServiceClient::HealthFn done_;
};

// One plain HTTP request (GET, or POST with a JSON body). Registered in `open` like a stream, so the
// client's destructor aborts it.
class RequestJob final : public juce::ThreadPoolJob {
public:
    RequestJob(std::shared_ptr<ServiceClient::Shared> shared, std::string id, juce::URL url, bool post, juce::String headers,
               ServiceClient::ResponseFn done)
        : juce::ThreadPoolJob("Flowstate request"),
          shared_(std::move(shared)),
          id_(std::move(id)),
          url_(std::move(url)),
          post_(post),
          headers_(std::move(headers)),
          done_(std::move(done)) {}

    JobStatus runJob() override {
        int status = 0;
        std::string body;
        juce::WebInputStream stream(url_, post_);
        stream.withExtraHeaders(headers_);
        stream.withConnectionTimeout(kIdleTimeoutMs);
        {
            const std::lock_guard lock(shared_->mutex);
            if (shared_->cancelled.count(id_) > 0) return jobHasFinished;
            shared_->open[id_] = &stream;
        }
        if (stream.connect(nullptr) && !stream.isError() && !shouldExit() && !shared_->isCancelled(id_)) {
            status = stream.getStatusCode();
            body = stream.readEntireStreamAsString().toStdString();
        }
        {
            const std::lock_guard lock(shared_->mutex);
            shared_->open.erase(id_);
            shared_->cancelled.erase(id_);
        }
        ServiceClient::Shared::post(shared_, [done = std::move(done_), status, body = std::move(body)](ServiceClient::Shared&) {
            done(status, body);
        });
        return jobHasFinished;
    }

private:
    std::shared_ptr<ServiceClient::Shared> shared_;
    std::string id_;
    juce::URL url_;
    bool post_;
    juce::String headers_;
    ServiceClient::ResponseFn done_;
};

}  // namespace

ServiceClient::ServiceClient(std::string instanceId, EventFn onEvent, EndFn onEnd)
    : instanceId_(std::move(instanceId)), shared_(std::make_shared<Shared>()), pool_(std::make_unique<Pool>()) {
    shared_->onEvent = std::move(onEvent);
    shared_->onEnd = std::move(onEnd);
}

ServiceClient::~ServiceClient() {
    shared_->alive = false;
    {
        const std::lock_guard lock(shared_->mutex);
        for (auto& [id, stream] : shared_->open) {
            shared_->cancelled.insert(id);
            stream->cancel();
        }
    }
    // Running jobs keep their own reference to shared_ and end soon; if this is the last
    // client, the pool waits for them as it goes.
}

juce::File ServiceClient::serviceFile() {
    const auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    return base.getChildFile("Application Support/Flowstate/service.json");
#else
    return base.getChildFile("Flowstate/service.json");
#endif
}

ServiceSettings ServiceClient::settings() {
    std::optional<std::string> file;
    if (const auto f = serviceFile(); f.existsAsFile()) file = f.loadFileAsString().toStdString();
    return resolveServiceSettings(juce::SystemStats::getEnvironmentVariable("FLOWSTATE_SERVICE_URL", {}).toStdString(),
                                  juce::SystemStats::getEnvironmentVariable("FLOWSTATE_SERVICE_TOKEN", {}).toStdString(),
                                  file);
}

std::optional<fb::ErrorInfo> ServiceClient::startPlan(const std::string& streamId, const fb::PlanRequest& request,
                                                     const std::optional<std::string>& providerKey) {
    nlohmann::json body;
    fb::to_json(body, request);
    return start(streamId, "/v1/plan", body.dump(), providerKey);
}

std::optional<fb::ErrorInfo> ServiceClient::startEdit(const std::string& streamId, const fb::EditRequest& request,
                                                     const std::optional<std::string>& providerKey) {
    nlohmann::json body;
    fb::to_json(body, request);
    return start(streamId, "/v1/edit", body.dump(), providerKey);
}

void ServiceClient::checkHealth(HealthFn done) {
    const auto id = "health." + std::to_string(++healthChecks_);
    pool_->shared->pool.addJob(new HealthJob(shared_, id, juce::URL(juce::String(settings().url) + "/v1/health"), std::move(done)), true);
}

std::optional<fb::ErrorInfo> ServiceClient::start(const std::string& streamId, const char* path, const std::string& text,
                                                  const std::optional<std::string>& providerKey) {
    const auto service = settings();
    // Like the tester token, a key never crosses the network in the clear.
    if (providerKey && !tokenAllowedFor(service.url))
        return error(fb::ErrorCode::Unavailable, "Your key is only sent to an https service. Check the service address.");
    const auto url = juce::URL(juce::String(service.url) + path).withPOSTData(juce::MemoryBlock(text.data(), text.size()));
    // The request id joins the plugin's and the service's logs. The tester token (hosted service,
    // P1-13) is read here per request, and the BYOK key comes from the keychain for this request
    // (P1-12); neither is stored or logged.
    auto headers = juce::String("Content-Type: application/json\r\nAccept: text/event-stream\r\n") +
                   "x-flowstate-request-id: " + juce::String(instanceId_.substr(0, 8)) + "-" + juce::String(streamId);
    if (!service.token.empty()) headers << "\r\nAuthorization: Bearer " << juce::String(service.token);
    if (providerKey) headers << "\r\nx-flowstate-provider-key: " << juce::String(*providerKey);
    {
        const std::lock_guard lock(shared_->mutex);
        shared_->cancelled.erase(streamId);
    }
    pool_->shared->pool.addJob(new PlanJob(shared_, streamId, url, headers), true);
    return std::nullopt;
}

std::optional<fb::ErrorInfo> ServiceClient::startSignIn(const std::string& streamId, const fb::SignInRequest& request) {
    nlohmann::json body;
    fb::to_json(body, request);
    return start(streamId, "/v1/auth/login", body.dump(), std::nullopt);
}

void ServiceClient::listProviders(ResponseFn done) { request("/v1/providers", std::nullopt, std::move(done)); }

void ServiceClient::answerSignIn(const fb::SignInAnswer& answer, ResponseFn done) {
    nlohmann::json body;
    fb::to_json(body, answer);
    request("/v1/auth/answer", body.dump(), std::move(done));
}

void ServiceClient::request(const char* path, std::optional<std::string> body, ResponseFn done) {
    const auto service = settings();
    auto url = juce::URL(juce::String(service.url) + path);
    if (body) url = url.withPOSTData(juce::MemoryBlock(body->data(), body->size()));
    auto headers = juce::String("Content-Type: application/json\r\nAccept: application/json");
    if (!service.token.empty() && tokenAllowedFor(service.url)) headers << "\r\nAuthorization: Bearer " << juce::String(service.token);
    const auto id = "request." + std::to_string(++requests_);
    pool_->shared->pool.addJob(new RequestJob(shared_, id, url, body.has_value(), headers, std::move(done)), true);
}

void ServiceClient::cancel(const std::string& streamId) {
    const std::lock_guard lock(shared_->mutex);
    shared_->cancelled.insert(streamId);
    if (const auto it = shared_->open.find(streamId); it != shared_->open.end()) it->second->cancel();
}

}  // namespace flowstate::plugin
