// Rhythmic gate and the shared 16-step sequencer. Plain C++20, no JUCE.
//
// One pattern, four players: resonator, reverb, cloud and the whole wet signal each read it
// at their own speed. The two modulation lanes are sources in the modulation matrix.
#pragma once
#include "../Modulation/ModMatrix.h"

namespace hs
{
constexpr int kSteps = 16, kGatePlayers = 4, kGateGroups = 4;
enum class GateMode { volume, harmonic, input, hybrid, count };
enum class GateTrigger { clock, audio, note, count };
enum class GateDirection { forward, reverse, pingPong, random, count };
struct GateRatio { const char* name; double value; };
inline constexpr std::array<GateRatio, 11> kGateRatios { {
    { "1/4x", 0.25 }, { "1/3x", 1.0 / 3 }, { "1/2x", 0.5 }, { "2/3x", 2.0 / 3 }, { "3/4x", 0.75 }, { "1x", 1 },
    { "4/3x", 4.0 / 3 }, { "3/2x", 1.5 }, { "2x", 2 }, { "3x", 3 }, { "4x", 4 } } };

struct Step
{
    bool on = true, accent = false;
    double level = 1, length = 0.5, probability = 1, modA = 0, modB = 0;
    int ratchet = 1;
};

struct RhythmParams
{
    bool on = false, hold = false;
    GateMode mode = GateMode::volume;
    GateTrigger trigger = GateTrigger::clock;
    GateDirection direction = GateDirection::forward;
    int division = 13, steps = 16, euclidHits = 0, euclidRotate = 0;   // hits 0 = use the On lane
    double rate = 8, swing = 0, attack = 0.002, release = 0.03, probability = 1, threshold = 0.05;
    std::array<double, kGatePlayers> depth { 0, 0, 0, 1 };             // resonator, reverb, cloud, all
    std::array<double, kGatePlayers> ratio { 1, 1, 1, 1 };
    std::array<Step, kSteps> step {};
};

inline bool euclid (int step, int hits, int steps) noexcept            // evenly spread hits
{
    return steps > 0 && ((step * hits) % steps) < hits;
}

class RhythmGate
{
public:
    void reset() noexcept
    {
        position = 0; count = 0; armed = true;
        env.fill (1); groupEnv.fill (1); output.fill (1); inputGain.fill (1); groups.fill (1);
        modA = modB = 0; shownStep = 0;
    }
    void setParams (const RhythmParams& p) noexcept { params = p; }
    void noteOn() noexcept { if (params.trigger == GateTrigger::note) advance(); }

    // rateFactor and depthFactor come from the modulation matrix.
    void tick (double dt, const Transport& t, double inputPeak, double rateFactor) noexcept
    {
        const double beats = kDivisions[(size_t) params.division].beats;
        const double perSecond = (beats > 0 ? t.bpm / (60.0 * beats) : params.rate) * rateFactor;
        double p;
        if (params.trigger == GateTrigger::clock)
        {
            const bool locked = beats > 0 && t.playing && ! params.hold && std::abs (rateFactor - 1.0) < 1e-6;
            if (locked) position = t.ppq / beats;
            else if (! params.hold) position += dt * perSecond;
            p = position;
        }
        else
        {
            if (params.trigger == GateTrigger::audio)
            {
                if (armed && inputPeak > params.threshold) { advance(); armed = false; }
                else if (inputPeak < 0.5 * params.threshold) armed = true;
            }
            if (! params.hold) sinceTrigger += dt * perSecond;
            p = (double) count + std::min (0.9999, sinceTrigger);
        }

        // The sequencer lanes run even when the gate is off, so they can be used on their own.
        const auto now = (std::int64_t) std::floor (p);
        shownStep = indexOf (now);
        modA = params.step[(size_t) shownStep].modA;
        modB = params.step[(size_t) shownStep].modB;

        const double up = 1.0 - std::exp (-dt / std::max (0.0005, params.attack));
        const double down = 1.0 - std::exp (-dt / std::max (0.0005, params.release));
        auto follow = [&] (double& e, double target) { e += (target > e ? up : down) * (target - e); };
        for (size_t i = 0; i < env.size(); ++i) follow (env[i], params.on ? valueAt (p * params.ratio[i], (int) i, 0) : 1.0);
        for (size_t g = 0; g < groupEnv.size(); ++g) follow (groupEnv[g], params.on ? valueAt (p * params.ratio[0], 8, (int) g) : 1.0);

        output.fill (1); inputGain.fill (1); groups.fill (1);
        if (! params.on && settled()) return;
        for (size_t i = 0; i < env.size(); ++i)
        {
            // "All" stands for every engine here: in these modes it must not gate the finished sound as well.
            const bool viaEngines = params.mode == GateMode::input || params.mode == GateMode::harmonic;
            if (i == 3 && viaEngines) continue;
            const double d = params.mode == GateMode::input ? std::max (params.depth[i], params.depth[3]) : params.depth[i];
            const double g = std::max (0.0, 1.0 - d + d * env[i]);
            if (params.mode == GateMode::input) inputGain[i] = g;
            else if (params.mode == GateMode::hybrid && i < 3) output[i] = 0.5 + 0.5 * g;
            else if (params.mode == GateMode::harmonic && (i == 0 || i == 2)) continue;     // done by the groups
            else output[i] = g;
        }
        if (params.mode == GateMode::harmonic || params.mode == GateMode::hybrid)
        {
            const double d = std::max ({ params.depth[0], params.depth[2], params.mode == GateMode::harmonic ? params.depth[3] : 0.0 });
            for (size_t g = 0; g < groups.size(); ++g) groups[g] = std::max (0.0, 1.0 - d + d * groupEnv[g]);
        }
    }

    // Results for the end of this tick; the caller ramps towards them.
    std::array<double, kGatePlayers> output { 1, 1, 1, 1 };     // resonator, reverb, cloud, all
    std::array<double, kGatePlayers> inputGain { 1, 1, 1, 1 };
    std::array<double, kGateGroups> groups { 1, 1, 1, 1 };
    double modA = 0, modB = 0;
    int shownStep = 0;
    double envelope() const noexcept { return env[3]; }

private:
    void advance() noexcept { ++count; sinceTrigger = 0; }
    bool settled() const noexcept
    {
        for (double e : env) if (std::abs (e - 1) > 1e-4) return false;
        for (double e : groupEnv) if (std::abs (e - 1) > 1e-4) return false;
        return true;
    }
    int indexOf (std::int64_t n) const noexcept
    {
        const int s = std::clamp (params.steps, 1, kSteps);
        auto mod = [] (std::int64_t a, int b) { return (int) (((a % b) + b) % b); };
        switch (params.direction)
        {
            case GateDirection::reverse:  return s - 1 - mod (n, s);
            case GateDirection::pingPong: { if (s == 1) return 0; const int k = mod (n, 2 * s - 2); return k < s ? k : 2 * s - 2 - k; }
            case GateDirection::random:   return std::min (s - 1, (int) (0.5 * (lfoRandom (21, n) + 1) * s));
            case GateDirection::forward: case GateDirection::count: break;
        }
        return mod (n, s);
    }
    double valueAt (double p, int player, int offset) const noexcept
    {
        auto n = (std::int64_t) std::floor (p);
        double in = p - (double) n;
        if (n & 1)                                              // swing: every second step starts later
        {
            const double late = 0.6 * params.swing;
            if (in < late) return 0.0;
            in = (in - late) / (1.0 - late);
        }
        n += offset;
        const int i = indexOf (n);
        const auto& s = params.step[(size_t) i];
        const int length = std::clamp (params.steps, 1, kSteps);
        const bool on = params.euclidHits > 0 ? euclid ((i + params.euclidRotate) % length, std::min (params.euclidHits, length), length) : s.on;
        if (! on) return 0.0;
        if (0.5 * (lfoRandom (30 + player, n) + 1) > s.probability * params.probability) return 0.0;
        const double sub = in * std::max (1, s.ratchet);
        if (sub - std::floor (sub) > s.length) return 0.0;
        return s.level * (s.accent ? 1.4 : 1.0);
    }

    RhythmParams params;
    double position = 0, sinceTrigger = 0;
    std::int64_t count = 0;
    bool armed = true;
    std::array<double, kGatePlayers> env { 1, 1, 1, 1 };
    std::array<double, kGateGroups> groupEnv { 1, 1, 1, 1 };
};
} // namespace hs
