// The 16 steps of the rhythm section, one lane at a time. Draw with the mouse.
#pragma once
#include "Theme.h"
#include "Plugin/PluginProcessor.h"

class StepGrid final : public juce::Component
{
public:
    explicit StepGrid (HarmonicSpaceProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void randomise();                       // the visible lane only
    void clearLane();
    static juce::StringArray patternNames();
    void applyPattern (int index);

private:
    juce::RangedAudioParameter* param (int step, int lane) const { return params[(size_t) step][(size_t) lane]; }
    float value (int step, int lane) const  { return param (step, lane)->convertFrom0to1 (param (step, lane)->getValue()); }
    void set (int step, int lane, float realValue);
    void edit (const juce::MouseEvent&, bool first);
    void showLane (int);
    juce::Rectangle<float> cell (int step) const;

    HarmonicSpaceProcessor& proc;
    std::array<std::array<juce::RangedAudioParameter*, hs::kLanes>, hs::kSteps> params {};
    juce::OwnedArray<juce::TextButton> tabs;
    int lane = 0;
    bool drawOn = true;
};
