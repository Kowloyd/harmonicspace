// Tests for Engine 3 and the three-engine routing.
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
static Buf sine (double fs, double sec, double f, double a = 0.2, double until = 1e9) { Buf b (size_t (fs * sec)); for (size_t i = 0; i < b.size() && double (i) < until * fs; ++i) b[i] = a * std::sin (2 * M_PI * f * double (i) / fs); return b; }
static Run render (HarmonicSpaceCore& h, const Buf& in, int block, const std::function<void (int)>& at = {})
{
    Run o { Buf (in.size()), Buf (in.size()) };
    for (int p = 0; p < (int) in.size(); p += block)
    { if (at) at (p); const int n = std::min (block, (int) in.size() - p); h.process (&in[(size_t) p], &in[(size_t) p], &o.l[(size_t) p], &o.r[(size_t) p], n); }
    return o;
}
static double rms (const Buf& b, double a, double e, double fs) { double s = 0; const auto x = size_t (a * fs), y = size_t (e * fs); for (size_t i = x; i < y; ++i) s += b[i] * b[i]; return std::sqrt (s / double (y - x)); }
static double peak (const Buf& b, size_t from = 0) { double m = 0; for (size_t i = from; i < b.size(); ++i) { if (! std::isfinite (b[i])) return 1e99; m = std::max (m, std::abs (b[i])); } return m; }
static double dB (double x) { return 20 * std::log10 (x + 1e-30); }
static double mag (const Buf& b, double f, double fs, double at, double len = 0.5)
{ double c = 0, s = 0; const auto a = size_t (at * fs), n = size_t (len * fs); for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * M_PI * double (i) / double (n)); c += w * b[a + i] * std::cos (2 * M_PI * f * double (i) / fs); s += w * b[a + i] * std::sin (2 * M_PI * f * double (i) / fs); } return 4 * std::sqrt (c * c + s * s) / double (n); }
static RoutingParams only() { RoutingParams r; r.route = Route::parallel; r.resonatorOn = false; r.cloudOn = true; return r; }
static CloudParams plain() { CloudParams p; p.blur = 0; return p; }
static HarmonicSpaceCore make (const CloudParams& p, double fs, RoutingParams r = only()) { HarmonicSpaceCore h; h.cloud.setParams (p); h.setRouting (r); h.prepare (fs); return h; }

int main()
{
    const double fs = 48000;
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto h = make (plain(), sr); auto o = render (h, sine (sr, 2, 440), 256); char s[80];
        std::snprintf (s, 80, "neutral settings pass a sine at its level, %.0f Hz (dB)", sr); const double d = dB (mag (o.l, 440, sr, 1) / 0.2); check (std::abs (d) < 2, s, d);
    }
    {
        auto h = make (plain(), fs); auto o = render (h, noise (96000, 0.1), 256); const double d = dB (rms (o.l, 1, 2, fs) / 0.1); check (std::abs (d) < 3.5, "neutral settings keep the level of noise (dB)", d);
        auto q = make (plain(), fs); check (peak (render (q, Buf (96000), 256).l) == 0, "silence stays silence");
    }
    {   // pitch and shift
        auto p = plain(); p.pitch = 7; auto h = make (p, fs); auto o = render (h, sine (fs, 2, 440), 256); const double up = 440 * std::exp2 (7.0 / 12);
        check (dB (mag (o.l, up, fs, 1) / mag (o.l, 440, fs, 1)) > 40 && mag (o.l, up, fs, 1) > 0.1, "Pitch +7: a fifth up (dB over the original)", dB (mag (o.l, up, fs, 1) / mag (o.l, 440, fs, 1)));
        p.pitch = 0; p.shift = 137; auto g = make (p, fs); o = render (g, sine (fs, 2, 440), 256); check (dB (mag (o.l, 577, fs, 1) / mag (o.l, 440, fs, 1)) > 40, "Shift +137 Hz: 440 becomes 577", dB (mag (o.l, 577, fs, 1) / mag (o.l, 440, fs, 1)));
    }
    {   // freeze
        auto p = plain(); auto h = make (p, fs); auto in = noise (int (fs * 31), 0.1); auto tone = sine (fs, 31, 660, 0.2); for (size_t i = 0; i < in.size(); ++i) in[i] = i < 48000 ? tone[i] : in[i];
        auto o = render (h, in, 480, [&] (int q) { if (q == 43200) { p.freeze = true; h.cloud.setParams (p); } });
        const double d = dB (rms (o.l, 28, 31, fs) / rms (o.l, 2, 5, fs)); check (std::abs (d) < 0.1, "Freeze: same level half a minute later (dB)", d);
        check (mag (o.l, 660, fs, 20) > 0.15 && mag (o.l, 1500, fs, 20) < 1e-3, "Freeze keeps the tone and ignores new input", mag (o.l, 660, fs, 20));
        double jump = 0, usual = 0; for (size_t i = 24000; i < 40000; ++i) usual = std::max (usual, std::abs (o.l[i] - 2 * o.l[i - 1] + o.l[i - 2])); for (size_t i = 43200; i < 200000; ++i) jump = std::max (jump, std::abs (o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]));
        check (jump < 1.3 * usual, "switching Freeze on is click-free", jump / usual);
    }
    {   // hold, blur, clear
        auto p = plain(); p.hold = 3; auto h = make (p, fs); auto o = render (h, sine (fs, 4, 440, 0.2, 1), 256); const double t = -60 * 1.0 / dB (rms (o.l, 2.5, 2.6, fs) / rms (o.l, 1.5, 1.6, fs)); check (std::abs (t - 3) < 0.3, "Hold 3 s: rings with T60 = 3 s", t);
        auto q = make (p, fs); o = render (q, sine (fs, 4, 440, 0.2, 1), 256, [&] (int x) { if (x == 256 * 250) q.clearTails(); }); check (peak (o.l, 72000) < 1e-6 && rms (o.l, 1.2, 1.3, fs) > 0.05, "Clear empties the cloud", peak (o.l, 72000));
    }
    {   // MIDI focus
        auto p = plain(); p.focus = 1; auto h = make (p, fs); h.noteOn (1, 69, 1); auto o = render (h, noise (int (fs * 4), 0.1), 256); double on = 0, off = 0;
        for (int n = 1; n < 12; ++n) for (int j = -3; j <= 3; ++j) { on += mag (o.l, 440 * n + 4 * j, fs, 2); off += mag (o.l, 440 * n + 220 + 4 * j, fs, 2); } check (dB (on / off) > 35, "Focus: noise becomes the harmonics of the played A4 (dB)", dB (on / off));
    }
    {   // grains
        auto p = plain(); p.grainMix = 1; p.random = 0.4; auto h = make (p, fs); auto o = render (h, noise (int (fs * 6), 0.1), 256); check (std::abs (dB (rms (o.l, 2, 6, fs) / 0.1)) < 4, "grains keep the level (dB)", dB (rms (o.l, 2, 6, fs) / 0.1));
        p.random = 0; p.grainPitch = 12; p.density = 30; auto g = make (p, fs); o = render (g, sine (fs, 5, 440), 256); double a = 0, b = 0; for (int j = -60; j <= 60; j += 2) { a += std::pow (mag (o.l, 880 + j, fs, 3, 1), 2); b += std::pow (mag (o.l, 440 + j, fs, 3, 1), 2); }
        check (10 * std::log10 (a / b) > 30, "Grain pitch +12: an octave up (dB over the original)", 10 * std::log10 (a / b));
        p.position = 1; p.grainPitch = 0; auto l = make (p, fs); Buf burst (size_t (fs * 3)); auto nz = noise (int (fs * 3), 0.2); for (size_t i = 24000; i < 36000; ++i) burst[i] = nz[i]; o = render (l, burst, 256);
        check (rms (o.l, 1.6, 1.8, fs) > 20 * rms (o.l, 0.9, 1.3, fs), "Position 1 s: the past is heard a second later", rms (o.l, 1.6, 1.8, fs) / rms (o.l, 0.9, 1.3, fs));
        p.feedback = 1; p.position = 0.1; auto f = make (p, fs); o = render (f, noise (int (fs * 40), 0.3, 48000), 256); check (peak (o.l) < 5 && rms (o.l, 38, 40, fs) < 0.3 * rms (o.l, 1.2, 3, fs), "Grain feedback 100 %: bounded and dies away (dB)", dB (rms (o.l, 38, 40, fs) / rms (o.l, 1.2, 3, fs)));
    }
    for (int t = 0; t < (int) Texture::count; ++t)
    {   // every texture changes the sound, none explodes in level
        auto p = plain(); p.texture = Texture (t); p.texAmount = 1; auto h = make (p, fs); Buf in = sine (fs, 5, 220, 0.1); auto n = noise ((int) in.size(), 0.01); for (int k = 2; k < 12; ++k) { auto s = sine (fs, 5, 220 * k, 0.1 / k); for (size_t i = 0; i < in.size(); ++i) in[i] += s[i]; }
        for (size_t i = 0; i < in.size(); ++i) in[i] += n[i];
        auto o = render (h, in, 256); const double d = dB (rms (o.l, 2, 5, fs) / rms (in, 2, 5, fs)); double lo = 0, hi = 0; for (int k = 0; k < 60; ++k) { lo += std::pow (mag (o.l, 100 + 15 * k, fs, 2), 2); hi += std::pow (mag (o.l, 1500 + 90 * k, fs, 2), 2); }
        char s[80]; std::snprintf (s, 80, "texture %-10s level %5.1f dB, highs/lows (dB)", kTextureNames[(size_t) t], d); check (d > -14 && d < 8, s, 10 * std::log10 (hi / lo));
    }
    {   // buffers
        auto go = [&] (int block) { CloudParams p; p.grainMix = 0.5; p.texture = Texture::air; p.drift = 0.5; p.disperse = 0.5; p.rotate = 0.5; p.feedback = 0.4; RoutingParams r; r.route = Route::hybrid; r.reverbOn = r.cloudOn = true; r.inToCloud = 0.5; auto h = make (p, fs, r);
            ModParams m; m.lfo[0].rate = 2; m.slot[0] = { ModSource::lfo1, ModDest::cloudShift, 0.1 }; m.slot[1] = { ModSource::lfo1, ModDest::grainPosition, 0.1 }; h.resonator.setModulation (m); h.noteOn (1, 50, 1); return render (h, noise (96000, 0.1), block); };
        auto a = go (32), b = go (777); double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, std::abs (a.l[i] - b.l[i])); check (d < 1e-9, "buffer 32 and 777 give the same result", d);
    }
    {   // routing
        RoutingParams r; r.reverbOn = r.cloudOn = true; auto c = connect (r); check (c.resRev == 1 && c.revCloud == 1 && c.inRev + c.inCloud + c.resCloud == 0, "Serial: Resonator > Reverb > Cloud"); r.reverbOn = false; c = connect (r); check (c.resCloud == 1 && c.revCloud == 0, "Serial without reverb: Resonator > Cloud"); r.resonatorOn = false; c = connect (r); check (c.inCloud == 1, "Serial with cloud alone: input > Cloud");
        auto h = make (plain(), fs); auto o = render (h, noise (int (fs * 3), 0.1, 40000), 480, [&] (int q) { if (q == 33600) { auto x = only(); x.cloudOn = false; h.setRouting (x); } if (q == 96000) h.setRouting (only()); }); check (peak (o.l, 60000) < 1e-6, "off and on again: nothing old comes back", peak (o.l, 60000));
    }
    {   // abuse of all three engines
        HarmonicSpaceCore h; h.prepare (fs); std::mt19937 g (9); std::uniform_real_distribution<double> u (0, 1);
        auto o = render (h, noise (48000 * 60, 0.5), 128, [&] (int)
        {
            const int note = int (u (g) * 128); if (u (g) < 0.3) h.noteOn (1, note, float (u (g))); else if (u (g) < 0.5) h.noteOff (1, note);
            h.pitchBend (1, 2 * u (g) - 1); if (u (g) < 0.003) h.clearTails();
            if (u (g) < 0.04) { CloudParams p; p.freeze = u (g) < 0.3; p.morph = u (g); p.feed = u (g); p.blur = u (g); p.hold = 10 * u (g); p.smear = u (g); p.shift = 2000 * u (g) - 1000; p.pitch = 48 * u (g) - 24; p.focus = u (g); p.drift = u (g); p.disperse = u (g); p.rotate = u (g); p.rotRate = 10 * u (g); p.texture = Texture (int (8 * u (g))); p.texAmount = u (g);
                p.grainMix = u (g); p.grainSize = 0.01 + 0.49 * u (g); p.density = 1 + 99 * u (g); p.position = 3 * u (g); p.grainPitch = 48 * u (g) - 24; p.random = u (g); p.spread = u (g); p.feedback = u (g); h.cloud.setParams (p);
                RoutingParams r; r.route = Route (int (3 * u (g))); r.inToReverb = u (g); r.resToReverb = u (g); r.inToCloud = u (g); r.resToCloud = u (g); r.revToCloud = u (g); r.resonatorOn = u (g) < 0.8; r.reverbOn = u (g) < 0.8; r.cloudOn = u (g) < 0.8; h.setRouting (r);
                ModParams m; for (auto& s : m.slot) s = { ModSource (int (11 * u (g))), ModDest (int (40 * u (g))), 2 * u (g) - 1 }; h.resonator.setModulation (m); }
        });
        check (peak (o.l) < 1000 && peak (o.r) < 1000, "60 s of random abuse stays finite (before the limiter)", peak (o.l)); check (h.cloud.numGrains() <= 64, "never more than 64 grains", h.cloud.numGrains());
    }
    for (double sr : { 48000.0, 96000.0, 192000.0 })
    {
        CloudParams p; p.grainMix = 0.5; p.density = 60; p.grainSize = 0.3; p.texture = Texture::choir; p.drift = p.rotate = p.smear = 0.5; auto h = make (p, sr); auto in = noise (int (sr * 4), 0.1); Buf l (in.size()), r (in.size()); double worst = 0; const auto t0 = std::chrono::steady_clock::now();
        for (size_t i = 0; i + 64 <= in.size(); i += 64) { const auto a = std::chrono::steady_clock::now(); h.process (&in[i], &in[i], &l[i], &r[i], 64); worst = std::max (worst, std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count()); }
        std::printf ("CPU   cloud (and idle resonator), %.0f kHz: %.1f %% of one core, worst 64-sample buffer %.0f %%\n", sr / 1000, 25 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(), 100 * worst * sr / 64);
    }
    std::printf ("%d failure(s)\n", failures); return failures != 0;
}
