// Tests for harmony, arpeggiator, rhythm, modulation additions and master effects.
#include "../../Source/Core/HarmonicSpaceCore.h"
#include <cstdio>
#include <functional>
#include <random>
#include <set>
#include <string>
using namespace hs;
static int failures = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s  %-66s %.4g\n", ok ? "PASS" : "FAIL", what, v); if (! ok) ++failures; }
using Buf = std::vector<double>; struct Run { Buf l, r; };
static Buf noise (int n, double a) { std::mt19937 g (1); std::normal_distribution<double> d (0, a); Buf b ((size_t) n); for (auto& x : b) x = d (g); return b; }
static Buf sine (double fs, double sec, double f, double a = 0.2) { Buf b (size_t (fs * sec)); for (size_t i = 0; i < b.size(); ++i) b[i] = a * std::sin (2 * M_PI * f * double (i) / fs); return b; }
static Run render (HarmonicSpaceCore& h, const Buf& in, int block, const std::function<void (int)>& at = {})
{
    Run o { Buf (in.size()), Buf (in.size()) };
    for (int p = 0; p < (int) in.size(); p += block)
    {
        if (at) at (p);
        const int n = std::min (block, (int) in.size() - p);
        h.process (&in[(size_t) p], &in[(size_t) p], &o.l[(size_t) p], &o.r[(size_t) p], n);
    }
    return o;
}
static double rms (const Buf& b, double a, double e, double fs) { double s = 0; const auto x = size_t (a * fs), y = size_t (e * fs); for (size_t i = x; i < y; ++i) s += b[i] * b[i]; return std::sqrt (s / double (y - x)); }
static double peak (const Buf& b) { double m = 0; for (double x : b) { if (! std::isfinite (x)) return 1e99; m = std::max (m, std::abs (x)); } return m; }
static double mag (const Buf& b, double f, double fs, double at, double len)
{
    double c = 0, s = 0; const auto a = size_t (at * fs), n = size_t (len * fs);
    for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * M_PI * double (i) / double (n)); c += w * b[a + i] * std::cos (2 * M_PI * f * double (i) / fs); s += w * b[a + i] * std::sin (2 * M_PI * f * double (i) / fs); }
    return 4 * std::sqrt (c * c + s * s) / double (n);
}
// The notes that are sounding after everything the path has sent
struct Listener
{
    std::multiset<int> on; std::vector<int> started;
    void take (NotePath& p) { p.drain ([this] (const NoteEvent& e) { if (e.on) { on.insert (e.note); started.push_back (e.note); } else if (auto i = on.find (e.note); i != on.end()) on.erase (i); }); }
};
static ChordResult chordOf (std::initializer_list<int> notes)
{
    std::uint16_t m = 0; int low = 127; for (int n : notes) { m = (std::uint16_t) (m | (1u << (n % 12))); low = std::min (low, n); }
    return recogniseChord (m, low % 12);
}
static bool named (ChordResult c, int root, const char* name) { return c.root == root && c.type >= 0 && c.type < (int) kChords.size() && std::string (kChords[(size_t) c.type].name) == name; }

int main()
{
    const double fs = 48000, dt = 64 / fs;
    {   // chords and scales
        check (named (chordOf ({ 60, 64, 67 }), 0, "Major"), "C E G = C Major");
        check (named (chordOf ({ 64, 67, 72 }), 0, "Major"), "first inversion is still C Major");
        check (named (chordOf ({ 57, 60, 64, 67 }), 9, "Minor 7"), "A C E G = A Minor 7");
        check (named (chordOf ({ 60, 64, 67, 69 }), 0, "Major 6"), "C E G A = C Major 6 (the bass decides)");
        check (named (chordOf ({ 62, 65, 68 }), 2, "Diminished") && named (chordOf ({ 60, 64, 68 }), 0, "Augmented"), "diminished and augmented");
        check (named (chordOf ({ 60, 65, 67 }), 0, "Sus4") && named (chordOf ({ 60, 62, 67 }), 0, "Sus2"), "sus4 and sus2");
        check (chordOf ({ 60, 61, 62 }).type == kChordCluster, "three neighbours are a cluster");
        check (snapToScale (61, 0, 0) == 60 && snapToScale (66, 0, 0) == 65 && snapToScale (64, 0, 0) == 64, "snapping to C major");
    }
    {   // intervals, scale, release
        NotePath p; NotePathParams q; q.interval[1] = true; q.interval[3] = true; q.scaleOn = true; q.scaleRoot = 2; q.scale = 4; p.setParams (q);   // D dorian: fifth and third
        Listener s; p.noteOn (1, 62, 1); s.take (p); check (s.on == std::multiset<int> { 62, 65, 69 }, "D + third + fifth in D Dorian = D F A", (double) s.on.size());
        p.setParams (NotePathParams {}); p.noteOff (1, 62); s.take (p); check (s.on.empty(), "release ends the added notes even after a change of settings");
    }
    {   // two keys that share a produced note
        NotePath p; NotePathParams q; q.interval[0] = true; p.setParams (q); Listener s;
        p.noteOn (1, 48, 1); p.noteOn (1, 60, 1); p.noteOff (1, 48); s.take (p); check (s.on.count (60) == 1 && s.on.count (48) == 0, "a shared note stays until its last key is released");
        p.noteOff (1, 60); s.take (p); check (s.on.empty(), "nothing hangs afterwards");
    }
    {   // memory, pedal
        NotePath p; NotePathParams q; q.memory = true; p.setParams (q); Listener s;
        p.noteOn (1, 60, 1); p.noteOn (1, 64, 1); p.noteOff (1, 60); p.noteOff (1, 64); s.take (p); check (s.on.size() == 2, "Chord Memory holds the chord");
        p.noteOn (1, 50, 1); s.take (p); check (s.on == std::multiset<int> { 50 }, "a new key replaces it");
        p.noteOff (1, 50); p.setParams (NotePathParams {}); p.tick (dt, {}, 0); s.take (p); check (s.on.empty(), "switching Memory off releases it");
        p.sustain (1, true); p.noteOn (1, 60, 1); p.noteOff (1, 60); s.take (p); check (s.on.size() == 1, "the pedal holds"); p.sustain (1, false); s.take (p); check (s.on.empty(), "pedal up releases");
    }
    {   // arpeggiator
        NotePath p; NotePathParams q; q.arpOn = true; q.arpDivision = 0; q.arpRate = 10; q.arpOctaves = 2; p.setParams (q); p.tick (dt, {}, 0);
        for (int n : { 64, 60, 67 }) p.noteOn (1, n, 1);
        Listener s; int most = 0; for (double t = 0; t < 0.75; t += dt) { p.tick (dt, {}, 0); s.take (p); most = std::max (most, (int) s.on.size()); }
        check (s.started == std::vector<int> { 60, 64, 67, 72, 76, 79, 60, 64 }, "Arp Up over two octaves, 10 notes a second", (double) s.started.size()); check (most == 1, "one note at a time", most);
        for (int n : { 64, 60, 67 }) p.noteOff (1, n); p.tick (dt, {}, 0); s.take (p); check (s.on.empty(), "arp stops with the keys");
        q.arpMode = ArpMode::upDown; q.arpOctaves = 1; p.setParams (q); s.started.clear(); for (int n : { 60, 64, 67 }) p.noteOn (1, n, 1); for (double t = 0; t < 0.55; t += dt) { p.tick (dt, {}, 0); s.take (p); }
        check (s.started == std::vector<int> { 60, 64, 67, 64, 60, 64 }, "Arp Up/Down does not repeat the ends", (double) s.started.size());
    }
    {   // rhythm
        int hits = 0; for (int i = 0; i < 16; ++i) hits += euclid (i, 5, 16) ? 1 : 0; check (hits == 5, "Euclid 5 of 16 has five hits", hits);
        RhythmGate g; RhythmParams r; r.on = true; r.division = 0; r.rate = 4; r.attack = 0.001; r.release = 0.001; for (int i = 0; i < 16; ++i) r.step[(size_t) i].on = i % 2 == 0; g.setParams (r); g.reset();
        double on = 0, off = 0; int a = 0, b = 0; for (double t = 0; t < 4; t += dt) { g.tick (dt, {}, 0, 1); const double p = t * 4, f = p - std::floor (p); if (((int) p) % 2 == 0 && f > 0.1 && f < 0.45) { on += g.output[3]; ++a; } if (((int) p) % 2 == 1 && f > 0.1) { off += g.output[3]; ++b; } }
        check (on / a > 0.98 && off / b < 0.02, "gate opens and closes with the steps", off / b);
        r.on = false; g.setParams (r); for (int i = 0; i < 4000; ++i) g.tick (dt, {}, 0, 1); check (g.output[3] == 1 && g.output[0] == 1, "gate off = exactly one");
        r.on = true; r.trigger = GateTrigger::audio; r.threshold = 0.1; g.setParams (r); g.reset(); int moved = 0, last = -1; for (double t = 0; t < 2; t += dt) { g.tick (dt, {}, std::fmod (t, 0.5) < 0.05 ? 0.5 : 0.0, 1); if (g.shownStep != last) { ++moved; last = g.shownStep; } } check (moved == 4, "audio trigger: one step per attack", moved);
    }
    {   // gate through the core, click-free
        HarmonicSpaceCore h; RhythmParams r; r.on = true; r.division = 0; r.rate = 4; r.attack = r.release = 0.004; h.rhythm.setParams (r); ResonatorParams p; p.harmonics = 1; p.decay = 0.5; p.damping = 0; h.resonator.setParams (p); h.prepare (fs); h.noteOn (1, 69, 1);
        auto o = render (h, sine (fs, 4, 440), 480); double lo = 1e9, hi = 0, click = 0; for (double t = 2; t < 3.9; t += 0.01) { const double x = rms (o.l, t, t + 0.01, fs); lo = std::min (lo, x); hi = std::max (hi, x); } for (size_t i = 96000; i < o.l.size(); ++i) click = std::max (click, std::abs (o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]));
        check (hi / lo > 1000, "Volume gate closes completely (dB)", 20 * std::log10 (hi / lo)); check (click < 0.02 * peak (o.l), "gate edges are click-free", click / peak (o.l));
    }
    {   // morph and bloom
        ResonatorParams p; p.harmonics = 6; p.tilt = 0; p.decay = 20; p.damping = 0; p.width = 0; p.morphOn = true; p.morph = 1; Buf in (96000); in[10] = 1;
        HarmonicSpaceCore h; h.resonator.setParams (p); h.prepare (fs); h.noteOn (1, 57, 1); auto o = render (h, in, 480); const double b2 = 220 * std::exp2 (1.18);
        check (mag (o.l, b2, fs, 0.5, 1) > 50 * mag (o.l, 440, fs, 0.5, 1), "Morph B: the second partial has moved", mag (o.l, b2, fs, 0.5, 1) / mag (o.l, 440, fs, 0.5, 1));
        p = {}; p.harmonics = 8; p.decay = 60; p.damping = 0; p.bloom = 1; p.bloomTime = 2; HarmonicSpaceCore g; g.resonator.setParams (p); g.prepare (fs); g.noteOn (1, 45, 1); Buf hit (size_t (fs * 3)); auto n = noise (4800, 0.3); std::copy (n.begin(), n.end(), hit.begin()); o = render (g, hit, 480);
        check (rms (o.l, 2.2, 2.5, fs) > 4 * rms (o.l, 0.2, 0.3, fs), "Bloom: louder two seconds after the attack", rms (o.l, 2.2, 2.5, fs) / rms (o.l, 0.2, 0.3, fs));
    }
    {   // glide
        ResonatorParams p; p.harmonics = 1; p.decay = 3; p.damping = 0; p.glideTime = 1; HarmonicSpaceCore h; h.resonator.setParams (p); h.prepare (fs); h.noteOn (1, 57, 1); h.noteOff (1, 57); h.noteOn (1, 69, 1);
        Buf in (size_t (fs * 3)); in[24000] = 1; in[96000] = 1; auto o = render (h, in, 480); check (mag (o.l, 440, fs, 2.1, 0.8) > 30 * mag (o.l, 220, fs, 2.1, 0.8), "Glide arrives at the new note", mag (o.l, 440, fs, 2.1, 0.8));
    }
    {   // MPE
        ResonatorParams p; p.harmonics = 1; p.decay = 3; p.damping = 0; HarmonicSpaceCore h; h.resonator.setParams (p); h.setBend (true, 48, 2); h.prepare (fs); h.noteOn (2, 69, 1); h.pitchBend (2, 12.0 / 48); Buf in (96000); in[24000] = 1; auto o = render (h, in, 480);
        check (mag (o.l, 880, fs, 0.6, 1) > 50 * mag (o.l, 440, fs, 0.6, 1), "MPE: a quarter of the wheel = 12 semitones", mag (o.l, 880, fs, 0.6, 1));
    }
    auto effect = [&] (const FxParams& f, const Buf& in, bool dry = false)
    {
        MasterFx x; x.setParams (f); x.prepare (fs); ModMatrix m; Run o { in, in }; Buf zero (64);
        for (size_t i = 0; i + 64 <= in.size(); i += 64) { x.updateTick (dt, {}, m); x.process (&o.l[i], &o.r[i], dry ? &in[i] : zero.data(), dry ? &in[i] : zero.data(), 64); }
        return o;
    };
    {   // master effects
        auto in = noise (96000, 0.1); auto o = effect ({}, in); double d = 0; for (size_t i = 0; i < in.size(); ++i) d = std::max (d, std::abs (in[i] - o.l[i])); check (d == 0, "all effects off = bit for bit the same", d);
        FxParams f; f.lp = 1000; check (rms (effect (f, sine (fs, 1, 8000)).l, 0.5, 1, fs) < 0.03 * rms (sine (fs, 1, 8000), 0.5, 1, fs), "Low Pass 1 kHz removes 8 kHz");
        f = {}; f.eqGain = 12; const double g = 20 * std::log10 (rms (effect (f, sine (fs, 1, 1000)).l, 0.5, 1, fs) / rms (sine (fs, 1, 1000), 0.5, 1, fs)); check (std::abs (g - 12) < 0.2, "EQ +12 dB at its centre", g);
        for (int m = 1; m < (int) SatMode::count; ++m) { f = {}; f.sat = SatMode (m); f.drive = 24; const auto y = effect (f, sine (fs, 1, 200, 0.5)); double dc = 0; for (size_t i = 24000; i < y.l.size(); ++i) dc += y.l[i]; dc /= double (y.l.size() - 24000); check (peak (y.l) < 1.5 && std::abs (dc) < 0.01, "saturation: bounded, no DC", peak (y.l)); }
        f = {}; f.sat = SatMode::tube; f.drive = 12; { const auto y = effect (f, sine (fs, 1, 200, 0.5)); check (mag (y.l, 400, fs, 0.5, 0.4) > 0.01 * mag (y.l, 200, fs, 0.5, 0.4), "tube adds the second harmonic", mag (y.l, 400, fs, 0.5, 0.4)); }
        f = {}; f.delay = DelayMode::stereo; f.dlyTime = 0.25; f.dlyFeedback = 0.5; f.dlyMix = 1; f.dlyTone = 18000; Buf click (96000); auto burst = noise (480, 0.3); std::copy (burst.begin(), burst.end(), click.begin() + 24000);
        { const auto y = effect (f, click); check (rms (y.l, 0.75, 0.76, fs) > 0.05 && rms (y.l, 0.6, 0.7, fs) < 1e-6, "delay: the echo comes after 250 ms", rms (y.l, 0.75, 0.76, fs)); check (std::abs (rms (y.l, 1.0, 1.01, fs) / rms (y.l, 0.75, 0.76, fs) - 0.5) < 0.12, "feedback 50 % halves the next echo", rms (y.l, 1.0, 1.01, fs) / rms (y.l, 0.75, 0.76, fs)); }
        for (int m = 1; m < (int) DelayMode::count; ++m) { f.delay = DelayMode (m); f.dlyFeedback = 0.95; const auto y = effect (f, noise (480000, 0.2)); check (peak (y.l) < 20, "delay at 95 % feedback stays bounded", peak (y.l)); }
        for (int m = 1; m < (int) ChorusMode::count; ++m) { f = {}; f.chorus = ChorusMode (m); f.choDepth = f.choMix = 1; const auto y = effect (f, noise (96000, 0.1)); const double v = 20 * std::log10 (rms (y.l, 1, 2, fs) / 0.1); check (std::abs (v) < 7, "chorus keeps the level (dB)", v); }
        f = {}; f.duck = 1; check (rms (effect (f, sine (fs, 1, 200, 0.5), true).l, 0.5, 1, fs) < 0.1, "ducking lowers the wet signal while the input plays"); f = {}; f.kill = true; check (rms (effect (f, noise (96000, 0.1)).l, 1, 2, fs) < 1e-6, "Kill mutes");
    }
    {   // buffer size and abuse with everything on
        auto make = [&] (int block) { HarmonicSpaceCore h; NotePathParams n; n.arpOn = true; n.interval[1] = true; h.notes.setParams (n); RhythmParams r; r.on = true; r.mode = GateMode::hybrid; r.depth = { 0.5, 0.5, 0.5, 0.8 }; h.rhythm.setParams (r); FxParams f; f.sat = SatMode::tape; f.chorus = ChorusMode::ensemble; f.delay = DelayMode::multitap; h.fx.setParams (f); RoutingParams t; t.reverbOn = t.cloudOn = true; h.setRouting (t); h.prepare (fs); h.setTransport ({ 120, 0, true }); h.noteOn (1, 50, 1); h.noteOn (1, 57, 1); return render (h, noise (96000, 0.1), block); };
        auto a = make (32), b = make (777); double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, std::abs (a.l[i] - b.l[i])); check (d < 1e-9, "buffer 32 and 777 give the same result", d);
        HarmonicSpaceCore h; h.prepare (fs); std::mt19937 g (11); std::uniform_real_distribution<double> u (0, 1);
        auto o = render (h, noise (48000 * 60, 0.5), 128, [&] (int)
        {
            const int note = int (u (g) * 128), ch = 1 + int (u (g) * 3); if (u (g) < 0.3) h.noteOn (ch, note, float (u (g))); else if (u (g) < 0.6) h.noteOff (ch, note);
            if (u (g) < 0.02) h.sustain (ch, u (g) < 0.5);
            h.pitchBend (ch, 2 * u (g) - 1);
            if (u (g) < 0.04)
            {
                NotePathParams n; n.chordMode = u (g) < 0.5; n.memory = u (g) < 0.3; n.scaleOn = u (g) < 0.5; n.snapPlayed = u (g) < 0.5; n.voicing = Voicing (int (3 * u (g))); n.rootLevel = u (g); n.scaleRoot = int (12 * u (g)); n.scale = int (14 * u (g)); for (auto& i : n.interval) i = u (g) < 0.3; n.maxAdded = 1 + int (8 * u (g)); n.spread = u (g); n.arpOn = u (g) < 0.4; n.arpHold = u (g) < 0.3; n.arpMode = ArpMode (int (8 * u (g))); n.arpDivision = int (16 * u (g)); n.arpOctaves = 1 + int (4 * u (g)); n.arpGate = 0.05 + 0.95 * u (g); h.notes.setParams (n);
                RhythmParams r; r.on = u (g) < 0.7; r.mode = GateMode (int (4 * u (g))); r.trigger = GateTrigger (int (3 * u (g))); r.direction = GateDirection (int (4 * u (g))); r.division = int (16 * u (g)); r.steps = 1 + int (16 * u (g)); r.euclidHits = int (17 * u (g)); r.euclidRotate = int (16 * u (g)); for (auto& s : r.step) { s.ratchet = 1 + int (4 * u (g)); s.modA = 2 * u (g) - 1; s.level = u (g); } h.rhythm.setParams (r);
                FxParams f; f.hp = 20 + 4000 * u (g); f.lp = 100 + 19000 * u (g); f.lpResonance = u (g); f.eqGain = 36 * u (g) - 18; f.eqFreq = 40 + 15000 * u (g); f.eqQ = 0.2 + 11 * u (g); f.sat = SatMode (int (5 * u (g))); f.drive = 36 * u (g); f.chorus = ChorusMode (int (5 * u (g))); f.choRate = 8 * u (g); f.choDepth = u (g); f.delay = DelayMode (int (4 * u (g))); f.dlyTime = 0.005 + 2 * u (g); f.dlyFeedback = 0.95 * u (g); f.width = 2 * u (g); f.duck = u (g); h.fx.setParams (f);
                ResonatorParams p; p.morphOn = u (g) < 0.5; p.morph = 2 * u (g); p.morphRandom = u (g); p.bloom = u (g); p.bloomTime = 0.05 + 5 * u (g); p.glideTime = 2 * u (g); p.decay = 0.05 + 60 * u (g); h.resonator.setParams (p);
                RoutingParams t; t.route = Route (int (3 * u (g))); t.reverbOn = u (g) < 0.6; t.cloudOn = u (g) < 0.6; h.setRouting (t); h.setBend (u (g) < 0.5, 1 + 95 * u (g), 24 * u (g));
                ModParams m; for (auto& s : m.slot) s = { ModSource (int (double (ModSource::count) * u (g))), ModDest (int (double (ModDest::count) * u (g))), 2 * u (g) - 1, ModCurve (int (4 * u (g))) }; h.resonator.setModulation (m);
            }
        });
        check (peak (o.l) < 1e4 && peak (o.r) < 1e4, "60 s of random abuse stays finite (before the limiter)", peak (o.l));
        h.allNotesOff(); render (h, Buf (4800), 480); check (h.resonator.numHeld() == 0, "no hanging notes afterwards", h.resonator.numHeld());
    }
    std::printf ("%d failure(s)\n", failures); return failures != 0;
}
