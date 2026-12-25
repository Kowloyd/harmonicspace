// Tests for Engine 2 and the routing between the engines.
#include "../../Source/Core/HarmonicSpaceCore.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
using namespace hs;
static int failures = 0;
static void check (bool ok, const char* what, double v = 0) { std::printf ("%s  %-66s %.4g\n", ok ? "PASS" : "FAIL", what, v); if (! ok) ++failures; }
using Buf = std::vector<double>; struct Run { Buf l, r; };
static Buf noise (int n, double a, int until = 1 << 30) { std::mt19937 g (1); std::normal_distribution<double> d (0, a); Buf b ((size_t) n); for (int i = 0; i < std::min (n, until); ++i) b[(size_t) i] = d (g); return b; }
static Run render (HarmonicSpaceCore& h, const Buf& in, int block, const std::function<void (int)>& at = {})
{
    Run o { Buf (in.size()), Buf (in.size()) };
    for (int p = 0; p < (int) in.size(); p += block)
    { if (at) at (p); const int n = std::min (block, (int) in.size() - p); h.process (&in[(size_t) p], &in[(size_t) p], &o.l[(size_t) p], &o.r[(size_t) p], n); }
    return o;
}
static double rms (const Buf& b, double a, double e, double fs) { double s = 0; const auto x = size_t (a * fs), y = size_t (e * fs); for (size_t i = x; i < y; ++i) s += b[i] * b[i]; return std::sqrt (s / double (y - x)); }
static double peak (const Buf& b) { double m = 0; for (double x : b) { if (! std::isfinite (x)) return 1e99; m = std::max (m, std::abs (x)); } return m; }
static double dB (double x) { return 20 * std::log10 (x + 1e-30); }
static double mag (const Buf& b, double f, double fs, size_t a, size_t len)
{ double c = 0, s = 0; for (size_t i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * M_PI * double (i) / double (len)); c += w * b[a + i] * std::cos (2 * M_PI * f * double (i) / fs); s += w * b[a + i] * std::sin (2 * M_PI * f * double (i) / fs); } return 4 * std::sqrt (c * c + s * s) / double (len); }
static RoutingParams parallel() { RoutingParams r; r.route = Route::parallel; r.reverbOn = true; return r; }

int main()
{
    const double fs = 48000;
    for (double sr : { 44100.0, 96000.0, 192000.0 })
        for (auto [mode, t] : { std::pair { SpaceMode::room, 0.6 }, std::pair { SpaceMode::chamber, 1.5 }, std::pair { SpaceMode::hall, 3.0 }, std::pair { SpaceMode::cathedral, 8.0 } })
        {
            ReverbParams p; p.mode = mode; p.decay = t; p.damping = 0; p.modDepth = 0; p.sympathy = 0;
            HarmonicSpaceCore h; h.reverb.setParams (p); h.setRouting (parallel()); h.prepare (sr);
            auto o = render (h, noise (int (sr * (0.5 + t)), 0.1, int (sr * 0.4)), 256);
            const double a = 0.4 + 0.2 * t, e = 0.4 + 0.8 * t, w = 0.1 * t;
            const double got = -60 * (e - a) / (dB (rms (o.l, e, e + w, sr)) - dB (rms (o.l, a, a + w, sr)));
            char s[90]; std::snprintf (s, 90, "%s at %.0f Hz: T60 should be %.1f s", kSpaceNames[(size_t) mode], sr, t); check (std::abs (got / t - 1) < 0.06, s, got);
        }
    {   // damping: highs shorter than lows
        ReverbParams p; p.damping = 0.8; p.sympathy = 0; HarmonicSpaceCore h; h.reverb.setParams (p); h.setRouting (parallel()); h.prepare (fs);
        auto o = render (h, noise (int (fs * 3), 0.1, 24000), 256); double lo = 0, hi = 0;
        for (int k = 0; k < 40; ++k) { lo += mag (o.l, 300 + 7 * k, fs, 60000, 24000); hi += mag (o.l, 6000 + 70 * k, fs, 60000, 24000); }
        check (dB (lo / hi) > 25, "damping makes the highs die first (dB)", dB (lo / hi));
        double lr = 0, ll = 0, rr = 0; for (size_t i = 48000; i < 96000; ++i) { lr += o.l[i] * o.r[i]; ll += o.l[i] * o.l[i]; rr += o.r[i] * o.r[i]; }
        check (std::abs (lr / std::sqrt (ll * rr)) < 0.25, "mono input gives a wide tail (L/R correlation)", lr / std::sqrt (ll * rr));
    }
    {   // the network follows MIDI
        ReverbParams p; p.sympathy = 1; p.overlap = 0; p.netDecay = 6; p.decay = 0.5; HarmonicSpaceCore h; h.reverb.setParams (p); auto r = parallel(); r.resonatorOn = false; h.setRouting (r); h.prepare (fs);
        check (peak (render (h, noise (48000, 0.1), 512).l) < 1e-12, "Sympathy 100 % without a note is silent");
        h.noteOn (1, 57, 1); auto o = render (h, noise (int (fs * 5), 0.1, 48000), 512); double worst = 1e9;
        for (int n = 1; n < 8; ++n) worst = std::min (worst, mag (o.l, 220 * n, fs, 120000, 96000) / (1e-12 + mag (o.l, 220 * n + 110, fs, 120000, 96000)));
        check (worst > 100, "network rings on n x 220 Hz after A3", worst);
    }
    {   // routing
        HarmonicSpaceCore h; auto r = parallel(); r.route = Route::serial; h.setRouting (r); h.prepare (fs);
        check (peak (render (h, noise (24000, 0.1), 512).l) == 0, "Serial without a note is silent");
        r.route = Route::parallel; r.resonatorOn = false; HarmonicSpaceCore q; q.setRouting (r); q.prepare (fs);
        check (peak (render (q, noise (24000, 0.1), 512).l) > 0.01, "Parallel without a note is an ordinary reverb");
        RoutingParams off; HarmonicSpaceCore a; a.setRouting (off); a.prepare (fs); HarmonicResonator b; b.prepare (fs); a.noteOn (1, 60, 1); b.noteOn (1, 60, 1);
        auto in = noise (48000, 0.1); auto x = render (a, in, 100); Buf l (48000), rr (48000); b.process (in.data(), in.data(), l.data(), rr.data(), 48000); double d = 0;
        for (size_t i = 0; i < l.size(); ++i) d = std::max (d, std::abs (l[i] - x.l[i]));
        check (d < 1e-12, "reverb off = exactly the sound of version 0.2", d);
    }
    {   // buffer independence with modulation and feedback
        auto make = [&] (int block) { HarmonicSpaceCore h; ReverbParams p; p.link = 0.5; p.feedback = 0.6; h.reverb.setParams (p); auto r = parallel(); r.route = Route::hybrid; h.setRouting (r);
            ModParams m; m.lfo[0].rate = 3; m.slot[0] = { ModSource::lfo1, ModDest::revLevel, 0.5 }; m.slot[1] = { ModSource::lfo1, ModDest::revSize, 0.2 }; h.resonator.setModulation (m); h.prepare (fs); h.noteOn (1, 50, 1); return render (h, noise (96000, 0.1), block); };
        auto a = make (32), b = make (777); double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, std::abs (a.l[i] - b.l[i])); check (d < 1e-10, "buffer 32 and 777 give the same result", d);
    }
    {   // infinite and freeze
        ReverbParams p; p.mode = SpaceMode::infinite; p.damping = 0; p.modDepth = 0; p.sympathy = 0; HarmonicSpaceCore h; h.reverb.setParams (p); auto r = parallel(); r.resonatorOn = false; h.setRouting (r); h.prepare (fs);
        auto o = render (h, noise (int (fs * 62), 0.1, 48000), 512); double d = dB (rms (o.l, 58, 62, fs) / rms (o.l, 2, 6, fs)); check (std::abs (d) < 0.5, "Infinite keeps its level for a minute (dB)", d);
        p.mode = SpaceMode::hall; p.decay = 1; p.modDepth = 0.5; p.damping = 0.5; HarmonicSpaceCore f; f.reverb.setParams (p); f.setRouting (r); f.prepare (fs);
        o = render (f, noise (int (fs * 22), 0.1), 512, [&] (int q) { if (q > 48000) { p.freeze = true; f.reverb.setParams (p); } }); d = dB (rms (o.l, 19, 22, fs) / rms (o.l, 2, 5, fs)); check (std::abs (d) < 1, "Freeze holds the space for 20 s (dB)", d);
    }
    for (int mode = 0; mode < 4; ++mode)
        for (double t : { 1.0, 20.0 }) for (double lk : { 0.0, 0.4, 1.0 })
        {   // full feedback with any amount of link must still die away
            ReverbParams p; p.mode = SpaceMode (mode); p.decay = t; p.link = lk; p.feedback = p.sympathy = 1; p.netDecay = 4; p.damping = 0.2; p.modes = 16; HarmonicSpaceCore h; h.reverb.setParams (p); auto r = parallel(); r.resonatorOn = false; h.setRouting (r); h.prepare (fs);
            for (int n : { 36, 43, 48, 52, 55, 60, 64, 67 }) h.noteOn (1, n + 2 * mode, 1);
            auto o = render (h, noise (int (fs * 62), 0.1, 48000), 512); const double d = dB (rms (o.l, 58, 61, fs) / rms (o.l, 2, 5, fs));
            char s[90]; std::snprintf (s, 90, "feedback 100 %%, link %.0f %%, %s, decay %.0f s: gone in a minute (dB)", 100 * lk, kSpaceNames[(size_t) mode], t); check (d < -60, s, d);
        }
    {   // clear and off
        HarmonicSpaceCore h; ReverbParams p; p.decay = 30; h.reverb.setParams (p); auto r = parallel(); r.resonatorOn = false; h.setRouting (r); h.prepare (fs);
        auto o = render (h, noise (int (fs * 4), 0.1, 48000), 480, [&] (int q) { if (q == 96000) h.clearTails(); }); check (peak (Buf (o.l.begin() + 100000, o.l.end())) < 1e-6 && rms (o.l, 1.5, 2, fs) > 1e-3, "Clear Tail empties the space", peak (Buf (o.l.begin() + 100000, o.l.end())));
        HarmonicSpaceCore g; g.reverb.setParams (p); g.setRouting (r); g.prepare (fs);
        o = render (g, noise (int (fs * 5), 0.1, 48000), 480, [&] (int q) { if (q == 48000 || q == 144000) { r.reverbOn = q == 144000; g.setRouting (r); } }); check (rms (o.l, 3.1, 5, fs) < 1e-6, "off and on again: no old tail comes back", rms (o.l, 3.1, 5, fs));
    }
    {   // abuse
        HarmonicSpaceCore h; h.prepare (fs); std::mt19937 g (5); std::uniform_real_distribution<double> u (0, 1);
        auto o = render (h, noise (48000 * 60, 0.5), 128, [&] (int)
        {
            const int note = int (u (g) * 128); if (u (g) < 0.3) h.noteOn (1, note, float (u (g))); else if (u (g) < 0.5) h.noteOff (1, note);
            h.pitchBend (1, 2 * u (g) - 1); if (u (g) < 0.003) h.clearTails();
            if (u (g) < 0.04) { ReverbParams p; p.mode = SpaceMode (int (5 * u (g))); p.size = u (g); p.decay = 0.2 + 60 * u (g); p.preDelay = 0.25 * u (g); p.diffusion = u (g); p.damping = u (g); p.early = u (g); p.late = u (g); p.modDepth = u (g); p.modRate = 0.01 + 10 * u (g); p.width = u (g); p.sympathy = u (g); p.modes = 1 + 31 * u (g); p.netDecay = 0.05 + 60 * u (g); p.netDamping = u (g); p.overlap = u (g); p.link = u (g); p.feedback = u (g); p.freeze = u (g) < 0.2; h.reverb.setParams (p);
                RoutingParams r; r.route = Route (int (3 * u (g))); r.inToReverb = u (g); r.resToReverb = u (g); r.resonatorOn = u (g) < 0.8; r.reverbOn = u (g) < 0.8; h.setRouting (r);
                ModParams m; for (auto& s : m.slot) s = { ModSource (int (11 * u (g))), ModDest (int (40 * u (g))), 2 * u (g) - 1 }; h.resonator.setModulation (m); }
        });
        check (peak (o.l) < 1e4 && peak (o.r) < 1e4, "60 s of random abuse stays finite (before the limiter)", peak (o.l));
        SafetyLimiter lim; lim.prepare (fs); lim.process (o.l.data(), o.r.data(), (int) o.l.size());
        check (peak (o.l) <= 0.9 + 1e-9 && peak (o.r) <= 0.9 + 1e-9, "and leaves the limiter under its ceiling", peak (o.l));
        check (h.reverb.numModes() <= 128, "never more than 128 modes", h.reverb.numModes());
    }
    for (auto mode : { SpaceMode::room, SpaceMode::chamber, SpaceMode::hall, SpaceMode::cathedral, SpaceMode::infinite })
    {
        ReverbParams p; p.mode = mode; HarmonicSpaceCore h; auto r = parallel(); r.resonatorOn = false; h.setRouting (r);
        double v[3]; int i = 0; for (double s : { 0.0, 0.5, 1.0 }) { p.sympathy = s; h.reverb.setParams (p); h.prepare (fs); for (int n : { 45, 52, 60 }) h.noteOn (1, n, 0.8f); v[i++] = dB (rms (render (h, noise (int (4 * fs), 0.1), 512).l, 2, 4, fs) / 0.1); }
        std::printf ("LEVEL %-10s sympathy 0/50/100 %%: %.1f  %.1f  %.1f dB\n", kSpaceNames[(size_t) mode], v[0], v[1], v[2]);
    }
    for (double sr : { 48000.0, 96000.0 })
    {
        ReverbParams p; p.modes = 16; p.link = p.feedback = 0.5; HarmonicSpaceCore h; h.reverb.setParams (p); h.setRouting (parallel()); h.prepare (sr); for (int i = 0; i < 8; ++i) h.reverb.noteOn (1, 40 + i, 1);
        auto in = noise (int (sr * 4), 0.1); const auto t0 = std::chrono::steady_clock::now(); render (h, in, 128);
        std::printf ("CPU   reverb, %d modes, %.0f kHz: %.1f %% of one core\n", h.reverb.numModes(), sr / 1000, 25 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    std::printf ("%d failure(s)\n", failures); return failures != 0;
}
