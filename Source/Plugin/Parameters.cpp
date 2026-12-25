#include "Parameters.h"

namespace hs
{
using namespace juce;

static StringArray choicesFor (const String& id)
{
    StringArray a;
    if (id == "voicing")            a = StringArray { "As played", "Open", "Wide" };
    else if (id == "scaleRoot")     a = StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    else if (id == "scaleType")     for (auto& s : kScales) a.add (s.name);
    else if (id == "arpMode")       a = StringArray { "Up", "Down", "Up/Down", "Random", "As played", "Chord", "Octave", "Custom (Mod A)" };
    else if (id == "gateMode")      a = StringArray { "Volume", "Harmonic", "Resonance", "Hybrid" };
    else if (id == "gateTrigger")   a = StringArray { "Clock", "Audio", "MIDI note" };
    else if (id == "gateDirection") a = StringArray { "Forward", "Reverse", "Ping-Pong", "Random" };
    else if (id.startsWith ("ratio")) for (auto& r : kGateRatios) a.add (r.name);
    else if (id == "satMode")       a = StringArray { "Saturation off", "Tape", "Tube", "Soft Clip", "Exciter" };
    else if (id == "choMode")       a = StringArray { "Chorus off", "Chorus", "Ensemble", "Dimension", "Micro Detune" };
    else if (id == "dlyMode")       a = StringArray { "Delay off", "Stereo", "Ping Pong", "Multitap" };
    else                            for (auto& d : kDivisions) a.add (d.name);      // arpSync, gateSync, dlySync
    return a;
}

AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    // Parameter IDs are saved in projects: never rename or reuse one.
    auto add = [&l] (const char* id, const char* name, float lo, float hi, float def, const char* unit,
                     int decimals, float centre = 0, float step = 0)
    {
        NormalisableRange<float> r (lo, hi, step);
        if (centre > 0) r.setSkewForCentre (centre);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction (
                [decimals] (float v, int) { return decimals == 0 ? String (roundToInt (v)) : String (v, decimals); })));
    };
    auto percent = [&l] (const char* id, const char* name, float lo, float hi, float def)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi), def,
            AudioParameterFloatAttributes().withLabel ("%")
                .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)); })
                .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100.0f; })));
    };
    auto toggle = [&l] (const char* id, const char* name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    add ("harmonics", "Harmonics", 1, 64, 32, "", 0, 0, 1);
    percent ("density", "Density", 0, 1, 1);
    percent ("odd", "Odd Level", 0, 1, 1);
    percent ("even", "Even Level", 0, 1, 1);
    add ("tilt", "Spectral Tilt", -12, 6, -4.5f, "dB/oct", 1);
    percent ("spread", "Spread", -1, 1, 0);
    percent ("shift", "Shift", -1, 1, 0);
    percent ("inharm", "Inharmonicity", 0, 1, 0);
    add ("detune", "Detune", 0, 100, 0, "ct", 1, 20);
    percent ("random", "Random Deviation", 0, 1, 0);
    percent ("motion", "Harmonic Motion", 0, 1, 0);
    add ("motionRate", "Motion Rate", 0.01f, 10, 0.2f, "Hz", 2, 0.5f);
    add ("decay", "Decay", 0.05f, 60, 4, "s", 2, 4);
    add ("release", "Tail Release", 0.05f, 60, 3, "s", 2, 4);
    percent ("damping", "Damping", 0, 1, 0.3f);
    percent ("resonance", "Resonance", 0, 1, 0.5f);
    add ("excitation", "Excitation", -24, 24, 0, "dB", 1);
    add ("attack", "Input Attack", 0.001f, 5, 0.01f, "s", 3, 0.2f);
    percent ("width", "Stereo Width", 0, 1, 0.7f);
    percent ("velocity", "Velocity", 0, 1, 0.7f);
    add ("bendRange", "Bend Range", 0, 24, 2, "st", 0, 0, 1);
    add ("maxTails", "Tail Memory", 0, 32, 24, "voices", 0, 0, 1);
    toggle ("freeze", "Freeze", false);
    toggle ("engineOn", "Resonator On", true);
    add ("input", "Input Gain", -24, 24, 0, "dB", 1);
    add ("wet", "Wet Level", -48, 24, 0, "dB", 1, -6);
    percent ("mix", "Dry/Wet", 0, 1, 0.6f);
    add ("output", "Output Gain", -24, 24, 0, "dB", 1);

    add ("envA", "Env Attack", 0.001f, 20, 0.01f, "s", 3, 0.5f);
    add ("envD", "Env Decay", 0.005f, 20, 0.5f, "s", 3, 0.5f);
    percent ("envS", "Env Sustain", 0, 1, 0.7f);
    add ("envR", "Env Release", 0.005f, 30, 1, "s", 3, 1);
    percent ("envAmount", "Env Amount", 0, 1, 0);

    auto choice = [&l] (const String& id, const String& name, const StringArray& items, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    StringArray shapes, divisions, sources, dests, curves;
    for (auto* n : kCurveNames) curves.add (n);
    for (auto* n : kShapeNames) shapes.add (n);
    for (auto& d : kDivisions) divisions.add (d.name);
    for (auto* n : kSourceNames) sources.add (n);
    for (auto* n : kDestNames) dests.add (n);
    for (int i = 1; i <= kNumLfos; ++i)
    {
        const String id = "lfo" + String (i), name = "LFO " + String (i) + " ";
        add ((id + "Rate").toRawUTF8(), (name + "Rate").toRawUTF8(), 0.01f, 30, 1, "Hz", 2, 1);
        choice (id + "Sync", name + "Sync", divisions, 0);
        choice (id + "Shape", name + "Shape", shapes, 0);
        toggle ((id + "Retrig").toRawUTF8(), (name + "Retrigger").toRawUTF8(), false);
    }
    for (int i = 1; i <= kNumModSlots; ++i)
    {
        const String id = "mod" + String (i), name = "Mod " + String (i) + " ";
        choice (id + "Src", name + "Source", sources, 0);
        choice (id + "Dst", name + "Destination", dests, 0);
        percent ((id + "Amt").toRawUTF8(), (name + "Amount").toRawUTF8(), -1, 1, 0);
        choice (id + "Crv", name + "Curve", curves, 0);
    }

    StringArray spaces, routes;
    for (auto* n : kSpaceNames) spaces.add (n);
    for (auto* n : kRouteNames) routes.add (n);
    toggle ("revOn", "Reverb On", false);             // off, so projects from 0.1 and 0.2 sound the same
    choice ("revMode", "Space Mode", spaces, 2);
    percent ("revSize", "Space Size", 0, 1, 0.5f);
    add ("revDecay", "Space Decay", 0.2f, 60, 3, "s", 2, 4);
    add ("revPre", "Pre-delay", 0, 250, 20, "ms", 0, 50);
    percent ("revDiffusion", "Diffusion", 0, 1, 0.7f);
    percent ("revDamping", "Space Damping", 0, 1, 0.4f);
    percent ("revEarly", "Early Reflections", 0, 1, 0.5f);
    percent ("revLate", "Late Reverb", 0, 1, 1);
    percent ("revModDepth", "Space Mod Depth", 0, 1, 0.3f);
    add ("revModRate", "Space Mod Rate", 0.01f, 10, 0.5f, "Hz", 2, 0.5f);
    percent ("revWidth", "Space Width", 0, 1, 1);
    percent ("sympathy", "Sympathy", 0, 1, 0.5f);
    add ("netModes", "Modes per Note", 1, 32, 12, "", 0, 0, 1);
    add ("netDecay", "Network Decay", 0.05f, 60, 4, "s", 2, 4);
    percent ("netDamping", "Network Damping", 0, 1, 0.3f);
    percent ("netOverlap", "Overlap", 0, 1, 0.1f);
    percent ("netLink", "Link", 0, 1, 0);
    percent ("revFeedback", "Feedback", 0, 1, 0);
    choice ("route", "Routing", routes, 0);
    percent ("sendIn", "Send Input", 0, 1, 0.5f);
    percent ("sendRes", "Send Resonator", 0, 1, 1);
    add ("resLevel", "Resonator Level", -60, 12, 0, "dB", 1, -9);
    add ("revLevel", "Reverb Level", -60, 12, 0, "dB", 1, -9);

    StringArray textures;
    for (auto* n : kTextureNames) textures.add (n);
    toggle ("cloudOn", "Cloud On", false);
    toggle ("cloudFreeze", "Spectral Freeze", false);
    percent ("cloudMorph", "Freeze Morph", 0, 1, 1);
    percent ("cloudFeed", "Freeze Feed", 0, 1, 0);
    percent ("cloudBlur", "Blur", 0, 1, 0.2f);
    add ("cloudHold", "Hold", 0, 20, 0, "s", 2, 2);
    percent ("cloudSmear", "Smear", 0, 1, 0);
    add ("cloudShift", "Spectral Shift", -1000, 1000, 0, "Hz", 0);
    add ("cloudPitch", "Spectral Pitch", -24, 24, 0, "st", 1);
    percent ("cloudFocus", "Focus", 0, 1, 0);
    percent ("cloudDrift", "Drift", 0, 1, 0);
    percent ("cloudDisperse", "Disperse", 0, 1, 0);
    percent ("cloudRotate", "Rotate", 0, 1, 0);
    add ("cloudRotRate", "Rotate Rate", 0.01f, 10, 0.2f, "Hz", 2, 0.5f);
    choice ("cloudTexture", "Texture", textures, 0);
    percent ("cloudTexAmount", "Texture Amount", 0, 1, 0.5f);
    percent ("grainMix", "Grain Mix", 0, 1, 0);
    add ("grainSize", "Grain Size", 10, 500, 120, "ms", 0, 100);
    add ("grainDensity", "Grain Density", 1, 100, 20, "/s", 1, 20);
    add ("grainPosition", "Grain Position", 0, 3, 0.1f, "s", 2, 0.5f);
    add ("grainPitch", "Grain Pitch", -24, 24, 0, "st", 1);
    percent ("grainRandom", "Grain Random", 0, 1, 0.3f);
    percent ("grainSpread", "Grain Spread", 0, 1, 0.7f);
    percent ("grainFeedback", "Grain Feedback", 0, 1, 0);
    percent ("cloudIn", "Input to Cloud", 0, 1, 0);
    percent ("cloudRes", "Resonator to Cloud", 0, 1, 0.5f);
    percent ("cloudRev", "Reverb to Cloud", 0, 1, 0.5f);
    add ("cloudLevel", "Cloud Level", -60, 12, 0, "dB", 1, -9);

    for (auto& t : kTable)
    {
        if (t.kind == 'b')      toggle (t.id, t.name, t.def > 0.5f);
        else if (t.kind == 'p') percent (t.id, t.name, t.lo, t.hi, t.def);
        else if (t.kind == 'c') choice (t.id, t.name, choicesFor (t.id), roundToInt (t.def));
        else                    add (t.id, t.name, t.lo, t.hi, t.def, t.unit, t.decimals, t.centre, t.kind == 'i' ? 1.0f : 0.0f);
    }
    for (int s = 1; s <= kSteps; ++s)
        for (int lane = 0; lane < kLanes; ++lane)
        {
            const String id = "st" + String (s) + kLaneIds[lane], name = "Step " + String (s) + " " + kLaneNames[lane];
            if (lane == 0 || lane == 5) toggle (id.toRawUTF8(), name.toRawUTF8(), lane == 0);
            else if (lane == 4)         add (id.toRawUTF8(), name.toRawUTF8(), 1, 4, 1, "", 0, 0, 1);
            else if (lane >= 6)         percent (id.toRawUTF8(), name.toRawUTF8(), -1, 1, 0);
            else                        percent (id.toRawUTF8(), name.toRawUTF8(), lane == 2 ? 0.05f : 0.0f, 1, lane == 2 ? 0.5f : 1.0f);
        }
    return l;
}

ParamRefs::ParamRefs (AudioProcessorValueTreeState& s)
{
    auto g = [&s] (const String& id) { auto* p = s.getRawParameterValue (id); jassert (p != nullptr); return p; };
    harmonics = g ("harmonics"); density = g ("density"); odd = g ("odd"); even = g ("even"); tilt = g ("tilt");
    spread = g ("spread"); shift = g ("shift"); inharm = g ("inharm"); detune = g ("detune"); random = g ("random");
    motion = g ("motion"); motionRate = g ("motionRate"); decay = g ("decay"); release = g ("release");
    damping = g ("damping"); resonance = g ("resonance"); excitation = g ("excitation"); attack = g ("attack");
    width = g ("width"); velocity = g ("velocity"); bendRange = g ("bendRange"); maxTails = g ("maxTails");
    freeze = g ("freeze"); engineOn = g ("engineOn"); input = g ("input"); wet = g ("wet"); mix = g ("mix"); output = g ("output");
    envA = g ("envA"); envD = g ("envD"); envS = g ("envS"); envR = g ("envR"); envAmount = g ("envAmount");
    revOn = g ("revOn"); revMode = g ("revMode"); revSize = g ("revSize"); revDecay = g ("revDecay"); revPre = g ("revPre");
    revDiffusion = g ("revDiffusion"); revDamping = g ("revDamping"); revEarly = g ("revEarly"); revLate = g ("revLate");
    revModDepth = g ("revModDepth"); revModRate = g ("revModRate"); revWidth = g ("revWidth"); sympathy = g ("sympathy");
    netModes = g ("netModes"); netDecay = g ("netDecay"); netDamping = g ("netDamping"); netOverlap = g ("netOverlap");
    netLink = g ("netLink"); revFeedback = g ("revFeedback"); route = g ("route"); sendIn = g ("sendIn"); sendRes = g ("sendRes");
    resLevel = g ("resLevel"); revLevel = g ("revLevel");
    cloudOn = g ("cloudOn"); cloudFreeze = g ("cloudFreeze"); cloudMorph = g ("cloudMorph"); cloudFeed = g ("cloudFeed");
    cloudBlur = g ("cloudBlur"); cloudHold = g ("cloudHold"); cloudSmear = g ("cloudSmear"); cloudShift = g ("cloudShift");
    cloudPitch = g ("cloudPitch"); cloudFocus = g ("cloudFocus"); cloudDrift = g ("cloudDrift"); cloudDisperse = g ("cloudDisperse");
    cloudRotate = g ("cloudRotate"); cloudRotRate = g ("cloudRotRate"); cloudTexture = g ("cloudTexture"); cloudTexAmount = g ("cloudTexAmount");
    grainMix = g ("grainMix"); grainSize = g ("grainSize"); grainDensity = g ("grainDensity"); grainPosition = g ("grainPosition");
    grainPitch = g ("grainPitch"); grainRandom = g ("grainRandom"); grainSpread = g ("grainSpread"); grainFeedback = g ("grainFeedback");
    cloudIn = g ("cloudIn"); cloudRes = g ("cloudRes"); cloudRev = g ("cloudRev"); cloudLevel = g ("cloudLevel");

    for (int i = 0; i < kNumLfos; ++i)
    {
        const String id = "lfo" + String (i + 1);
        lfo[(size_t) i] = { g (id + "Rate"), g (id + "Sync"), g (id + "Shape"), g (id + "Retrig") };
    }
    for (int i = 0; i < kNumModSlots; ++i)
    {
        const String id = "mod" + String (i + 1);
        slot[(size_t) i] = { g (id + "Src"), g (id + "Dst"), g (id + "Amt"), g (id + "Crv") };
    }
    for (size_t i = 0; i < table.size(); ++i) table[i] = g (kTable[i].id);
    for (int i = 0; i < kSteps; ++i)
        for (int lane = 0; lane < kLanes; ++lane)
            steps[(size_t) i][(size_t) lane] = g ("st" + String (i + 1) + kLaneIds[lane]);
}

ResonatorParams ParamRefs::resonator() const noexcept
{
    auto v = [] (std::atomic<float>* p) { return (double) p->load (std::memory_order_relaxed); };
    ResonatorParams r;
    r.harmonics = v (harmonics); r.density = v (density); r.odd = v (odd); r.even = v (even); r.tilt = v (tilt);
    r.spread = v (spread); r.shift = v (shift); r.inharm = v (inharm); r.detune = v (detune); r.randomDev = v (random);
    r.motion = v (motion); r.motionRate = v (motionRate); r.decay = v (decay); r.release = v (release);
    r.damping = v (damping); r.resonance = v (resonance); r.excitation = v (excitation); r.attack = v (attack);
    r.width = v (width); r.velocityAmt = v (velocity); r.bendRange = v (bendRange);
    r.envAttack = v (envA); r.envDecay = v (envD); r.envSustain = v (envS); r.envRelease = v (envR); r.envAmount = v (envAmount);
    r.morphOn = on (P::morphOn); r.morph = get (P::morph); r.morphAmount = get (P::morphAmount); r.morphTime = get (P::morphTime);
    r.morphCurve = get (P::morphCurve); r.morphRandom = get (P::morphRandom); r.morphVelocity = get (P::morphVelocity);
    r.bloom = get (P::bloom); r.bloomTime = get (P::bloomTime); r.bloomCurve = get (P::bloomCurve);
    r.bloomLow = get (P::bloomLow); r.bloomHigh = get (P::bloomHigh); r.bloomDensity = get (P::bloomDensity);
    r.glideTime = get (P::glideTime); r.glideAmount = get (P::glideAmount); r.glideCurve = get (P::glideCurve); r.glideLegato = on (P::glideLegato);
    r.maxTails = roundToInt (v (maxTails)); r.freeze = v (freeze) > 0.5;
    return r;
}

ModParams ParamRefs::modulation() const noexcept
{
    ModParams m;
    for (size_t i = 0; i < lfo.size(); ++i)
        m.lfo[i] = { (double) lfo[i].rate->load(), roundToInt (lfo[i].sync->load()),
                     (LfoShape) roundToInt (lfo[i].shape->load()), lfo[i].retrig->load() > 0.5f };
    for (size_t i = 0; i < slot.size(); ++i)
        m.slot[i] = { (ModSource) roundToInt (slot[i].source->load()), (ModDest) roundToInt (slot[i].dest->load()), (double) slot[i].amount->load(), (ModCurve) roundToInt (slot[i].curve->load()) };
    m.envelope[0] = { (double) get (P::env2A), (double) get (P::env2D), (double) get (P::env2S), (double) get (P::env2R) };
    m.envelope[1] = { (double) get (P::env3A), (double) get (P::env3D), (double) get (P::env3S), (double) get (P::env3R) };
    return m;
}

ReverbParams ParamRefs::reverb() const noexcept
{
    auto v = [] (std::atomic<float>* p) { return (double) p->load (std::memory_order_relaxed); };
    ReverbParams r;
    r.mode = (SpaceMode) roundToInt (v (revMode)); r.size = v (revSize); r.decay = v (revDecay); r.preDelay = v (revPre) * 0.001;
    r.diffusion = v (revDiffusion); r.damping = v (revDamping); r.early = v (revEarly); r.late = v (revLate);
    r.modDepth = v (revModDepth); r.modRate = v (revModRate); r.width = v (revWidth); r.sympathy = v (sympathy);
    r.modes = v (netModes); r.netDecay = v (netDecay); r.netDamping = v (netDamping); r.overlap = v (netOverlap);
    r.link = v (netLink); r.feedback = v (revFeedback); r.bendRange = v (bendRange); r.freeze = v (freeze) > 0.5;
    return r;
}

NotePathParams ParamRefs::notePath() const noexcept
{
    NotePathParams n;
    n.chordMode = on (P::chordMode); n.memory = on (P::chordMemory); n.scaleOn = on (P::scaleOn); n.snapPlayed = on (P::scaleSnap);
    n.voicing = (Voicing) whole (P::voicing); n.rootLevel = get (P::rootLevel);
    n.scaleRoot = whole (P::scaleRoot); n.scale = whole (P::scaleType);
    n.interval = { on (P::ivOctave), on (P::ivFifth), on (P::ivFourth), on (P::ivMajor3), on (P::ivMinor3), on (P::ivMajor2), on (P::ivMinor2), on (P::ivUserOn) };
    n.userInterval = whole (P::ivUser); n.amount = get (P::ivAmount); n.balance = get (P::ivBalance); n.spread = get (P::ivSpread); n.maxAdded = whole (P::ivVoices);
    n.arpOn = on (P::arpOn); n.arpHold = on (P::arpHold); n.arpRetrigger = on (P::arpRetrig); n.arpMode = (ArpMode) whole (P::arpMode);
    n.arpDivision = whole (P::arpSync); n.arpRate = get (P::arpRate); n.arpGate = get (P::arpGate); n.arpSwing = get (P::arpSwing);
    n.arpOctaves = whole (P::arpOctaves); n.arpFixedVelocity = get (P::arpVelocity);
    return n;
}

RhythmParams ParamRefs::rhythm() const noexcept
{
    RhythmParams r;
    r.on = on (P::gateOn); r.hold = on (P::gateHold); r.mode = (GateMode) whole (P::gateMode); r.trigger = (GateTrigger) whole (P::gateTrigger);
    r.direction = (GateDirection) whole (P::gateDirection); r.division = whole (P::gateSync); r.rate = get (P::gateRate);
    r.steps = whole (P::gateSteps); r.swing = get (P::gateSwing); r.attack = get (P::gateAttack) * 0.001; r.release = get (P::gateRelease) * 0.001;
    r.probability = get (P::gateProb); r.threshold = Decibels::decibelsToGain ((double) get (P::gateThreshold));
    r.euclidHits = whole (P::euclidHits); r.euclidRotate = whole (P::euclidRotate);
    r.depth = { (double) get (P::gateRes), (double) get (P::gateRev), (double) get (P::gateCloud), (double) get (P::gateAll) };
    auto speed = [this] (P p) { return kGateRatios[(size_t) whole (p)].value; };
    r.ratio = { speed (P::ratioRes), speed (P::ratioRev), speed (P::ratioCloud), 1.0 };
    for (size_t s = 0; s < steps.size(); ++s)
    {
        auto v = [this, s] (int lane) { return (double) steps[s][(size_t) lane]->load (std::memory_order_relaxed); };
        auto& t = r.step[s];
        t.on = v (0) > 0.5; t.level = v (1); t.length = v (2); t.probability = v (3);
        t.ratchet = roundToInt (v (4)); t.accent = v (5) > 0.5; t.modA = v (6); t.modB = v (7);
    }
    return r;
}

FxParams ParamRefs::fx() const noexcept
{
    FxParams f;
    f.hp = get (P::fxHp); f.lp = get (P::fxLp); f.lpResonance = get (P::fxLpRes);
    f.eqFreq = get (P::fxEqFreq); f.eqGain = get (P::fxEqGain); f.eqQ = get (P::fxEqQ); f.tilt = get (P::fxTilt);
    f.sat = (SatMode) whole (P::satMode); f.drive = get (P::satDrive); f.satMix = get (P::satMix);
    f.chorus = (ChorusMode) whole (P::choMode); f.choRate = get (P::choRate); f.choDepth = get (P::choDepth); f.choMix = get (P::choMix);
    f.delay = (DelayMode) whole (P::dlyMode); f.dlyDivision = whole (P::dlySync); f.dlyTime = get (P::dlyTime) * 0.001;
    f.dlyFeedback = get (P::dlyFeedback); f.dlyTone = get (P::dlyTone); f.dlyMix = get (P::dlyMix);
    f.duck = get (P::fxDuck); f.duckRelease = get (P::fxDuckRelease) * 0.001; f.width = get (P::fxWidth); f.kill = on (P::kill);
    return f;
}

CloudParams ParamRefs::cloud() const noexcept
{
    auto v = [] (std::atomic<float>* p) { return (double) p->load (std::memory_order_relaxed); };
    CloudParams c;
    c.freeze = v (cloudFreeze) > 0.5 || v (freeze) > 0.5;
    c.morph = v (cloudMorph); c.feed = v (cloudFeed); c.blur = v (cloudBlur); c.hold = v (cloudHold); c.smear = v (cloudSmear);
    c.shift = v (cloudShift); c.pitch = v (cloudPitch); c.focus = v (cloudFocus); c.drift = v (cloudDrift); c.disperse = v (cloudDisperse);
    c.rotate = v (cloudRotate); c.rotRate = v (cloudRotRate); c.texture = (Texture) roundToInt (v (cloudTexture)); c.texAmount = v (cloudTexAmount);
    c.grainMix = v (grainMix); c.grainSize = v (grainSize) * 0.001; c.density = v (grainDensity); c.position = v (grainPosition);
    c.grainPitch = v (grainPitch); c.random = v (grainRandom); c.spread = v (grainSpread); c.feedback = v (grainFeedback);
    c.bendRange = v (bendRange);
    return c;
}

RoutingParams ParamRefs::routing() const noexcept
{
    RoutingParams r;
    r.route = (Route) roundToInt (route->load()); r.inToReverb = sendIn->load(); r.resToReverb = sendRes->load();
    r.inToCloud = cloudIn->load(); r.resToCloud = cloudRes->load(); r.revToCloud = cloudRev->load();
    r.cloudLevel = Decibels::decibelsToGain ((double) cloudLevel->load(), -59.9);
    r.cloudOn = cloudOn->load() > 0.5f;
    r.resonatorLevel = Decibels::decibelsToGain ((double) resLevel->load(), -59.9);
    r.reverbLevel = Decibels::decibelsToGain ((double) revLevel->load(), -59.9);
    r.resonatorOn = engineOn->load() > 0.5f; r.reverbOn = revOn->load() > 0.5f;
    return r;
}

// Anything a preset does not mention goes to its default value.
const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> p {
        { "Init", "Init", {} },
        { "Piano Halo", "Piano", { { "harmonics", 24 }, { "tilt", -6 }, { "inharm", 0.25f }, { "decay", 9 }, { "release", 6 },
                          { "damping", 0.45f }, { "resonance", 0.4f }, { "motion", 0.15f }, { "motionRate", 0.12f }, { "width", 0.8f }, { "mix", 0.45f } } },
        { "Hollow Reed", "Experimental", { { "harmonics", 21 }, { "even", 0.05f }, { "tilt", -3 }, { "decay", 1.2f }, { "release", 1 },
                           { "damping", 0.2f }, { "resonance", 0.35f }, { "motion", 0.25f }, { "motionRate", 3.5f }, { "width", 0.4f }, { "mix", 0.8f } } },
        { "Struck Metal", "Percussion", { { "harmonics", 40 }, { "density", 0.55f }, { "tilt", -2 }, { "spread", 0.7f }, { "shift", 0.37f }, { "inharm", 0.8f },
                            { "decay", 7 }, { "release", 7 }, { "damping", 0.35f }, { "resonance", 0.65f }, { "width", 1 }, { "mix", 0.7f } } },
        { "Slow Tide", "Ambient", { { "harmonics", 48 }, { "tilt", -4 }, { "detune", 9 }, { "random", 0.45f }, { "motion", 0.85f }, { "motionRate", 0.07f },
                         { "decay", 18 }, { "release", 14 }, { "damping", 0.3f }, { "resonance", 0.55f }, { "attack", 1.2f }, { "width", 1 }, { "mix", 0.85f } } },
        { "Barely There", "Subtle", { { "harmonics", 10 }, { "tilt", -7.5f }, { "decay", 2.5f }, { "release", 2 }, { "damping", 0.6f },
                            { "resonance", 0.25f }, { "width", 0.5f }, { "mix", 0.2f } } },
        // Modulated. lfoNSync / lfoNShape / modNSrc / modNDst are positions in the lists of ModMatrix.h.
        { "Breathing Pulse", "Rhythm", { { "harmonics", 28 }, { "tilt", -4 }, { "decay", 10 }, { "release", 6 }, { "resonance", 0.5f }, { "width", 0.9f }, { "wet", -7 }, { "mix", 0.75f },
                               { "lfo1Sync", 8 }, { "lfo1Shape", 0 }, { "mod1Src", 1 }, { "mod1Dst", 0 }, { "mod1Amt", 0.85f },
                               { "lfo2Sync", 2 }, { "lfo2Shape", 1 }, { "mod2Src", 2 }, { "mod2Dst", 2 }, { "mod2Amt", 0.25f } } },
        { "Glass Pluck", "Percussion", { { "harmonics", 20 }, { "tilt", -3 }, { "inharm", 0.5f }, { "decay", 8 }, { "release", 8 }, { "damping", 0.2f }, { "resonance", 0.6f }, { "wet", 11 }, { "mix", 0.8f },
                           { "envA", 0.002f }, { "envD", 0.9f }, { "envS", 0.08f }, { "envR", 1.4f }, { "envAmount", 1 },
                           { "mod1Src", 5 }, { "mod1Dst", 2 }, { "mod1Amt", 0.35f } } },
        { "Restless Steps", "Rhythm", { { "harmonics", 36 }, { "tilt", -3 }, { "decay", 6 }, { "release", 4 }, { "resonance", 0.55f }, { "width", 1 }, { "wet", -8 }, { "mix", 0.8f },
                              { "lfo1Sync", 11 }, { "lfo1Shape", 5 }, { "mod1Src", 1 }, { "mod1Dst", 2 }, { "mod1Amt", 0.6f },
                              { "lfo2Sync", 13 }, { "lfo2Shape", 4 }, { "mod2Src", 2 }, { "mod2Dst", 0 }, { "mod2Amt", 0.6f },
                              { "lfo3Rate", 0.15f }, { "lfo3Shape", 6 }, { "mod3Src", 3 }, { "mod3Dst", 6 }, { "mod3Amt", -0.6f } } },
        // Both engines
        { "Cathedral Strings", "Strings", { { "wet", -12 }, { "harmonics", 30 }, { "tilt", -5 }, { "decay", 6 }, { "release", 5 }, { "motion", 0.3f }, { "width", 0.8f }, { "mix", 0.65f },
                                 { "revOn", 1 }, { "revMode", 3 }, { "route", 0 }, { "revDecay", 7 }, { "revPre", 45 }, { "sympathy", 0.25f }, { "resLevel", -6 } } },
        { "Tuned Room", "Subtle", { { "wet", -15 }, { "engineOn", 0 }, { "mix", 0.6f }, { "revOn", 1 }, { "revMode", 0 }, { "route", 1 }, { "revDecay", 0.8f }, { "revSize", 0.7f }, { "revPre", 4 },
                          { "sympathy", 0.8f }, { "netModes", 16 }, { "netDecay", 2.5f }, { "netLink", 0.35f }, { "revEarly", 0.8f } } },
        { "Open Strings", "Strings", { { "wet", -11 }, { "engineOn", 0 }, { "mix", 0.65f }, { "revOn", 1 }, { "revMode", 1 }, { "route", 1 }, { "revDecay", 2.2f }, { "sympathy", 0.9f }, { "netModes", 20 },
                            { "netDecay", 9 }, { "netDamping", 0.35f }, { "netOverlap", 0.45f }, { "netLink", 0.6f }, { "revFeedback", 0.3f } } },
        { "Endless Bloom", "Ambient", { { "wet", -3 }, { "harmonics", 40 }, { "tilt", -5 }, { "random", 0.3f }, { "motion", 0.5f }, { "decay", 8 }, { "release", 6 }, { "attack", 0.6f }, { "width", 1 }, { "mix", 0.8f },
                             { "revOn", 1 }, { "revMode", 4 }, { "route", 2 }, { "sendIn", 0.15f }, { "sendRes", 0.8f }, { "revSize", 0.8f }, { "revModDepth", 0.5f }, { "sympathy", 0.4f },
                             { "resLevel", -8 }, { "lfo1Rate", 0.08f }, { "mod1Src", 1 }, { "mod1Dst", 23 }, { "mod1Amt", 0.3f } } },
        { "Feedback Garden", "Experimental", { { "wet", -11 }, { "harmonics", 18 }, { "density", 0.7f }, { "shift", 0.12f }, { "decay", 4 }, { "release", 4 }, { "mix", 0.75f },
                               { "revOn", 1 }, { "revMode", 2 }, { "route", 2 }, { "sendIn", 0.4f }, { "sendRes", 0.7f }, { "revDecay", 5 }, { "sympathy", 0.75f }, { "netDecay", 7 },
                               { "netOverlap", 0.6f }, { "revFeedback", 0.85f }, { "resLevel", -10 }, { "lfo1Rate", 0.11f }, { "lfo1Shape", 6 }, { "mod1Src", 1 }, { "mod1Dst", 24 }, { "mod1Amt", 0.4f } } },
        // Spectral Cloud
        { "Shimmer Veil", "Ambient", { { "wet", -12 }, { "harmonics", 24 }, { "tilt", -6 }, { "decay", 5 }, { "release", 5 }, { "mix", 0.65f }, { "resLevel", -10 }, { "revOn", 1 }, { "revMode", 2 }, { "revDecay", 6 }, { "sympathy", 0.2f }, { "revLevel", -5 },
                            { "cloudOn", 1 }, { "cloudBlur", 0.45f }, { "cloudHold", 2.5f }, { "cloudTexture", 6 }, { "cloudTexAmount", 0.7f }, { "cloudDrift", 0.3f } } },
        { "Ghost Choir", "Vocal", { { "wet", 7 }, { "engineOn", 0 }, { "mix", 0.7f }, { "cloudOn", 1 }, { "cloudFocus", 0.85f }, { "cloudBlur", 0.5f }, { "cloudHold", 3 }, { "cloudSmear", 0.25f },
                           { "cloudTexture", 4 }, { "cloudTexAmount", 0.9f }, { "cloudDrift", 0.4f } } },
        { "Broken Glass", "Experimental", { { "engineOn", 0 }, { "mix", 0.65f }, { "cloudOn", 1 }, { "cloudBlur", 0.1f }, { "cloudHold", 1.2f }, { "cloudTexture", 2 }, { "cloudTexAmount", 0.8f }, { "cloudDisperse", 0.5f },
                            { "grainMix", 0.85f }, { "grainSize", 60 }, { "grainDensity", 26 }, { "grainPosition", 0.35f }, { "grainPitch", 12 }, { "grainRandom", 0.7f }, { "grainSpread", 1 }, { "grainFeedback", 0.45f } } },
        { "Grain Weather", "Ambient", { { "mix", 0.75f }, { "harmonics", 28 }, { "decay", 5 }, { "release", 4 }, { "resLevel", -9 }, { "route", 2 }, { "cloudOn", 1 }, { "cloudIn", 0.5f }, { "cloudRes", 0.8f }, { "cloudSmear", 0.2f }, { "cloudRotate", 0.6f }, { "cloudRotRate", 0.13f },
                             { "grainMix", 0.7f }, { "grainSize", 220 }, { "grainDensity", 18 }, { "grainPosition", 0.8f }, { "grainPitch", -12 }, { "grainRandom", 0.8f }, { "grainFeedback", 0.35f },
                             { "lfo1Rate", 0.09f }, { "lfo1Shape", 6 }, { "mod1Src", 1 }, { "mod1Dst", 38 }, { "mod1Amt", 0.3f } } },
        { "Three Engines", "Cinematic", { { "wet", -10 }, { "harmonics", 32 }, { "tilt", -5 }, { "motion", 0.4f }, { "decay", 7 }, { "release", 6 }, { "mix", 0.75f }, { "resLevel", -9 }, { "revOn", 1 }, { "revMode", 3 }, { "revDecay", 8 }, { "sympathy", 0.5f }, { "netLink", 0.3f }, { "revLevel", -5 },
                             { "cloudOn", 1 }, { "cloudBlur", 0.6f }, { "cloudFocus", 0.4f }, { "cloudTexture", 5 }, { "cloudTexAmount", 0.35f }, { "cloudRotate", 0.5f }, { "cloudRotRate", 0.07f }, { "cloudLevel", -3 } } },
        // Harmony, rhythm and master effects (levels set by calculation, not yet heard)
        { "Swelling Fifths", "Cinematic", { { "wet", -4 }, { "harmonics", 40 }, { "tilt", -5 }, { "decay", 14 }, { "release", 9 }, { "mix", 0.8f }, { "width", 1 }, { "bloom", 0.9f }, { "bloomTime", 4.5f }, { "bloomLow", 4 }, { "ivFifth", 1 }, { "ivOctave", 1 }, { "ivAmount", 0.55f }, { "revOn", 1 }, { "revMode", 3 }, { "revDecay", 7 }, { "sympathy", 0.2f }, { "resLevel", -4 }, { "revLevel", -4 } } },
        { "Morph Journey", "Experimental", { { "wet", -3 }, { "harmonics", 36 }, { "tilt", -4.5f }, { "decay", 9 }, { "release", 7 }, { "mix", 0.8f }, { "width", 0.9f }, { "morphOn", 1 }, { "morph", 0.9f }, { "morphTime", 6 }, { "morphRandom", 0.35f }, { "lfo1Rate", 0.05f }, { "lfo1Shape", 1 }, { "mod1Src", 1 }, { "mod1Dst", 40 }, { "mod1Amt", 0.45f } } },
        { "Memory Chapel", "Ambient", { { "wet", -8 }, { "harmonics", 26 }, { "tilt", -6 }, { "decay", 12 }, { "release", 10 }, { "mix", 0.75f }, { "chordMode", 1 }, { "chordMemory", 1 }, { "voicing", 1 }, { "rootLevel", 0.6f }, { "revOn", 1 }, { "revMode", 3 }, { "revDecay", 10 }, { "sympathy", 0.4f }, { "resLevel", -6 }, { "fxDuck", 0.35f } } },
        { "Dorian Halo", "Piano", { { "wet", -3 }, { "harmonics", 18 }, { "tilt", -6.5f }, { "decay", 7 }, { "release", 5 }, { "mix", 0.5f }, { "scaleOn", 1 }, { "scaleRoot", 2 }, { "scaleType", 4 }, { "ivMajor3", 1 }, { "ivFifth", 1 }, { "ivAmount", 0.5f }, { "choMode", 3 }, { "choMix", 0.4f } } },
        { "Trance Window", "Rhythm", { { "wet", -4 }, { "harmonics", 40 }, { "tilt", -3 }, { "decay", 10 }, { "release", 6 }, { "mix", 0.85f }, { "width", 1 }, { "gateOn", 1 }, { "gateSync", 13 }, { "gateRelease", 45 }, { "st3On", 0 }, { "st6On", 0 }, { "st8On", 0 }, { "st11On", 0 }, { "st14On", 0 }, { "st1Accent", 1 }, { "st9Accent", 1 }, { "st16Ratchet", 2 }, { "dlyMode", 2 }, { "dlySync", 10 }, { "dlyMix", 0.25f } } },
        { "Three Against Four", "Rhythm", { { "wet", -8 }, { "harmonics", 30 }, { "decay", 8 }, { "release", 6 }, { "mix", 0.8f }, { "resLevel", -3 }, { "revOn", 1 }, { "revMode", 2 }, { "revDecay", 5 }, { "sympathy", 0.4f }, { "revLevel", -2 }, { "gateOn", 1 }, { "gateAll", 0 }, { "gateRes", 0.9f }, { "gateRev", 0.8f }, { "ratioRev", 4 }, { "gateSync", 11 }, { "gateRelease", 120 }, { "euclidHits", 5 }, { "gateSteps", 8 } } },
        { "Harmonic Stutter", "Rhythm", { { "wet", -3 }, { "harmonics", 48 }, { "tilt", -2.5f }, { "decay", 9 }, { "release", 6 }, { "mix", 0.8f }, { "gateOn", 1 }, { "gateMode", 1 }, { "gateRes", 0.95f }, { "gateAll", 0 }, { "gateSync", 13 }, { "euclidHits", 7 }, { "gateRelease", 70 }, { "gateSwing", 0.2f } } },
        { "Hidden Arp", "Rhythm", { { "wet", -2 }, { "harmonics", 24 }, { "tilt", -4 }, { "decay", 5 }, { "release", 2.5f }, { "mix", 0.75f }, { "arpOn", 1 }, { "arpMode", 2 }, { "arpSync", 13 }, { "arpOctaves", 2 }, { "arpGate", 0.45f }, { "dlyMode", 1 }, { "dlySync", 7 }, { "dlyMix", 0.3f } } },
        { "Gliding Choir", "Vocal", { { "wet", -6 }, { "harmonics", 30 }, { "tilt", -5 }, { "decay", 6 }, { "release", 4 }, { "mix", 0.7f }, { "resLevel", -12 }, { "glideTime", 0.6f }, { "glideCurve", 0.3f }, { "cloudOn", 1 }, { "cloudBlur", 0.35f }, { "cloudTexture", 4 }, { "cloudTexAmount", 0.8f }, { "choMode", 2 }, { "choMix", 0.45f } } },
        { "Warm Tape Bed", "Subtle", { { "wet", -5 }, { "harmonics", 14 }, { "tilt", -7 }, { "decay", 5 }, { "release", 4 }, { "mix", 0.35f }, { "satMode", 1 }, { "satDrive", 9 }, { "fxLp", 6500 }, { "fxDuck", 0.3f }, { "width", 0.8f } } },
        { "Four Macros", "Cinematic", { { "wet", -7 }, { "harmonics", 32 }, { "decay", 7 }, { "release", 6 }, { "mix", 0.75f }, { "morphOn", 1 }, { "revOn", 1 }, { "revMode", 2 }, { "revDecay", 4 }, { "sympathy", 0.3f }, { "resLevel", -4 }, { "revLevel", -3 }, { "choMode", 2 }, { "choMix", 0 },
                                         { "mod1Src", 16 }, { "mod1Dst", 40 }, { "mod1Amt", 0.8f }, { "mod2Src", 17 }, { "mod2Dst", 22 }, { "mod2Amt", 0.5f }, { "mod3Src", 18 }, { "mod3Dst", 6 }, { "mod3Amt", -0.7f }, { "mod4Src", 19 }, { "mod4Dst", 51 }, { "mod4Amt", 0.6f } } }
    };
    return p;
}
}
