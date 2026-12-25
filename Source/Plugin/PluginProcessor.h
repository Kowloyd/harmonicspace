#pragma once
#include "Parameters.h"

class HarmonicSpaceProcessor final : public juce::AudioProcessor
{
public:
    HarmonicSpaceProcessor();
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
    juce::MidiKeyboardState keyboard;                 // on-screen keyboard
    std::atomic<bool> clearTail { false };

    // Written by the audio thread, read by the display.
    std::array<std::atomic<float>, hs::kSpectrumBins> spectrum {};
    std::atomic<int> held { 0 }, tails { 0 }, partials { 0 }, modes { 0 }, grains { 0 }, midiCount { 0 };
    std::atomic<float> peakIn { 0 }, peakOut { 0 }, envelope { 0 };
    std::array<std::atomic<float>, hs::kNumLfos> lfoPhase {}, lfoOutput {};

private:
    template <typename T> void run (juce::AudioBuffer<T>&, juce::MidiBuffer&);
    void handle (const juce::MidiMessage&) noexcept;

    hs::ParamRefs refs;
    hs::HarmonicSpaceCore core;
    void pushParameters() noexcept;
    hs::SafetyLimiter limiter;
    juce::AudioBuffer<double> work;                   // in L/R, wet L/R
    juce::SmoothedValue<double> inGain, wetGain, mix, outGain;
    int program = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicSpaceProcessor)
};
