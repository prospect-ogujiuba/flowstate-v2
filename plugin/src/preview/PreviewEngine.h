// The preview instrument (P1-26): a sound per part role, so an idea is judged by something closer to a
// record than a test tone. Synthesized, with no samples: virtual-analog and FM voices for the pitched
// roles, and an 808/909-style kit with hand percussion on channel 10 (General MIDI drum notes).
//
// JUCE-free, so it is unit-tested and renders offline (tools/preview_render.cpp).
// prepare() allocates (message thread). render() and the note calls run on the audio thread: no
// allocation, locks or I/O. Output is deterministic for the same events.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace flowstate::plugin::preview {

// The sound a channel plays. Values follow bridge Role (Chords..Drums); None = the channel's default
// (drums on channel 10, keys elsewhere).
enum class Sound : std::uint8_t { Chords, Pad, Arp, Bass, Melody, Counter, Drums, None = 255 };

using ChannelSounds = std::array<Sound, 16>;
ChannelSounds defaultSounds() noexcept;

struct Event {
    enum class Kind : std::uint8_t { NoteOn, NoteOff, SetSound, AllNotesOff };
    int sampleOffset = 0;
    Kind kind = Kind::NoteOn;
    std::uint8_t channel = 0;  // 0..15
    std::uint8_t pitch = 0;    // NoteOn/NoteOff; SetSound: the Sound value
    std::uint8_t velocity = 0;
};

namespace detail {

struct Svf {  // Simper's TPT state-variable filter
    float ic1 = 0.0f, ic2 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f;
    void set(float cutoffHz, float q, float sampleRate) noexcept;
    struct Out { float low, band, high; };
    Out process(float v0) noexcept;
    void clear() noexcept { ic1 = ic2 = 0.0f; }
};

struct Rng {
    std::uint32_t s = 0x9e3779b9u;
    float next() noexcept;  // -1..1
};

struct Tone {
    bool active = false, released = false;
    std::uint8_t channel = 0, note = 0;
    Sound sound = Sound::Chords;
    std::uint32_t age = 0;
    float vel = 0.0f, freq = 0.0f, t = 0.0f;
    double ph[4] = {0, 0, 0, 0};
    float env = 0.0f, envCoef = 0.0f, attackInc = 0.0f, sustain = 0.0f, releaseCoef = 0.0f;
    int stage = 0;  // 0 attack, 1 decay, 2 release
    Svf fl, fr;
    float panL = 1.0f, panR = 1.0f;
};

struct Hit {
    bool active = false, choked = false;
    std::uint8_t note = 0;
    std::uint32_t age = 0;
    float vel = 0.0f, t = 0.0f, life = 0.0f, choke = 1.0f;
    double ph[6] = {0, 0, 0, 0, 0, 0};
    Svf f1, f2;
    Rng rng;
    float panL = 1.0f, panR = 1.0f;
};

struct Comb {
    std::vector<float> buf;
    std::size_t i = 0;
    float store = 0.0f;
    float process(float in, float feedback, float damp) noexcept;
};
struct Allpass {
    std::vector<float> buf;
    std::size_t i = 0;
    float process(float in) noexcept;
};

}  // namespace detail

class Engine {
public:
    static constexpr int kTones = 32;
    static constexpr int kHits = 24;
    static constexpr int kChunk = 256;

    // Ready at 44.1 kHz from construction (message thread), so a host that renders before
    // prepareToPlay gets sound, not a crash.
    Engine() { prepare(44100.0); }

    // Message thread: sizes the reverb for this rate and resets.
    void prepare(double sampleRate);
    // Silence at once (no tails).
    void reset() noexcept;

    // Renders n samples into left and right (overwritten), applying the events at their offsets.
    // Events must be sorted by sampleOffset. right may be null: the mix is then folded to mono in left.
    void render(float* left, float* right, int n, const Event* events, int count) noexcept;

    void setSound(int channel, Sound sound) noexcept;
    void noteOn(int channel, int pitch, int velocity) noexcept;
    void noteOff(int channel, int pitch) noexcept;
    void allNotesOff() noexcept;  // releases (tails ring out)

    int activeVoices() const noexcept;

private:
    void apply(const Event& e) noexcept;
    void renderSegment(float* left, float* right, int n) noexcept;
    void startTone(detail::Tone& v, int channel, int pitch, int velocity, Sound sound) noexcept;
    void renderTone(detail::Tone& v, float* l, float* r, float* send, int n) noexcept;
    void startHit(detail::Hit& h, int pitch, int velocity) noexcept;
    void renderHit(detail::Hit& h, float* l, float* r, float* send, int n) noexcept;

    float sr = 44100.0f;
    ChannelSounds sounds = defaultSounds();
    std::array<detail::Tone, kTones> tones{};
    std::array<detail::Hit, kHits> hits{};
    std::uint32_t clock = 0;
    std::array<float, kChunk> sendBuf{};
    std::array<detail::Comb, 8> combs;     // 4 left, 4 right
    std::array<detail::Allpass, 4> allpasses;  // 2 left, 2 right
};

}  // namespace flowstate::plugin::preview
