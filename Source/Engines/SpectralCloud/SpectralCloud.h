// HARMONIC SPACE - Engine 3: Spectral Cloud. Plain C++20, no JUCE.
//
//  input --> [grains] --> [STFT: freeze, blur, hold, smear, shift, pitch, focus, texture ...] --> out
//
// The spectrum is resynthesised with running phases (phase vocoder), so that a frozen or
// stretched sound continues without repeating. Output is one window (about 43 ms) late.
#pragma once
#include "../../Modulation/ModMatrix.h"
#include <vector>

namespace hs
{
enum class Texture { off, metallic, glass, air, choir, bell, shimmer, abstract, count };
inline constexpr std::array<const char*, (size_t) Texture::count> kTextureNames {
    "No texture", "Metallic", "Glass", "Air", "Choir", "Bell", "Shimmer", "Abstract" };

struct CloudParams
{
    bool   freeze    = false;
    double morph     = 1.0;   // while frozen: 0 = live spectrum, 1 = frozen spectrum
    double feed      = 0.0;   // 0..1, how fast new input is added to the frozen spectrum
    double blur      = 0.2;   // 0..1, slows every change of the spectrum down (up to 4 s)
    double hold      = 0.0;   // s, T60 with which each frequency lingers
    double smear     = 0.0;   // 0..1, spreads energy to neighbouring frequencies
    double shift     = 0.0;   // Hz, moves every frequency by the same amount
    double pitch     = 0.0;   // semitones
    double focus     = 0.0;   // 0..1, keeps only the harmonics of the MIDI notes
    double drift     = 0.0;   // 0..1, slow wandering of each frequency
    double disperse  = 0.0;   // 0..1, each frequency gets its own delay (up to 0.67 s)
    double rotate    = 0.0;   // 0..1, a peak travelling through the spectrum, opposite in L and R
    double rotRate   = 0.2;   // Hz
    Texture texture  = Texture::off;
    double texAmount = 0.5;

    double grainMix  = 0.0;   // 0 = input, 1 = grains only
    double grainSize = 0.12;  // s, 0.01..0.5
    double density   = 20;    // grains per second, 1..100
    double position  = 0.1;   // s back in time, 0..3
    double grainPitch = 0.0;  // semitones
    double random    = 0.3;   // 0..1: time, position, size, tuning, level
    double spread    = 0.7;   // 0..1 stereo
    double feedback  = 0.0;   // 0..1 grains back into the recording
    double bendRange = 2.0;
};

class SpectralCloud
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void clear() noexcept { clearing = true; }          // short fade, then empty
    void clearNow() noexcept { wipe(); clearing = false; muteGain = 1; }   // only while nobody listens
    void setParams (const CloudParams& p) noexcept { target = p; }

    void setGroups (const std::array<double, 4>& g) noexcept { groups = g; }   // rhythmic gate: four sets of bands

    void noteOn (int channel, int note) noexcept;
    void noteOff (int channel, int note) noexcept;
    void sustain (int channel, bool down) noexcept;
    void pitchBend (int channel, double b) noexcept { bend[(size_t) channel] = b; }
    void allNotesOff() noexcept;

    void process (const double* inL, const double* inR, double* outL, double* outR, int n, const ModMatrix& mod) noexcept;
    int  numGrains() const noexcept { return (int) std::count_if (grains.begin(), grains.end(), [] (const Grain& g) { return g.on; }); }
    int  latencySamples() const noexcept { return size + 8 * 64; }
    template <typename Bins> void addSpectrum (Bins& m) const noexcept
    {
        for (int k = 1; k < bins; ++k)
        {
            const auto i = (size_t) k;
            const double e = 0.5 * (ch[0].shown[i] * ch[0].shown[i] + ch[1].shown[i] * ch[1].shown[i]);
            const int b = (int) ((double) m.size() * std::log10 (k * fs / size / 20.0) / 3.0);
            if (e > 1e-12 && b >= 0 && b < (int) m.size()) m[(size_t) b] = (float) std::sqrt (m[(size_t) b] * m[(size_t) b] + e);
        }
    }

private:
    static constexpr int kTick = 64, kHistory = 64, kGrains = 64;
    struct Channel
    {
        // per bin
        std::vector<double> lastPhase, mag, freq, frozenMag, frozenFreq, phase, outMag, outFreq, outBest, shown, work, sum;
        std::vector<float> histMag, histFreq;           // kHistory frames
        std::vector<double> specRe, specIm;             // analysis in, synthesis out
    };
    struct Grain { bool on = false; double pos = 0, step = 1, phase = 0, inc = 0, gl = 0, gr = 0; };

    void updateTick (const ModMatrix&) noexcept;
    // One frame = eight steps on eight consecutive ticks, so no single buffer carries all of it.
    void analyseBegin() noexcept;
    void analyseEnd() noexcept;
    void measure (int channel) noexcept;
    void shape (int channel) noexcept;
    void synthesiseBegin() noexcept;
    void synthesiseEnd() noexcept;
    void fft (bool inverse, bool secondHalf) noexcept;
    void updateComb() noexcept;
    void startGrain() noexcept;
    void renderGrains (double& l, double& r) noexcept;
    void wipe() noexcept;
    double rnd() noexcept { seed = seed * 1664525U + 1013904223U; return (seed >> 8) / 16777216.0; }

    CloudParams target, cur;
    double fs = 48000, muteGain = 1;
    int size = 2048, hop = 512, bins = 850, tick = 0, frameTick = 0, frame = 0;
    bool clearing = false, wasFrozen = false, frozenNow = false;
    std::array<Channel, 2> ch;
    std::vector<double> window, inL, inR, outL, outR, re, im, twRe, twIm, comb, combTarget;
    std::vector<float> hashA, hashB, logPos;
    std::vector<int> bitrev;
    int inPos = 0, outPos = 0;
    double rotPhase = 0, time = 0;

    std::vector<float> tapeL, tapeR;                    // grain recording
    size_t tapeMask = 0, tapePos = 0, recorded = 0;
    std::array<Grain, kGrains> grains;
    double untilNext = 0, grainNorm = 1, loopNorm = 1, grainL = 0, grainR = 0;
    std::uint32_t seed = 1;

    std::array<std::array<std::uint8_t, 128>, 17> keys {};   // 1 = down, 2 = held by the pedal
    std::array<double, 17> bend {}, bendUsed {};
    std::array<bool, 17> pedal {};
    int keysDown = 0;
    std::array<double, 4> groups { 1, 1, 1, 1 };
    bool combDirty = false, combActive = false;
};
} // namespace hs
