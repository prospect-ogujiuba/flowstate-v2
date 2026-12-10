#include "preview/PreviewEngine.h"

#include <algorithm>
#include <cmath>

namespace flowstate::plugin::preview {

namespace {

constexpr float kTwoPi = 6.283185307179586f;
constexpr double kTwoPiD = 6.283185307179586;

float midiHz(int note) noexcept { return 440.0f * std::pow(2.0f, (static_cast<float>(note) - 69.0f) / 12.0f); }
float coef(float tauSeconds, float sampleRate) noexcept { return std::exp(-1.0f / (tauSeconds * sampleRate)); }
float velAmp(float v) noexcept { return std::pow(v, 1.4f); }

// Band-limited step correction for the naive saw and square.
float polyBlep(double t, double dt) noexcept {
    if (t < dt) {
        t /= dt;
        return static_cast<float>(t + t - t * t - 1.0);
    }
    if (t > 1.0 - dt) {
        t = (t - 1.0) / dt;
        return static_cast<float>(t * t + t + t + 1.0);
    }
    return 0.0f;
}

void advance(double& ph, double inc) noexcept {
    ph += inc;
    if (ph >= 1.0) ph -= std::floor(ph);
}

float saw(double& ph, double inc) noexcept {
    const float v = static_cast<float>(2.0 * ph - 1.0) - polyBlep(ph, inc);
    advance(ph, inc);
    return v;
}

float square(double& ph, double inc) noexcept {
    float v = ph < 0.5 ? 1.0f : -1.0f;
    v += polyBlep(ph, inc);
    double h = ph + 0.5;
    if (h >= 1.0) h -= 1.0;
    v -= polyBlep(h, inc);
    advance(ph, inc);
    return v;
}

float sine(double& ph, double inc) noexcept {
    const float v = static_cast<float>(std::sin(kTwoPiD * ph));
    advance(ph, inc);
    return v;
}

// Equal-power pan, -1 (left) .. 1 (right).
void pan(float p, float& l, float& r) noexcept {
    const float a = (std::clamp(p, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
    l = std::cos(a) * 1.41421356f;
    r = std::sin(a) * 1.41421356f;
}

// The 808 hat and cymbal oscillators: six square waves at inharmonic ratios.
constexpr float kMetal[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};

float metal(double* ph, float scale, float sampleRate) noexcept {
    float s = 0.0f;
    for (int i = 0; i < 6; ++i) {
        const double inc = kMetal[i] * scale / sampleRate;
        s += ph[i] < 0.5 ? 1.0f : -1.0f;
        advance(ph[i], inc);
    }
    return s / 6.0f;
}

bool isHat(int note) noexcept { return note == 42 || note == 44 || note == 46; }

struct TonePatch {
    float attack, decayTau, sustain, releaseTau, gain, send, pan;
};

TonePatch patchFor(Sound s) noexcept {
    switch (s) {
        case Sound::Bass: return {0.003f, 0.6f, 0.75f, 0.06f, 0.75f, 0.0f, 0.0f};
        case Sound::Chords: return {0.002f, 1.6f, 0.0f, 0.14f, 0.24f, 0.22f, 0.0f};
        case Sound::Pad: return {0.45f, 0.8f, 0.9f, 0.55f, 0.21f, 0.4f, 0.0f};
        case Sound::Arp: return {0.001f, 0.22f, 0.1f, 0.1f, 0.55f, 0.28f, -0.25f};
        case Sound::Melody: return {0.006f, 0.3f, 0.75f, 0.1f, 0.5f, 0.2f, 0.0f};
        case Sound::Counter: return {0.015f, 0.4f, 0.7f, 0.16f, 0.45f, 0.22f, 0.3f};
        default: return {0.002f, 1.6f, 0.0f, 0.14f, 0.2f, 0.22f, 0.0f};
    }
}

// Drum kit: how long a hit lasts, its level, reverb send and pan.
struct HitPatch {
    float life, gain, send, pan;
};

HitPatch hitFor(int note) noexcept {
    switch (note) {
        case 35: case 36: return {0.9f, 0.95f, 0.0f, 0.0f};
        case 38: case 40: return {0.5f, 0.6f, 0.12f, 0.0f};
        case 39: return {0.5f, 0.6f, 0.15f, 0.05f};
        case 37: return {0.1f, 0.45f, 0.08f, 0.0f};
        case 42: return {0.2f, 0.26f, 0.03f, 0.2f};
        case 44: return {0.15f, 0.2f, 0.03f, 0.2f};
        case 46: return {1.4f, 0.24f, 0.05f, 0.2f};
        case 41: return {1.0f, 0.55f, 0.08f, -0.35f};
        case 43: return {1.0f, 0.55f, 0.08f, -0.25f};
        case 45: return {0.9f, 0.55f, 0.08f, -0.15f};
        case 47: return {0.9f, 0.55f, 0.08f, 0.0f};
        case 48: return {0.8f, 0.5f, 0.08f, 0.15f};
        case 50: return {0.8f, 0.5f, 0.08f, 0.3f};
        case 49: case 57: return {4.5f, 0.2f, 0.1f, -0.3f};
        case 52: return {3.0f, 0.18f, 0.1f, 0.3f};
        case 55: return {1.8f, 0.18f, 0.1f, 0.35f};
        case 51: case 59: return {2.8f, 0.16f, 0.08f, 0.35f};
        case 53: return {2.0f, 0.18f, 0.08f, 0.35f};
        case 54: return {0.6f, 0.26f, 0.08f, -0.35f};
        case 56: return {0.8f, 0.26f, 0.08f, 0.25f};
        case 60: return {0.45f, 0.42f, 0.1f, 0.35f};
        case 61: return {0.55f, 0.45f, 0.1f, 0.3f};
        case 62: return {0.2f, 0.45f, 0.1f, -0.3f};
        case 63: return {0.75f, 0.48f, 0.1f, -0.3f};
        case 64: return {0.9f, 0.5f, 0.1f, -0.4f};
        case 65: return {1.4f, 0.32f, 0.12f, 0.4f};
        case 66: return {1.6f, 0.34f, 0.12f, 0.3f};
        case 67: return {1.2f, 0.22f, 0.12f, -0.4f};
        case 68: return {1.2f, 0.22f, 0.12f, -0.3f};
        case 69: return {0.3f, 0.2f, 0.06f, 0.4f};
        case 70: case 82: return {0.25f, 0.2f, 0.06f, 0.4f};
        case 73: return {0.25f, 0.26f, 0.08f, -0.4f};
        case 74: return {0.45f, 0.26f, 0.08f, -0.4f};
        case 75: return {0.15f, 0.36f, 0.1f, 0.3f};
        case 76: return {0.2f, 0.32f, 0.1f, -0.25f};
        case 77: return {0.2f, 0.32f, 0.1f, -0.2f};
        case 80: return {0.4f, 0.12f, 0.1f, 0.45f};
        case 81: return {4.5f, 0.12f, 0.12f, 0.45f};
        default: return {0.4f, 0.2f, 0.05f, 0.0f};
    }
}

constexpr int kCombL[4] = {1116, 1188, 1277, 1356};
constexpr int kAllpass[2] = {556, 441};
constexpr int kStereoSpread = 23;
// Headroom: a full idea sits around -18 dBFS RMS, so the saturation only catches peaks.
constexpr float kMasterGain = 0.35f;
// The kit against the pitched parts.
constexpr float kDrumBus = 0.7f;

}  // namespace

ChannelSounds defaultSounds() noexcept {
    ChannelSounds s{};
    s.fill(Sound::None);
    return s;
}

namespace detail {

void Svf::set(float cutoffHz, float q, float sampleRate) noexcept {
    const float fc = std::clamp(cutoffHz, 20.0f, sampleRate * 0.45f);
    const float g = std::tan(3.14159265f * fc / sampleRate);
    k = 1.0f / std::max(q, 0.1f);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

Svf::Out Svf::process(float v0) noexcept {
    const float v3 = v0 - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    return {v2, v1, v0 - k * v1 - v2};
}

float Rng::next() noexcept {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s) * (2.0f / 4294967295.0f) - 1.0f;
}

float Comb::process(float in, float feedback, float damp) noexcept {
    const float out = buf[i];
    store = out * (1.0f - damp) + store * damp;
    buf[i] = in + store * feedback;
    if (++i >= buf.size()) i = 0;
    return out;
}

float Allpass::process(float in) noexcept {
    const float b = buf[i];
    buf[i] = in + b * 0.5f;
    if (++i >= buf.size()) i = 0;
    return b - in;
}

}  // namespace detail

using detail::Hit;
using detail::Tone;

void Engine::prepare(double sampleRate) {
    sr = static_cast<float>(sampleRate > 0.0 ? sampleRate : 44100.0);
    const float scale = sr / 44100.0f;
    for (int i = 0; i < 4; ++i) {
        combs[static_cast<std::size_t>(i)].buf.assign(static_cast<std::size_t>(kCombL[i] * scale), 0.0f);
        combs[static_cast<std::size_t>(i + 4)].buf.assign(static_cast<std::size_t>((kCombL[i] + kStereoSpread) * scale), 0.0f);
    }
    for (int i = 0; i < 2; ++i) {
        allpasses[static_cast<std::size_t>(i)].buf.assign(static_cast<std::size_t>(kAllpass[i] * scale), 0.0f);
        allpasses[static_cast<std::size_t>(i + 2)].buf.assign(static_cast<std::size_t>((kAllpass[i] + kStereoSpread) * scale), 0.0f);
    }
    reset();
}

void Engine::reset() noexcept {
    for (auto& v : tones) v.active = false;
    for (auto& h : hits) h.active = false;
    for (auto& c : combs) {
        std::fill(c.buf.begin(), c.buf.end(), 0.0f);
        c.i = 0;
        c.store = 0.0f;
    }
    for (auto& a : allpasses) {
        std::fill(a.buf.begin(), a.buf.end(), 0.0f);
        a.i = 0;
    }
}

int Engine::activeVoices() const noexcept {
    int n = 0;
    for (const auto& v : tones) n += v.active ? 1 : 0;
    for (const auto& h : hits) n += h.active ? 1 : 0;
    return n;
}

void Engine::setSound(int channel, Sound sound) noexcept {
    if (channel >= 0 && channel < 16) sounds[static_cast<std::size_t>(channel)] = sound;
}

void Engine::noteOn(int channel, int pitch, int velocity) noexcept {
    if (channel < 0 || channel > 15 || pitch < 0 || pitch > 127) return;
    if (velocity <= 0) {
        noteOff(channel, pitch);
        return;
    }
    Sound s = sounds[static_cast<std::size_t>(channel)];
    if (s == Sound::None) s = channel == 9 ? Sound::Drums : Sound::Chords;
    ++clock;

    if (s == Sound::Drums) {
        // A new hat chokes the ringing hats, as on a real hi-hat.
        if (isHat(pitch))
            for (auto& h : hits)
                if (h.active && isHat(h.note)) h.choked = true;
        Hit* pick = nullptr;
        for (auto& h : hits)
            if (!h.active) { pick = &h; break; }
        if (pick == nullptr) {
            pick = &hits[0];
            for (auto& h : hits)
                if (h.age < pick->age) pick = &h;
        }
        startHit(*pick, pitch, velocity);
        return;
    }

    // Same key again: retrigger that voice. Else a free voice, else the oldest released, else the oldest.
    Tone* pick = nullptr;
    for (auto& v : tones)
        if (v.active && v.channel == channel && v.note == pitch) { pick = &v; break; }
    if (pick == nullptr)
        for (auto& v : tones)
            if (!v.active) { pick = &v; break; }
    if (pick == nullptr) {
        for (auto& v : tones)
            if (v.released && (pick == nullptr || v.age < pick->age)) pick = &v;
    }
    if (pick == nullptr) {
        pick = &tones[0];
        for (auto& v : tones)
            if (v.age < pick->age) pick = &v;
    }
    startTone(*pick, channel, pitch, velocity, s);
}

void Engine::noteOff(int channel, int pitch) noexcept {
    for (auto& v : tones) {
        if (v.active && !v.released && v.channel == channel && v.note == pitch) {
            v.released = true;
            v.stage = 2;
        }
    }
    // Drum hits are one-shots: note-off lets them ring out.
}

void Engine::allNotesOff() noexcept {
    for (auto& v : tones) {
        if (v.active) {
            v.released = true;
            v.stage = 2;
        }
    }
}

void Engine::apply(const Event& e) noexcept {
    switch (e.kind) {
        case Event::Kind::NoteOn: noteOn(e.channel, e.pitch, e.velocity); break;
        case Event::Kind::NoteOff: noteOff(e.channel, e.pitch); break;
        case Event::Kind::SetSound: setSound(e.channel, static_cast<Sound>(e.pitch)); break;
        case Event::Kind::AllNotesOff: allNotesOff(); break;
    }
}

void Engine::render(float* left, float* right, int n, const Event* events, int count) noexcept {
    int ei = 0, pos = 0;
    while (pos < n) {
        while (ei < count && events[ei].sampleOffset <= pos) apply(events[ei++]);
        int end = std::min(n, pos + kChunk);
        if (ei < count) end = std::min(end, std::max(pos + 1, events[ei].sampleOffset));
        renderSegment(left + pos, right != nullptr ? right + pos : nullptr, end - pos);
        pos = end;
    }
    while (ei < count) apply(events[ei++]);  // offsets past the block: apply rather than lose them
}

void Engine::renderSegment(float* left, float* right, int n) noexcept {
    // right == null (mono bus): render both sides, then fold them into left.
    std::array<float, kChunk> rightScratch;
    float* r = right != nullptr ? right : rightScratch.data();
    std::fill(left, left + n, 0.0f);
    std::fill(r, r + n, 0.0f);
    std::fill(sendBuf.begin(), sendBuf.begin() + n, 0.0f);

    for (auto& v : tones)
        if (v.active) renderTone(v, left, r, sendBuf.data(), n);
    for (auto& h : hits)
        if (h.active) renderHit(h, left, r, sendBuf.data(), n);

    // A small Freeverb-style room on the send.
    const bool room = !combs[0].buf.empty();
    for (int i = 0; i < n; ++i) {
        const float in = sendBuf[static_cast<std::size_t>(i)] * 0.3f;
        float wl = 0.0f, wr = 0.0f;
        for (int c = 0; c < (room ? 4 : 0); ++c) {
            wl += combs[static_cast<std::size_t>(c)].process(in, 0.8f, 0.35f);
            wr += combs[static_cast<std::size_t>(c + 4)].process(in, 0.8f, 0.35f);
        }
        if (room) {
            wl = allpasses[1].process(allpasses[0].process(wl));
            wr = allpasses[3].process(allpasses[2].process(wr));
        }
        // Gentle master saturation keeps dense ideas from clipping without pumping.
        left[i] = std::tanh(kMasterGain * (left[i] + wl * 0.5f));
        r[i] = std::tanh(kMasterGain * (r[i] + wr * 0.5f));
        if (right == nullptr) left[i] = 0.5f * (left[i] + r[i]);
    }
}

// ---- Pitched voices --------------------------------------------------------------------------

void Engine::startTone(Tone& v, int channel, int pitch, int velocity, Sound sound) noexcept {
    const auto p = patchFor(sound);
    const bool retrigger = v.active && v.channel == channel && v.note == pitch;
    v.active = true;
    v.released = false;
    v.channel = static_cast<std::uint8_t>(channel);
    v.note = static_cast<std::uint8_t>(pitch);
    v.sound = sound;
    v.age = clock;
    v.vel = static_cast<float>(velocity) / 127.0f;
    v.freq = midiHz(pitch);
    v.t = 0.0f;
    if (!retrigger) {
        v.env = 0.0f;
        for (auto& ph : v.ph) ph = 0.0;
        // Spread the pad's detuned oscillators so they don't start in phase.
        v.ph[1] = 0.33;
        v.ph[2] = 0.67;
        v.fl.clear();
        v.fr.clear();
    }
    v.stage = 0;
    v.attackInc = 1.0f / std::max(1.0f, p.attack * sr);
    // Keys decay faster up high, like a struck string or tine.
    float decay = p.decayTau;
    if (sound == Sound::Chords) decay *= std::clamp(std::pow(2.0f, -(static_cast<float>(pitch) - 60.0f) / 24.0f), 0.4f, 2.0f);
    v.envCoef = coef(decay, sr);
    v.sustain = p.sustain;
    v.releaseCoef = coef(p.releaseTau, sr);
    pan(p.pan, v.panL, v.panR);
}

void Engine::renderTone(Tone& v, float* l, float* r, float* send, int n) noexcept {
    const auto p = patchFor(v.sound);
    const float amp = velAmp(v.vel) * p.gain;
    const float dt = 1.0f / sr;
    const double f = v.freq;
    const double inc = f / sr;

    for (int i = 0; i < n; ++i) {
        // Amplitude envelope: linear attack, exponential decay to sustain, exponential release.
        if (v.stage == 0) {
            v.env += v.attackInc;
            if (v.env >= 1.0f) {
                v.env = 1.0f;
                v.stage = 1;
            }
        } else if (v.stage == 1) {
            v.env = v.sustain + (v.env - v.sustain) * v.envCoef;
        } else {
            v.env *= v.releaseCoef;
            if (v.env < 3.0e-4f) {  // -70 dB
                v.active = false;
                return;
            }
        }
        const float t = v.t;
        const bool updateFilter = (i & 15) == 0;
        float outL = 0.0f, outR = 0.0f;

        switch (v.sound) {
            case Sound::Bass: {
                // Sub sine under a filtered saw, with a little drive.
                if (updateFilter)
                    v.fl.set(120.0f + v.freq * 2.0f + 1800.0f * v.vel * std::exp(-t / 0.18f), 0.9f, sr);
                const float sub = sine(v.ph[0], inc);
                const float body = v.fl.process(saw(v.ph[1], inc)).low;
                const float s = std::tanh(1.4f * (0.75f * sub + 0.5f * body));
                outL = outR = s;
                break;
            }
            case Sound::Pad: {
                // Three detuned saws, spread left and right, through a slowly moving low-pass.
                if (updateFilter) {
                    const float lfo = 0.5f + 0.5f * std::sin(kTwoPi * 0.23f * t + static_cast<float>(v.note));
                    const float cut = 700.0f + 700.0f * lfo + 700.0f * v.vel;
                    v.fl.set(cut, 0.6f, sr);
                    v.fr.set(cut * 1.07f, 0.6f, sr);
                }
                const float a = saw(v.ph[0], inc * 0.99538);  // -8 cents
                const float b = saw(v.ph[1], inc);
                const float c = saw(v.ph[2], inc * 1.00463);  // +8 cents
                const float sub = 0.4f * sine(v.ph[3], inc * 0.5);
                outL = v.fl.process(a + 0.6f * b).low + sub;
                outR = v.fr.process(c + 0.6f * b).low + sub;
                break;
            }
            case Sound::Arp: {
                // Pluck: saw and square with a snapping filter envelope. Two filter stages (24 dB/oct)
                // keep the snap round, not buzzy.
                if (updateFilter) {
                    const float cut = 250.0f + v.freq * 2.0f + 2400.0f * v.vel * std::exp(-t / 0.08f);
                    v.fl.set(cut, 0.8f, sr);
                    v.fr.set(cut, 0.6f, sr);
                }
                const float s = v.fr.process(v.fl.process(saw(v.ph[0], inc) + 0.4f * square(v.ph[1], inc * 1.003)).low).low;
                outL = outR = s;
                break;
            }
            case Sound::Melody: {
                // Lead: saw and square, with vibrato that fades in on held notes.
                const float depth = 0.006f * std::clamp((t - 0.25f) / 0.3f, 0.0f, 1.0f);
                const double vib = inc * (1.0 + depth * std::sin(kTwoPi * 5.5f * t));
                // Two filter stages (24 dB/oct), cutoff following the pitch, so it sings and doesn't buzz.
                if (updateFilter) {
                    const float cut = std::min(500.0f + v.freq * 1.8f + 1000.0f * v.vel * std::exp(-t / 0.2f), 3500.0f);
                    v.fl.set(cut, 0.75f, sr);
                    v.fr.set(cut, 0.6f, sr);
                }
                const float s = v.fr.process(v.fl.process(saw(v.ph[0], vib) + 0.4f * square(v.ph[1], vib * 1.005)).low).low;
                outL = outR = s;
                break;
            }
            case Sound::Counter: {
                // A mellow, hollow square under the lead.
                if (updateFilter) {
                    v.fl.set(700.0f + v.freq * 1.5f, 0.7f, sr);
                    v.fr.set(700.0f + v.freq * 1.5f, 0.6f, sr);
                }
                const float s = v.fr.process(v.fl.process(square(v.ph[0], inc)).low).low + 0.5f * sine(v.ph[1], inc);
                outL = outR = s;
                break;
            }
            default: {
                // Keys: a two-pair FM electric piano. Pair 1 is the body (ratio 1, index falling with
                // time); pair 2 is the tine (ratio 14, a quick bright attack). Tremolo pans it gently.
                // The tine softens up high, and a pitch-tracking low-pass rounds off the top.
                const float high = std::clamp(std::pow(2.0f, -(static_cast<float>(v.note) - 60.0f) / 18.0f), 0.25f, 1.0f);
                const float idx1 = (0.3f + 1.0f * v.vel) * std::exp(-t / 0.4f) + 0.15f;
                const float idx2 = 0.7f * v.vel * high * std::exp(-t / 0.015f);
                const float m1 = static_cast<float>(std::sin(kTwoPiD * v.ph[1]));
                const float m2 = static_cast<float>(std::sin(kTwoPiD * v.ph[3]));
                const float c1 = static_cast<float>(std::sin(kTwoPiD * v.ph[0] + idx1 * m1));
                const float c2 = static_cast<float>(std::sin(kTwoPiD * v.ph[2] + idx2 * m2));
                advance(v.ph[0], inc);
                advance(v.ph[1], inc);
                advance(v.ph[2], inc);
                advance(v.ph[3], std::min(inc * 14.0, 0.45));
                if (updateFilter) v.fl.set(std::min(2600.0f + v.freq * 4.0f, 8000.0f), 0.5f, sr);
                const float s = v.fl.process(c1 + 0.3f * c2).low;
                const float trem = 0.12f * std::sin(kTwoPi * 4.5f * t);
                outL = s * (1.0f + trem);
                outR = s * (1.0f - trem);
                break;
            }
        }

        const float g = amp * v.env;
        l[i] += outL * g * v.panL;
        r[i] += outR * g * v.panR;
        send[i] += 0.5f * (outL + outR) * g * p.send;
        v.t += dt;
    }
}

// ---- Drums -----------------------------------------------------------------------------------

void Engine::startHit(Hit& h, int pitch, int velocity) noexcept {
    const auto p = hitFor(pitch);
    h.active = true;
    h.choked = false;
    h.choke = 1.0f;
    h.note = static_cast<std::uint8_t>(pitch);
    h.age = clock;
    h.vel = static_cast<float>(velocity) / 127.0f;
    h.t = 0.0f;
    h.life = p.life;
    for (auto& ph : h.ph) ph = 0.0;
    h.f1.clear();
    h.f2.clear();
    h.rng.s = 0x9e3779b9u ^ (static_cast<std::uint32_t>(pitch) * 2654435761u) ^ clock;
    if (h.rng.s == 0) h.rng.s = 1;
    pan(p.pan, h.panL, h.panR);

    // Fixed filters per sound, set once.
    switch (pitch) {
        case 38: h.f1.set(3500.0f, 0.7f, sr); break;
        case 40: h.f1.set(4500.0f, 0.7f, sr); break;
        case 39: h.f1.set(1150.0f, 2.0f, sr); break;
        case 37: h.f1.set(4000.0f, 1.0f, sr); break;
        case 42: case 44: case 46: h.f1.set(7500.0f, 0.7f, sr); h.f2.set(9000.0f, 0.7f, sr); break;
        case 49: case 57: case 52: case 55: h.f1.set(4000.0f, 0.7f, sr); break;
        case 51: case 59: case 53: h.f1.set(5000.0f, 1.2f, sr); break;
        case 54: h.f1.set(7500.0f, 1.5f, sr); h.f2.set(8000.0f, 0.7f, sr); break;
        case 56: h.f1.set(900.0f, 1.6f, sr); break;
        case 69: h.f1.set(6500.0f, 0.7f, sr); break;
        case 70: case 82: h.f1.set(5500.0f, 0.7f, sr); h.f2.set(8000.0f, 1.0f, sr); break;
        case 73: case 74: h.f1.set(3000.0f, 2.0f, sr); break;
        case 41: case 43: case 45: case 47: case 48: case 50: h.f1.set(1500.0f, 0.7f, sr); break;
        case 60: case 61: case 62: case 63: case 64: h.f1.set(2500.0f, 0.7f, sr); break;
        default: h.f1.set(2000.0f, 0.7f, sr); break;
    }
}

void Engine::renderHit(Hit& h, float* l, float* r, float* send, int n) noexcept {
    const auto p = hitFor(h.note);
    const float amp = velAmp(h.vel) * p.gain * kDrumBus;
    const float dt = 1.0f / sr;
    const float chokeCoef = coef(0.006f, sr);
    const int note = h.note;

    auto membrane = [&](float base, float bend, float bendTau, float tau, float overtone) {
        const float t = h.t;
        const double f = base * (1.0f + bend * std::exp(-t / bendTau));
        const float body = static_cast<float>(std::sin(kTwoPiD * h.ph[0]));
        const float over = static_cast<float>(std::sin(kTwoPiD * h.ph[1]));
        advance(h.ph[0], f / sr);
        advance(h.ph[1], f * 1.59 / sr);
        const float slap = h.f1.process(h.rng.next()).high * std::exp(-t / 0.004f) * 0.35f;
        return (body + overtone * over) * std::exp(-t / tau) + slap;
    };
    auto partials = [&](float f0, const float* ratios, const float* levels, int count, float tau) {
        float s = 0.0f;
        for (int k = 0; k < count; ++k) {
            const double f = std::min<double>(f0 * ratios[k], sr * 0.45);
            s += levels[k] * static_cast<float>(std::sin(kTwoPiD * h.ph[k]));
            advance(h.ph[k], f / sr);
        }
        return s * std::exp(-h.t / tau);
    };

    for (int i = 0; i < n; ++i) {
        const float t = h.t;
        float s = 0.0f;
        switch (note) {
            case 35:
            case 36: {
                // 808-style kick: a sine that drops fast in pitch, a long body and a click.
                const double f = 48.0 + 115.0 * std::exp(-t / 0.035f) + 60.0 * std::exp(-t / 0.004f);
                const float body = static_cast<float>(std::sin(kTwoPiD * h.ph[0]));
                advance(h.ph[0], f / sr);
                const float click = h.rng.next() * std::exp(-t / 0.0015f) * 0.25f;
                s = std::tanh(1.8f * body * std::exp(-t / 0.32f)) * 0.9f + click;
                break;
            }
            case 38:
            case 40: {
                const float bright = note == 40 ? 1.2f : 1.0f;
                const float tone = (0.55f * static_cast<float>(std::sin(kTwoPiD * h.ph[0])) +
                                    0.3f * static_cast<float>(std::sin(kTwoPiD * h.ph[1]))) *
                                   std::exp(-t / 0.05f);
                advance(h.ph[0], (185.0 * (1.0 + 0.2 * std::exp(-t / 0.01f))) / sr);
                advance(h.ph[1], 330.0 / sr);
                const auto f = h.f1.process(h.rng.next());
                const float noise = (0.6f * f.band + 0.5f * f.high) * bright * std::exp(-t / 0.13f);
                s = tone + noise;
                break;
            }
            case 39: {
                // Clap: three quick bursts, then a short room tail.
                float env = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    const float tk = t - 0.011f * static_cast<float>(k);
                    if (tk >= 0.0f) env += std::exp(-tk / 0.004f);
                }
                if (t > 0.022f) env += 0.7f * std::exp(-(t - 0.022f) / 0.11f);
                s = h.f1.process(h.rng.next()).band * env * 2.2f;
                break;
            }
            case 37: {
                const float tone = 0.8f * static_cast<float>(std::sin(kTwoPiD * h.ph[0])) * std::exp(-t / 0.010f) +
                                   0.5f * static_cast<float>(std::sin(kTwoPiD * h.ph[1])) * std::exp(-t / 0.018f);
                advance(h.ph[0], 1720.0 / sr);
                advance(h.ph[1], 830.0 / sr);
                s = tone + h.f1.process(h.rng.next()).band * std::exp(-t / 0.004f) * 0.6f;
                break;
            }
            case 42:
            case 44:
            case 46: {
                const float tau = note == 42 ? 0.035f : note == 44 ? 0.025f : 0.28f;
                const float m = metal(h.ph, 1.0f, sr) + 0.35f * h.rng.next();
                s = h.f2.process(h.f1.process(m).high).low * std::exp(-t / tau) * 1.6f;
                break;
            }
            case 41: case 43: case 45: case 47: case 48: case 50: {
                const float base = note == 41 ? 82.0f : note == 43 ? 98.0f : note == 45 ? 110.0f
                                 : note == 47 ? 131.0f : note == 48 ? 147.0f : 175.0f;
                s = membrane(base, 0.6f, 0.04f, 0.22f, 0.15f);
                break;
            }
            case 49: case 57: case 52: case 55: {
                const float tau = note == 55 ? 0.45f : note == 52 ? 0.8f : 1.1f;
                const float m = 0.6f * metal(h.ph, 1.3f, sr) + 0.6f * h.rng.next();
                s = h.f1.process(m).high * std::exp(-t / tau);
                break;
            }
            case 51:
            case 59: {
                const float m = metal(h.ph, 1.6f, sr) + 0.2f * h.rng.next();
                const float wash = h.f1.process(m).band * std::exp(-t / 0.7f);
                const float ping = 0.25f * std::sin(kTwoPi * 3150.0f * t) * std::exp(-t / 0.6f);
                s = wash + ping;
                break;
            }
            case 53: {
                static constexpr float ratios[3] = {1.0f, 1.5f, 3.46f};
                static constexpr float levels[3] = {0.6f, 0.45f, 0.25f};
                s = partials(740.0f, ratios, levels, 3, 0.5f);
                break;
            }
            case 54: {
                const float m = h.f2.process(metal(h.ph, 2.0f, sr)).high;
                const float env = std::min(1.0f, t / 0.002f) * std::exp(-t / 0.12f);
                s = (h.f1.process(h.rng.next()).band * 1.4f + 0.5f * m) * env;
                break;
            }
            case 56: {
                // 808 cowbell: two squares through a band-pass, with a two-stage decay.
                const float sq = (square(h.ph[0], 540.0 / sr) + square(h.ph[1], 800.0 / sr)) * 0.5f;
                s = h.f1.process(sq).band * (0.65f * std::exp(-t / 0.02f) + 0.35f * std::exp(-t / 0.18f)) * 1.8f;
                break;
            }
            case 60: s = membrane(400.0f, 0.25f, 0.02f, 0.09f, 0.35f); break;
            case 61: s = membrane(290.0f, 0.25f, 0.02f, 0.12f, 0.35f); break;
            case 62: s = membrane(340.0f, 0.15f, 0.01f, 0.04f, 0.2f) * 1.2f; break;
            case 63: s = membrane(330.0f, 0.12f, 0.015f, 0.18f, 0.3f); break;
            case 64: s = membrane(230.0f, 0.12f, 0.015f, 0.22f, 0.3f); break;
            case 65:
            case 66: {
                const float base = note == 65 ? 560.0f : 400.0f;
                const float body = membrane(base, 0.1f, 0.01f, 0.2f, 0.2f);
                const float ring = 0.35f * static_cast<float>(std::sin(kTwoPiD * h.ph[2]) + 0.6 * std::sin(kTwoPiD * h.ph[3])) *
                                   std::exp(-t / 0.4f);
                advance(h.ph[2], base * 2.32 / sr);
                advance(h.ph[3], base * 3.7 / sr);
                s = body + ring;
                break;
            }
            case 67:
            case 68: {
                static constexpr float ratios[3] = {1.0f, 2.7f, 4.1f};
                static constexpr float levels[3] = {0.7f, 0.35f, 0.18f};
                s = partials(note == 67 ? 950.0f : 650.0f, ratios, levels, 3, 0.3f);
                break;
            }
            case 69:
            case 70:
            case 82: {
                const float tau = note == 69 ? 0.06f : 0.045f;
                const float env = std::min(1.0f, t / 0.012f) * (t > 0.012f ? std::exp(-(t - 0.012f) / tau) : 1.0f);
                float x = h.f1.process(h.rng.next()).high;
                if (note != 69) x = h.f2.process(x).band * 1.5f + 0.4f * x;
                s = x * env;
                break;
            }
            case 73:
            case 74: {
                const float len = note == 73 ? 0.16f : 0.35f;
                const float gate = 0.5f + 0.5f * std::sin(kTwoPi * 38.0f * t);
                const float window = t < len ? std::sin(3.14159265f * t / len) : 0.0f;
                s = h.f1.process(h.rng.next()).band * gate * gate * window * 2.0f;
                break;
            }
            case 75: {
                static constexpr float ratios[2] = {1.0f, 2.04f};
                static constexpr float levels[2] = {0.9f, 0.3f};
                s = partials(2500.0f, ratios, levels, 2, 0.028f);
                break;
            }
            case 76:
            case 77: {
                static constexpr float ratios[2] = {1.0f, 2.9f};
                static constexpr float levels[2] = {0.85f, 0.35f};
                s = partials(note == 76 ? 1800.0f : 1300.0f, ratios, levels, 2, 0.035f);
                break;
            }
            case 80:
            case 81: {
                static constexpr float ratios[3] = {1.0f, 2.72f, 5.4f};
                static constexpr float levels[3] = {0.6f, 0.4f, 0.25f};
                s = partials(4200.0f, ratios, levels, 3, note == 80 ? 0.08f : 1.2f);
                break;
            }
            default: s = h.f1.process(h.rng.next()).high * std::exp(-t / 0.08f); break;
        }

        if (h.choked) h.choke *= chokeCoef;
        const float g = amp * h.choke;
        l[i] += s * g * h.panL;
        r[i] += s * g * h.panR;
        send[i] += s * g * p.send;
        h.t += dt;
        if (h.t >= h.life || h.choke < 1.0e-4f) {
            h.active = false;
            return;
        }
    }
}

}  // namespace flowstate::plugin::preview
