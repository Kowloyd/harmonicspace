#include "PluginProcessor.h"
#include "GUI/PluginEditor.h"
using namespace juce;

HarmonicSpaceProcessor::HarmonicSpaceProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "HARMONIC_SPACE", hs::createLayout()), refs (state)
{
    for (auto& c : ccParam) c = -1;
    startTimerHz (60);
}
HarmonicSpaceProcessor::~HarmonicSpaceProcessor() { stopTimer(); }

void HarmonicSpaceProcessor::pushParameters() noexcept
{
    core.resonator.setParams (refs.resonator());
    core.resonator.setModulation (refs.modulation());
    core.reverb.setParams (refs.reverb());
    core.cloud.setParams (refs.cloud());
    core.setRouting (refs.routing());
    core.notes.setParams (refs.notePath());
    core.rhythm.setParams (refs.rhythm());
    core.fx.setParams (refs.fx());
    core.setMacros ({ (double) refs.get (hs::P::macro1), (double) refs.get (hs::P::macro2), (double) refs.get (hs::P::macro3), (double) refs.get (hs::P::macro4) });
    core.setBend (refs.on (hs::P::mpeOn), refs.get (hs::P::mpeRange), refs.bendRange->load());
}

void HarmonicSpaceProcessor::prepareToPlay (double sr, int maxBlock)
{
    pushParameters();
    core.prepare (sr);
    limiter.prepare (sr);
    work.setSize (4, jmax (maxBlock, 32), false, true, false);
    for (auto* s : { &inGain, &wetGain, &mix, &outGain }) s->reset (sr, 0.02);
    inGain.setCurrentAndTargetValue (Decibels::decibelsToGain ((double) refs.input->load()));
    wetGain.setCurrentAndTargetValue (Decibels::decibelsToGain ((double) refs.wet->load()));
    mix.setCurrentAndTargetValue (refs.mix->load());
    outGain.setCurrentAndTargetValue (Decibels::decibelsToGain ((double) refs.output->load()));
}

void HarmonicSpaceProcessor::reset() { core.reset(); limiter.reset(); }

bool HarmonicSpaceProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto i = l.getMainInputChannelSet(), o = l.getMainOutputChannelSet();
    const auto mono = AudioChannelSet::mono(), stereo = AudioChannelSet::stereo();
    return (i == mono && o == mono) || ((i == mono || i == stereo) && o == stereo);
}

void HarmonicSpaceProcessor::handle (const MidiMessage& m) noexcept
{
    const int ch = m.getChannel();
    if (ch < 1) return;
    if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (cc != 64 && cc < 120)                     // the pedal and channel mode messages keep their meaning
        {
            const int wanted = learning.exchange (-1);
            if (wanted >= 0)
            {
                for (auto& c : ccParam) if (c.load() == wanted) c = -1;
                ccParam[(size_t) cc] = wanted;
            }
            if (ccParam[(size_t) cc].load() >= 0)
            {
                ccValue[(size_t) cc] = (float) m.getControllerValue() / 127.0f;
                ccChanged[(size_t) cc] = true;
                return;
            }
        }
    }
    if (m.isNoteOn())                     { core.noteOn (ch, m.getNoteNumber(), m.getFloatVelocity()); midiCount.fetch_add (1, std::memory_order_relaxed); }
    else if (m.isNoteOff())               core.noteOff (ch, m.getNoteNumber());
    else if (m.isPitchWheel())            core.pitchBend (ch, (m.getPitchWheelValue() - 8192) / 8192.0);
    else if (m.isChannelPressure())       core.resonator.pressure (ch, m.getChannelPressureValue() / 127.0);
    else if (m.isAftertouch())            core.resonator.polyPressure (ch, m.getNoteNumber(), m.getAfterTouchValue() / 127.0);
    else if (m.isSustainPedalOn())        core.sustain (ch, true);
    else if (m.isSustainPedalOff())       core.sustain (ch, false);
    else if (m.isControllerOfType (1))    core.resonator.modWheel (m.getControllerValue() / 127.0);
    else if (m.isControllerOfType (74))   core.timbre (m.getControllerValue() / 127.0);
    else if (m.isAllNotesOff())           core.allNotesOff();
    else if (m.isAllSoundOff())           { core.allNotesOff(); core.clearTails(); }
}

template <typename T>
void HarmonicSpaceProcessor::run (AudioBuffer<T>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels();
    if (total == 0 || outs == 0) return;
    keyboard.processNextMidiBuffer (midi, 0, total, true);
    if (clearTail.exchange (false)) core.clearTails();

    pushParameters();
    hs::Transport transport;                          // 120 bpm if the host gives no tempo
    if (auto* head = getPlayHead())
        if (auto where = head->getPosition())
        {
            transport.bpm = jlimit (10.0, 999.0, where->getBpm().orFallback (120.0));
            const auto ppq = where->getPpqPosition();
            transport.playing = where->getIsPlaying() && ppq.hasValue();
            transport.ppq = ppq.orFallback (0.0);
        }
    core.setTransport (transport);
    inGain.setTargetValue (Decibels::decibelsToGain ((double) refs.input->load()));
    wetGain.setTargetValue (Decibels::decibelsToGain ((double) refs.wet->load(), -47.9));
    mix.setTargetValue (refs.mix->load());
    outGain.setTargetValue (Decibels::decibelsToGain ((double) refs.output->load()));

    auto event = midi.cbegin();
    const int chunk = work.getNumSamples();
    double pIn = 0, pOut = 0;
    for (int pos = 0; pos < total; pos += chunk)      // hosts may send more than they announced
    {
        const int n = jmin (chunk, total - pos);
        double *xl = work.getWritePointer (0), *xr = work.getWritePointer (1),
               *wl = work.getWritePointer (2), *wr = work.getWritePointer (3);
        const T* sl = ins > 0 ? buffer.getReadPointer (0) + pos : nullptr;
        const T* sr = ins > 1 ? buffer.getReadPointer (1) + pos : sl;
        for (int i = 0; i < n; ++i)
        {
            const double g = inGain.getNextValue();
            const double a = sl != nullptr ? (double) sl[i] * g : 0.0, b = sr != nullptr ? (double) sr[i] * g : 0.0;
            xl[i] = std::isfinite (a) ? a : 0.0;      // one bad sample must not poison the resonators
            xr[i] = std::isfinite (b) ? b : 0.0;
            pIn = jmax (pIn, std::abs (xl[i]), std::abs (xr[i]));
        }
        int done = 0;
        while (done < n)                              // sample-accurate notes
        {
            while (event != midi.cend() && (*event).samplePosition <= pos + done) { handle ((*event).getMessage()); ++event; }
            const int next = event != midi.cend() ? jmin (n, (*event).samplePosition - pos) : n;
            core.process (xl + done, xr + done, wl + done, wr + done, next - done);
            done = next;
        }
        for (int i = 0; i < n; ++i) { const double g = wetGain.getNextValue(); wl[i] *= g; wr[i] *= g; }
        limiter.process (wl, wr, n);

        T* ol = buffer.getWritePointer (0) + pos;
        T* orr = outs > 1 ? buffer.getWritePointer (1) + pos : nullptr;
        for (int i = 0; i < n; ++i)
        {
            // Dry stays full up to the middle, wet from the middle on.
            const double m = mix.getNextValue(), o = outGain.getNextValue();
            const double d = jmin (1.0, 2.0 - 2.0 * m) * o, w = jmin (1.0, 2.0 * m) * o;
            const double l = xl[i] * d + wl[i] * w, r = xr[i] * d + wr[i] * w;
            if (orr != nullptr) { ol[i] = (T) l; orr[i] = (T) r; }
            else                ol[i] = (T) (0.5 * (l + r));
            pOut = jmax (pOut, std::abs (l), std::abs (r));
        }
    }
    while (event != midi.cend()) { handle ((*event).getMessage()); ++event; }
    midi.clear();

    std::array<float, hs::kSpectrumBins> s;
    const auto routing = refs.routing();
    if (routing.resonatorOn) core.resonator.getSpectrum (s); else s.fill (0.0f);
    if (routing.reverbOn) core.reverb.addSpectrum (s);
    if (routing.cloudOn) core.cloud.addSpectrum (s);
    grains = routing.cloudOn ? core.cloud.numGrains() : 0;
    modes = routing.reverbOn ? core.reverb.numModes() : 0;
    for (size_t i = 0; i < s.size(); ++i) spectrum[i].store (s[i], std::memory_order_relaxed);
    held = core.resonator.numHeld(); tails = core.resonator.numTails(); partials = routing.resonatorOn ? core.resonator.numActivePartials() : 0;
    envelope = (float) core.resonator.envelope();
    morphPosition = (float) core.resonator.morphPosition();
    gateLevel = (float) core.rhythm.envelope();
    currentStep = core.rhythm.shownStep;
    const auto chord = core.notes.currentChord();
    chordRoot = chord.root; chordType = chord.type;
    for (int i = 0; i < hs::kNumLfos; ++i)
    {
        lfoPhase[(size_t) i] = (float) core.resonator.modulation().lfoPhase (i);
        lfoOutput[(size_t) i] = (float) core.resonator.modulation().lfoOutput (i);
    }
    peakIn = jmax ((float) pIn, peakIn.load() * 0.95f);
    peakOut = jmax ((float) pOut, peakOut.load() * 0.95f);
}

void HarmonicSpaceProcessor::setCurrentProgram (int i)
{
    const auto& all = hs::factoryPresets();
    if (i < 0 || i >= (int) all.size()) return;
    program = i;
    presets.loadFactory (i);
}

// ---- MIDI Learn, Random, locks ------------------------------------------------

int HarmonicSpaceProcessor::indexOf (const String& id) const
{
    if (auto* p = state.getParameter (id)) return p->getParameterIndex();
    return -1;
}
void HarmonicSpaceProcessor::startLearning (const String& id) { learning = isLearning (id) ? -1 : indexOf (id); }
bool HarmonicSpaceProcessor::isLearning (const String& id) const { const int i = indexOf (id); return i >= 0 && learning.load() == i; }
int HarmonicSpaceProcessor::midiControllerFor (const String& id) const
{
    const int wanted = indexOf (id);
    for (int c = 0; c < 128; ++c) if (wanted >= 0 && ccParam[(size_t) c].load() == wanted) return c;
    return -1;
}
void HarmonicSpaceProcessor::forgetMidi (const String& id)
{
    if (const int c = midiControllerFor (id); c >= 0) ccParam[(size_t) c] = -1;
}

void HarmonicSpaceProcessor::timerCallback()
{
    for (size_t c = 0; c < ccChanged.size(); ++c)
        if (ccChanged[c].exchange (false))
        {
            const int i = ccParam[c].load();
            if (isPositiveAndBelow (i, getParameters().size())) getParameters()[i]->setValueNotifyingHost (ccValue[c].load());
        }
}

void HarmonicSpaceProcessor::setLocked (const String& id, bool on)
{
    if (on) locks.addIfNotAlreadyThere (id); else locks.removeString (id);
}

void HarmonicSpaceProcessor::randomise (RandomGroup group, float amount)
{
    // Levels, switches of whole engines and controller settings are never touched.
    auto groupOf = [] (const String& id) -> int
    {
        auto any = [&id] (std::initializer_list<const char*> starts) { for (auto* s : starts) if (id.startsWith (s)) return true; return false; };
        if (id == "revOn" || id == "cloudOn" || id == "cloudFreeze" || id == "cloudLevel" || id == "revLevel" || id == "resLevel"
            || id == "morphOn" || id == "arpHold" || id == "gateHold" || id == "gateOn" || id == "arpOn" || id == "envAmount") return -1;
        if (any ({ "harmonics", "density", "odd", "even", "tilt", "spread", "shift", "inharm", "detune", "random", "morph", "iv" })) return (int) RandomGroup::harmonic;
        if (any ({ "decay", "release", "damping", "resonance", "attack", "bloom", "net", "sympathy", "glideTime" })) return (int) RandomGroup::resonance;
        if (any ({ "cloud", "grain" })) return (int) RandomGroup::spectral;
        if (any ({ "rev", "width", "dly", "cho" })) return (int) RandomGroup::spatial;
        if (any ({ "lfo", "motion", "env" }) || (id.startsWith ("mod") && id.endsWith ("Amt"))) return (int) RandomGroup::modulation;
        if (any ({ "st", "euclid", "gate", "arp", "ratio" })) return (int) RandomGroup::rhythm;
        return -1;
    };
    auto& rng = Random::getSystemRandom();
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (p))
        {
            const int g = groupOf (r->paramID);
            if (g < 0 || isLocked (r->paramID) || (group != RandomGroup::all && g != (int) group)) continue;
            const float now = r->getValue();
            float next = now + amount * (rng.nextFloat() - now);
            if (r->getNumSteps() <= 32)                 // switches and lists: a jump, but not every time
                next = rng.nextFloat() < 0.5f * amount ? r->convertTo0to1 (r->convertFrom0to1 (rng.nextFloat())) : now;
            r->setValueNotifyingHost (jlimit (0.0f, 1.0f, next));
        }
}
const String HarmonicSpaceProcessor::getProgramName (int i)
{
    const auto& all = hs::factoryPresets();
    return i >= 0 && i < (int) all.size() ? all[(size_t) i].name : "";
}

void HarmonicSpaceProcessor::getStateInformation (MemoryBlock& d)
{
    auto t = state.copyState();
    t.setProperty ("version", 1, nullptr);
    t.setProperty ("program", program.load(), nullptr);
    t.setProperty ("presetName", presets.currentName, nullptr);
    t.setProperty ("locks", locks.joinIntoString (" "), nullptr);
    StringArray midi;
    for (int c = 0; c < 128; ++c)
        if (auto* r = dynamic_cast<RangedAudioParameter*> (getParameters()[ccParam[(size_t) c].load()]))     // Array returns nullptr for -1
            midi.add (String (c) + ":" + r->paramID);
    t.setProperty ("midi", midi.joinIntoString (" "), nullptr);
    if (auto xml = t.createXml()) copyXmlToBinary (*xml, d);
}
void HarmonicSpaceProcessor::setStateInformation (const void* d, int n)
{
    if (auto xml = getXmlFromBinary (d, n); xml != nullptr && xml->hasTagName (state.state.getType()))
    {
        auto t = ValueTree::fromXml (*xml);
        program = jlimit (0, getNumPrograms() - 1, (int) t.getProperty ("program", 0));
        presets.currentName = t.getProperty ("presetName", getProgramName (program)).toString();
        locks = StringArray::fromTokens (t.getProperty ("locks", "").toString(), " ", "");
        locks.removeEmptyStrings();
        for (auto& c : ccParam) c = -1;
        for (auto& m : StringArray::fromTokens (t.getProperty ("midi", "").toString(), " ", ""))
        {
            const int c = m.upToFirstOccurrenceOf (":", false, false).getIntValue();
            if (m.containsChar (':') && isPositiveAndBelow (c, 128)) ccParam[(size_t) c] = indexOf (m.fromFirstOccurrenceOf (":", false, false));
        }
        state.replaceState (t);
    }
}
AudioProcessorEditor* HarmonicSpaceProcessor::createEditor() { return new HarmonicSpaceEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HarmonicSpaceProcessor(); }
