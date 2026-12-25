#include "Parameters.h"

namespace hs
{
using namespace juce;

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
    StringArray shapes, divisions, sources, dests;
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
        slot[(size_t) i] = { g (id + "Src"), g (id + "Dst"), g (id + "Amt") };
    }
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
        m.slot[i] = { (ModSource) roundToInt (slot[i].source->load()), (ModDest) roundToInt (slot[i].dest->load()), (double) slot[i].amount->load() };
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
        { "Init", {} },
        { "Piano Halo", { { "harmonics", 24 }, { "tilt", -6 }, { "inharm", 0.25f }, { "decay", 9 }, { "release", 6 },
                          { "damping", 0.45f }, { "resonance", 0.4f }, { "motion", 0.15f }, { "motionRate", 0.12f }, { "width", 0.8f }, { "mix", 0.45f } } },
        { "Hollow Reed", { { "harmonics", 21 }, { "even", 0.05f }, { "tilt", -3 }, { "decay", 1.2f }, { "release", 1 },
                           { "damping", 0.2f }, { "resonance", 0.35f }, { "motion", 0.25f }, { "motionRate", 3.5f }, { "width", 0.4f }, { "mix", 0.8f } } },
        { "Struck Metal", { { "harmonics", 40 }, { "density", 0.55f }, { "tilt", -2 }, { "spread", 0.7f }, { "shift", 0.37f }, { "inharm", 0.8f },
                            { "decay", 7 }, { "release", 7 }, { "damping", 0.35f }, { "resonance", 0.65f }, { "width", 1 }, { "mix", 0.7f } } },
        { "Slow Tide", { { "harmonics", 48 }, { "tilt", -4 }, { "detune", 9 }, { "random", 0.45f }, { "motion", 0.85f }, { "motionRate", 0.07f },
                         { "decay", 18 }, { "release", 14 }, { "damping", 0.3f }, { "resonance", 0.55f }, { "attack", 1.2f }, { "width", 1 }, { "mix", 0.85f } } },
        { "Barely There", { { "harmonics", 10 }, { "tilt", -7.5f }, { "decay", 2.5f }, { "release", 2 }, { "damping", 0.6f },
                            { "resonance", 0.25f }, { "width", 0.5f }, { "mix", 0.2f } } },
        // Modulated. lfoNSync / lfoNShape / modNSrc / modNDst are positions in the lists of ModMatrix.h.
        { "Breathing Pulse", { { "harmonics", 28 }, { "tilt", -4 }, { "decay", 10 }, { "release", 6 }, { "resonance", 0.5f }, { "width", 0.9f }, { "wet", -7 }, { "mix", 0.75f },
                               { "lfo1Sync", 8 }, { "lfo1Shape", 0 }, { "mod1Src", 1 }, { "mod1Dst", 0 }, { "mod1Amt", 0.85f },
                               { "lfo2Sync", 2 }, { "lfo2Shape", 1 }, { "mod2Src", 2 }, { "mod2Dst", 2 }, { "mod2Amt", 0.25f } } },
        { "Glass Pluck", { { "harmonics", 20 }, { "tilt", -3 }, { "inharm", 0.5f }, { "decay", 8 }, { "release", 8 }, { "damping", 0.2f }, { "resonance", 0.6f }, { "wet", 11 }, { "mix", 0.8f },
                           { "envA", 0.002f }, { "envD", 0.9f }, { "envS", 0.08f }, { "envR", 1.4f }, { "envAmount", 1 },
                           { "mod1Src", 5 }, { "mod1Dst", 2 }, { "mod1Amt", 0.35f } } },
        { "Restless Steps", { { "harmonics", 36 }, { "tilt", -3 }, { "decay", 6 }, { "release", 4 }, { "resonance", 0.55f }, { "width", 1 }, { "wet", -8 }, { "mix", 0.8f },
                              { "lfo1Sync", 11 }, { "lfo1Shape", 5 }, { "mod1Src", 1 }, { "mod1Dst", 2 }, { "mod1Amt", 0.6f },
                              { "lfo2Sync", 13 }, { "lfo2Shape", 4 }, { "mod2Src", 2 }, { "mod2Dst", 0 }, { "mod2Amt", 0.6f },
                              { "lfo3Rate", 0.15f }, { "lfo3Shape", 6 }, { "mod3Src", 3 }, { "mod3Dst", 6 }, { "mod3Amt", -0.6f } } },
        // Both engines
        { "Cathedral Strings", { { "wet", -12 }, { "harmonics", 30 }, { "tilt", -5 }, { "decay", 6 }, { "release", 5 }, { "motion", 0.3f }, { "width", 0.8f }, { "mix", 0.65f },
                                 { "revOn", 1 }, { "revMode", 3 }, { "route", 0 }, { "revDecay", 7 }, { "revPre", 45 }, { "sympathy", 0.25f }, { "resLevel", -6 } } },
        { "Tuned Room", { { "wet", -15 }, { "engineOn", 0 }, { "mix", 0.6f }, { "revOn", 1 }, { "revMode", 0 }, { "route", 1 }, { "revDecay", 0.8f }, { "revSize", 0.7f }, { "revPre", 4 },
                          { "sympathy", 0.8f }, { "netModes", 16 }, { "netDecay", 2.5f }, { "netLink", 0.35f }, { "revEarly", 0.8f } } },
        { "Open Strings", { { "wet", -11 }, { "engineOn", 0 }, { "mix", 0.65f }, { "revOn", 1 }, { "revMode", 1 }, { "route", 1 }, { "revDecay", 2.2f }, { "sympathy", 0.9f }, { "netModes", 20 },
                            { "netDecay", 9 }, { "netDamping", 0.35f }, { "netOverlap", 0.45f }, { "netLink", 0.6f }, { "revFeedback", 0.3f } } },
        { "Endless Bloom", { { "wet", -3 }, { "harmonics", 40 }, { "tilt", -5 }, { "random", 0.3f }, { "motion", 0.5f }, { "decay", 8 }, { "release", 6 }, { "attack", 0.6f }, { "width", 1 }, { "mix", 0.8f },
                             { "revOn", 1 }, { "revMode", 4 }, { "route", 2 }, { "sendIn", 0.15f }, { "sendRes", 0.8f }, { "revSize", 0.8f }, { "revModDepth", 0.5f }, { "sympathy", 0.4f },
                             { "resLevel", -8 }, { "lfo1Rate", 0.08f }, { "mod1Src", 1 }, { "mod1Dst", 23 }, { "mod1Amt", 0.3f } } },
        { "Feedback Garden", { { "wet", -11 }, { "harmonics", 18 }, { "density", 0.7f }, { "shift", 0.12f }, { "decay", 4 }, { "release", 4 }, { "mix", 0.75f },
                               { "revOn", 1 }, { "revMode", 2 }, { "route", 2 }, { "sendIn", 0.4f }, { "sendRes", 0.7f }, { "revDecay", 5 }, { "sympathy", 0.75f }, { "netDecay", 7 },
                               { "netOverlap", 0.6f }, { "revFeedback", 0.85f }, { "resLevel", -10 }, { "lfo1Rate", 0.11f }, { "lfo1Shape", 6 }, { "mod1Src", 1 }, { "mod1Dst", 24 }, { "mod1Amt", 0.4f } } },
        // Spectral Cloud
        { "Shimmer Veil", { { "wet", -12 }, { "harmonics", 24 }, { "tilt", -6 }, { "decay", 5 }, { "release", 5 }, { "mix", 0.65f }, { "resLevel", -10 }, { "revOn", 1 }, { "revMode", 2 }, { "revDecay", 6 }, { "sympathy", 0.2f }, { "revLevel", -5 },
                            { "cloudOn", 1 }, { "cloudBlur", 0.45f }, { "cloudHold", 2.5f }, { "cloudTexture", 6 }, { "cloudTexAmount", 0.7f }, { "cloudDrift", 0.3f } } },
        { "Ghost Choir", { { "wet", 7 }, { "engineOn", 0 }, { "mix", 0.7f }, { "cloudOn", 1 }, { "cloudFocus", 0.85f }, { "cloudBlur", 0.5f }, { "cloudHold", 3 }, { "cloudSmear", 0.25f },
                           { "cloudTexture", 4 }, { "cloudTexAmount", 0.9f }, { "cloudDrift", 0.4f } } },
        { "Broken Glass", { { "engineOn", 0 }, { "mix", 0.65f }, { "cloudOn", 1 }, { "cloudBlur", 0.1f }, { "cloudHold", 1.2f }, { "cloudTexture", 2 }, { "cloudTexAmount", 0.8f }, { "cloudDisperse", 0.5f },
                            { "grainMix", 0.85f }, { "grainSize", 60 }, { "grainDensity", 26 }, { "grainPosition", 0.35f }, { "grainPitch", 12 }, { "grainRandom", 0.7f }, { "grainSpread", 1 }, { "grainFeedback", 0.45f } } },
        { "Grain Weather", { { "mix", 0.75f }, { "harmonics", 28 }, { "decay", 5 }, { "release", 4 }, { "resLevel", -9 }, { "route", 2 }, { "cloudOn", 1 }, { "cloudIn", 0.5f }, { "cloudRes", 0.8f }, { "cloudSmear", 0.2f }, { "cloudRotate", 0.6f }, { "cloudRotRate", 0.13f },
                             { "grainMix", 0.7f }, { "grainSize", 220 }, { "grainDensity", 18 }, { "grainPosition", 0.8f }, { "grainPitch", -12 }, { "grainRandom", 0.8f }, { "grainFeedback", 0.35f },
                             { "lfo1Rate", 0.09f }, { "lfo1Shape", 6 }, { "mod1Src", 1 }, { "mod1Dst", 38 }, { "mod1Amt", 0.3f } } },
        { "Three Engines", { { "wet", -10 }, { "harmonics", 32 }, { "tilt", -5 }, { "motion", 0.4f }, { "decay", 7 }, { "release", 6 }, { "mix", 0.75f }, { "resLevel", -9 }, { "revOn", 1 }, { "revMode", 3 }, { "revDecay", 8 }, { "sympathy", 0.5f }, { "netLink", 0.3f }, { "revLevel", -5 },
                             { "cloudOn", 1 }, { "cloudBlur", 0.6f }, { "cloudFocus", 0.4f }, { "cloudTexture", 5 }, { "cloudTexAmount", 0.35f }, { "cloudRotate", 0.5f }, { "cloudRotRate", 0.07f }, { "cloudLevel", -3 } } }
    };
    return p;
}
}
