// Loads the built VST3 as a DAW would. Usage: hs_host_test <plugin.vst3>
// Offline render: hs_host_test <plugin.vst3> render in.wav out.wav start:length:note,... preset
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
using namespace juce;
static int failures = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "PASS  " : "FAIL  ") << what << std::endl; if (! ok) ++failures; }

static float run (AudioPluginInstance& p, int blocks, int size, bool withInput, MidiBuffer first, Random& r)
{
    float peak = 0;
    for (int i = 0; i < blocks; ++i)
    {
        AudioBuffer<float> b (2, size); b.clear();
        if (withInput) for (int c = 0; c < 2; ++c) for (int s = 0; s < size; ++s) b.setSample (c, s, 0.2f * (r.nextFloat() - 0.5f));
        p.processBlock (b, first); first.clear();
        const float m = b.getMagnitude (0, size);
        if (! std::isfinite (m)) return 1e9f;
        peak = jmax (peak, m);
    }
    return peak;
}
static AudioProcessorParameter* find (AudioPluginInstance& p, const String& name)
{
    for (auto* x : p.getParameters()) if (x->getName (64) == name) return x;
    return nullptr;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc < 2) return 2;
    AudioPluginFormatManager fm; fm.addFormat (new VST3PluginFormat());
    OwnedArray<PluginDescription> found; VST3PluginFormat f; f.findAllTypesForFile (found, File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName());
    check (found.size() == 1, "host finds the plugin"); if (found.isEmpty()) return 1;
    check (! found[0]->isInstrument, "registered as an effect, not an instrument (" + found[0]->category + ")");
    String err; auto p = fm.createPluginInstance (*found[0], 48000, 512, err);
    check (p != nullptr, "plugin loads " + err); if (! p) return 1;
    check (p->acceptsMidi(), "plugin accepts MIDI");
    Random r (1);

    if (argc >= 7)      // offline render, notes = "start:length:note,..."
    {
        AudioFormatManager af; af.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> rd (af.createReaderFor (File (argv[3])));
        AudioBuffer<float> all (2, (int) rd->lengthInSamples); rd->read (&all, 0, all.getNumSamples(), 0, true, true);
        MidiBuffer notes; const double sr = rd->sampleRate;
        for (auto& t : StringArray::fromTokens (argv[5], ",", ""))
        {
            auto v = StringArray::fromTokens (t, ":", ""); const double s = v[0].getDoubleValue();
            notes.addEvent (MidiMessage::noteOn (1, v[2].getIntValue(), 0.85f), (int) (s * sr));
            notes.addEvent (MidiMessage::noteOff (1, v[2].getIntValue()), (int) ((s + v[1].getDoubleValue()) * sr));
        }
        p->setCurrentProgram (String (argv[6]).getIntValue()); p->prepareToPlay (sr, 256);
        for (int pos = 0; pos < all.getNumSamples(); pos += 256)
        {
            const int n = jmin (256, all.getNumSamples() - pos);
            AudioBuffer<float> b (all.getArrayOfWritePointers(), 2, pos, n);
            MidiBuffer m; m.addEvents (notes, pos, n, -pos); p->processBlock (b, m);
        }
        File out (argv[4]); out.deleteFile();
        std::unique_ptr<OutputStream> os (new FileOutputStream (out));
        auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        std::cout << p->getProgramName (p->getCurrentProgram()) << "  peak " << all.getMagnitude (0, all.getNumSamples()) << std::endl;
        return 0;
    }

    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int size : { 16, 512, 2048 })
        {
            p->releaseResources(); p->setRateAndBufferSizeDetails (sr, size); p->prepareToPlay (sr, size);
            const float v = run (*p, (int) (0.3 * sr / size) + 1, size, true, MidiBuffer (MidiMessage::noteOn (1, 48, 0.9f)), r);
            check (v > 0.05f && v < 4.0f, String (sr) + " Hz, buffer " + String (size));
            run (*p, 4, size, false, MidiBuffer (MidiMessage::allSoundOff (1)), r);
        }
    p->releaseResources(); p->setRateAndBufferSizeDetails (48000, 512); p->prepareToPlay (48000, 512);
    auto* mix = find (*p, "Dry/Wet"); check (mix != nullptr, "parameters visible to the host");
    mix->setValue (1.0f); run (*p, 200, 512, false, {}, r);
    check (run (*p, 60, 512, false, MidiBuffer (MidiMessage::noteOn (1, 60, 1.0f)), r) < 1e-6f, "MIDI with silent input stays silent");
    check (run (*p, 60, 512, true, {}, r) > 1e-3f, "same note sounds once audio arrives");
    run (*p, 1, 512, false, MidiBuffer (MidiMessage::noteOff (1, 60)), r);
    check (run (*p, 20, 512, false, {}, r) > 1e-4f, "tail continues after note off");
    p->setCurrentProgram (3); run (*p, 4, 512, false, {}, r);
    auto* spread = find (*p, "Spread"); const float want = spread->getValue(); check (want > 0.8f, "host can select a factory preset");
    MemoryBlock st; p->getStateInformation (st); spread->setValue (0.1f); run (*p, 2, 512, false, {}, r);
    p->setStateInformation (st.getData(), (int) st.getSize()); run (*p, 2, 512, false, {}, r);
    check (std::abs (spread->getValue() - want) < 1e-4f, "project state is restored");

    p->setCurrentProgram (0); run (*p, 2, 512, false, {}, r); mix->setValue (1.0f);
    auto level = [&] { float lo = 1e9f, hi = 0; MidiBuffer m (MidiMessage::noteOn (1, 60, 1.0f)); run (*p, 100, 512, true, m, r);
        for (int i = 0; i < 100; ++i) { const float v = run (*p, 1, 512, true, {}, r); lo = jmin (lo, v); hi = jmax (hi, v); } return hi / lo; };
    const float steady = level();
    find (*p, "Mod 1 Source")->setValue (find (*p, "Mod 1 Source")->getValueForText ("LFO 1"));
    find (*p, "Mod 1 Amount")->setValue (1.0f);
    const float pulsing = level();
    check (pulsing > 5 * steady, "LFO 1 -> Level pulses through the host (" + String (steady, 1) + " -> " + String (pulsing, 1) + ")");
    p->setCurrentProgram (0); run (*p, 2, 512, false, {}, r); mix->setValue (1.0f);
    run (*p, 1, 512, false, MidiBuffer (MidiMessage::allSoundOff (1)), r); run (*p, 100, 512, false, {}, r);
    find (*p, "Reverb On")->setValue (1.0f); find (*p, "Routing")->setValue (find (*p, "Routing")->getValueForText ("Parallel")); find (*p, "Sympathy")->setValue (0.0f);
    check (run (*p, 60, 512, true, {}, r) > 0.005f, "Parallel reverb sounds without a note");
    check (run (*p, 40, 512, false, {}, r) > 1e-4f, "reverb tail continues after the input stops");
    find (*p, "Reverb On")->setValue (0.0f); find (*p, "Cloud On")->setValue (1.0f); run (*p, 150, 512, false, {}, r);
    check (run (*p, 60, 512, true, {}, r) > 0.01f, "cloud sounds without a note in Parallel");
    find (*p, "Spectral Freeze")->setValue (1.0f); run (*p, 20, 512, true, {}, r);
    check (run (*p, 400, 512, false, {}, r) > 0.005f && run (*p, 10, 512, false, {}, r) > 0.005f, "Spectral Freeze keeps sounding without input");
    p.reset(); std::cout << failures << " failure(s)" << std::endl; return failures != 0;
}
