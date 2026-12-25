#include "HarmonicResonator.h"
#include <algorithm>
#include <cmath>

namespace hs
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr double ln1000 = 6.907755278982137;   // T60 -> time constant
constexpr double silence = 1.0e-12;            // energy: -120 dB

// Small deterministic generator, so a preset sounds the same every time.
double hash01 (std::uint32_t x) noexcept
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x / 4294967295.0;
}
double dbToGain (double db) noexcept { return std::pow (10.0, db / 20.0); }
}

void HarmonicResonator::prepare (double sampleRate)
{
    fs = sampleRate;
    voices.resize (kNumSlots);           // the only allocation; never on the audio thread
    for (int n = 0; n < kMaxPartials; ++n)
    {
        const auto u = (std::uint32_t) n;
        rndPitch[(size_t) n] = n == 0 ? 0.0 : 2.0 * hash01 (u * 4 + 11) - 1.0;
        rndLevel[(size_t) n] = 2.0 * hash01 (u * 4 + 12) - 1.0;
        rndOrder[(size_t) n] = hash01 (u * 4 + 13);
        rndPhase[(size_t) n] = 2.0 * pi * hash01 (u * 4 + 14);
    }
    cur = target;
    reset();
}

void HarmonicResonator::reset() noexcept
{
    for (auto& v : voices) v = Voice {};
    bend.fill (0); bendCur.fill (0); press.fill (0); pedal.fill (false);
    wheel = 0; phase = driftPhase = 0; tick = 0; counter = 0;
    cur = target;
    groups.fill (1); morphRatio.fill (1); morphNow = target.morph; bloomNow = target.bloom; lastVelocity = 0; lastNote = -1;
    mod.reset(); newestEnv = follower = 0;
    updateShared (0.0);
    ampFrom = amp; levelFrom = level; amountFrom = eff.envAmount;
}

double HarmonicResonator::bendRatio (int ch) const noexcept
{
    return std::exp2 (bendCur[(size_t) ch] * cur.bendRange / 12.0) * pitchRatio;
}

// Everything that is the same for all voices: frequency ratios, levels, panning.
void HarmonicResonator::updateShared (double dt) noexcept
{
    const double a = dt > 0 ? 1.0 - std::exp (-dt / 0.02) : 1.0;   // 20 ms smoothing
    auto s = [a] (double& c, double t) { c += a * (t - c); };
    s (cur.harmonics, target.harmonics); s (cur.density, target.density);
    s (cur.odd, target.odd);             s (cur.even, target.even);
    s (cur.tilt, target.tilt);           s (cur.spread, target.spread);
    s (cur.shift, target.shift);         s (cur.inharm, target.inharm);
    s (cur.detune, target.detune);       s (cur.randomDev, target.randomDev);
    s (cur.motion, target.motion);       s (cur.motionRate, target.motionRate);
    s (cur.decay, target.decay);         s (cur.release, target.release);
    s (cur.damping, target.damping);     s (cur.resonance, target.resonance);
    s (cur.excitation, target.excitation); s (cur.width, target.width);
    s (cur.bendRange, target.bendRange); s (cur.envSustain, target.envSustain);
    s (cur.envAmount, target.envAmount);
    cur.morphOn = target.morphOn; cur.morph = target.morph; cur.morphTime = target.morphTime;
    s (cur.morphAmount, target.morphOn ? target.morphAmount : 0.0); s (cur.morphCurve, target.morphCurve);
    s (cur.morphRandom, target.morphRandom); s (cur.morphVelocity, target.morphVelocity);
    s (cur.bloom, target.bloom); cur.bloomTime = target.bloomTime; cur.bloomCurve = target.bloomCurve;
    cur.bloomLow = target.bloomLow; cur.bloomHigh = target.bloomHigh; cur.bloomDensity = target.bloomDensity;
    cur.glideTime = target.glideTime; cur.glideAmount = target.glideAmount; cur.glideCurve = target.glideCurve; cur.glideLegato = target.glideLegato;
    cur.envAttack = target.envAttack; cur.envDecay = target.envDecay; cur.envRelease = target.envRelease;
    cur.attack = target.attack; cur.velocityAmt = target.velocityAmt;
    cur.maxTails = target.maxTails; cur.freeze = target.freeze;
    for (size_t c = 0; c < bend.size(); ++c) s (bendCur[c], bend[c]);

    // Modulation goes on top of the smoothed knob values.
    updateSources();
    mod.update (dt);
    eff = cur;
    auto add = [this] (double& v, ModDest d, double range, double lo, double hi)
    { v = std::clamp (v + range * mod.get (d), lo, hi); };
    auto scale = [this] (double& v, ModDest d, double lo, double hi)
    { v = std::clamp (v * std::exp2 (4.0 * mod.get (d)), lo, hi); };
    add (eff.harmonics, ModDest::harmonics, 63, 1, 64);   add (eff.density, ModDest::density, 1, 0, 1);
    add (eff.odd, ModDest::odd, 1, 0, 1);                 add (eff.even, ModDest::even, 1, 0, 1);
    add (eff.tilt, ModDest::tilt, 12, -24, 12);           add (eff.spread, ModDest::spread, 1, -1, 1);
    add (eff.shift, ModDest::shift, 1, -1, 1);            add (eff.inharm, ModDest::inharm, 1, 0, 1);
    add (eff.detune, ModDest::detune, 100, 0, 100);       add (eff.randomDev, ModDest::random, 1, 0, 1);
    add (eff.motion, ModDest::motion, 1, 0, 1);           add (eff.damping, ModDest::damping, 1, 0, 1);
    add (eff.resonance, ModDest::resonance, 1, 0, 1);     add (eff.excitation, ModDest::excitation, 24, -48, 24);
    add (eff.width, ModDest::width, 1, 0, 1);
    scale (eff.motionRate, ModDest::motionRate, 0.005, 20);
    scale (eff.decay, ModDest::decay, 0.02, 60);          scale (eff.release, ModDest::release, 0.02, 60);
    pitchRatio = std::exp2 (std::clamp (mod.get (ModDest::pitch), -2.0, 2.0));
    level = std::clamp (1.0 + mod.get (ModDest::level), 0.0, 2.0);

    bloomNow = std::clamp (eff.bloom + mod.get (ModDest::bloom), 0.0, 1.0);
    updateMorph (dt);

    phase += dt * eff.motionRate;   phase -= std::floor (phase);
    driftPhase += dt * 0.13;        // slow; wraps after 1000 cycles of the slowest term
    if (driftPhase > 1000.0) driftPhase -= 1000.0;

    const double motion = std::min (1.0, eff.motion + wheel);
    const double B = 0.004 * eff.inharm * eff.inharm;
    for (int i = 0; i < kMaxPartials; ++i)
    {
        const auto k = (size_t) i;
        const double n = i + 1.0;
        double r = std::pow (n, 1.0 + 0.25 * eff.spread) * std::sqrt ((1.0 + B * n * n) / (1.0 + B));
        if (i > 0) r += eff.shift;
        const double drift = std::sin (2.0 * pi * driftPhase * (1 + i % 5) + rndPhase[k]);
        const double cents = eff.detune * rndPitch[k]
                           + 25.0 * eff.randomDev * drift * (i > 0 ? 1.0 : 0.2)
                           + 6.0 * motion * std::sin (2.0 * pi * phase + rndPhase[k]);
        ratio[k] = std::max (0.05, r * morphRatio[k]) * std::exp2 (cents / 1200.0);

        const double side = i == 0 ? 0.0 : (i % 2 ? 1.0 : -1.0) * (0.45 + 0.55 * rndOrder[k]);
        const double angle = 0.25 * pi * (1.0 + std::clamp (eff.width * side, -1.0, 1.0));
        panL[k] = std::sqrt (2.0) * std::cos (angle);
        panR[k] = std::sqrt (2.0) * std::sin (angle);
    }
    computeLevels (cur, 0.0, base, true);       // knob positions set the overall loudness ...
    computeLevels (eff, motion, amp, false);    // ... so modulation is heard as a real change
    for (int i = 0; i < kMaxPartials; ++i) amp[(size_t) i] *= groups[(size_t) (i % 4)];
}

// Position 0..2 between three distributions of the partials. Mixing the logarithms of the
// frequencies makes every point in between a sensible spectrum.
void HarmonicResonator::updateMorph (double dt) noexcept
{
    double want = eff.morph + 2.0 * mod.get (ModDest::morph) + eff.morphVelocity * lastVelocity;
    if (eff.morphRandom > 0)
        want += eff.morphRandom * (std::sin (2 * pi * 0.37 * driftPhase + 1.0) + 0.6 * std::sin (2 * pi * 1.13 * driftPhase + 4.0));
    want = std::clamp (want, 0.0, 2.0);
    const double step = dt > 0 ? 2.0 * dt / std::max (0.005, eff.morphTime) : 2.0;
    morphNow += std::clamp (want - morphNow, -step, step);
    if (eff.morphAmount < 1e-6) { morphRatio.fill (1); return; }

    const double part = morphNow < 1.0 ? morphNow : morphNow - 1.0;
    const double x = std::pow (part, std::exp2 (-2.0 * eff.morphCurve));
    for (int i = 0; i < kMaxPartials; ++i)
    {
        const auto k = (size_t) i;
        const double octaves = std::log2 (i + 1.0);
        // B: the series opens up, as if every octave were 2.27 wide. C: stretched further and thrown about.
        const double b = 0.18 * octaves, c = 0.34 * octaves + (i > 0 ? 0.16 * rndPitch[k] : 0.0);
        const double shift = morphNow < 1.0 ? x * b : b + x * (c - b);
        morphRatio[k] = std::exp2 (eff.morphAmount * shift);
    }
}

double HarmonicResonator::voicePitch (const Voice& v) const noexcept
{
    double glide = 0;
    if (v.glidePos < 1.0) glide = v.glideStart * (1.0 - std::pow (v.glidePos, std::exp2 (-2.0 * eff.glideCurve)));
    return v.f0 * bendRatio (v.channel) * std::exp2 (glide / 12.0);
}

// Once per tick and voice: glide and bloom.
void HarmonicResonator::updateMovement (Voice& v, double dt) noexcept
{
    if (v.glidePos < 1.0) v.glidePos = std::min (1.0, v.glidePos + dt / std::max (0.001, eff.glideTime));

    v.bloomFrom = v.bloomTo;
    if (bloomNow < 1e-5) { v.bloomTo.fill (1); return; }
    // The clock starts with the first sound that reaches the note, not with the key.
    if (v.bloomAge > 0 || follower > 0.003) v.bloomAge += dt;
    const double p = std::pow (std::clamp (v.bloomAge / std::max (0.02, eff.bloomTime), 0.0, 1.0), std::exp2 (-2.0 * eff.bloomCurve));
    const double lo = std::min (eff.bloomLow, eff.bloomHigh), hi = std::max (eff.bloomLow, eff.bloomHigh);
    for (int i = 0; i < kMaxPartials; ++i)
    {
        const auto k = (size_t) i;
        const bool chosen = i + 1 >= lo - 0.5 && i + 1 <= hi + 0.5 && rndOrder[k] <= eff.bloomDensity;
        v.bloomTo[k] = chosen ? 1.0 + bloomNow * (2.0 * p - 1.0) : 1.0;     // from silence to twice the level
    }
}

// Level of every partial. Applied at the resonator outputs, so a change is heard at once
// even when the partial has a long decay.
void HarmonicResonator::computeLevels (const ResonatorParams& p, double motion,
                                       std::array<double, kMaxPartials>& dest, bool normalise) noexcept
{
    double power = 0;
    for (int i = 0; i < kMaxPartials; ++i)
    {
        const auto k = (size_t) i;
        double g = std::pow (i + 1.0, p.tilt / 6.0205999);
        g *= (i % 2 == 0) ? p.odd : p.even;                 // partial 1 is odd
        g *= std::clamp (p.harmonics - i, 0.0, 1.0);        // fades in/out, no steps
        if (i > 0) g *= std::clamp ((p.density - rndOrder[k]) * 12.0 + 1.0, 0.0, 1.0);
        power += g * g;
        const double drift = std::sin (2.0 * pi * driftPhase * (1 + i % 5) + rndPhase[k]);
        g *= dbToGain (9.0 * p.randomDev * (0.5 * rndLevel[k] + 0.5 * drift));
        g *= 1.0 - motion * 0.95 * (0.5 - 0.5 * std::sin (2.0 * pi * phase - 0.45 * i));
        dest[k] = g;
    }
    if (normalise) norm = power > 1e-9 ? 1.0 / std::sqrt (power) : 0.0;
    for (auto& g : dest) g = std::min (4.0, g * norm);
}

void HarmonicResonator::updateSources() noexcept
{
    const Voice* v = nullptr;                   // the latest note that is still sounding
    for (auto& x : voices)
        if (x.state != State::free && x.state != State::dying && (! v || x.age > v->age)) v = &x;
    newestEnv = v ? v->env : 0.0;
    if (v) lastVelocity = v->vel;
    mod.setGate (numHeld() > 0);
    mod.setSource (ModSource::envelope, newestEnv);
    if (v)
    {
        mod.setSource (ModSource::velocity, v->vel);
        mod.setSource (ModSource::note, std::clamp ((v->note - 60) / 36.0, -1.0, 1.0));
        mod.setSource (ModSource::aftertouch, std::max (press[(size_t) v->channel], v->poly));
    }
    mod.setSource (ModSource::wheel, wheel);
    mod.setSource (ModSource::inputLevel, std::clamp (1.0 + std::log10 (follower + 1e-9) * 20.0 / 48.0, 0.0, 1.0));
}

// One complex one-pole resonator per partial and channel:  z[t] = p z[t-1] + g x[t]
// with p = r e^{jw}. Changing w or r never makes the output jump, because |z| is
// kept. Panning acts on the input for the same reason; partial levels are ramped outputs.
void HarmonicResonator::updateVoice (Voice& v) noexcept
{
    double sum = 0;
    int last = 0;
    for (int i = 0; i < v.active; ++i)
    {
        const auto k = (size_t) i;
        double e = v.reL[k] * v.reL[k] + v.imL[k] * v.imL[k]
                 + v.reR[k] * v.reR[k] + v.imR[k] * v.imR[k];
        if (e < 1e-30) v.reL[k] = v.imL[k] = v.reR[k] = v.imR[k] = 0;  // no denormals
        else { e *= std::max (amp[k] * amp[k], 1e-6 * base[k] * base[k]); sum += e; if (e > silence * 1e-3) last = i + 1; }
    }
    v.energy = sum;
    const bool ringingOut = v.state == State::released || v.state == State::dying;
    const bool shut = eff.envAmount > 0.9999 && v.env < 1e-5;    // closed by the ADSR for good
    if (ringingOut && v.gate < 1e-4 && (sum < silence || shut)) { v.state = State::free; v.active = 0; return; }

    const double f0 = voicePitch (v);
    const bool frozen = eff.freeze && v.state != State::dying;
    const double t60 = v.state == State::dying ? 0.03
                     : v.state == State::released ? std::min (eff.release, eff.decay * 4.0) : eff.decay;
    const double velGain = 1.0 - eff.velocityAmt + eff.velocityAmt * v.vel * v.vel;
    const double touch = 1.0 + 1.5 * std::max (press[(size_t) v.channel], v.poly);
    const double drive = dbToGain (eff.excitation) * velGain * touch;

    // Highest pole angle we allow. Partials fade out over the last 10 %.
    const double fTop = std::min (0.45 * fs, 20000.0);
    int active = 0;
    for (int i = 0; i < kMaxPartials; ++i)
    {
        const auto k = (size_t) i;
        const double f = f0 * ratio[k];
        const double fade = std::clamp ((fTop - f) / (0.1 * fTop), 0.0, 1.0);
        double g = std::max (amp[k], base[k]) < 1e-6 ? 0.0 : fade;
        if (g == 0 && i >= last)
        {
            v.cr[k] = v.ci[k] = v.gl[k] = v.gr[k] = 0;
            v.reL[k] = v.imL[k] = v.reR[k] = v.imR[k] = 0;
            continue;
        }
        active = i + 1;

        const double t = v.state == State::dying ? t60
                       : std::max (0.02, t60 / (1.0 + 3.0 * eff.damping * eff.damping * f / 1000.0));
        const double x = ln1000 / (t * fs);
        // A partial pushed past the top must not keep ringing there and alias.
        const double r = fade == 0 ? 0.99 : frozen ? 1.0 : std::exp (-x);
        const double w = 2.0 * pi * std::min (f, 0.49 * fs) / fs;
        v.cr[k] = r * std::cos (w);
        v.ci[k] = r * std::sin (w);

        // resonance 0: a sine on the partial passes at unity whatever the decay.
        // resonance 1: equal energy from broadband input whatever the decay.
        const double in = 2.0 * x * std::pow (std::max (1.0, 6900.0 * t), 0.5 * eff.resonance);
        g *= frozen ? 0.0 : in * drive;
        v.gl[k] = g * panL[k];
        v.gr[k] = g * panR[k];
    }
    v.active = active;
}

void HarmonicResonator::renderVoice (Voice& v, const double* inL, const double* inR,
                                     double* outL, double* outR, int n) noexcept
{
    std::fill (voiceL.begin(), voiceL.begin() + n, 0.0);
    std::fill (voiceR.begin(), voiceR.begin() + n, 0.0);
    const double timeS = v.gateTarget > v.gate ? std::max (0.001, eff.attack) : 0.008;
    const double c = 1.0 - std::exp (-1.0 / (timeS * fs));
    for (int i = 0; i < n; ++i)
    {
        v.gate += c * (v.gateTarget - v.gate);
        tmpL[(size_t) i] = inL[i] * v.gate;
        tmpR[(size_t) i] = inR[i] * v.gate;
    }

    constexpr int W = 8;    // partials per pass; fixed-size loops the compiler vectorises
    for (int b = 0; b < v.active; b += W)
    {
        double cr[W], ci[W], gl[W], gr[W], aL[W], bL[W], aR[W], bR[W], w[W], dw[W];
        for (int k = 0; k < W; ++k)
        {
            const auto j = (size_t) (b + k);
            cr[k] = v.cr[j]; ci[k] = v.ci[j]; gl[k] = v.gl[j]; gr[k] = v.gr[j];
            aL[k] = v.reL[j]; bL[k] = v.imL[j]; aR[k] = v.reR[j]; bR[k] = v.imR[j];
            const double from = ampFrom[j] * v.bloomFrom[j], to = amp[j] * v.bloomTo[j];
            dw[k] = (to - from) / kControlTick; w[k] = from + dw[k] * tick;
        }
        for (int i = 0; i < n; ++i)
        {
            const double xl = tmpL[(size_t) i], xr = tmpR[(size_t) i];
            for (int k = 0; k < W; ++k)
            {
                const double t = aL[k] * cr[k] - bL[k] * ci[k] + xl * gl[k];
                bL[k] = aL[k] * ci[k] + bL[k] * cr[k];
                aL[k] = t;
            }
            for (int k = 0; k < W; ++k)
            {
                const double t = aR[k] * cr[k] - bR[k] * ci[k] + xr * gr[k];
                bR[k] = aR[k] * ci[k] + bR[k] * cr[k];
                aR[k] = t;
            }
            double sl[W], sr[W];
            for (int k = 0; k < W; ++k) { w[k] += dw[k]; sl[k] = aL[k] * w[k]; sr[k] = aR[k] * w[k]; }
            voiceL[(size_t) i] += ((sl[0] + sl[1]) + (sl[2] + sl[3])) + ((sl[4] + sl[5]) + (sl[6] + sl[7]));
            voiceR[(size_t) i] += ((sr[0] + sr[1]) + (sr[2] + sr[3])) + ((sr[4] + sr[5]) + (sr[6] + sr[7]));
        }
        for (int k = 0; k < W; ++k)
        {
            const auto j = (size_t) (b + k);
            v.reL[j] = aL[k]; v.imL[j] = bL[k]; v.reR[j] = aR[k]; v.imR[j] = bR[k];
        }
    }
    applyEnvelope (v, n);
    for (int i = 0; i < n; ++i) { outL[i] += voiceL[(size_t) i]; outR[i] += voiceR[(size_t) i]; }
}

// Linear attack, exponential decay and release (each reaches -60 dB of its way in the set time).
void HarmonicResonator::applyEnvelope (Voice& v, int n) noexcept
{
    const bool open = v.state == State::held || v.state == State::sustained;
    const double up = 1.0 / (std::max (0.001, eff.envAttack) * fs);
    const double down = 1.0 - std::exp (-ln1000 / (std::max (0.005, eff.envDecay) * fs));
    const double rel = 1.0 - std::exp (-ln1000 / (std::max (0.005, eff.envRelease) * fs));
    const double da = (eff.envAmount - amountFrom) / kControlTick;
    double amount = amountFrom + da * tick;
    for (int i = 0; i < n; ++i)
    {
        if (! open)               v.env -= rel * v.env;
        else if (v.envDecaying)   v.env += down * (eff.envSustain - v.env);
        else if ((v.env += up) >= 1.0) { v.env = 1.0; v.envDecaying = true; }
        amount += da;
        const double g = 1.0 - amount + amount * v.env;
        voiceL[(size_t) i] *= g; voiceR[(size_t) i] *= g;
    }
}

void HarmonicResonator::process (const double* inL, const double* inR,
                                 double* outL, double* outR, int n) noexcept
{
    std::fill (outL, outL + n, 0.0);
    std::fill (outR, outR + n, 0.0);
    int pos = 0;
    while (pos < n)
    {
        if (tick == 0)      // runs on its own clock, so results do not depend on buffer size
        {
            ampFrom = amp; levelFrom = level; amountFrom = eff.envAmount;
            updateShared (kControlTick / fs);
            enforceLimits();
            for (auto& v : voices)
                if (v.state != State::free) { updateMovement (v, kControlTick / fs); updateVoice (v); }
        }
        const int m = std::min (n - pos, kControlTick - tick);
        for (auto& v : voices)
            if (v.state != State::free)
                renderVoice (v, inL + pos, inR + pos, outL + pos, outR + pos, m);
        const double fall = std::exp (-1.0 / (0.12 * fs)), dl = (level - levelFrom) / kControlTick;
        double lv = levelFrom + dl * tick;
        for (int i = pos; i < pos + m; ++i)
        {
            follower = std::max ({ std::abs (inL[i]), std::abs (inR[i]), follower * fall });
            lv += dl; outL[i] *= lv; outR[i] *= lv;
        }
        tick = (tick + m) % kControlTick;
        pos += m;
    }
}

// ---- notes ---------------------------------------------------------------

void HarmonicResonator::release (Voice& v) noexcept
{
    v.state = State::released;
    v.gateTarget = 0;
    updateVoice (v);
}

void HarmonicResonator::enforceLimits() noexcept
{
    // Tails over the limit: the quietest fade out first.
    for (int excess = numTails() - cur.maxTails; excess > 0; --excess)
    {
        Voice* q = nullptr;
        for (auto& v : voices)
            if (v.state == State::released && (! q || v.energy < q->energy)) q = &v;
        if (q) q->state = State::dying;
    }
}

HarmonicResonator::Voice& HarmonicResonator::allocate() noexcept
{
    if (numHeld() >= kMaxHeld)          // steal the oldest held note; it fades in 30 ms
    {
        Voice* o = nullptr;
        for (auto& v : voices)
            if ((v.state == State::held || v.state == State::sustained) && (! o || v.age < o->age)) o = &v;
        if (o) { o->state = State::dying; o->gateTarget = 0; updateVoice (*o); }
    }
    for (auto& v : voices) if (v.state == State::free) return v;

    // Every slot busy: reuse the quietest one that is already on its way out.
    Voice* q = nullptr;
    for (auto& v : voices)
        if ((v.state == State::dying || v.state == State::released) && (! q || v.energy < q->energy)) q = &v;
    return q ? *q : voices.front();
}

void HarmonicResonator::noteOn (int ch, int note, float velocity) noexcept
{
    if (voices.empty()) return;
    if (velocity <= 0.0f) { noteOff (ch, note); return; }
    for (auto& v : voices)              // same key again: the old resonance becomes a tail
        if ((v.state == State::held || v.state == State::sustained) && v.channel == ch && v.note == note)
            release (v);

    const bool legato = numHeld() > 0;
    Voice& v = allocate();
    v = Voice {};
    v.bloomFrom.fill (1.0 - (bloomNow > 1e-5 ? bloomNow : 0.0)); v.bloomTo = v.bloomFrom;
    v.channel = ch; v.note = note; v.vel = velocity; v.age = ++counter;
    v.f0 = 440.0 * std::exp2 ((note - 69) / 12.0);
    if (target.glideTime > 0.001 && lastNote >= 0 && lastNote != note && (legato || ! target.glideLegato))
    {
        v.glideStart = (lastNote - note) * target.glideAmount; v.glidePos = 0;
    }
    lastNote = note;
    v.state = State::held; v.gateTarget = 1;
    mod.noteOn();
    updateVoice (v);
}

void HarmonicResonator::noteOff (int ch, int note) noexcept
{
    for (auto& v : voices)
        if (v.state == State::held && v.channel == ch && v.note == note)
        {
            if (pedal[(size_t) ch]) v.state = State::sustained;
            else release (v);
        }
}

void HarmonicResonator::sustain (int ch, bool down) noexcept
{
    pedal[(size_t) ch] = down;
    if (! down)
        for (auto& v : voices)
            if (v.state == State::sustained && v.channel == ch) release (v);
}

void HarmonicResonator::pitchBend (int ch, double b) noexcept { bend[(size_t) ch] = b; }
void HarmonicResonator::pressure (int ch, double p) noexcept  { press[(size_t) ch] = p; }
void HarmonicResonator::polyPressure (int ch, int note, double p) noexcept
{
    for (auto& v : voices)
        if (v.state != State::free && v.channel == ch && v.note == note) v.poly = p;
}

void HarmonicResonator::allNotesOff() noexcept
{
    pedal.fill (false);
    for (auto& v : voices)
        if (v.state == State::held || v.state == State::sustained) release (v);
}

void HarmonicResonator::fadeAll() noexcept
{
    for (auto& v : voices)
        if (v.state == State::released) v.state = State::dying;
        else if (v.state == State::held || v.state == State::sustained)
        {
            // Held notes stay playable: only what they have stored is let go.
            const Voice old = v;
            for (auto& s : voices)
                if (s.state == State::free) { s = old; s.state = State::dying; s.gateTarget = 0; updateVoice (s); break; }
            v.reL.fill (0); v.imL.fill (0); v.reR.fill (0); v.imR.fill (0);
        }
}

// ---- information for the display -------------------------------------------

int HarmonicResonator::numHeld() const noexcept
{
    return (int) std::count_if (voices.begin(), voices.end(), [] (const Voice& v)
        { return v.state == State::held || v.state == State::sustained; });
}
int HarmonicResonator::numTails() const noexcept
{
    return (int) std::count_if (voices.begin(), voices.end(), [] (const Voice& v)
        { return v.state == State::released; });
}
int HarmonicResonator::numActivePartials() const noexcept
{
    int n = 0;
    for (auto& v : voices) if (v.state != State::free) n += v.active;
    return n;
}
double HarmonicResonator::partialFrequency (int note, int i) const noexcept
{
    return 440.0 * std::exp2 ((note - 69) / 12.0) * ratio[(size_t) i];
}

void HarmonicResonator::getSpectrum (std::array<float, kSpectrumBins>& m) const noexcept
{
    m.fill (0);
    for (auto& v : voices)
    {
        if (v.state == State::free) continue;
        const double f0 = voicePitch (v), env = 1.0 - eff.envAmount + eff.envAmount * v.env;
        for (int i = 0; i < v.active; ++i)
        {
            const auto k = (size_t) i;
            const double g = amp[k] * v.bloomTo[k] * env * level;
            const double e = g * g * (v.reL[k] * v.reL[k] + v.imL[k] * v.imL[k]
                                    + v.reR[k] * v.reR[k] + v.imR[k] * v.imR[k]);
            if (e < silence) continue;
            const int b = (int) (kSpectrumBins * std::log10 (f0 * ratio[k] / 20.0) / 3.0);
            if (b >= 0 && b < kSpectrumBins) m[(size_t) b] += (float) (0.5 * e);
        }
    }
    for (auto& x : m) x = std::sqrt (x);
}

// ---- limiter ---------------------------------------------------------------

void SafetyLimiter::prepare (double sampleRate) noexcept
{
    rel = std::exp (-1.0 / (0.25 * sampleRate));
    env = 0;
}

void SafetyLimiter::process (double* l, double* r, int n) noexcept
{
    constexpr double ceiling = 0.9;
    for (int i = 0; i < n; ++i)
    {
        env = std::max ({ std::abs (l[i]), std::abs (r[i]), env * rel, 1e-15 });
        if (env > ceiling) { const double g = ceiling / env; l[i] *= g; r[i] *= g; }
    }
}
} // namespace hs
