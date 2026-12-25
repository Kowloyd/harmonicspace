// LFOs and modulation routing. Plain C++, no JUCE. Runs once per control tick.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace hs
{
constexpr int kNumLfos = 4;
constexpr int kNumModSlots = 8;

// The order of these lists is saved in projects: only append.
enum class ModSource { off, lfo1, lfo2, lfo3, lfo4, envelope, velocity, note, wheel, aftertouch, inputLevel, count };
enum class ModDest { level, pitch, tilt, harmonics, density, odd, even, spread, shift, inharm, detune, random,
                     motion, motionRate, decay, release, damping, resonance, excitation, width,
                     revLevel, revSize, revDecay, revDamping, revFeedback, sympathy, netDecay,
                     cloudLevel, cloudMorph, cloudBlur, cloudShift, cloudPitch, cloudFocus, cloudDisperse, cloudTexture,
                     grainMix, grainSize, grainDensity, grainPosition, grainPitch, count };
enum class LfoShape { sine, triangle, sawUp, sawDown, square, sampleHold, smoothRandom, count };

inline constexpr std::array<const char*, (size_t) ModSource::count> kSourceNames {
    "Off", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Envelope", "Velocity", "Note", "Mod Wheel", "Aftertouch", "Input Level" };
inline constexpr std::array<const char*, (size_t) ModDest::count> kDestNames {
    "Level", "Pitch", "Tilt", "Harmonics", "Density", "Odd", "Even", "Spread", "Shift", "Inharmonic", "Detune", "Random",
    "Motion", "Motion Rate", "Decay", "Release", "Damping", "Resonance", "Excitation", "Width",
    "Reverb Level", "Space Size", "Space Decay", "Space Damping", "Feedback", "Sympathy", "Network Decay",
    "Cloud Level", "Freeze Morph", "Blur", "Spectral Shift", "Spectral Pitch", "Focus", "Disperse", "Texture",
    "Grain Mix", "Grain Size", "Grain Density", "Grain Position", "Grain Pitch" };
inline constexpr std::array<const char*, (size_t) LfoShape::count> kShapeNames {
    "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Sample & Hold", "Smooth Random" };

// Length in quarter notes; index 0 means "free, use Rate".
struct Division { const char* name; double beats; };
inline constexpr std::array<Division, 16> kDivisions { {
    { "Free", 0 }, { "4 bars", 16 }, { "2 bars", 8 }, { "1/1", 4 }, { "1/2.", 3 }, { "1/2", 2 }, { "1/2T", 4.0 / 3 },
    { "1/4.", 1.5 }, { "1/4", 1 }, { "1/4T", 2.0 / 3 }, { "1/8.", 0.75 }, { "1/8", 0.5 }, { "1/8T", 1.0 / 3 },
    { "1/16", 0.25 }, { "1/16T", 1.0 / 6 }, { "1/32", 0.125 } } };

struct LfoParams { double rate = 1.0; int division = 0; LfoShape shape = LfoShape::sine; bool retrigger = false; };
struct ModSlot   { ModSource source = ModSource::off; ModDest dest = ModDest::level; double amount = 0; };
struct ModParams { std::array<LfoParams, kNumLfos> lfo; std::array<ModSlot, kNumModSlots> slot; };
struct Transport { double bpm = 120, ppq = 0; bool playing = false; };

inline double lfoRandom (int lfo, std::int64_t cycle) noexcept       // -1..1, repeatable
{
    auto x = (std::uint32_t) cycle * 0x9e3779b9U + (std::uint32_t) lfo * 0x85ebca6bU + 77U;
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x / 2147483647.5 - 1.0;
}

inline double lfoValue (LfoShape s, double phase, int lfo, std::int64_t cycle) noexcept
{
    switch (s)
    {
        case LfoShape::triangle:     return phase < 0.25 ? 4 * phase : phase < 0.75 ? 2 - 4 * phase : 4 * phase - 4;
        case LfoShape::sawUp:        return 2 * phase - 1;
        case LfoShape::sawDown:      return 1 - 2 * phase;
        case LfoShape::square:       return phase < 0.5 ? 1 : -1;
        case LfoShape::sampleHold:   return lfoRandom (lfo, cycle);
        case LfoShape::smoothRandom:
        {
            const double t = phase * phase * (3 - 2 * phase), a = lfoRandom (lfo, cycle);
            return a + t * (lfoRandom (lfo, cycle + 1) - a);
        }
        case LfoShape::sine: case LfoShape::count: break;
    }
    return std::sin (2 * 3.14159265358979323846 * phase);
}

class ModMatrix
{
public:
    void reset() noexcept { pos.fill (0); src.fill (0); amounts.fill (0); }
    void setParams (const ModParams& p) noexcept { params = p; }
    void setTransport (const Transport& t) noexcept { transport = t; }
    void noteOn() noexcept { for (size_t i = 0; i < pos.size(); ++i) if (params.lfo[i].retrigger) pos[i] = 0; }
    void setSource (ModSource s, double v) noexcept { raw[(size_t) s] = v; }

    void update (double dt) noexcept
    {
        if (transport.playing) transport.ppq += dt * transport.bpm / 60.0;
        for (int i = 0; i < kNumLfos; ++i)
        {
            const auto k = (size_t) i;
            const auto& l = params.lfo[k];
            const double beats = kDivisions[(size_t) l.division].beats;
            pos[k] += dt * (beats > 0 ? transport.bpm / (60.0 * beats) : l.rate);
            // Locked to the song position while the host plays, unless notes restart it.
            const double p = beats > 0 && transport.playing && ! l.retrigger ? transport.ppq / beats : pos[k];
            const double whole = std::floor (p);
            phases[k] = p - whole;
            raw[(size_t) ModSource::lfo1 + k] = lfoValue (l.shape, phases[k], i, (std::int64_t) whole);
        }
        // 3 ms smoothing takes the click out of square, saw and S&H edges.
        const double a = 1.0 - std::exp (-dt / 0.003), b = 1.0 - std::exp (-dt / 0.02);
        for (size_t s = 1; s < src.size(); ++s) src[s] += a * (raw[s] - src[s]);
        out.fill (0);
        for (size_t s = 0; s < amounts.size(); ++s)
        {
            const auto& m = params.slot[s];
            amounts[s] += b * (m.amount - amounts[s]);
            if (m.source == ModSource::off) continue;
            const double shaped = m.dest == ModDest::pitch ? amounts[s] * std::abs (amounts[s]) : amounts[s];
            out[(size_t) m.dest] += shaped * src[(size_t) m.source];
        }
    }
    double get (ModDest d) const noexcept { return out[(size_t) d]; }
    double lfoPhase (int i) const noexcept { return phases[(size_t) i]; }
    double lfoOutput (int i) const noexcept { return src[(size_t) ModSource::lfo1 + (size_t) i]; }

private:
    ModParams params; Transport transport;
    std::array<double, kNumLfos> pos {}, phases {};
    std::array<double, (size_t) ModSource::count> raw {}, src {};
    std::array<double, kNumModSlots> amounts {};
    std::array<double, (size_t) ModDest::count> out {};
};
} // namespace hs
