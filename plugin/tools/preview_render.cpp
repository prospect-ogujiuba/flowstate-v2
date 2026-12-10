// fs-preview-render: plays a realized plan (fs-realize --out-notes) through the preview instrument
// and writes a WAV, so the preview sounds can be judged blind without a DAW (P1-26).
//
// usage: fs-preview-render --in notes.json --out out.wav [--legacy] [--loops N] [--rate HZ] [--rms DBFS]
//   --legacy   the Phase 0 preview (triangle tones, sine and noise drums), for the old-against-new test
//   --rms      loudness-match to this RMS level (default -18 dBFS), so neither option wins by level; 0 = as rendered

#include "preview/PreviewEngine.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using flowstate::plugin::preview::Engine;
using flowstate::plugin::preview::Event;
using flowstate::plugin::preview::Sound;

namespace {

// ---- The Phase 0 preview, ported from the removed PreviewSynth.h (JUCE ADSR and voices) ----------

struct LegacyTone {
    bool active = false, released = false;
    int ch = 0, note = 0, stage = 0;  // 0 attack, 1 decay, 2 sustain, 3 release
    unsigned age = 0;
    double phase = 0, inc = 0;
    float level = 0, env = 0, releaseRate = 0;
};

struct LegacyDrum {
    bool active = false, kick = false, hat = false;
    double pitch = 0, bell = 0, phase = 0;
    int remaining = 0, total = 1, note = 0;
    unsigned age = 0;
    float level = 0, last = 0;
};

class Legacy {
public:
    explicit Legacy(double rate) : sr(rate) {}

    void noteOn(int ch, int note, int vel) {
        ++clock;
        const float v = static_cast<float>(vel) / 127.0f;
        if (ch == 9) {
            LegacyDrum* d = pickOldest(drums);
            *d = {};
            d->active = true;
            d->age = clock;
            d->note = note;
            d->kick = note == 35 || note == 36;
            d->hat = note == 42 || note == 44 || note == 46;
            d->pitch = membraneHz(note);
            d->bell = d->pitch > 0 ? 0 : bellHz(note);
            d->remaining = static_cast<int>(sr * (d->kick ? 0.18 : d->hat ? 0.045 : d->pitch > 0 ? 0.16
                                                  : d->bell > 0 ? (note == 81 ? 0.4 : 0.07) : 0.12));
            d->total = d->remaining;
            d->level = 0.3f * v;
            return;
        }
        LegacyTone* t = pickOldest(tones);
        *t = {};
        t->active = true;
        t->age = clock;
        t->ch = ch;
        t->note = note;
        t->inc = 440.0 * std::pow(2.0, (note - 69) / 12.0) / sr;
        t->level = 0.08f * v;
    }

    void noteOff(int ch, int note) {
        for (auto& t : tones)
            if (t.active && !t.released && t.ch == ch && t.note == note) {
                t.released = true;
                t.stage = 3;
                t.releaseRate = t.env / static_cast<float>(0.12 * sr);  // JUCE ADSR: linear from the current level
            }
    }

    void render(float* l, float* r, int n) {
        const float attack = 1.0f / static_cast<float>(0.004 * sr), decay = (1.0f - 0.55f) / static_cast<float>(0.25 * sr);
        for (int i = 0; i < n; ++i) {
            float s = 0;
            for (auto& t : tones) {
                if (!t.active) continue;
                // JUCE ADSR {0.004, 0.25, 0.55, 0.12}: linear segments.
                if (t.stage == 0) {
                    t.env += attack;
                    if (t.env >= 1.0f) { t.env = 1.0f; t.stage = 1; }
                } else if (t.stage == 1) {
                    t.env -= decay;
                    if (t.env <= 0.55f) { t.env = 0.55f; t.stage = 2; }
                } else if (t.stage == 3) {
                    t.env -= t.releaseRate;
                    if (t.env <= 0) { t.active = false; continue; }
                }
                s += static_cast<float>(4.0 * std::abs(t.phase - 0.5) - 1.0) * t.level * t.env;
                t.phase += t.inc;
                if (t.phase >= 1.0) t.phase -= 1.0;
            }
            for (auto& d : drums) {
                if (!d.active) continue;
                const float tt = 1.0f - static_cast<float>(d.remaining) / static_cast<float>(d.total);
                const float env = (1 - tt) * (1 - tt);
                float x;
                if (d.kick) {
                    d.phase += 6.283185307 * (45.0 + 110.0 * (1 - tt) * (1 - tt)) / sr;
                    x = static_cast<float>(std::sin(d.phase));
                } else if (d.pitch > 0) {
                    d.phase += 6.283185307 * d.pitch * (1.0 + 0.15 * (1 - tt)) / sr;
                    x = static_cast<float>(std::sin(d.phase)) * 0.9f + noise() * 0.1f * (1 - tt);
                } else if (d.bell > 0) {
                    d.phase += 6.283185307 * d.bell / sr;
                    x = static_cast<float>(std::sin(d.phase) * 0.6 + std::sin(d.phase * 1.48) * 0.4);
                } else {
                    x = noise();
                    if (d.hat) {
                        const float hp = x - d.last;
                        d.last = x;
                        x = hp * 0.5f;
                    }
                }
                s += x * env * d.level;
                if (--d.remaining <= 0) d.active = false;
            }
            l[i] = r[i] = s;
        }
    }

private:
    template <typename V, std::size_t N>
    static V* pickOldest(V (&pool)[N]) {
        for (auto& v : pool)
            if (!v.active) return &v;
        V* o = &pool[0];
        for (auto& v : pool)
            if (v.age < o->age) o = &v;
        return o;
    }
    float noise() {
        rng = rng * 1664525u + 1013904223u;
        return static_cast<float>(rng >> 8) / 8388608.0f - 1.0f;
    }
    static double membraneHz(int n) {
        switch (n) {
            case 41: case 43: return 90; case 45: case 47: return 130; case 48: case 50: return 180;
            case 60: return 420; case 61: return 300; case 62: return 260; case 63: return 240; case 64: return 170;
            case 65: return 520; case 66: return 380; default: return 0;
        }
    }
    static double bellHz(int n) {
        switch (n) {
            case 56: return 800; case 67: return 1000; case 68: return 750; case 75: return 2500;
            case 76: return 1800; case 77: return 1300; case 80: case 81: return 4200; default: return 0;
        }
    }

    double sr;
    unsigned clock = 0, rng = 0x5eed;
    LegacyTone tones[16];
    LegacyDrum drums[6];
};

// ---- WAV ------------------------------------------------------------------------------------------

void put32(std::ofstream& f, std::uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); }
void put16(std::ofstream& f, std::uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); }

bool writeWav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int rate) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const auto frames = static_cast<std::uint32_t>(l.size());
    f.write("RIFF", 4);
    put32(f, 36 + frames * 4);
    f.write("WAVEfmt ", 8);
    put32(f, 16);
    put16(f, 1);
    put16(f, 2);
    put32(f, static_cast<std::uint32_t>(rate));
    put32(f, static_cast<std::uint32_t>(rate) * 4);
    put16(f, 4);
    put16(f, 16);
    f.write("data", 4);
    put32(f, frames * 4);
    for (std::size_t i = 0; i < l.size(); ++i)
        for (float v : {l[i], r[i]})
            put16(f, static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f))));
    return static_cast<bool>(f);
}

struct Note {
    long long at, end;
    int ch, pitch, vel;
};

}  // namespace

int main(int argc, char** argv) {
    std::string in, out;
    bool legacy = false;
    int loops = 2, rate = 44100;
    double rmsDb = -18.0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--in") in = next();
        else if (a == "--out") out = next();
        else if (a == "--legacy") legacy = true;
        else if (a == "--loops") loops = std::max(1, std::atoi(next().c_str()));
        else if (a == "--rate") rate = std::max(8000, std::atoi(next().c_str()));
        else if (a == "--rms") rmsDb = std::atof(next().c_str());
        else {
            std::fprintf(stderr, "unknown argument %s\n", a.c_str());
            return 2;
        }
    }
    if (in.empty() || out.empty()) {
        std::fprintf(stderr, "usage: fs-preview-render --in notes.json --out out.wav [--legacy] [--loops N] [--rate HZ] [--rms DBFS]\n");
        return 2;
    }

    nlohmann::json j;
    try {
        std::ifstream f(in);
        j = nlohmann::json::parse(f);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s: %s\n", in.c_str(), e.what());
        return 1;
    }
    const double ppq = j.value("ppq", 960);
    const double tempo = j.value("tempo", 120.0);
    const double clipTicks = j.value("bars", 1) * j.value("ticksPerBar", 3840);
    const double samplesPerTick = rate * 60.0 / tempo / ppq;
    const auto clipSamples = static_cast<long long>(std::llround(clipTicks * samplesPerTick));

    static const char* kRoles[] = {"chords", "pad", "arp", "bass", "melody", "counter", "drums"};
    std::vector<Event> setup;
    std::vector<Note> notes;
    for (const auto& p : j["parts"]) {
        const int ch = p.value("channel", 1) - 1;
        const std::string role = p.value("role", "chords");
        for (int k = 0; k < 7; ++k)
            if (role == kRoles[k]) setup.push_back({0, Event::Kind::SetSound, static_cast<std::uint8_t>(ch), static_cast<std::uint8_t>(k), 0});
        for (int loop = 0; loop < loops; ++loop) {
            for (const auto& n : p["notes"]) {
                const double tick = n["tick"].get<double>() + loop * clipTicks;
                const double end = std::min(tick + n["dur"].get<double>(), (loop + 1) * clipTicks - 1);
                notes.push_back({std::llround(tick * samplesPerTick), std::llround(end * samplesPerTick), ch,
                                 n["pitch"].get<int>(), n["vel"].get<int>()});
            }
        }
    }
    // Every event in time order; offs before ons at the same sample.
    struct Ev {
        long long at;
        bool on;
        int ch, pitch, vel;
    };
    std::vector<Ev> evs;
    for (const auto& n : notes) {
        evs.push_back({n.at, true, n.ch, n.pitch, n.vel});
        evs.push_back({std::max(n.end, n.at + 1), false, n.ch, n.pitch, 0});
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.at != b.at ? a.at < b.at : (!a.on && b.on); });

    const long long total = clipSamples * loops + static_cast<long long>(1.5 * rate);
    std::vector<float> l(static_cast<std::size_t>(total)), r(static_cast<std::size_t>(total));
    Engine engine;
    engine.prepare(rate);
    Legacy old(rate);
    std::size_t e = 0;
    constexpr int kBlock = 256;
    for (long long pos = 0; pos < total; pos += kBlock) {
        const int n = static_cast<int>(std::min<long long>(kBlock, total - pos));
        std::vector<Event> block;
        if (pos == 0) block = setup;
        for (; e < evs.size() && evs[e].at < pos + n; ++e) {
            const auto& x = evs[e];
            if (legacy) {
                // The legacy voices start at block boundaries; the offset is under 6 ms at 44.1 kHz.
                x.on ? old.noteOn(x.ch, x.pitch, x.vel) : old.noteOff(x.ch, x.pitch);
            } else {
                block.push_back({static_cast<int>(x.at - pos), x.on ? Event::Kind::NoteOn : Event::Kind::NoteOff,
                                 static_cast<std::uint8_t>(x.ch), static_cast<std::uint8_t>(x.pitch), static_cast<std::uint8_t>(x.vel)});
            }
        }
        if (legacy) old.render(l.data() + pos, r.data() + pos, n);
        else engine.render(l.data() + pos, r.data() + pos, n, block.data(), static_cast<int>(block.size()));
    }

    double sum = 0;
    float peak = 0;
    for (std::size_t i = 0; i < l.size(); ++i) {
        sum += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
        peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
    }
    const double rms = std::sqrt(sum / std::max<double>(1, 2.0 * static_cast<double>(l.size())));
    double gain = rms > 0 && rmsDb < 0 ? std::pow(10.0, rmsDb / 20.0) / rms : 1.0;  // --rms 0: as rendered
    if (peak * gain > 0.98) gain = 0.98 / peak;  // never clip; the louder file is then a little quieter
    for (std::size_t i = 0; i < l.size(); ++i) {
        l[i] = static_cast<float>(l[i] * gain);
        r[i] = static_cast<float>(r[i] * gain);
    }
    if (!writeWav(out, l, r, rate)) {
        std::fprintf(stderr, "cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("%s: %.1f s, %s, rms %.1f dBFS before matching\n", out.c_str(), static_cast<double>(total) / rate,
                legacy ? "legacy" : "preview", 20.0 * std::log10(std::max(rms, 1e-9)));
    return 0;
}
