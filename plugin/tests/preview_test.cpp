// The preview instrument (P1-26): every role and every drum sound the realizer writes is audible,
// bounded and ends; output is deterministic; a playing clip tells the instrument each channel's role.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "preview/PreviewEngine.h"
#include "session/Audition.h"

#include <cmath>
#include <vector>

using namespace flowstate::plugin;
using preview::Engine;
using preview::Event;
using preview::Sound;

namespace {

constexpr double kRate = 48000.0;

struct Stats {
    float peak = 0.0f;
    double energy = 0.0;
    bool finite = true;
};

Stats stats(const std::vector<float>& l, const std::vector<float>& r) {
    Stats s;
    for (std::size_t i = 0; i < l.size(); ++i) {
        for (float v : {l[i], r[i]}) {
            if (!std::isfinite(v)) s.finite = false;
            s.peak = std::max(s.peak, std::abs(v));
            s.energy += static_cast<double>(v) * v;
        }
    }
    return s;
}

// Renders `seconds` with the events at the start, in 512-sample blocks.
void renderFor(Engine& e, std::vector<Event> events, double seconds, std::vector<float>& l, std::vector<float>& r) {
    const int total = static_cast<int>(seconds * kRate);
    l.assign(static_cast<std::size_t>(total), 0.0f);
    r.assign(static_cast<std::size_t>(total), 0.0f);
    for (int pos = 0; pos < total; pos += 512) {
        const int n = std::min(512, total - pos);
        std::vector<Event> block;
        for (const auto& ev : events)
            if (ev.sampleOffset >= pos && ev.sampleOffset < pos + n) {
                auto shifted = ev;
                shifted.sampleOffset -= pos;
                block.push_back(shifted);
            }
        e.render(l.data() + pos, r.data() + pos, n, block.data(), static_cast<int>(block.size()));
    }
}

Event on(int ch, int pitch, int vel, int at = 0) { return {at, Event::Kind::NoteOn, static_cast<std::uint8_t>(ch), static_cast<std::uint8_t>(pitch), static_cast<std::uint8_t>(vel)}; }
Event off(int ch, int pitch, int at) { return {at, Event::Kind::NoteOff, static_cast<std::uint8_t>(ch), static_cast<std::uint8_t>(pitch), 0}; }
Event sound(int ch, Sound s) { return {0, Event::Kind::SetSound, static_cast<std::uint8_t>(ch), static_cast<std::uint8_t>(s), 0}; }

}  // namespace

TEST_CASE("every pitched role sounds, stays below full scale and stops after release") {
    for (Sound s : {Sound::Chords, Sound::Pad, Sound::Arp, Sound::Bass, Sound::Melody, Sound::Counter}) {
        CAPTURE(static_cast<int>(s));
        Engine e;
        e.prepare(kRate);
        const int release = static_cast<int>(1.0 * kRate);
        std::vector<Event> ev{sound(0, s)};
        for (int p : {48, 55, 60, 64, 67}) ev.push_back(on(0, p, 127));
        for (int p : {48, 55, 60, 64, 67}) ev.push_back(off(0, p, release));
        std::vector<float> l, r;
        renderFor(e, ev, 6.0, l, r);
        const auto st = stats(l, r);
        CHECK(st.finite);
        CHECK(st.energy > 1.0);
        CHECK(st.peak < 1.0f);
        CHECK(e.activeVoices() == 0);
    }
}

TEST_CASE("every drum note the realizer writes sounds and ends") {
    const int notes[] = {35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56,
                         57, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 73, 74, 75, 76, 77, 80, 81, 82};
    for (int n : notes) {
        CAPTURE(n);
        Engine e;
        e.prepare(kRate);
        std::vector<float> l, r;
        renderFor(e, {on(9, n, 110)}, 5.0, l, r);
        const auto st = stats(l, r);
        CHECK(st.finite);
        CHECK(st.energy > 0.005);  // audible: the pedal hat, the softest, is about 0.026
        CHECK(st.peak < 1.0f);
        CHECK(e.activeVoices() == 0);
    }
}

TEST_CASE("roles change the sound; the same events give the same samples") {
    auto run = [](Sound s) {
        Engine e;
        e.prepare(kRate);
        std::vector<float> l, r;
        renderFor(e, {sound(2, s), on(2, 60, 100), off(2, 60, 24000)}, 1.0, l, r);
        return l;
    };
    CHECK(run(Sound::Bass) != run(Sound::Chords));
    CHECK(run(Sound::Pad) == run(Sound::Pad));
}

TEST_CASE("an open hat is choked by the next closed hat") {
    Engine a, b;
    a.prepare(kRate);
    b.prepare(kRate);
    std::vector<float> la, ra, lb, rb;
    renderFor(a, {on(9, 46, 110)}, 0.6, la, ra);
    renderFor(b, {on(9, 46, 110), on(9, 42, 1, 4800)}, 0.6, lb, rb);  // a very soft closed hat at 100 ms
    double tailA = 0, tailB = 0;
    for (std::size_t i = 14400; i < la.size(); ++i) {  // after 300 ms
        tailA += std::abs(la[i]);
        tailB += std::abs(lb[i]);
    }
    CHECK(tailB < tailA * 0.05);
}

TEST_CASE("an engine renders before prepare() is called (hosts may)") {
    Engine e;
    std::vector<float> l(512), r(512);
    Event ev = on(0, 60, 100);
    e.render(l.data(), r.data(), 512, &ev, 1);
    CHECK(e.activeVoices() == 1);
}

TEST_CASE("mono output folds both sides into one channel") {
    Engine e;
    e.prepare(kRate);
    std::vector<float> l(4800, 0.0f);
    std::vector<Event> ev{sound(0, Sound::Pad), on(0, 60, 100)};
    e.render(l.data(), nullptr, 4800, ev.data(), static_cast<int>(ev.size()));
    double energy = 0;
    for (float v : l) energy += static_cast<double>(v) * v;
    CHECK(energy > 0.0);
}

namespace {
struct RoleSink final : EventSink {
    std::vector<std::array<std::uint8_t, 16>> seen;
    void emit(const ScheduledEvent&) noexcept override {}
    void roles(int, const std::array<std::uint8_t, 16>& r) noexcept override { seen.push_back(r); }
};
}  // namespace

TEST_CASE("a clip announces its parts' roles when it starts playing") {
    namespace fb = flowstate::bridge;
    fb::Clip clip;
    clip.bars = 1;
    clip.ticksPerBar = 3840;
    fb::ClipPart bass;
    bass.partId = "b";
    bass.role = fb::Role::Bass;
    bass.channel = 2;
    bass.notes.push_back({0, 480, 36, 100});
    fb::ClipPart kit;
    kit.partId = "d";
    kit.role = fb::Role::Drums;
    kit.channel = 10;
    kit.notes.push_back({0, 120, 36, 100});
    clip.parts = {bass, kit};
    const auto rendered = renderAudition(clip, {});
    CHECK(rendered.channelRoles[1] == static_cast<std::uint8_t>(fb::Role::Bass));
    CHECK(rendered.channelRoles[9] == static_cast<std::uint8_t>(fb::Role::Drums));
    CHECK(rendered.channelRoles[0] == RenderedClip::kNoRole);

    AuditionScheduler s;
    RoleSink sink;
    s.setClip(&rendered, sink, 0);
    REQUIRE(sink.seen.size() == 1);
    CHECK(sink.seen[0] == rendered.channelRoles);

    // A queued clip announces its roles when it takes over.
    auto next = rendered;
    next.channelRoles[1] = static_cast<std::uint8_t>(fb::Role::Melody);
    s.queueClip(&next);
    BlockPosition pos;
    pos.isPlaying = false;
    pos.numSamples = 256;
    s.process(pos, sink);
    REQUIRE(sink.seen.size() == 2);
    CHECK(sink.seen[1][1] == static_cast<std::uint8_t>(fb::Role::Melody));
}
