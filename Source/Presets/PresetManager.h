// Factory presets, user presets on disk, favourites. Message thread only.
#pragma once
#include "Plugin/Parameters.h"

class PresetManager
{
public:
    struct Entry { juce::String name, category; bool factory = true, favourite = false; int index = 0; juce::File file; };

    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : state (s) { refresh(); }
    static juce::File folder();

    void refresh();
    const std::vector<Entry>& entries() const noexcept { return all; }
    juce::StringArray categories() const;

    bool load (const Entry&);
    bool loadFactory (int index);
    bool loadFile (const juce::File&);
    bool save (const juce::String& name, const juce::String& category);     // replaces a user preset of the same name
    bool rename (const Entry&, const juce::String& newName);
    bool remove (const Entry&);
    bool exportTo (const juce::File&, const juce::String& name) const;
    bool importFrom (const juce::File&);
    void setFavourite (const Entry&, bool);

    juce::String currentName { "Init" };

private:
    static constexpr const char* extension = ".hspreset";
    static juce::File fileFor (const juce::String& name);
    std::unique_ptr<juce::XmlElement> toXml (const juce::String& name, const juce::String& category) const;
    void applyValues (const std::function<bool (const juce::String& id, float& value)>& lookup);
    juce::StringArray favourites() const;

    juce::AudioProcessorValueTreeState& state;
    std::vector<Entry> all;
};
