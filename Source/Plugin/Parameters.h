#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Core/HarmonicSpaceCore.h"
#include "ParameterTable.h"

namespace hs
{
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Cached atomics, so the audio thread never looks a parameter up by name.
struct ParamRefs
{
    explicit ParamRefs (juce::AudioProcessorValueTreeState&);
    ResonatorParams resonator() const noexcept;
    ModParams modulation() const noexcept;
    ReverbParams reverb() const noexcept;
    CloudParams cloud() const noexcept;
    RoutingParams routing() const noexcept;
    NotePathParams notePath() const noexcept;
    RhythmParams rhythm() const noexcept;
    FxParams fx() const noexcept;
    float get (P p) const noexcept   { return table[(size_t) p]->load (std::memory_order_relaxed); }
    bool  on (P p) const noexcept    { return get (p) > 0.5f; }
    int   whole (P p) const noexcept { return juce::roundToInt (get (p)); }
    std::atomic<float> *harmonics, *density, *odd, *even, *tilt, *spread, *shift, *inharm, *detune,
        *random, *motion, *motionRate, *decay, *release, *damping, *resonance, *excitation, *attack,
        *width, *velocity, *bendRange, *maxTails, *freeze, *engineOn, *input, *wet, *mix, *output,
        *envA, *envD, *envS, *envR, *envAmount,
        *revOn, *revMode, *revSize, *revDecay, *revPre, *revDiffusion, *revDamping, *revEarly, *revLate,
        *revModDepth, *revModRate, *revWidth, *sympathy, *netModes, *netDecay, *netDamping, *netOverlap, *netLink,
        *revFeedback, *route, *sendIn, *sendRes, *resLevel, *revLevel,
        *cloudOn, *cloudFreeze, *cloudMorph, *cloudFeed, *cloudBlur, *cloudHold, *cloudSmear, *cloudShift, *cloudPitch,
        *cloudFocus, *cloudDrift, *cloudDisperse, *cloudRotate, *cloudRotRate, *cloudTexture, *cloudTexAmount,
        *grainMix, *grainSize, *grainDensity, *grainPosition, *grainPitch, *grainRandom, *grainSpread, *grainFeedback,
        *cloudIn, *cloudRes, *cloudRev, *cloudLevel;
    struct Lfo { std::atomic<float> *rate, *sync, *shape, *retrig; };
    struct Slot { std::atomic<float> *source, *dest, *amount, *curve; };
    std::array<Lfo, kNumLfos> lfo;
    std::array<Slot, kNumModSlots> slot;
    std::array<std::atomic<float>*, (size_t) P::count> table {};
    std::array<std::array<std::atomic<float>*, kLanes>, kSteps> steps {};
};

struct Preset { const char* name; const char* category; std::vector<std::pair<const char*, float>> values; };
const std::vector<Preset>& factoryPresets();
}
