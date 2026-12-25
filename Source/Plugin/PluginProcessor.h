#pragma once
#include "Parameters.h"
#include "Presets/PresetManager.h"

class HarmonicSpaceProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    HarmonicSpaceProcessor();
    ~HarmonicSpaceProcessor() override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override  { run (b, m); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { run (b, m); }
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                { return true; }
    const juce::String getName() const override    { return "Harmonic Space"; }
    bool acceptsMidi() const override              { return true; }
    bool producesMidi() const override             { return false; }
    double getTailLengthSeconds() const override   { return 60.0; }
    int getNumPrograms() override                  { return (int) hs::factoryPresets().size(); }
    int getCurrentProgram() override               { return program; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    hs::Connections connections() const noexcept { return hs::connect (refs.routing()); }
    juce::AudioProcessorValueTreeState state;
    PresetManager presets { state };

    // MIDI Learn: the audio thread only notes the last value of a controller; the timer below
    // passes it on to the parameter, because telling the host is not allowed on the audio thread.
    void startLearning (const juce::String& paramID);           // the next controller is taken; again = cancel
    void forgetMidi (const juce::String& paramID);
    int  midiControllerFor (const juce::String& paramID) const; // -1 = none
    bool isLearning (const juce::String& paramID) const;

    enum class RandomGroup { harmonic, resonance, spectral, spatial, modulation, rhythm, all };
    void randomise (RandomGroup, float amount);
    void setLocked (const juce::String& paramID, bool);
    bool isLocked (const juce::String& paramID) const { return locks.contains (paramID); }

    juce::MidiKeyboardState keyboard;                 // on-screen keyboard
    std::atomic<bool> clearTail { false };

    // Written by the audio thread, read by the display.
    std::array<std::atomic<float>, hs::kSpectrumBins> spectrum {};
    std::atomic<int> held { 0 }, tails { 0 }, partials { 0 }, modes { 0 }, grains { 0 }, midiCount { 0 };
    std::atomic<float> peakIn { 0 }, peakOut { 0 }, envelope { 0 }, morphPosition { 0 }, gateLevel { 1 };
    std::atomic<int> chordRoot { -1 }, chordType { hs::kChordNone }, currentStep { 0 };
    std::array<std::atomic<float>, hs::kNumLfos> lfoPhase {}, lfoOutput {};

private:
    template <typename T> void run (juce::AudioBuffer<T>&, juce::MidiBuffer&);
    void handle (const juce::MidiMessage&) noexcept;

    void timerCallback() override;
    int indexOf (const juce::String& paramID) const;

    std::array<std::atomic<int>, 128> ccParam;                  // parameter index or -1
    std::array<std::atomic<float>, 128> ccValue {};
    std::array<std::atomic<bool>, 128> ccChanged {};
    std::atomic<int> learning { -1 };
    juce::StringArray locks;
    hs::ParamRefs refs;
    hs::HarmonicSpaceCore core;
    void pushParameters() noexcept;
    hs::SafetyLimiter limiter;
    juce::AudioBuffer<double> work;                   // in L/R, wet L/R
    juce::SmoothedValue<double> inGain, wetGain, mix, outGain;
    std::atomic<int> program { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicSpaceProcessor)
};
