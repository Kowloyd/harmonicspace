// HARMONIC SPACE - Engine 2: Sympathetic Reverb. Plain C++20, no JUCE.
//
//  input --+--> [network: up to 128 modes tuned by MIDI] --+--> space (early + 16-line FDN) --> out
//          +------------------ direct --------------------+            |
//                    ^------------- feedback (64 samples later) <------+
#pragma once
#include "../../Modulation/ModMatrix.h"
#include <vector>

namespace hs
{
constexpr int kMaxModes = 128;
constexpr int kLines = 16;
enum class SpaceMode { room, chamber, hall, cathedral, infinite, count };
inline constexpr std::array<const char*, (size_t) SpaceMode::count> kSpaceNames { "Room", "Chamber", "Hall", "Cathedral", "Infinite" };

struct ReverbParams
{
    SpaceMode mode   = SpaceMode::hall;
    double size      = 0.5;   // 0..1
    double decay     = 3.0;   // s, T60
    double preDelay  = 0.02;  // s, 0..0.25
    double diffusion = 0.7;   // 0..1
    double damping   = 0.4;   // 0..1
    double early     = 0.5;   // 0..1
    double late      = 1.0;   // 0..1
    double modDepth  = 0.3;   // 0..1
    double modRate   = 0.5;   // Hz
    double width     = 1.0;   // 0..1
    double sympathy  = 0.5;   // 0 = plain reverb, 1 = only the tuned network feeds the space
    double modes     = 12;    // per note, 1..32
    double netDecay  = 4.0;   // s
    double netDamping = 0.3;  // 0..1
    double overlap   = 0.1;   // 0..1, spreads neighbouring modes until they beat
    double link      = 0.0;   // 0 = notes ring independently, 1 = strongly interconnected
    double feedback  = 0.0;   // 0..1, space back into the network
    double bendRange = 2.0;
    bool   freeze    = false;
};

class SympatheticReverb
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const ReverbParams& p) noexcept { target = p; }

    void noteOn (int channel, int note, float velocity) noexcept;
    void noteOff (int channel, int note) noexcept;
    void sustain (int channel, bool down) noexcept;
    void pitchBend (int channel, double b) noexcept { bend[(size_t) channel] = b; }
    void allNotesOff() noexcept;
    void clear() noexcept;                       // mutes, lets every delay line run empty, comes back
    bool isClear() const noexcept { return empty; }

    void process (const double* inL, const double* inR, double* outL, double* outR, int n, const ModMatrix& mod) noexcept;
    int  numModes() const noexcept;
    template <typename Bins> void addSpectrum (Bins& magnitudes) const noexcept
    {
        for (size_t i = 0; i < kMaxModes; ++i)
        {
            if (! used[i]) continue;
            const double e = 0.5 * (reL[i] * reL[i] + imL[i] * imL[i] + reR[i] * reR[i] + imR[i] * imR[i]) * out[i] * out[i] * showGain * showGain;
            const int b = (int) ((double) magnitudes.size() * std::log10 (freq[i] / 20.0) / 3.0);
            if (e > 1e-12 && b >= 0 && b < (int) magnitudes.size())
                magnitudes[(size_t) b] = (float) std::sqrt (magnitudes[(size_t) b] * magnitudes[(size_t) b] + e);
        }
    }

private:
    struct Ring
    {
        std::vector<double> data; size_t mask = 0, pos = 0;
        void resize (int minimum);
        void push (double x) noexcept { pos = (pos + 1) & mask; data[pos] = x; }
        double at (size_t d) const noexcept { return data[(pos - d) & mask]; }
        double cubic (double d) const noexcept
        {
            const auto i = (size_t) d; const double f = d - (double) i;
            if (f <= 0.0) return at (i);
            const double a = at (i - 1), b = at (i), c = at (i + 1), e = at (i + 2);
            return b + 0.5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
        }
    };
    struct Allpass
    {
        Ring ring; size_t length = 1;
        double process (double x, double g) noexcept
        {
            const double d = ring.at (length - 1), v = x - g * d;
            ring.push (v); return d + g * v;
        }
    };
    void updateTick (const ModMatrix&) noexcept;
    void updateNetwork() noexcept;
    void updateLoopGain() noexcept;
    void renderNetwork (const double*, const double*, const double*, const double*, double*, double*, int) noexcept;
    void renderSpace (const double*, const double*, double*, double*, int) noexcept;

    ReverbParams target, cur;
    double fs = 48000;
    int tick = 0, ticks = 0, clearLeft = 0;
    bool empty = true;

    // network, structure of arrays
    alignas (64) std::array<double, kMaxModes> cr {}, ci {}, gn {}, out {}, gc {}, gs {}, reL {}, imL {}, reR {}, imR {};
    std::array<double, kMaxModes> freq {}, energy {}, vel {}, gate {}, bandwidth {}, share {};
    std::array<int, kMaxModes> modeNote {}, modeChannel {}, modePartial {};
    std::array<bool, kMaxModes> used {}, listening {}, pedalHeld {};
    std::array<double, 17> bend {}, bendCur {};
    std::array<bool, 17> pedal {};
    std::array<double, 64> fbL {}, fbR {}, netL {}, netR {}, xL {}, xR {};
    double follower = 0, inPeak = 0, backPeak = 0, guard = 1, guardFrom = 1;   // see updateTick
    double makeup = 1, showGain = 0;

    // space
    std::array<Ring, kLines> line;
    std::array<Allpass, 8> diffuser;             // 4 per channel
    Ring preL, preR;
    std::array<double, kLines> len {}, lenFrom {}, lenTo {}, lineGain {}, lineLp {}, lineState {};
    double lfo = 0, loopScale = 1, loopPeak = 0, outNorm = 1, fbNorm = 1, inputGain = 1, muteGain = 1;
    double hpL = 0, hpR = 0, hpCoef = 0, erScale = 0.02, preLen = 0, preFrom = 0, directGain = 1, netGain = 0;
};
} // namespace hs
