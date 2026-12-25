// HARMONIC SPACE - Engine 1: Harmonic Resonator.
// Plain C++20, no JUCE. See docs/ARHITEKTURA.md for the design.
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "../../Modulation/ModMatrix.h"

namespace hs
{
constexpr int kMaxPartials = 64;
constexpr int kMaxHeld     = 32;   // simultaneously sounding (non-released) notes
constexpr int kNumSlots    = 72;   // 32 held + 32 tails + 8 being faded out
constexpr int kControlTick = 64;   // samples between coefficient updates
constexpr int kSpectrumBins = 120; // log-spaced display bins, 20 Hz .. 20 kHz

struct ResonatorParams
{
    double harmonics   = 32;    // 1..64
    double density     = 1.0;   // 0..1, thins out partials (the fundamental always stays)
    double odd         = 1.0;   // 0..1
    double even        = 1.0;   // 0..1
    double tilt        = -4.5;  // dB / octave
    double spread      = 0.0;   // -1..1, stretches or squeezes the series
    double shift       = 0.0;   // -1..1, moves partials 2.. by this many fundamentals
    double inharm      = 0.0;   // 0..1, stiff-string stretch
    double detune      = 0.0;   // cents, fixed random offset per partial
    double randomDev   = 0.0;   // 0..1, slow random drift of pitch and level
    double motion      = 0.0;   // 0..1, travelling movement through the partials
    double motionRate  = 0.2;   // Hz
    double decay       = 4.0;   // s, T60 while the note is held
    double release     = 3.0;   // s, T60 after the note is released
    double damping     = 0.3;   // 0..1, highs die faster
    double resonance   = 0.5;   // 0..1, how strongly the decay time raises the level
    double excitation  = 0.0;   // dB, drive into the resonators
    double attack      = 0.01;  // s, how fast a new note opens to the input
    double width       = 0.7;   // 0..1, stereo distribution of partials
    double velocityAmt = 0.7;   // 0..1
    double bendRange   = 2.0;   // semitones
    double envAttack   = 0.01;  // s   ADSR on the level of each voice
    double envDecay    = 0.5;   // s
    double envSustain  = 0.7;   // 0..1
    double envRelease  = 1.0;   // s
    double envAmount   = 0.0;   // 0 = natural resonance only, 1 = fully shaped by the ADSR
    int    maxTails    = 24;    // 0..32 released voices allowed to ring
    bool   freeze      = false; // hold current resonances for ever, ignore input
};

class HarmonicResonator
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const ResonatorParams& p) noexcept { target = p; }

    void setModulation (const ModParams& p) noexcept { mod.setParams (p); }
    void setTransport (const Transport& t) noexcept { mod.setTransport (t); }
    const ModMatrix& modulation() const noexcept { return mod; }
    double envelope() const noexcept { return newestEnv; }   // of the latest note

    void noteOn  (int channel, int note, float velocity) noexcept;
    void noteOff (int channel, int note) noexcept;
    void sustain (int channel, bool down) noexcept;
    void pitchBend (int channel, double minusOneToOne) noexcept;
    void pressure (int channel, double zeroToOne) noexcept;
    void polyPressure (int channel, int note, double zeroToOne) noexcept;
    void modWheel (double zeroToOne) noexcept { wheel = zeroToOne; }
    void allNotesOff() noexcept;
    void fadeAll() noexcept;            // "Clear tail": click-free stop

    // Adds nothing to the input: outL/outR receive the resonances only.
    void process (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept;

    int  numHeld() const noexcept;
    int  numTails() const noexcept;
    int  numActivePartials() const noexcept;
    void getSpectrum (std::array<float, kSpectrumBins>& magnitudes) const noexcept;
    double partialFrequency (int note, int partialIndex) const noexcept; // for tests/GUI

private:
    enum class State : std::uint8_t { free, held, sustained, released, dying };

    struct alignas (64) Voice
    {
        // per partial, structure of arrays
        alignas (64) std::array<double, kMaxPartials> cr, ci, gl, gr;
        alignas (64) std::array<double, kMaxPartials> reL, imL, reR, imR;
        double f0 = 0, gate = 0, gateTarget = 0, vel = 1, poly = 0, energy = 0, env = 0;
        bool envDecaying = false;
        std::uint64_t age = 0;
        int channel = 1, note = 0, active = 0;
        State state = State::free;
    };

    void updateSources() noexcept;
    void computeLevels (const ResonatorParams&, double motion, std::array<double, kMaxPartials>&, bool normalise) noexcept;
    void applyEnvelope (Voice&, int n) noexcept;
    void updateShared (double seconds) noexcept;
    void updateVoice (Voice&) noexcept;
    void renderVoice (Voice&, const double*, const double*, double*, double*, int) noexcept;
    Voice& allocate() noexcept;
    void enforceLimits() noexcept;
    void release (Voice&) noexcept;
    double bendRatio (int channel) const noexcept;

    ResonatorParams target, cur, eff;   // wanted, smoothed, smoothed + modulation
    ModMatrix mod;
    std::vector<Voice> voices;
    std::array<double, kMaxPartials> ratio {}, base {}, amp {}, ampFrom {}, panL {}, panR {};
    std::array<double, kMaxPartials> rndPitch {}, rndLevel {}, rndOrder {}, rndPhase {};
    std::array<double, 17> bend {}, bendCur {}, press {};
    std::array<bool, 17> pedal {};
    double norm = 0, pitchRatio = 1, level = 1, levelFrom = 1, amountFrom = 0, newestEnv = 0, follower = 0;
    double fs = 48000, wheel = 0, phase = 0, driftPhase = 0;
    int tick = 0;
    std::uint64_t counter = 0;
    std::array<double, kControlTick> tmpL {}, tmpR {}, voiceL {}, voiceR {};
};

// Stereo-linked peak limiter with instant attack. Output never exceeds the ceiling.
class SafetyLimiter
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept { env = 0; }
    void process (double* l, double* r, int n) noexcept;
private:
    double env = 0, rel = 0.9999;
};
} // namespace hs
