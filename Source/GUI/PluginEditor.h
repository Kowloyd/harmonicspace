#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Plugin/PluginProcessor.h"

class HarmonicLook final : public juce::LookAndFeel_V4
{
public:
    HarmonicLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
};

class HarmonicSpaceEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HarmonicSpaceEditor (HarmonicSpaceProcessor&);
    ~HarmonicSpaceEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // Everything is laid out at 1200 x 760 on this component, which is then scaled.
    struct Canvas final : public juce::Component
    {
        explicit Canvas (HarmonicSpaceEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { owner.paintCanvas (g); }
        HarmonicSpaceEditor& owner;
    };
    struct Knob
    {
        juce::Slider slider; juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link;
    };
    struct Combo
    {
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> link;
    };
    struct Toggle
    {
        juce::ToggleButton button { "NOTE" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> link;
    };
    struct LfoControls { Combo shape, sync; Toggle retrig; };
    struct SlotControls { Combo source, dest; juce::Slider amount; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; };
    struct Group { juce::String title; juce::Rectangle<int> area; int first, count, columns; int page; };
    void timerCallback() override;
    void paintCanvas (juce::Graphics&);
    void paintModulation (juce::Graphics&);
    void paintRouting (juce::Graphics&);
    juce::Slider& knobFor (const char* title);
    void setPage (int);
    float param (const juce::String& id) const { return proc.state.getRawParameterValue (id)->load(); }

    HarmonicSpaceProcessor& proc;
    HarmonicLook look;
    Canvas canvas { *this };
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Group> groups;
    juce::ToggleButton engineOn { "RESONATOR" }, freeze { "FREEZE" }, reverbOn { "REVERB" }, cloudOn { "CLOUD" }, cloudFreeze { "FREEZE" };
    juce::TextButton clear { "CLEAR" }, tabSound { "SOUND" }, tabSpace { "SPACE" }, tabCloud { "CLOUD" }, tabMod { "MOD" }, tabRouting { "ROUTING" };
    std::array<LfoControls, hs::kNumLfos> lfos;
    std::array<SlotControls, hs::kNumModSlots> slots;
    Combo spaceMode, route, texture;
    int page = 0;
    juce::ComboBox presets;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> engineLink, freezeLink, reverbLink, cloudLink, cloudFreezeLink;
    juce::MidiKeyboardComponent keys;
    std::array<float, hs::kSpectrumBins> shown {};
    int lastMidi = 0; float midiLight = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicSpaceEditor)
};
