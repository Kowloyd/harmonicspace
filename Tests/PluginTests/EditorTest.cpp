// Opens the real editor, plays a chord through the real processor and saves a picture.
#include "Plugin/PluginProcessor.h"
#include <iostream>
using namespace juce;
int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    HarmonicSpaceProcessor p;
    p.setCurrentProgram (argc > 2 ? String (argv[2]).getIntValue() : 1);
    p.prepareToPlay (48000, 512);
    std::unique_ptr<AudioProcessorEditor> e (p.createEditor());
    if (argc > 3)                   // open the page with this name
        for (auto* child : e->getChildren())
            for (auto* c : child->getChildren())
                if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == argv[3] && b->onClick) b->onClick();
    MidiBuffer m;
    for (int n : { 45, 52, 60 }) m.addEvent (MidiMessage::noteOn (1, n, 0.9f), 0);
    Random r (1);
    for (int i = 0; i < 30; ++i)
    {
        for (int k = 0; k < 4; ++k)
        {
            AudioBuffer<float> b (2, 512);
            for (int c = 0; c < 2; ++c) for (int s = 0; s < 512; ++s) b.setSample (c, s, 0.2f * (r.nextFloat() - 0.5f));
            p.processBlock (b, m); m.clear();
        }
        MessageManager::getInstance()->runDispatchLoopUntil (35);
    }
    auto image = e->createComponentSnapshot (e->getLocalBounds());
    e->setSize (600, 400);          // smallest size must lay out as well
    if (argc > 1) { File f (File::getCurrentWorkingDirectory().getChildFile (argv[1])); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (image, o); }
    std::cout << "editor ok " << image.getWidth() << " x " << image.getHeight() << std::endl;
    return 0;
}
