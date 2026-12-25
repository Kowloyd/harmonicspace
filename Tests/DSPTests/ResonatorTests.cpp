// Tests for the JUCE-free DSP core. Exit code 0 = everything passed.
#include "../../Source/Engines/HarmonicResonator/HarmonicResonator.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>
using namespace hs;
static int failures = 0;
static void check (bool ok, const char* what, double value = 0)
{
    std::printf ("%s  %-62s %.4g\n", ok ? "PASS" : "FAIL", what, value);
    if (! ok) ++failures;
}
using Buf = std::vector<double>;
struct Run { Buf l, r; };
static Buf noise (int n, double a = 0.1)
{
    std::mt19937 g (1); std::normal_distribution<double> d (0, a);
    Buf b ((size_t) n); for (auto& x : b) x = d (g); return b;
}
static Run render (HarmonicResonator& h, const Buf& in, int block, const std::function<void (int)>& at = {})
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
static double rms (const Buf& b, size_t a, size_t e) { double s = 0; for (size_t i = a; i < e; ++i) s += b[i] * b[i]; return std::sqrt (s / double (e - a)); }
static double peak (const Buf& b) { double m = 0; for (double x : b) { if (! std::isfinite (x)) return 1e99; m = std::max (m, std::abs (x)); } return m; }
static double mag (const Buf& b, double f, double fs, size_t a, size_t len) // Hann-windowed single DFT bin
{
    double c = 0, s = 0;
    for (size_t i = 0; i < len; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * M_PI * double (i) / double (len));
        c += w * b[a + i] * std::cos (2 * M_PI * f * double (i) / fs); s += w * b[a + i] * std::sin (2 * M_PI * f * double (i) / fs);
    }
    return 4 * std::sqrt (c * c + s * s) / double (len);
}
static double t60of (const Buf& b, double fs, double a, double e)
{
    const double w = 0.1; auto r = [&] (double t) { return 20 * std::log10 (rms (b, size_t (t * fs), size_t ((t + w) * fs))); };
    return -60.0 * (e - a) / (r (e) - r (a));
}

int main()
{
    const double fs = 48000;
    {   // it is an effect, not a synthesizer
        HarmonicResonator h; h.prepare (fs); h.noteOn (1, 60, 1);
        check (peak (render (h, Buf (48000), 512).l) == 0, "note + silent input = exact silence");
        HarmonicResonator g; g.prepare (fs);
        check (peak (render (g, noise (48000), 512).l) == 0, "input without a note = no resonance");
    }
    {   // frequencies follow n*f0
        ResonatorParams p; p.harmonics = 8; p.tilt = 0; p.decay = 8; p.damping = 0;
        HarmonicResonator h; h.setParams (p); h.prepare (fs); h.noteOn (1, 57, 1);
        Buf in (96000); in[0] = 1; auto o = render (h, in, 512);
        double worst = 1e9;
        for (int n = 1; n <= 8; ++n)
            worst = std::min (worst, mag (o.l, 220.0 * n, fs, 0, 96000) / (1e-12 + mag (o.l, 220.0 * n + 110, fs, 0, 96000)));
        check (worst > 300, "partials sit on n x f0 (peak / between-peak ratio)", worst);
        check (mag (o.l, 220 * 9, fs, 0, 96000) < 1e-3 * mag (o.l, 220 * 2, fs, 0, 96000), "Harmonics = 8 really stops at the 8th");
    }
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {   // decay is right at every sample rate
        ResonatorParams p; p.harmonics = 1; p.decay = 2; p.damping = 0;
        HarmonicResonator h; h.setParams (p); h.prepare (sr); h.noteOn (1, 69, 1);
        Buf in (size_t (2 * sr)); in[10] = 1; const double t = t60of (render (h, in, 256).l, sr, 0.2, 1.4);
        check (std::abs (t - 2) < 0.03, "T60 = 2 s", t);
    }
    {   // level independent of sample rate
        double lev[2]; int i = 0;
        for (double sr : { 48000.0, 192000.0 })
        {
            HarmonicResonator h; h.prepare (sr); h.noteOn (1, 57, 1);
            Buf in (size_t (3 * sr)); for (size_t k = 0; k < in.size(); ++k) in[k] = 0.1 * std::sin (2 * M_PI * 440 * double (k) / sr);
            lev[i++] = rms (render (h, in, 512).l, size_t (2 * sr), size_t (3 * sr));
        }
        const double d = 20 * std::log10 (lev[1] / lev[0]); check (std::abs (d) < 0.2, "same level at 48 and 192 kHz (dB)", d);
    }
    {   // buffer size must not change the sound
        auto in = noise (96000); ResonatorParams p; p.motion = 0.7; p.randomDev = 0.5;
        HarmonicResonator a, b; a.setParams (p); b.setParams (p); a.prepare (fs); b.prepare (fs);
        a.noteOn (1, 50, 0.8f); b.noteOn (1, 50, 0.8f);
        auto x = render (a, in, 32), y = render (b, in, 777); double d = 0;
        for (size_t i = 0; i < x.l.size(); ++i) d = std::max (d, std::abs (x.l[i] - y.l[i]));
        check (d < 1e-12, "buffer 32 and buffer 777 give the same result", d);
    }
    {   // tail continues after note off, then the voice frees itself
        ResonatorParams p; p.harmonics = 1; p.release = 1; p.damping = 0; HarmonicResonator h; h.setParams (p); h.prepare (fs); h.noteOn (1, 60, 1);
        auto in = noise (48000 * 5); for (size_t i = 48000; i < in.size(); ++i) in[i] = 0;
        auto o = render (h, in, 480, [&] (int q) { if (q == 48000) h.noteOff (1, 60); });
        double jump = 0, normal = 0;
        for (size_t i = 40000; i < 47990; ++i) normal = std::max (normal, std::abs (o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]));
        for (size_t i = 47990; i < 50000; ++i) jump = std::max (jump, std::abs (o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]));
        check (jump < 1.5 * normal, "no click at note off (vs. normal signal)", jump / normal);
        const double t = t60of (o.l, fs, 1.1, 1.9); check (std::abs (t - 1) < 0.03, "released tail uses Release = 1 s", t);
        check (h.numHeld() + h.numTails() == 0, "finished tail frees its voice");
    }
    {   // new input must not excite a released note
        HarmonicResonator h; h.prepare (fs); h.noteOn (1, 60, 1); h.noteOff (1, 60);
        check (peak (render (h, noise (48000), 512).l) < 1e-9, "released note no longer listens to the input");
    }
    {   // sustain pedal
        HarmonicResonator h; h.prepare (fs); h.sustain (1, true); h.noteOn (1, 60, 1); h.noteOff (1, 60);
        check (h.numHeld() == 1, "pedal keeps the note"); h.sustain (1, false); check (h.numHeld() == 0, "pedal up releases it");
    }
    {   // pitch bend
        ResonatorParams p; p.harmonics = 1; p.decay = 6; HarmonicResonator h; h.setParams (p); h.prepare (fs); h.noteOn (1, 69, 1); h.pitchBend (1, 1.0);
        Buf in (96000); in[20000] = 1; auto o = render (h, in, 512); const double up = 440 * std::exp2 (2.0 / 12);
        const double q = mag (o.l, up, fs, 30000, 48000) / mag (o.l, 440, fs, 30000, 48000); check (q > 100, "bend +1 = two semitones up", q);
    }
    {   // freeze
        ResonatorParams p; p.decay = 0.5; HarmonicResonator h; h.setParams (p); h.prepare (fs); h.noteOn (1, 48, 1);
        auto o = render (h, noise (48000 * 20), 512, [&] (int q) { if (q > 48000) { p.freeze = true; h.setParams (p); } });
        const double d = 20 * std::log10 (rms (o.l, 48000 * 18, 48000 * 20) / rms (o.l, 48000 * 2, 48000 * 4));
        check (std::abs (d) < 0.5, "freeze holds the level for 20 s (dB change)", d);
    }
    {   // abuse: everything at the extremes, random notes and parameters
        HarmonicResonator h; h.prepare (fs); SafetyLimiter lim; lim.prepare (fs);
        std::mt19937 g (3); std::uniform_real_distribution<double> u (0, 1);
        auto in = noise (48000 * 30, 0.5);
        int most = 0; auto o = render (h, in, 128, [&] (int)
        {
            const int note = int (u (g) * 128); if (u (g) < 0.5) h.noteOn (1, note, float (u (g))); else h.noteOff (1, note);
            if (u (g) < 0.05)
            {
                ResonatorParams p; p.harmonics = 1 + 63 * u (g); p.density = u (g); p.odd = u (g); p.even = u (g); p.tilt = -12 + 18 * u (g);
                p.spread = 2 * u (g) - 1; p.shift = 2 * u (g) - 1; p.inharm = u (g); p.detune = 100 * u (g); p.randomDev = u (g); p.motion = u (g);
                p.motionRate = 10 * u (g); p.decay = 0.05 + 60 * u (g); p.release = 0.05 + 60 * u (g); p.damping = u (g); p.resonance = u (g);
                p.excitation = 24 * u (g); p.freeze = u (g) < 0.2; p.maxTails = int (33 * u (g));
                p.envAmount = u (g); p.envAttack = 0.001 + u (g); p.envDecay = 0.005 + u (g); p.envSustain = u (g); p.envRelease = 0.005 + u (g); h.setParams (p);
                ModParams m; for (auto& l : m.lfo) l = { 30 * u (g), int (16 * u (g)), LfoShape (int (7 * u (g))), u (g) < 0.5 };
                for (auto& s : m.slot) s = { ModSource (int (11 * u (g))), ModDest (int (20 * u (g))), 2 * u (g) - 1 };
                h.setModulation (m); h.setTransport ({ 20 + 300 * u (g), 1000 * u (g), u (g) < 0.5 });
            }
            if (u (g) < 0.01) h.fadeAll();
            h.pitchBend (1, 2 * u (g) - 1); most = std::max (most, h.numHeld());
        });
        lim.process (o.l.data(), o.r.data(), (int) o.l.size());
        check (peak (o.l) <= 0.9 + 1e-9 && peak (o.r) <= 0.9 + 1e-9, "30 s of random abuse: finite and under the ceiling", peak (o.l));
        check (most <= kMaxHeld, "never more than 32 held notes", most);
    }
    auto sine = [fs] (double sec, double f) { Buf b (size_t (sec * fs)); for (size_t i = 0; i < b.size(); ++i) b[i] = 0.1 * std::sin (2 * M_PI * f * double (i) / fs); return b; };
    auto maxStep = [] (const Buf& b, size_t a, size_t e) { double m = 0; for (size_t i = a; i < e; ++i) m = std::max (m, std::abs (b[i] - 2 * b[i - 1] + b[i - 2])); return m; };
    ResonatorParams one; one.harmonics = 1; one.decay = 0.3; one.release = 10; one.damping = 0; one.velocityAmt = 0;
    {   // ADSR shapes the level
        ResonatorParams p = one; p.envAmount = 1; p.envAttack = 1; p.envDecay = 0.5; p.envSustain = 0.25; p.envRelease = 0.6;
        HarmonicResonator h, dry; h.setParams (p); h.prepare (fs); dry.setParams (one); dry.prepare (fs); h.noteOn (1, 69, 1); dry.noteOn (1, 69, 1);
        auto in = sine (5, 440); auto off = [&] (HarmonicResonator& x) { return [&x] (int q) { if (q == 480 * 300) x.noteOff (1, 69); }; };
        auto o = render (h, in, 480, off (h)), d = render (dry, in, 480, off (dry));
        auto g = [&] (double t) { const auto a = size_t (t * fs); return rms (o.l, a, a + 480) / rms (d.l, a, a + 480); };
        check (std::abs (g (0.495) - 0.5) < 0.01, "ADSR: half way up after half the attack", g (0.495));
        check (std::abs (g (0.99) - 0.995) < 0.01, "ADSR: attack reaches full level", g (0.99));
        check (std::abs (g (2.5) - 0.25) < 0.005, "ADSR: sustain level", g (2.5));
        check (g (3.58) < 0.0005 && g (3.1) > 0.02, "ADSR: release reaches -60 dB in the set time", g (3.58));
        check (h.numTails() == 0, "ADSR: closed voice frees itself although the resonator still rings");
    }
    auto withMod = [&] (ModSlot s, LfoParams l, ResonatorParams p, const Buf& in, int note, Transport t = {}, int block = 480)
    {
        HarmonicResonator h; ModParams m; m.lfo[0] = l; m.slot[0] = s; h.setParams (p); h.setModulation (m); h.prepare (fs); h.setTransport (t); h.noteOn (1, note, 1);
        return render (h, in, block);
    };
    {   // LFO -> level
        auto o = withMod ({ ModSource::lfo1, ModDest::level, 1.0 }, { 2.0, 0, LfoShape::sine, true }, one, sine (4, 440), 69);
        const double hi = rms (o.l, size_t (3.115 * fs), size_t (3.135 * fs)), lo = rms (o.l, size_t (3.365 * fs), size_t (3.385 * fs));
        check (hi / lo > 50, "LFO 2 Hz on Level: peak at 1/4, silence at 3/4 of the cycle", hi / lo);
    }
    {   // tempo sync follows the song position
        auto o = withMod ({ ModSource::lfo1, ModDest::level, 1.0 }, { 9.0, 8, LfoShape::square, false }, one, sine (4, 440), 69, { 60, 100.0, true });
        const double on = rms (o.l, size_t (3.2 * fs), size_t (3.3 * fs)), of = rms (o.l, size_t (3.7 * fs), size_t (3.8 * fs));
        check (on > 0.1 && of < 1e-6 * on, "synced 1/4 at 60 bpm: on for the first half of the beat", of / on);
        check (maxStep (o.l, 48000, 190000) < 0.02 * peak (o.l), "square LFO edges are click-free", maxStep (o.l, 48000, 190000) / peak (o.l));
    }
    {   // tilt must be heard at once even with a very long decay
        ResonatorParams p; p.harmonics = 16; p.decay = 60; p.damping = 0; p.tilt = -6; p.width = 0; Buf in (96000); in[10] = 1;
        auto o = withMod ({ ModSource::lfo1, ModDest::tilt, 0.5 }, { 1.0, 0, LfoShape::square, true }, p, in, 57);
        auto q = [&] (size_t a) { return mag (o.l, 1760, fs, a, 9600) / mag (o.l, 220, fs, a, 9600); };
        const double db = 20 * std::log10 (q (60000 - 9600) / q (84000 - 9600)); check (std::abs (db - 36) < 1.5, "LFO on Tilt, 60 s decay: +-6 dB/oct = 36 dB at 3 octaves", db);
    }
    {   // pitch
        ResonatorParams p = one; p.decay = 20; Buf in (96000); in[10] = 1;
        auto o = withMod ({ ModSource::velocity, ModDest::pitch, std::sqrt (2.0 / 12) }, {}, p, in, 69);
        const double q = mag (o.l, 440 * std::exp2 (2.0 / 12), fs, 40000, 48000) / mag (o.l, 440, fs, 40000, 48000); check (q > 100, "modulated pitch: +2 semitones", q);
    }
    {   // all of it, two buffer sizes
        ResonatorParams p; p.envAmount = 0.7; auto in = noise (96000); LfoParams l { 3, 11, LfoShape::smoothRandom, false }; ModSlot s { ModSource::lfo1, ModDest::shift, 0.4 };
        auto a = withMod (s, l, p, in, 45, { 97, 3.3, true }, 32), b = withMod (s, l, p, in, 45, { 97, 3.3, true }, 777); double d = 0;
        for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, std::abs (a.l[i] - b.l[i]));
        check (d < 1e-12, "with modulation: buffer 32 and 777 give the same result", d);
    }
    {   // stealing: 40 notes on a held chord
        HarmonicResonator h; h.prepare (fs); for (int n = 30; n < 70; ++n) h.noteOn (1, n, 1);
        render (h, noise (9600), 512); check (h.numHeld() == 32, "40 keys down = 32 voices", h.numHeld());
    }
    for (auto [held, sr] : { std::pair { 8, 48000.0 }, std::pair { 32, 48000.0 }, std::pair { 32, 96000.0 } })
    {
        ResonatorParams p; p.harmonics = 64; p.tilt = 0; p.motion = 0.5; HarmonicResonator h; h.setParams (p); h.prepare (sr);
        for (int i = 0; i < held; ++i) h.noteOn (1, 24 + i, 1);
        auto in = noise (int (sr * 4)); const auto t0 = std::chrono::steady_clock::now(); render (h, in, 128);
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("CPU   %2d notes, %4d partials, %3.0f kHz: %.1f %% of one core\n", held, h.numActivePartials(), sr / 1000, 25 * s);
    }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
