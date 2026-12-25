#pragma once
#include "Theme.h"
#include "Plugin/PluginProcessor.h"

class PresetBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    explicit PresetBrowser (HarmonicSpaceProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void rebuild();                             // after presets were changed elsewhere
    std::function<void()> onPresetsChanged;

private:
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { loadRow (row); }
    void returnKeyPressed (int row) override { loadRow (row); }
    void selectedRowsChanged (int) override { updateButtons(); }

    void loadRow (int);
    void filter();
    void updateButtons();
    void changed (const juce::String& message);
    const PresetManager::Entry* selected() const;

    HarmonicSpaceProcessor& proc;
    std::vector<PresetManager::Entry> shown;
    juce::ListBox list;
    juce::TextEditor search, name;
    juce::ComboBox category, saveCategory;
    juce::ToggleButton onlyFavourites { "FAVOURITES" };
    juce::TextButton load { "LOAD" }, save { "SAVE AS NEW" }, rename { "RENAME" }, remove { "DELETE" }, importButton { "IMPORT" }, exportButton { "EXPORT" };
    juce::Label message;
    std::unique_ptr<juce::FileChooser> chooser;
};
