#include "PresetBrowser.h"
using namespace juce;
using namespace theme;

PresetBrowser::PresetBrowser (HarmonicSpaceProcessor& p) : proc (p)
{
    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (ListBox::backgroundColourId, dark);
    list.setOutlineThickness (0);
    addAndMakeVisible (list);

    for (auto* e : { &search, &name })
    {
        e->setColour (TextEditor::backgroundColourId, dark); e->setColour (TextEditor::outlineColourId, edge);
        e->setColour (TextEditor::textColourId, text);       e->setColour (TextEditor::focusedOutlineColourId, petrol);
        e->setFont (font (15.0f));
        addAndMakeVisible (e);
    }
    search.setTextToShowWhenEmpty ("Search", dim);
    search.onTextChange = [this] { filter(); };
    name.setTextToShowWhenEmpty ("Name", dim);
    category.onChange = [this] { filter(); };
    onlyFavourites.onClick = [this] { filter(); };
    for (auto* c : { "User", "Piano", "Strings", "Ambient", "Vocal", "Cinematic", "Experimental", "Percussion", "Rhythm", "Subtle" }) saveCategory.addItem (c, saveCategory.getNumItems() + 1);
    saveCategory.setSelectedId (1, dontSendNotification);
    for (Component* c : std::initializer_list<Component*> { &category, &saveCategory, &onlyFavourites, &load, &save, &rename, &remove, &importButton, &exportButton, &message })
        addAndMakeVisible (c);
    message.setFont (font (13.0f));

    load.onClick = [this] { loadRow (list.getSelectedRow()); };
    save.onClick = [this]
    {
        const auto wanted = name.getText().trim();
        if (wanted.isEmpty()) { message.setText ("Type a name first.", dontSendNotification); return; }
        for (auto& e : proc.presets.entries())
            if (! e.factory && e.name.equalsIgnoreCase (wanted)) { message.setText ("A preset with this name exists. Delete it or choose another name.", dontSendNotification); return; }
        changed (proc.presets.save (wanted, saveCategory.getText()) ? "Saved: " + wanted : String ("The preset could not be written."));
    };
    rename.onClick = [this]
    {
        if (const auto* e = selected())
        {
            const auto copy = *e;               // the list is rebuilt while renaming
            changed (proc.presets.rename (copy, name.getText()) ? String ("Renamed.") : String ("Type a new, unused name first."));
        }
    };
    remove.onClick = [this]
    {
        if (const auto* e = selected())
            AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Delete preset", "Move \"" + e->name + "\" to the bin?", "Delete", "Cancel", this,
                ModalCallbackFunction::create ([safe = SafePointer<PresetBrowser> (this), copy = *e] (int result)
                {
                    if (result == 1 && safe != nullptr) safe->changed (safe->proc.presets.remove (copy) ? "Moved to the bin." : "It could not be deleted.");
                }));
    };
    importButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Import preset", File::getSpecialLocation (File::userDesktopDirectory), "*.hspreset");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& f)
        {
            if (f.getResult() != File()) changed (proc.presets.importFrom (f.getResult()) ? "Imported and loaded." : "This is not a Harmonic Space preset.");
        });
    };
    exportButton.onClick = [this]
    {
        const auto n = proc.presets.currentName;
        chooser = std::make_unique<FileChooser> ("Export the current sound", File::getSpecialLocation (File::userDesktopDirectory).getChildFile (File::createLegalFileName (n) + ".hspreset"), "*.hspreset");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this, n] (const FileChooser& f)
        {
            if (f.getResult() != File()) changed (proc.presets.exportTo (f.getResult(), n) ? "Exported." : "The file could not be written.");
        });
    };
    rebuild();
}

void PresetBrowser::changed (const String& text)
{
    rebuild();
    message.setText (text, dontSendNotification);
    if (onPresetsChanged) onPresetsChanged();
}

void PresetBrowser::rebuild()
{
    const auto before = category.getText();
    category.clear (dontSendNotification);
    category.addItem ("All categories", 1);
    for (auto& c : proc.presets.categories()) category.addItem (c, category.getNumItems() + 1);
    category.setSelectedId (1, dontSendNotification);
    for (int i = 0; i < category.getNumItems(); ++i)
        if (category.getItemText (i) == before) category.setSelectedItemIndex (i, dontSendNotification);
    filter();
}

void PresetBrowser::filter()
{
    shown.clear();
    const auto words = StringArray::fromTokens (search.getText(), " ", "");
    for (auto& e : proc.presets.entries())
    {
        if (category.getSelectedId() > 1 && e.category != category.getText()) continue;
        if (onlyFavourites.getToggleState() && ! e.favourite) continue;
        bool all = true;
        for (auto& w : words) all = all && (e.name + " " + e.category).containsIgnoreCase (w);
        if (all) shown.push_back (e);
    }
    list.updateContent();
    list.deselectAllRows();
    for (int i = 0; i < (int) shown.size(); ++i)
        if (shown[(size_t) i].name == proc.presets.currentName) { list.selectRow (i); break; }
    list.repaint();
    updateButtons();
}

const PresetManager::Entry* PresetBrowser::selected() const
{
    const int r = list.getSelectedRow();
    return isPositiveAndBelow (r, (int) shown.size()) ? &shown[(size_t) r] : nullptr;
}
void PresetBrowser::updateButtons()
{
    const auto* e = selected();
    load.setEnabled (e != nullptr);
    rename.setEnabled (e != nullptr && ! e->factory);
    remove.setEnabled (e != nullptr && ! e->factory);
}
void PresetBrowser::loadRow (int row)
{
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto e = shown[(size_t) row];
    // Factory presets go through the program, so that the DAW shows the same name.
    if (e.factory) proc.setCurrentProgram (e.index);
    const bool ok = e.factory || proc.presets.load (e);
    message.setText (ok ? "Loaded: " + e.name : String ("The preset could not be read."), dontSendNotification);
    if (onPresetsChanged) onPresetsChanged();
}
void PresetBrowser::listBoxItemClicked (int row, const MouseEvent& e)
{
    if (e.x < 28 && isPositiveAndBelow (row, (int) shown.size()))      // the star
    {
        const auto entry = shown[(size_t) row];
        proc.presets.setFavourite (entry, ! entry.favourite);
        rebuild();
    }
}
void PresetBrowser::paintListBoxItem (int row, Graphics& g, int w, int h, bool isSelected)
{
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& e = shown[(size_t) row];
    if (isSelected) { g.setColour (petrol.darker (0.45f)); g.fillRect (0, 0, w, h); }
    Path star; star.addStar ({ 14.0f, (float) h * 0.5f }, 5, 3.0f, 7.0f);
    g.setColour (e.favourite ? petrolLight : edge); g.fillPath (star);
    g.setColour (text); g.setFont (font (14.0f)); g.drawText (e.name, 32, 0, w - 260, h, Justification::centredLeft);
    g.setColour (dim); g.drawText (e.category, w - 220, 0, 130, h, Justification::centredLeft);
    g.drawText (e.factory ? "Factory" : "User", w - 80, 0, 70, h, Justification::centredRight);
}

void PresetBrowser::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (panel); g.fillRoundedRectangle (r, 5);
    g.setColour (edge);  g.drawRoundedRectangle (r.reduced (0.5f), 5, 1);
}
void PresetBrowser::resized()
{
    auto r = getLocalBounds().reduced (14);
    auto side = r.removeFromRight (300); r.removeFromRight (14);
    auto top = r.removeFromTop (28);
    onlyFavourites.setBounds (top.removeFromRight (120)); top.removeFromRight (8);
    category.setBounds (top.removeFromRight (190)); top.removeFromRight (8);
    search.setBounds (top);
    r.removeFromTop (8);
    list.setBounds (r);
    auto row = [&side] (int height) { auto x = side.removeFromTop (height); side.removeFromTop (8); return x; };
    load.setBounds (row (32));
    side.removeFromTop (10);
    name.setBounds (row (28));
    saveCategory.setBounds (row (28));
    save.setBounds (row (32));
    auto two = row (30); rename.setBounds (two.removeFromLeft (146)); two.removeFromLeft (8); remove.setBounds (two);
    side.removeFromTop (10);
    two = row (30); importButton.setBounds (two.removeFromLeft (146)); two.removeFromLeft (8); exportButton.setBounds (two);
    message.setBounds (side);
}
