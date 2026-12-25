#include "PluginProcessor.h"
#include "GUI/PluginEditor.h"
using namespace juce;

HarmonicSpaceProcessor::HarmonicSpaceProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "HARMONIC_SPACE", hs::createLayout()), refs (state) {}

void HarmonicSpaceProcessor::pushParameters() noexcept
{
    core.resonator.setParams (refs.resonator());
    core.resonator.setModulation (refs.modulation());
    core.reverb.setParams (refs.reverb());
    core.cloud.setParams (refs.cloud());
    core.setRouting (refs.routing());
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
    if (m.isNoteOn())                     { core.noteOn (ch, m.getNoteNumber(), m.getFloatVelocity()); midiCount.fetch_add (1, std::memory_order_relaxed); }
    else if (m.isNoteOff())               core.noteOff (ch, m.getNoteNumber());
    else if (m.isPitchWheel())            core.pitchBend (ch, (m.getPitchWheelValue() - 8192) / 8192.0);
    else if (m.isChannelPressure())       core.resonator.pressure (ch, m.getChannelPressureValue() / 127.0);
    else if (m.isAftertouch())            core.resonator.polyPressure (ch, m.getNoteNumber(), m.getAfterTouchValue() / 127.0);
    else if (m.isSustainPedalOn())        core.sustain (ch, true);
    else if (m.isSustainPedalOff())       core.sustain (ch, false);
    else if (m.isControllerOfType (1))    core.resonator.modWheel (m.getControllerValue() / 127.0);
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
    core.resonator.setTransport (transport);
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
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (p))
        {
            float v = r->getDefaultValue();
            for (auto& [id, value] : all[(size_t) i].values)
                if (r->paramID == id) v = r->convertTo0to1 (value);
            r->setValueNotifyingHost (v);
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
    t.setProperty ("program", program, nullptr);
    if (auto xml = t.createXml()) copyXmlToBinary (*xml, d);
}
void HarmonicSpaceProcessor::setStateInformation (const void* d, int n)
{
    if (auto xml = getXmlFromBinary (d, n); xml != nullptr && xml->hasTagName (state.state.getType()))
    {
        auto t = ValueTree::fromXml (*xml);
        program = jlimit (0, getNumPrograms() - 1, (int) t.getProperty ("program", 0));
        state.replaceState (t);
    }
}
AudioProcessorEditor* HarmonicSpaceProcessor::createEditor() { return new HarmonicSpaceEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HarmonicSpaceProcessor(); }
