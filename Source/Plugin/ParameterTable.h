// The parameters of the harmony, rhythm, arpeggiator and master modules, as one table.
// X (enumerator = saved ID, name, kind, min, max, default, unit, decimals, centre)
//   kind: f number, i whole number, p per cent, b switch, c choice (max = number of items)
// IDs are saved in projects: never rename or reuse one.
#pragma once

#define HS_TABLE(X) \
  X(morphOn, "Morph On", b, 0, 1, 0, "", 0, 0) \
  X(morph, "Morph A-B-C", f, 0, 2, 0, "", 2, 0) \
  X(morphAmount, "Morph Amount", p, 0, 1, 1, "%", 0, 0) \
  X(morphTime, "Morph Time", f, 0.005f, 20, 0.05f, "s", 2, 1) \
  X(morphCurve, "Morph Curve", p, -1, 1, 0, "%", 0, 0) \
  X(morphRandom, "Random Morph", p, 0, 1, 0, "%", 0, 0) \
  X(morphVelocity, "Velocity Morph", p, -1, 1, 0, "%", 0, 0) \
  X(bloom, "Bloom", p, 0, 1, 0, "%", 0, 0) \
  X(bloomTime, "Bloom Time", f, 0.05f, 30, 2, "s", 2, 2) \
  X(bloomCurve, "Bloom Curve", p, -1, 1, 0, "%", 0, 0) \
  X(bloomLow, "Bloom From", i, 1, 64, 1, "", 0, 0) \
  X(bloomHigh, "Bloom To", i, 1, 64, 64, "", 0, 0) \
  X(bloomDensity, "Bloom Density", p, 0, 1, 1, "%", 0, 0) \
  X(glideTime, "Glide Time", f, 0, 10, 0, "s", 2, 0.5f) \
  X(glideAmount, "Portamento Amount", p, 0, 1, 1, "%", 0, 0) \
  X(glideCurve, "Glide Curve", p, -1, 1, 0, "%", 0, 0) \
  X(glideLegato, "Glide Legato", b, 0, 1, 0, "", 0, 0) \
  X(mpeOn, "MPE", b, 0, 1, 0, "", 0, 0) \
  X(mpeRange, "MPE Bend Range", i, 1, 96, 48, "st", 0, 0) \
  X(chordMode, "Chord Intelligence", b, 0, 1, 0, "", 0, 0) \
  X(chordMemory, "Chord Memory", b, 0, 1, 0, "", 0, 0) \
  X(voicing, "Voicing", c, 0, 3, 0, "", 0, 0) \
  X(rootLevel, "Root Bass", p, 0, 1, 0, "%", 0, 0) \
  X(scaleOn, "Scale On", b, 0, 1, 0, "", 0, 0) \
  X(scaleSnap, "Snap Played Notes", b, 0, 1, 0, "", 0, 0) \
  X(scaleRoot, "Scale Root", c, 0, 12, 0, "", 0, 0) \
  X(scaleType, "Scale", c, 0, 14, 0, "", 0, 0) \
  X(ivOctave, "Add Octave", b, 0, 1, 0, "", 0, 0) \
  X(ivFifth, "Add Fifth", b, 0, 1, 0, "", 0, 0) \
  X(ivFourth, "Add Fourth", b, 0, 1, 0, "", 0, 0) \
  X(ivMajor3, "Add Major Third", b, 0, 1, 0, "", 0, 0) \
  X(ivMinor3, "Add Minor Third", b, 0, 1, 0, "", 0, 0) \
  X(ivMajor2, "Add Major Second", b, 0, 1, 0, "", 0, 0) \
  X(ivMinor2, "Add Minor Second", b, 0, 1, 0, "", 0, 0) \
  X(ivUserOn, "Add User Interval", b, 0, 1, 0, "", 0, 0) \
  X(ivUser, "User Interval", i, -24, 24, 9, "st", 0, 0) \
  X(ivAmount, "Interval Amount", p, 0, 1, 0.7f, "%", 0, 0) \
  X(ivBalance, "Interval Balance", p, -1, 1, 0, "%", 0, 0) \
  X(ivSpread, "Interval Spread", p, 0, 1, 0, "%", 0, 0) \
  X(ivVoices, "Interval Voices", i, 1, 8, 4, "", 0, 0) \
  X(arpOn, "Arp On", b, 0, 1, 0, "", 0, 0) \
  X(arpHold, "Arp Hold", b, 0, 1, 0, "", 0, 0) \
  X(arpRetrig, "Arp Retrigger", b, 0, 1, 1, "", 0, 0) \
  X(arpMode, "Arp Mode", c, 0, 8, 0, "", 0, 0) \
  X(arpSync, "Arp Sync", c, 0, 16, 11, "", 0, 0) \
  X(arpRate, "Arp Rate", f, 0.1f, 40, 8, "Hz", 2, 6) \
  X(arpGate, "Arp Gate", p, 0.05f, 1, 0.6f, "%", 0, 0) \
  X(arpSwing, "Arp Swing", p, 0, 1, 0, "%", 0, 0) \
  X(arpOctaves, "Arp Octaves", i, 1, 4, 1, "", 0, 0) \
  X(arpVelocity, "Arp Fixed Velocity", p, 0, 1, 0, "%", 0, 0) \
  X(gateOn, "Gate On", b, 0, 1, 0, "", 0, 0) \
  X(gateHold, "Gate Hold", b, 0, 1, 0, "", 0, 0) \
  X(gateMode, "Gate Mode", c, 0, 4, 0, "", 0, 0) \
  X(gateTrigger, "Gate Trigger", c, 0, 3, 0, "", 0, 0) \
  X(gateDirection, "Gate Direction", c, 0, 4, 0, "", 0, 0) \
  X(gateSync, "Gate Sync", c, 0, 16, 13, "", 0, 0) \
  X(gateRate, "Gate Rate", f, 0.1f, 50, 8, "Hz", 2, 6) \
  X(gateSteps, "Pattern Length", i, 1, 16, 16, "", 0, 0) \
  X(gateSwing, "Gate Swing", p, 0, 1, 0, "%", 0, 0) \
  X(gateAttack, "Gate Attack", f, 0.5f, 200, 2, "ms", 1, 10) \
  X(gateRelease, "Gate Release", f, 1, 1000, 30, "ms", 0, 60) \
  X(gateProb, "Gate Probability", p, 0, 1, 1, "%", 0, 0) \
  X(gateThreshold, "Audio Threshold", f, -60, 0, -26, "dB", 1, 0) \
  X(euclidHits, "Euclid Hits", i, 0, 16, 0, "", 0, 0) \
  X(euclidRotate, "Euclid Rotate", i, 0, 15, 0, "", 0, 0) \
  X(gateRes, "Gate Resonator", p, 0, 1, 0, "%", 0, 0) \
  X(gateRev, "Gate Reverb", p, 0, 1, 0, "%", 0, 0) \
  X(gateCloud, "Gate Cloud", p, 0, 1, 0, "%", 0, 0) \
  X(gateAll, "Gate All", p, 0, 1, 1, "%", 0, 0) \
  X(ratioRes, "Gate Speed Resonator", c, 0, 11, 5, "", 0, 0) \
  X(ratioRev, "Gate Speed Reverb", c, 0, 11, 5, "", 0, 0) \
  X(ratioCloud, "Gate Speed Cloud", c, 0, 11, 5, "", 0, 0) \
  X(env2A, "Env 2 Attack", f, 0.001f, 20, 0.01f, "s", 3, 0.5f) \
  X(env2D, "Env 2 Decay", f, 0.005f, 20, 0.5f, "s", 3, 0.5f) \
  X(env2S, "Env 2 Sustain", p, 0, 1, 0.5f, "%", 0, 0) \
  X(env2R, "Env 2 Release", f, 0.005f, 30, 0.5f, "s", 3, 1) \
  X(env3A, "Env 3 Attack", f, 0.001f, 20, 0.01f, "s", 3, 0.5f) \
  X(env3D, "Env 3 Decay", f, 0.005f, 20, 0.5f, "s", 3, 0.5f) \
  X(env3S, "Env 3 Sustain", p, 0, 1, 0.5f, "%", 0, 0) \
  X(env3R, "Env 3 Release", f, 0.005f, 30, 0.5f, "s", 3, 1) \
  X(macro1, "Macro 1", p, 0, 1, 0, "%", 0, 0) \
  X(macro2, "Macro 2", p, 0, 1, 0, "%", 0, 0) \
  X(macro3, "Macro 3", p, 0, 1, 0, "%", 0, 0) \
  X(macro4, "Macro 4", p, 0, 1, 0, "%", 0, 0) \
  X(fxHp, "High Pass", f, 20, 4000, 20, "Hz", 0, 200) \
  X(fxLp, "Low Pass", f, 100, 20000, 20000, "Hz", 0, 2500) \
  X(fxLpRes, "Low Pass Resonance", p, 0, 1, 0, "%", 0, 0) \
  X(fxEqFreq, "EQ Frequency", f, 40, 16000, 1000, "Hz", 0, 1000) \
  X(fxEqGain, "EQ Gain", f, -18, 18, 0, "dB", 1, 0) \
  X(fxEqQ, "EQ Q", f, 0.2f, 12, 1, "", 2, 1.5f) \
  X(fxTilt, "Master Tilt", f, -9, 9, 0, "dB", 1, 0) \
  X(satMode, "Saturation", c, 0, 5, 0, "", 0, 0) \
  X(satDrive, "Drive", f, 0, 36, 6, "dB", 1, 0) \
  X(satMix, "Saturation Mix", p, 0, 1, 1, "%", 0, 0) \
  X(choMode, "Chorus", c, 0, 5, 0, "", 0, 0) \
  X(choRate, "Chorus Rate", f, 0.01f, 8, 0.5f, "Hz", 2, 0.6f) \
  X(choDepth, "Chorus Depth", p, 0, 1, 0.5f, "%", 0, 0) \
  X(choMix, "Chorus Mix", p, 0, 1, 0.5f, "%", 0, 0) \
  X(dlyMode, "Delay", c, 0, 4, 0, "", 0, 0) \
  X(dlySync, "Delay Sync", c, 0, 16, 0, "", 0, 0) \
  X(dlyTime, "Delay Time", f, 5, 2000, 350, "ms", 0, 350) \
  X(dlyFeedback, "Delay Feedback", p, 0, 0.95f, 0.35f, "%", 0, 0) \
  X(dlyTone, "Delay Tone", f, 300, 18000, 6000, "Hz", 0, 3000) \
  X(dlyMix, "Delay Mix", p, 0, 1, 0.3f, "%", 0, 0) \
  X(fxDuck, "Ducking", p, 0, 1, 0, "%", 0, 0) \
  X(fxDuckRelease, "Duck Release", f, 20, 2000, 250, "ms", 0, 250) \
  X(fxWidth, "Master Width", p, 0, 2, 1, "%", 0, 0) \
  X(kill, "Kill", b, 0, 1, 0, "", 0, 0)

namespace hs
{
enum class P
{
#define X(id, name, kind, lo, hi, def, unit, dec, centre) id,
    HS_TABLE (X)
#undef X
    count
};
struct TableEntry { const char* id; const char* name; char kind; float lo, hi, def; const char* unit; int decimals; float centre; };
inline constexpr TableEntry kTable[] {
#define X(id, name, kind, lo, hi, def, unit, dec, centre) { #id, name, (#kind)[0], lo, hi, def, unit, dec, centre },
    HS_TABLE (X)
#undef X
};
// Lanes of the 16-step sequencer; parameter IDs are "st<step><lane>", e.g. st7Level.
inline constexpr const char* kLaneIds[] { "On", "Level", "Length", "Prob", "Ratchet", "Accent", "ModA", "ModB" };
inline constexpr const char* kLaneNames[] { "Gate", "Level", "Length", "Chance", "Ratchet", "Accent", "Mod A", "Mod B" };
constexpr int kLanes = 8;
}
