// Master effects on the wet signal. Plain C++20, no JUCE.
//   filter / EQ --> saturation --> chorus --> delay --> ducking, width, kill
// Every block is skipped, bit for bit, while it is off.
//
// The saturators use first-order antiderivative anti-aliasing instead of oversampling:
// y = (F(x1) - F(x0)) / (x1 - x0), where F is the integral of the curve.
#pragma once
#include "../Modulation/ModMatrix.h"
#include <vector>

namespace hs
{
enum class SatMode { off, tape, tube, softClip, exciter, count };
enum class ChorusMode { off, chorus, ensemble, dimension, microDetune, count };
enum class DelayMode { off, stereo, pingPong, multitap, count };

struct FxParams
{
    double hp = 20, lp = 20000, lpResonance = 0, eqFreq = 1000, eqGain = 0, eqQ = 1, tilt = 0;
    SatMode sat = SatMode::off;          double drive = 6, satMix = 1;
    ChorusMode chorus = ChorusMode::off; double choRate = 0.5, choDepth = 0.5, choMix = 0.5;
    DelayMode delay = DelayMode::off;    int dlyDivision = 0; double dlyTime = 0.35, dlyFeedback = 0.35, dlyTone = 6000, dlyMix = 0.3;
    double duck = 0, duckRelease = 0.25, width = 1;
    bool kill = false;
};

class MasterFx
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        auto size = [] (double samples) { size_t n = 1; while (n < (size_t) samples + 8) n *= 2; return n; };
        for (auto& c : chorusLine) c.assign (size (0.08 * fs), 0.0);
        for (auto& c : delayLine)  c.assign (size (4.1 * fs), 0.0);
        reset();
    }
    void reset() noexcept
    {
        cur = target;
        for (auto& f : hp) f = {};
        for (auto& f : lp) f = {};
        for (auto& f : bell) f = {};
        for (auto& f : exciterHp) f = {};
        tiltState.fill (0); satLast.fill (0); dcState.fill (0); tapeState.fill (0); dlyState.fill (0);
        chorusPos = delayPos = chorusValid = delayValid = 0; chorusPhase = 0; duckEnv = 0; killGain = 1;
        hpMix = lpMix = eqMix = satOn = choOn = dlyOn = 0; dlySamples = 0; detunePhase = 0;
    }
    void setParams (const FxParams& p) noexcept { target = p; }
    void clear() noexcept { delayValid = chorusValid = 0; }     // old samples are simply no longer read

    void updateTick (double dt, const Transport& t, const ModMatrix& mod) noexcept
    {
        const double a = 1.0 - std::exp (-dt / 0.02);
        auto s = [a] (double& c, double v) { c += a * (v - c); };
        auto unit = [&mod] (double v, ModDest d) { return std::clamp (v + mod.get (d), 0.0, 1.0); };
        s (cur.hp, std::clamp (target.hp * std::exp2 (6 * mod.get (ModDest::fxHp)), 20.0, 8000.0));
        s (cur.lp, std::clamp (target.lp * std::exp2 (6 * mod.get (ModDest::fxLp)), 60.0, 20000.0));
        s (cur.lpResonance, target.lpResonance); s (cur.eqFreq, target.eqFreq); s (cur.eqGain, target.eqGain); s (cur.eqQ, target.eqQ);
        s (cur.tilt, std::clamp (target.tilt + 9 * mod.get (ModDest::fxTilt), -12.0, 12.0));
        s (cur.drive, std::clamp (target.drive + 24 * mod.get (ModDest::fxDrive), 0.0, 48.0)); s (cur.satMix, target.satMix);
        s (cur.choRate, target.choRate); s (cur.choDepth, target.choDepth); s (cur.choMix, unit (target.choMix, ModDest::fxChorus));
        s (cur.dlyFeedback, std::clamp (target.dlyFeedback + mod.get (ModDest::fxDelayFeedback), 0.0, 0.95));
        s (cur.dlyTone, target.dlyTone); s (cur.dlyMix, unit (target.dlyMix, ModDest::fxDelay));
        s (cur.duck, target.duck); cur.duckRelease = target.duckRelease;
        s (cur.width, std::clamp (target.width + mod.get (ModDest::fxWidth), 0.0, 2.0));
        // A mode is only exchanged while its effect is faded out.
        if (satOn < 1e-3 && target.sat != SatMode::off)        cur.sat = target.sat;
        if (choOn < 1e-3 && target.chorus != ChorusMode::off)  cur.chorus = target.chorus;
        if (dlyOn < 1e-3 && target.delay != DelayMode::off)    cur.delay = target.delay;

        const double top = 0.45 * fs;
        hpC = svf (std::min (cur.hp, top), 0.7071);
        lpC = svf (std::min (cur.lp, top), 0.7071 * std::exp2 (4.0 * cur.lpResonance));
        const double A = std::pow (10.0, cur.eqGain / 40.0);
        eqC = svf (std::min (cur.eqFreq, top), cur.eqQ * A); eqK = eqC.k * (A * A - 1.0);
        excC = svf (std::min (2800.0, top), 0.7071);
        tiltLow = std::pow (10.0, -cur.tilt / 20.0); tiltHigh = 1.0 / tiltLow;
        tiltCoef = 1.0 - std::exp (-2 * pi * 800.0 / fs);
        gain = std::pow (10.0, cur.drive / 20.0); makeup = std::pow (gain, -0.65);
        dlyCoef = 1.0 - std::exp (-2 * pi * std::min (cur.dlyTone, top) / fs);

        const double beats = kDivisions[(size_t) target.dlyDivision].beats;
        const double seconds = std::min (4.0, beats > 0 ? beats * 60.0 / t.bpm : target.dlyTime);
        dlyTarget = std::max (16.0, seconds * fs);
        if (dlySamples <= 0) dlySamples = dlyTarget;
    }

    void process (double* l, double* r, const double* dryL, const double* dryR, int n) noexcept
    {
        const double fade = 1.0 - std::exp (-1.0 / (0.008 * fs)), glide = 1.0 - std::exp (-1.0 / (0.12 * fs));
        const double duckUp = 1.0 - std::exp (-1.0 / (0.004 * fs)), duckDown = 1.0 - std::exp (-1.0 / (std::max (0.01, cur.duckRelease) * fs));
        auto to = [fade] (double& v, bool on) { v += fade * ((on ? 1.0 : 0.0) - v); if (v < 1e-5) v = 0; };
        const bool tiltOn = std::abs (cur.tilt) > 0.01, widthOn = std::abs (cur.width - 1) > 1e-4;
        for (int i = 0; i < n; ++i)
        {
            std::array<double, 2> x { l[i], r[i] };

            to (hpMix, target.hp > 20.5 || cur.hp > 21); to (lpMix, target.lp < 19900 || cur.lp < 19800); to (eqMix, std::abs (target.eqGain) > 0.05);
            for (size_t c = 0; c < 2; ++c)
            {
                if (hpMix > 0) { const auto y = run (hp[c], hpC, x[c]); x[c] += hpMix * (y.high - x[c]); }
                if (lpMix > 0) { const auto y = run (lp[c], lpC, x[c]); x[c] += lpMix * (y.low - x[c]); }
                if (eqMix > 0) { const auto y = run (bell[c], eqC, x[c]); x[c] += eqMix * eqK * y.band; }
                if (tiltOn)
                {
                    tiltState[c] += tiltCoef * (x[c] - tiltState[c]);
                    x[c] = tiltLow * tiltState[c] + tiltHigh * (x[c] - tiltState[c]);
                }
            }

            to (satOn, target.sat != SatMode::off && target.sat == cur.sat);
            if (satOn > 0) for (size_t c = 0; c < 2; ++c) x[c] += satOn * cur.satMix * (saturate (x[c], c) - x[c]);

            to (choOn, target.chorus != ChorusMode::off && target.chorus == cur.chorus);
            if (choOn > 0) chorus (x);

            to (dlyOn, target.delay != DelayMode::off && target.delay == cur.delay);
            if (dlyOn > 0) { dlySamples += glide * (dlyTarget - dlySamples); delay (x); }

            const double level = std::max (std::abs (dryL[i]), std::abs (dryR[i]));
            duckEnv += (level > duckEnv ? duckUp : duckDown) * (level - duckEnv);
            if (cur.duck > 1e-4)
            {
                const double g = 1.0 - cur.duck * std::min (1.0, 4.0 * duckEnv);
                x[0] *= g; x[1] *= g;
            }
            if (widthOn)
            {
                const double mid = 0.5 * (x[0] + x[1]), side = 0.5 * (x[0] - x[1]) * cur.width;
                x[0] = mid + side; x[1] = mid - side;
            }
            killGain += fade * ((target.kill ? 0.0 : 1.0) - killGain);
            if (! target.kill && killGain > 0.99999) killGain = 1.0;
            l[i] = x[0] * killGain; r[i] = x[1] * killGain;
        }
    }

private:
    static constexpr double pi = 3.14159265358979323846;
    struct State { double a = 0, b = 0; };
    struct Coef  { double k = 1, a1 = 1, a2 = 0, a3 = 0; };
    struct Bands { double low, band, high; };
    Coef svf (double freq, double q) const noexcept
    {
        const double g = std::tan (pi * freq / fs), k = 1.0 / q, a1 = 1.0 / (1.0 + g * (g + k));
        return { k, a1, g * a1, g * g * a1 };
    }
    static Bands run (State& s, const Coef& c, double x) noexcept
    {
        const double v3 = x - s.b, v1 = c.a1 * s.a + c.a2 * v3, v2 = s.b + c.a2 * s.a + c.a3 * v3;
        s.a = 2 * v1 - s.a; s.b = 2 * v2 - s.b;
        return { v2, v1, x - c.k * v1 - v2 };
    }

    // tanh and its integral, log (cosh x), written so that it cannot overflow
    static double tanhInt (double x) noexcept { const double a = std::abs (x); return a + std::log1p (std::exp (-2 * a)) - 0.6931471805599453; }
    static double clip (double x) noexcept { return x / (1 + std::abs (x)); }
    static double clipInt (double x) noexcept { const double a = std::abs (x); return a - std::log1p (a); }
    double shape (double u, size_t c, bool soft) noexcept
    {
        const double last = satLast[c]; satLast[c] = u;
        const double d = u - last;
        if (std::abs (d) < 1e-5) return soft ? clip (0.5 * (u + last)) : std::tanh (0.5 * (u + last));
        return soft ? (clipInt (u) - clipInt (last)) / d : (tanhInt (u) - tanhInt (last)) / d;
    }
    double saturate (double x, size_t c) noexcept
    {
        switch (cur.sat)
        {
            case SatMode::tape:         // tanh, and highs that get softer with the drive
            {
                const double y = shape (gain * x, c, false) * makeup;
                const double cut = 1.0 - std::exp (-2 * pi * std::min (0.45 * fs, 18000.0 / (1.0 + 0.03 * cur.drive)) / fs);
                tapeState[c] += cut * (y - tapeState[c]); return tapeState[c];
            }
            case SatMode::tube:         // off-centre curve: even harmonics; the offset is filtered out
            {
                const double y = shape (gain * x + 0.35, c, false) * makeup;
                dcState[c] += (2 * pi * 8.0 / fs) * (y - dcState[c]); return y - dcState[c];
            }
            case SatMode::softClip:     return shape (gain * x, c, true) * makeup;
            case SatMode::exciter:      // new harmonics only from the highs, added to the sound
            {
                const double high = run (exciterHp[c], excC, x).high;
                return x + 0.5 * shape (gain * high, c, false) * makeup;
            }
            case SatMode::off: case SatMode::count: break;
        }
        return x;
    }

    static double read (const std::vector<double>& b, size_t pos, size_t valid, double d) noexcept
    {
        const auto i = (size_t) d; const double f = d - (double) i;
        const size_t mask = b.size() - 1;
        if (i + 1 >= valid) return 0.0;
        return b[(pos - i) & mask] * (1 - f) + b[(pos - i - 1) & mask] * f;
    }
    void chorus (std::array<double, 2>& x) noexcept
    {
        const size_t mask = chorusLine[0].size() - 1;
        chorusPos = (chorusPos + 1) & mask; chorusValid = std::min (chorusValid + 1, mask);
        chorusLine[0][chorusPos] = x[0]; chorusLine[1][chorusPos] = x[1];
        chorusPhase += cur.choRate / fs; chorusPhase -= std::floor (chorusPhase);
        auto wave = [this] (double offset) { return std::sin (2 * pi * (chorusPhase + offset)); };
        auto tap = [this] (size_t c, double ms) { return read (chorusLine[c], chorusPos, chorusValid, std::max (1.0, ms * 0.001 * fs)); };
        const double depth = cur.choDepth;
        double wl = 0, wr = 0;
        switch (cur.chorus)
        {
            case ChorusMode::chorus:
                wl = tap (0, 12 + 5 * depth * wave (0)); wr = tap (1, 12 + 5 * depth * wave (0.25)); break;
            case ChorusMode::ensemble:
                for (int k = 0; k < 3; ++k)
                {
                    const double o = k / 3.0, fast = 0.35 * std::sin (2 * pi * (6.0 * chorusPhase + o));
                    wl += 0.5 * tap (0, 10 + depth * (4 * wave (o) + fast)); wr += 0.5 * tap (1, 10 + depth * (4 * wave (o + 0.17) + fast));
                }
                break;
            case ChorusMode::dimension:     // two still, opposite taps, each crossed into the other side
            {
                const double a = tap (0, 9 + 1.6 * depth * wave (0)), b = tap (1, 9 - 1.6 * depth * wave (0));
                wl = a - 0.5 * b; wr = b - 0.5 * a; break;
            }
            case ChorusMode::microDetune:   // up to 20 cents down on the left, up on the right
            {
                const double window = 40.0, speed = (std::exp2 (20.0 * depth / 1200.0) - 1.0) * 1000.0 / window;
                detunePhase += speed / fs; detunePhase -= std::floor (detunePhase);
                for (int k = 0; k < 2; ++k)
                {
                    double p = detunePhase + 0.5 * k; p -= std::floor (p);
                    const double w = std::sin (pi * p);
                    wl += w * w * tap (0, 2 + window * p); wr += w * w * tap (1, 2 + window * (1 - p));
                }
                break;
            }
            case ChorusMode::off: case ChorusMode::count: break;
        }
        const double m = choOn * cur.choMix;
        x[0] = x[0] * (1 - 0.4 * m) + m * wl; x[1] = x[1] * (1 - 0.4 * m) + m * wr;
    }
    void delay (std::array<double, 2>& x) noexcept
    {
        const size_t mask = delayLine[0].size() - 1;
        delayPos = (delayPos + 1) & mask; delayValid = std::min (delayValid + 1, mask);
        // The cells at delayPos are written below, so a tap of d samples reads d - 1 further back.
        auto tap = [this] (size_t c, double part) { return read (delayLine[c], (delayPos - 1) & (delayLine[c].size() - 1), delayValid, std::max (1.0, dlySamples * part - 1.0)); };
        double wl = tap (0, 1), wr = tap (1, 1);
        dlyState[0] += dlyCoef * (wl - dlyState[0]); dlyState[1] += dlyCoef * (wr - dlyState[1]);
        const double fb = cur.dlyFeedback, bl = dlyState[0], br = dlyState[1];
        if (cur.delay == DelayMode::pingPong)
        {
            delayLine[0][delayPos] = 0.5 * (x[0] + x[1]) + fb * br;     // left, then right, then left ...
            delayLine[1][delayPos] = bl;
            wl = bl; wr = br;
        }
        else
        {
            delayLine[0][delayPos] = x[0] + fb * bl; delayLine[1][delayPos] = x[1] + fb * br;
            wl = bl; wr = br;
            if (cur.delay == DelayMode::multitap)
            {
                const double a = tap (0, 0.25) + tap (1, 0.25), b = tap (0, 0.5) + tap (1, 0.5), c = tap (0, 0.75) + tap (1, 0.75);
                wl = 0.8 * bl + 0.45 * a + 0.12 * b + 0.3 * c; wr = 0.8 * br + 0.12 * a + 0.4 * b + 0.12 * c;
            }
        }
        x[0] += dlyOn * cur.dlyMix * wl; x[1] += dlyOn * cur.dlyMix * wr;
    }

    FxParams target, cur;
    double fs = 48000;
    std::array<State, 2> hp, lp, bell, exciterHp;
    Coef hpC, lpC, eqC, excC;
    double eqK = 0, tiltLow = 1, tiltHigh = 1, tiltCoef = 0, gain = 1, makeup = 1, dlyCoef = 1, dlyTarget = 1000, dlySamples = 0;
    std::array<double, 2> tiltState {}, satLast {}, dcState {}, tapeState {}, dlyState {};
    std::array<std::vector<double>, 2> chorusLine, delayLine;
    size_t chorusPos = 0, delayPos = 0, chorusValid = 0, delayValid = 0;
    double chorusPhase = 0, detunePhase = 0, duckEnv = 0, killGain = 1;
    double hpMix = 0, lpMix = 0, eqMix = 0, satOn = 0, choOn = 0, dlyOn = 0;
};
} // namespace hs
