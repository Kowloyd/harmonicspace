#include "PresetManager.h"
using namespace juce;

namespace { const char* const rootTag = "HARMONIC_SPACE_PRESET"; }

File PresetManager::folder()
{
    const auto base = File::getSpecialLocation (File::userApplicationDataDirectory);
   #if JUCE_MAC
    return base.getChildFile ("Audio/Presets/Harmonic Space");      // base is ~/Library
   #else
    return base.getChildFile ("Harmonic Space/Presets");
   #endif
}
File PresetManager::fileFor (const String& name) { return folder().getChildFile (File::createLegalFileName (name.trim()) + extension); }

StringArray PresetManager::favourites() const
{
    StringArray f;
    folder().getChildFile ("favourites.txt").readLines (f);
    f.removeEmptyStrings();
    return f;
}

void PresetManager::refresh()
{
    all.clear();
    const auto stars = favourites();
    const auto& factory = hs::factoryPresets();
    for (int i = 0; i < (int) factory.size(); ++i)
    {
        Entry e; e.name = factory[(size_t) i].name; e.category = factory[(size_t) i].category; e.index = i;
        e.favourite = stars.contains ("factory:" + e.name);
        all.push_back (e);
    }
    auto files = folder().findChildFiles (File::findFiles, false, String ("*") + extension);
    files.sort();
    for (auto& f : files)
        if (auto xml = parseXML (f); xml != nullptr && xml->hasTagName (rootTag))
        {
            Entry e; e.factory = false; e.file = f;
            e.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
            e.category = xml->getStringAttribute ("category", "User");
            e.favourite = stars.contains ("user:" + e.name);
            all.push_back (e);
        }
}

StringArray PresetManager::categories() const
{
    StringArray c;
    for (auto& e : all) c.addIfNotAlreadyThere (e.category);
    c.sortNatural();
    return c;
}

// What a preset does not mention goes to its default, so presets from older versions
// always give the same sound.
void PresetManager::applyValues (const std::function<bool (const String&, float&)>& lookup)
{
    for (auto* p : state.processor.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (p))
        {
            float v = 0;
            const float target = lookup (r->paramID, v) ? r->convertTo0to1 (v) : r->getDefaultValue();
            if (std::abs (r->getValue() - target) > 1.0e-7f) r->setValueNotifyingHost (target);
        }
}

bool PresetManager::loadFactory (int index)
{
    const auto& factory = hs::factoryPresets();
    if (! isPositiveAndBelow (index, (int) factory.size())) return false;
    const auto& preset = factory[(size_t) index];
    applyValues ([&preset] (const String& id, float& v)
    {
        for (auto& [key, value] : preset.values) if (id == key) { v = value; return true; }
        return false;
    });
    currentName = preset.name;
    return true;
}

bool PresetManager::loadFile (const File& f)
{
    const auto xml = parseXML (f);
    if (xml == nullptr || ! xml->hasTagName (rootTag)) return false;
    std::map<String, float> values;
    for (auto* e : xml->getChildWithTagNameIterator ("P"))
        values[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    if (values.empty()) return false;
    applyValues ([&values] (const String& id, float& v)
    {
        const auto it = values.find (id);
        if (it == values.end() || ! std::isfinite (it->second)) return false;
        v = it->second; return true;
    });
    currentName = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
    return true;
}
bool PresetManager::load (const Entry& e) { return e.factory ? loadFactory (e.index) : loadFile (e.file); }

std::unique_ptr<XmlElement> PresetManager::toXml (const String& name, const String& category) const
{
    auto xml = std::make_unique<XmlElement> (rootTag);
    xml->setAttribute ("version", 1);
    xml->setAttribute ("name", name);
    xml->setAttribute ("category", category);
    for (auto* p : state.processor.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (p))
        {
            auto* e = xml->createNewChildElement ("P");
            e->setAttribute ("id", r->paramID);
            e->setAttribute ("value", (double) r->convertFrom0to1 (r->getValue()));
        }
    return xml;
}

bool PresetManager::save (const String& name, const String& category)
{
    const auto clean = name.trim();
    if (clean.isEmpty() || folder().createDirectory().failed()) return false;
    if (! toXml (clean, category.isEmpty() ? "User" : category)->writeTo (fileFor (clean))) return false;
    currentName = clean;
    refresh();
    return true;
}

bool PresetManager::rename (const Entry& e, const String& newName)
{
    const auto clean = newName.trim();
    const auto target = fileFor (clean);
    if (e.factory || clean.isEmpty() || (target.exists() && target != e.file)) return false;
    auto xml = parseXML (e.file);
    if (xml == nullptr) return false;
    xml->setAttribute ("name", clean);
    if (! xml->writeTo (target)) return false;
    if (target != e.file) e.file.deleteFile();
    if (e.favourite) { auto old = e; setFavourite (old, false); old.name = clean; setFavourite (old, true); }
    if (currentName == e.name) currentName = clean;
    refresh();
    return true;
}

bool PresetManager::remove (const Entry& e)
{
    if (e.factory || ! e.file.moveToTrash()) return false;          // the bin, not gone for good
    refresh();
    return true;
}

bool PresetManager::exportTo (const File& f, const String& name) const { return toXml (name, "User")->writeTo (f.withFileExtension (extension)); }

bool PresetManager::importFrom (const File& f)
{
    if (! loadFile (f)) return false;
    auto name = currentName;
    for (int n = 2; fileFor (name).exists(); ++n) name = currentName + " " + String (n);
    return save (name, "User");
}

void PresetManager::setFavourite (const Entry& e, bool on)
{
    auto stars = favourites();
    const auto key = (e.factory ? "factory:" : "user:") + e.name;
    if (on) stars.addIfNotAlreadyThere (key); else stars.removeString (key);
    if (folder().createDirectory().wasOk())
        folder().getChildFile ("favourites.txt").replaceWithText (stars.joinIntoString ("\n"));
    refresh();
}
