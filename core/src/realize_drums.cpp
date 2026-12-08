// Drums: per-voice step lanes, fills, groove dynamics, GM mapping.
#include "flowstate/grooves.h"
#include "flowstate/realize.h"
#include "realize_internal.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace flowstate::detail {

namespace {

struct DrumHit {
    Tick raw = 0;  // unswung tick
    DrumVoice voice = DrumVoice::Kick;
    char kind = 'x';     // x, X, g
    double scale = 1.0;  // fill crescendo
    Tick late = 0;       // feel: ticks behind the grid, added after swing
};

bool isHat(DrumVoice v) {
    return v == DrumVoice::ClosedHat || v == DrumVoice::PedalHat || v == DrumVoice::OpenHat;
}
bool isTom(DrumVoice v) { return v == DrumVoice::LowTom || v == DrumVoice::MidTom || v == DrumVoice::HighTom; }
bool isTimekeeper(DrumVoice v) {
    return isHat(v) || v == DrumVoice::Ride || v == DrumVoice::Shaker || v == DrumVoice::Tambourine;
}

double voiceLevel(DrumVoice v) {
    switch (v) {
        case DrumVoice::Kick: return 1.0;
        case DrumVoice::Snare: return 1.0;
        case DrumVoice::Clap: return 0.95;
        case DrumVoice::Rim: return 0.85;
        case DrumVoice::ClosedHat: return 0.8;
        case DrumVoice::PedalHat: return 0.7;
        case DrumVoice::OpenHat: return 0.85;
        case DrumVoice::LowTom:
        case DrumVoice::MidTom:
        case DrumVoice::HighTom: return 0.95;
        case DrumVoice::Crash: return 0.95;
        case DrumVoice::Ride: return 0.8;
        case DrumVoice::RideBell: return 0.85;
        case DrumVoice::Shaker: return 0.7;
        case DrumVoice::Tambourine: return 0.75;
        case DrumVoice::Cowbell: return 0.8;
        case DrumVoice::CongaHigh: return 0.85;
        case DrumVoice::CongaLow: return 0.85;
        case DrumVoice::CongaMute: return 0.75;
        case DrumVoice::BongoHigh: return 0.8;
        case DrumVoice::BongoLow: return 0.8;
        case DrumVoice::Clave: return 0.75;
        case DrumVoice::TimbaleHigh: return 0.85;
        case DrumVoice::TimbaleLow: return 0.85;
        case DrumVoice::AgogoHigh: return 0.75;
        case DrumVoice::AgogoLow: return 0.75;
        case DrumVoice::Cabasa: return 0.65;
        case DrumVoice::Guiro: return 0.65;
        case DrumVoice::Woodblock: return 0.75;
        case DrumVoice::Triangle: return 0.6;
    }
    return 1.0;
}

class FillBuilder {
public:
    FillBuilder(const PartEnv& env, std::vector<DrumHit>& hits, Tick barStart)
        : env_(env), hits_(hits), barStart_(barStart), barEnd_(barStart + env.time.ticksPerBar()) {
        const int num = env.time.numerator();
        const int fillBeats = std::max(1, num / 2);
        fillStart_ = barEnd_ - fillBeats * env.time.ticksPerBeat();
        grid_ = std::max(2, env.part.grid);
    }

    void remove(Tick from, Tick to, std::initializer_list<DrumVoice> voices) {
        auto matches = [&](const DrumHit& h) {
            if (h.raw < from || h.raw >= to) return false;
            for (auto v : voices)
                if (h.voice == v) return true;
            return false;
        };
        hits_.erase(std::remove_if(hits_.begin(), hits_.end(), matches), hits_.end());
    }

    void add(Tick t, DrumVoice v, char kind, double scale = 1.0) { hits_.push_back({t, v, kind, scale}); }

    // Fill-grid positions in [from, to) at `perBeat` steps per beat.
    std::vector<Tick> positions(Tick from, Tick to, int perBeat) const {
        std::vector<Tick> out;
        const double step = static_cast<double>(env_.time.ticksPerBeat()) / perBeat;
        for (int k = 0;; ++k) {
            Tick t = from + roundHalfUp(k * step);
            if (t >= to) break;
            out.push_back(t);
        }
        return out;
    }

    void apply(Fill fill) {
        using V = DrumVoice;
        const Tick beat = env_.time.ticksPerBeat();
        switch (fill) {
            case Fill::None: break;
            case Fill::SnareRoll:
                snareRoll();
                break;
            case Fill::TomRun: {
                remove(fillStart_, barEnd_, {V::Snare, V::Clap, V::Rim, V::ClosedHat, V::PedalHat, V::OpenHat,
                                             V::LowTom, V::MidTom, V::HighTom});
                auto pos = positions(fillStart_, barEnd_, grid_);
                const std::size_t n = pos.size();
                for (std::size_t i = 0; i < n; ++i) {
                    double f = n > 1 ? static_cast<double>(i) / static_cast<double>(n - 1) : 1.0;
                    V v = i * 3 < n ? V::HighTom : i * 3 < 2 * n ? V::MidTom : V::LowTom;
                    add(pos[i], v, i + 1 == n ? 'X' : 'x', 0.75 + 0.25 * f);
                }
                if (!pos.empty()) add(pos.back(), V::Kick, 'X');
                break;
            }
            case Fill::KickBuild: {
                remove(fillStart_, barEnd_, {V::Kick});
                const Tick mid = fillStart_ + (barEnd_ - fillStart_) / 2;
                std::vector<Tick> pos = positions(fillStart_, mid, std::max(1, grid_ / 2));
                for (Tick t : positions(mid, barEnd_, grid_)) pos.push_back(t);
                ramp(pos, V::Kick, 0.6, 1.0);
                if (!pos.empty()) add(pos.back(), V::Snare, 'X');
                break;
            }
            case Fill::CrashEnd: {
                remove(barStart_, barEnd_, {V::ClosedHat, V::PedalHat, V::OpenHat, V::Ride, V::RideBell});
                remove(barStart_, barStart_ + 1, {V::Kick});
                add(barStart_, V::Crash, 'X');
                add(barStart_, V::Kick, 'X');
                // Snare pickup into whatever comes next.
                auto pos = positions(barEnd_ - beat, barEnd_, grid_);
                if (pos.size() >= 2) {
                    remove(pos[pos.size() - 2], barEnd_, {V::Snare});
                    add(pos[pos.size() - 2], V::Snare, 'x', 0.8);
                    add(pos.back(), V::Snare, 'X');
                }
                break;
            }
            case Fill::HalfTimeBreak: {
                remove(barStart_, barEnd_, {V::Kick, V::Snare, V::Clap, V::Rim, V::ClosedHat, V::PedalHat,
                                            V::OpenHat});
                const int num = env_.time.numerator();
                const Tick half = barStart_ + std::max(1, num / 2) * beat;
                add(barStart_, V::Kick, 'X');
                add(half, V::Snare, 'X');
                Tick late = half + beat + beat / 2;
                if (late < barEnd_) add(late, V::Kick, 'x', 0.85);
                for (Tick t = barStart_; t < barEnd_; t += beat) add(t, V::ClosedHat, t == barStart_ ? 'X' : 'x');
                add(barEnd_ - beat / 2, V::OpenHat, 'x', 0.9);
                break;
            }
        }
    }

private:
    // A snare roll has one of several seeded shapes, so the same fill doesn't sound the same in every
    // idea and every block. The seed is the realization's, the part's id and the bar, so a score
    // always plays the same, and its blocks differ from each other.
    void snareRoll() {
        using V = DrumVoice;
        const Tick beat = env_.time.ticksPerBeat();
        Rng rng(mixSeed(env_.seed, "fill:snare_roll:" + env_.part.id + ":" + std::to_string(barStart_)));
        const int shape = rng.below(5);
        const double from = 0.35 + 0.2 * rng.uniform();
        // Doubling the grid needs a step of at least a 1/64 note.
        const int fine = beat / (2 * grid_) >= kMinNoteTicks ? grid_ * 2 : grid_;
        const auto clear = [&](Tick start) {
            remove(start, barEnd_, {V::Snare, V::Clap, V::Rim, V::ClosedHat, V::PedalHat, V::OpenHat, V::LowTom,
                                    V::MidTom, V::HighTom});
        };
        switch (shape) {
            case 0: {  // Build: on the grid, then twice as fast on the last beat.
                clear(fillStart_);
                std::vector<Tick> pos = positions(fillStart_, barEnd_ - beat, grid_);
                for (Tick t : positions(barEnd_ - beat, barEnd_, fine)) pos.push_back(t);
                ramp(pos, V::Snare, from, 1.0);
                break;
            }
            case 1: {  // Short: the last beat only, the rest of the groove plays on.
                clear(barEnd_ - beat);
                ramp(positions(barEnd_ - beat, barEnd_, grid_), V::Snare, from + 0.15, 1.0);
                break;
            }
            case 2: {  // Accents in threes (3+3+2 on a 16th grid), ghosts between.
                clear(fillStart_);
                const auto pos = positions(fillStart_, barEnd_, grid_);
                for (std::size_t i = 0; i < pos.size(); ++i) {
                    const bool last = i + 1 == pos.size();
                    const bool accent = last || i % 3 == 0;
                    add(pos[i], V::Snare, accent ? 'X' : 'x', accent ? 0.95 : from);
                }
                break;
            }
            case 3: {  // Snare, then down the toms on the last beat, landing with the kick.
                clear(fillStart_);
                ramp(positions(fillStart_, barEnd_ - beat, grid_), V::Snare, from, 0.85);
                const auto toms = positions(barEnd_ - beat, barEnd_, grid_);
                const std::size_t n = toms.size();
                for (std::size_t i = 0; i < n; ++i) {
                    const V v = i * 3 < n ? V::HighTom : i * 3 < 2 * n ? V::MidTom : V::LowTom;
                    add(toms[i], v, i + 1 == n ? 'X' : 'x', 0.85 + 0.15 * static_cast<double>(i + 1) / n);
                }
                if (n > 0) add(toms.back(), V::Kick, 'X');
                break;
            }
            default: {  // Broken: a syncopated pickup with gaps, the last two steps always played.
                clear(fillStart_);
                const auto all = positions(fillStart_, barEnd_, grid_);
                std::vector<Tick> pos;
                for (std::size_t i = 0; i < all.size(); ++i)
                    if (i + 2 >= all.size() || i == 0 || rng.uniform() < 0.55) pos.push_back(all[i]);
                ramp(pos, V::Snare, from, 1.0);
                if (!pos.empty()) add(pos.front(), V::Kick, 'x', 0.9);
                break;
            }
        }
    }

    void ramp(const std::vector<Tick>& pos, DrumVoice v, double from, double to) {
        const std::size_t n = pos.size();
        for (std::size_t i = 0; i < n; ++i) {
            double f = n > 1 ? static_cast<double>(i) / static_cast<double>(n - 1) : 1.0;
            add(pos[i], v, i + 1 == n ? 'X' : 'x', from + (to - from) * f);
        }
    }

    const PartEnv& env_;
    std::vector<DrumHit>& hits_;
    Tick barStart_, barEnd_, fillStart_;
    int grid_;
};

}  // namespace

std::vector<RawNote> realizeDrumPart(const PartEnv& env) {
    std::vector<RawNote> out;
    const double step = env.stepTicks();
    const Tick hitLen = std::clamp<Tick>(roundHalfUp(step), kMinNoteTicks, kPpq / 4);
    for (const auto& b : env.blocks()) {
        const Block& blk = env.block(b);
        std::vector<DrumHit> hits;
        // A named groove's lanes are the groove: a lane the block writes for a voice the groove already has is
        // ignored (warned), so the groove stays recognisable. Block lanes add the voices the groove lacks.
        struct Lane {
            DrumVoice voice;
            StepPattern pat;
            double late;
        };
        std::vector<Lane> lanes;
        const Groove* groove = blk.groove ? findGroove(*blk.groove) : nullptr;
        if (groove && (groove->numerator != env.time.numerator() || groove->denominator != env.time.denominator()))
            groove = nullptr;  // validateScore warned
        if (groove) {
            for (const auto& gl : groove->lanes) {
                // Groove lanes are written in core and tested to parse cleanly; finer bars (a 32nd hat roll)
                // are read at their resolution without telling the user.
                std::vector<std::string> quiet;
                StepPattern pat = parseSteps(gl.steps, env.time.stepsPerBar(groove->grid), "xXg.-", groove->name, quiet);
                pat.grid = groove->grid;
                lanes.push_back({gl.voice, pat, gl.late});
            }
        }
        if (blk.drums) {
            for (const auto& lane : *blk.drums) {
                const bool inGroove = groove && std::any_of(groove->lanes.begin(), groove->lanes.end(),
                                                            [&](const GrooveLane& g) { return g.voice == lane.voice; });
                if (inGroove) {
                    env.warnOnce(env.where(b) + ": " + toString(lane.voice) + " lane ignored; the groove \"" +
                                 groove->name + "\" plays it");
                    continue;
                }
                lanes.push_back({lane.voice, env.pattern(b, lane.steps, "xXg.-", toString(lane.voice)), 0.0});
            }
        }
        for (auto& lane : lanes) {
            env.vary(lane.pat, drumDensityKind(lane.voice), b, toString(lane.voice));
            env.thin(lane.pat, drumDensityKind(lane.voice), toString(lane.voice));
        }
        for (const auto& lane : lanes) {
            const auto& pat = lane.pat;
            if (pat.empty()) continue;
            const double stepLen = static_cast<double>(env.time.ticksPerBeat()) /
                                   ((pat.grid > 0 ? pat.grid : env.part.grid) * std::max(1, pat.scale));
            const Tick late = roundHalfUp(lane.late * stepLen);
            for (int bar = 0; bar < b.bars(); ++bar) {
                for (int s = 0; s < pat.stepsPerBar; ++s) {
                    char t = pat.at(bar, s);
                    if (t != 'x' && t != 'X' && t != 'g') continue;
                    Tick raw = env.stepTick(b, bar * pat.stepsPerBar + s, pat);
                    if (env.owns(b.index, raw)) hits.push_back({raw, lane.voice, t, 1.0, late});
                }
            }
        }
        if (lanes.empty() && !blk.notes && !(blk.fill && *blk.fill != Fill::None))
            env.warnOnce(env.where(b) + ": drums block has no lanes");
        if (blk.fill && *blk.fill != Fill::None) {
            Tick lastBar = env.time.barStart(b.endBar);
            if (env.owns(b.index, lastBar)) FillBuilder(env, hits, lastBar).apply(*blk.fill);
        }
        std::stable_sort(hits.begin(), hits.end(), [](const DrumHit& x, const DrumHit& y) { return x.raw < y.raw; });
        for (const auto& h : hits) {
            RawNote n;
            n.tick = env.swing.apply(h.raw) + h.late;
            n.pitch = drumVoiceNote(h.voice);
            n.fixedPitch = true;
            n.sublane = drumSublaneForNote(n.pitch);
            n.dur = (h.voice == DrumVoice::Crash || h.voice == DrumVoice::OpenHat) ? hitLen * 2 : hitLen;
            n.anchor = (h.voice == DrumVoice::Kick || h.voice == DrumVoice::Snare) &&
                       h.raw % env.time.ticksPerBeat() == 0;
            const double base = env.part.velocity * energyFactor(env.energyAt(h.raw));
            // Ghosts sit at a fixed fraction of the kit level, independent of the voice balance.
            double v = h.kind == 'g' ? base * kGhostFactor : base * voiceLevel(h.voice);
            v *= h.scale;
            if (h.kind == 'X') v += kAccentBoost;
            const double w = metricWeight(env.time, h.raw);
            if (isTimekeeper(h.voice) && h.kind != 'g') v += w >= 0.5 ? 5.0 : (w >= 0.0 ? 0.0 : -9.0);
            else if (!isTom(h.voice) && h.kind != 'g') v += w * 2.0;
            n.vel = clampVelocity(v);
            n.justified = true;
            out.push_back(n);
        }
    }
    return out;
}

}  // namespace flowstate::detail
