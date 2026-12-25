#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Plugin/PluginProcessor.h"
#include "PresetBrowser.h"
#include "StepGrid.h"

class HarmonicLook final : public juce::LookAndFeel_V4
{
public:
    HarmonicLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
};

// A right click opens the menu for MIDI Learn and the Random lock.
class KnobSlider final : public juce::Slider
{
public:
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override
    {
        menuClick = e.mods.isPopupMenu();
        if (! menuClick) juce::Slider::mouseDown (e);
        else if (onMenu) onMenu();
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! menuClick) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! menuClick) juce::Slider::mouseUp (e); }
private:
    bool menuClick = false;
};

class HarmonicSpaceEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HarmonicSpaceEditor (HarmonicSpaceProcessor&);
    ~HarmonicSpaceEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // Everything is laid out at 1200 x 800 on the canvas, which is then scaled. The body
    // lies on it, 40 lower, and holds the display, the pages and the keyboard.
    struct Canvas final : public juce::Component
    {
        explicit Canvas (HarmonicSpaceEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { owner.paintHeader (g); }
        HarmonicSpaceEditor& owner;
    };
    struct Body final : public juce::Component
    {
        explicit Body (HarmonicSpaceEditor& e) : owner (e) { setInterceptsMouseClicks (false, true); }
        void paint (juce::Graphics& g) override { owner.paintBody (g); }
        HarmonicSpaceEditor& owner;
    };
    struct Knob
    {
        KnobSlider slider; juce::Label label; juce::String id;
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
    struct SlotControls { Combo source, dest, curve; juce::Slider amount; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link; };
    struct Group { juce::String title; juce::Rectangle<int> area; int first, count, columns; int page; int view = -1; int inset = -1; };
    struct PageItem { std::unique_ptr<juce::Component> component; std::shared_ptr<void> link; int page; };
    void timerCallback() override;
    void paintHeader (juce::Graphics&);
    void paintBody (juce::Graphics&);
    bool visible (const Group& g) const noexcept { return (g.page == -1 || g.page == page) && (g.view < 0 || g.view == envView); }
    void addToggle (const juce::String& id, const juce::String& text, int onPage, juce::Rectangle<int>);
    void addCombo (const juce::String& id, int onPage, juce::Rectangle<int>);
    juce::TextButton& addButton (const juce::String& text, int onPage, juce::Rectangle<int>, std::function<void()>);
    void knobMenu (Knob&);
    void randomMenu();
    void fillPresetList();
    void updateVisibility();
    juce::String chordName() const;
    void paintModulation (juce::Graphics&);
    void paintRouting (juce::Graphics&);
    juce::Slider& knobFor (const char* title);
    void setPage (int);
    float param (const juce::String& id) const { return proc.state.getRawParameterValue (id)->load(); }

    HarmonicSpaceProcessor& proc;
    HarmonicLook look;
    Canvas canvas { *this };
    Body body { *this };
    StepGrid grid { proc };
    PresetBrowser browser { proc };
    juce::TooltipWindow tips { this, 600 };
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Group> groups;
    std::vector<PageItem> items;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ToggleButton engineOn { "RESONATOR" }, freeze { "FREEZE" }, reverbOn { "REVERB" }, cloudOn { "CLOUD" }, cloudFreeze { "FREEZE" }, kill { "KILL" };
    juce::TextButton clear { "CLEAR" }, random { "RANDOM" }, slotBank { "1-8" }, envelopeView { "ENV 1" };
    std::array<LfoControls, hs::kNumLfos> lfos;
    std::array<SlotControls, hs::kNumModSlots> slots;
    Combo spaceMode, route, texture;
    int page = 0, envView = 0, slotView = 0;
    float randomAmount = 0.4f;
    juce::ComboBox presets;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> engineLink, freezeLink, reverbLink, cloudLink, cloudFreezeLink, killLink;
    juce::MidiKeyboardComponent keys;
    std::array<float, hs::kSpectrumBins> shown {};
    int lastMidi = 0; float midiLight = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicSpaceEditor)
};
