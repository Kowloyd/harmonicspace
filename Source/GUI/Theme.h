#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace theme
{
const juce::Colour anthracite { 0xff1b1e21 }, panel { 0xff272b2f }, edge { 0xff3a4046 }, dark { 0xff121416 },
                   petrol { 0xff1f9aa8 }, petrolLight { 0xff5fd3dc }, text { 0xffd8dcdf }, dim { 0xff939ba2 }, warn { 0xffd9603f };
inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}
}
