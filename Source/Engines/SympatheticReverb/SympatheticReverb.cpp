#include "SympatheticReverb.h"
#include <bit>

namespace hs
{
namespace
{
constexpr double pi = 3.14159265358979323846, ln1000 = 6.907755278982137;
constexpr int kTick = 64;
constexpr double kBack = 1.0;
constexpr double maxLine = 0.25, maxPre = 0.25, maxEarly = 0.16;    // seconds

struct Character { double line, hf, early, diffuse, earlyGain; };   // s, damping factor, s, s, gain
constexpr std::array<Character, (size_t) SpaceMode::count> characters { {
    { 0.0070, 0.75, 0.018, 0.0021, 1.0 },    // room: close walls, bright, strong early part
    { 0.0115, 0.55, 0.030, 0.0034, 0.8 },    // chamber: denser, smooth
    { 0.0240, 1.00, 0.065, 0.0052, 0.6 },    // hall
    { 0.0380, 1.35, 0.120, 0.0075, 0.4 },    // cathedral: late, dark, wide
    { 0.0310, 0.35, 0.080, 0.0080, 0.3 } } };// infinite: no loss, almost no damping

// Ratios of the 16 delay lines, irregular so that no pitch of their own stands out.
constexpr std::array<double, kLines> ratios { 1.0, 1.0873, 1.1719, 1.2741, 1.3627, 1.4861, 1.5983, 1.7237,
                                              1.8539, 1.9891, 2.1433, 2.3071, 2.4919, 2.7043, 2.9327, 3.1897 };
constexpr std::array<double, 10> tapL { 0.061, 0.143, 0.211, 0.302, 0.389, 0.477, 0.588, 0.701, 0.842, 0.991 };
constexpr std::array<double, 10> tapR { 0.083, 0.127, 0.239, 0.281, 0.417, 0.503, 0.561, 0.738, 0.811, 0.964 };
constexpr std::array<double, 10> tapG { 0.62, -0.55, 0.49, 0.44, -0.39, 0.34, -0.30, 0.26, 0.22, -0.18 };

double hash01 (std::uint32_t x) noexcept
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x / 4294967295.0;
}
void hadamard (std::array<double, kLines>& v) noexcept      // energy preserving
{
    for (size_t h = 1; h < kLines; h *= 2)
        for (size_t i = 0; i < kLines; i += 2 * h)
            for (size_t j = i; j < i + h; ++j)
            { const double a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
    for (auto& x : v) x *= 0.25;
}
}

void SympatheticReverb::Ring::resize (int minimum)
{
    const auto n = std::bit_ceil ((size_t) std::max (8, minimum + 8));
    data.assign (n, 0.0); mask = n - 1; pos = 0;
}

void SympatheticReverb::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& l : line) l.resize ((int) (maxLine * fs));
    for (auto& d : diffuser) d.ring.resize ((int) (0.04 * fs));
    preL.resize ((int) ((maxPre + maxEarly) * fs)); preR.resize ((int) ((maxPre + maxEarly) * fs));
    hpCoef = 1.0 - std::exp (-2 * pi * 25.0 / fs);
    reset();
}

void SympatheticReverb::reset() noexcept
{
    for (auto& l : line) std::fill (l.data.begin(), l.data.end(), 0.0);
    for (auto& d : diffuser) std::fill (d.ring.data.begin(), d.ring.data.end(), 0.0);
    std::fill (preL.data.begin(), preL.data.end(), 0.0); std::fill (preR.data.begin(), preR.data.end(), 0.0);
    for (auto* a : { &cr, &ci, &gn, &out, &gc, &gs, &reL, &imL, &reR, &imR }) a->fill (0);
    energy.fill (0); gate.fill (0); used.fill (false); listening.fill (false); pedalHeld.fill (false);
    bend.fill (0); bendCur.fill (0); pedal.fill (false); fbL.fill (0); fbR.fill (0); lineState.fill (0);
    len.fill (0); tick = ticks = clearLeft = 0; empty = true;
    follower = inPeak = backPeak = 0; guard = guardFrom = 1;
    lfo = hpL = hpR = loopPeak = 0; loopScale = muteGain = 1; share.fill (1);
    cur = target;
}

void SympatheticReverb::clear() noexcept
{
    if (! empty) clearLeft = (int) ((maxLine + maxPre + maxEarly + 0.05) * fs / kTick) + 1;      // in ticks
    for (size_t i = 0; i < kMaxModes; ++i)
        if (! listening[i]) used[i] = false;
}

// ---- tuned network ----------------------------------------------------------

void SympatheticReverb::noteOn (int ch, int note, float velocity) noexcept
{
    if (velocity <= 0) { noteOff (ch, note); return; }
    const int want = std::clamp ((int) std::lround (target.modes), 1, 32);
    for (int p = 1; p <= want; ++p)
    {
        // Prefer: the same string again, a free mode, the quietest ringing one,
        // and at last the highest partial of a held note.
        int best = -1; double score = -1;
        for (int i = 0; i < kMaxModes; ++i)
        {
            const auto k = (size_t) i;
            double s;
            if (used[k] && modeNote[k] == note && modeChannel[k] == ch)
            {
                if (modePartial[k] != p) continue;
                s = 1e9;
            }
            else if (! used[k])         s = 1e6;
            else if (! listening[k])    s = 1e3 / (1.0 + energy[k] * 1e3);
            else if (modePartial[k] > p) s = 1e-3 * modePartial[k];
            else continue;
            if (s > score) { score = s; best = i; }
        }
        if (best < 0) break;            // 128 lower partials are already in use
        const auto k = (size_t) best;
        if (score < 1e8) { reL[k] = imL[k] = reR[k] = imR[k] = 0; gate[k] = 0; energy[k] = 0; }
        used[k] = listening[k] = true; pedalHeld[k] = false;
        modeNote[k] = note; modeChannel[k] = ch; modePartial[k] = p;
        vel[k] = 0.5 + 0.5 * velocity;
    }
    updateNetwork();
    updateLoopGain();
}

void SympatheticReverb::noteOff (int ch, int note) noexcept
{
    for (size_t i = 0; i < kMaxModes; ++i)
        if (listening[i] && modeNote[i] == note && modeChannel[i] == ch)
        {
            if (pedal[(size_t) ch]) pedalHeld[i] = true;
            else listening[i] = false;
        }
}
void SympatheticReverb::sustain (int ch, bool down) noexcept
{
    pedal[(size_t) ch] = down;
    if (! down)
        for (size_t i = 0; i < kMaxModes; ++i)
            if (pedalHeld[i] && modeChannel[i] == ch) { pedalHeld[i] = listening[i] = false; }
}
void SympatheticReverb::allNotesOff() noexcept { pedal.fill (false); pedalHeld.fill (false); listening.fill (false); }
int SympatheticReverb::numModes() const noexcept { return (int) std::count (used.begin(), used.end(), true); }

void SympatheticReverb::updateNetwork() noexcept
{
    for (size_t i = 0; i < kMaxModes; ++i)
    {
        if (! used[i]) { gn[i] = out[i] = gc[i] = gs[i] = cr[i] = ci[i] = reL[i] = imL[i] = reR[i] = imR[i] = 0; continue; }
        energy[i] = reL[i] * reL[i] + imL[i] * imL[i] + reR[i] * reR[i] + imR[i] * imR[i];
        gate[i] += 0.12 * ((listening[i] ? 1.0 : 0.0) - gate[i]);
        if (energy[i] < 1e-30) reL[i] = imL[i] = reR[i] = imR[i] = 0;
        if (! listening[i] && energy[i] < 1e-12 && gate[i] < 1e-4) { used[i] = false; continue; }

        const double n = modePartial[i];
        const double cents = i % 2 ? 30.0 : -30.0;
        const double f = 440.0 * std::exp2 ((modeNote[i] - 69 + bendCur[(size_t) modeChannel[i]] * cur.bendRange) / 12.0) * n
                       * std::exp2 (cur.overlap * cents * (0.4 + 0.6 * hash01 ((std::uint32_t) (modeNote[i] * 37 + modePartial[i]))) / 1200.0);
        freq[i] = f;
        const double top = std::min (0.45 * fs, 18000.0);
        const double t = std::max (0.03, cur.netDecay / (1.0 + 3.0 * cur.netDamping * cur.netDamping * f / 1000.0));
        const double x = ln1000 / (t * fs);
        const double r = f > top ? 0.9 : cur.freeze ? 1.0 : std::exp (-x);
        const double w = 2 * pi * std::min (f, 0.49 * fs) / fs;
        bandwidth[i] = x;
        cr[i] = r * std::cos (w); ci[i] = r * std::sin (w);
        gn[i] = f > top || cur.freeze ? 0.0 : 2.0 * x * gate[i] * vel[i];      // a sine on the mode passes at unity
        out[i] = f > top ? 0.0 : 1.0 / std::sqrt (n);
        // The returning signal is 64 samples old. Turning it by that much puts it back
        // in phase with this mode, so coupling always adds to the ring.
        gc[i] = gn[i] * share[i] * std::cos (w * kTick);
        gs[i] = gn[i] * share[i] * std::sin (w * kTick);
    }
}

// share[i] = 1 / (gain of the whole network at the frequency of mode i). It keeps the
// loop below one at every mode, however many notes have that partial in common.
void SympatheticReverb::updateLoopGain() noexcept
{
    if (target.link <= 0 && target.feedback <= 0 && cur.link < 1e-4 && cur.feedback < 1e-4) return;
    for (size_t i = 0; i < kMaxModes; ++i)
    {
        if (! used[i]) continue;
        double sum = 0;
        for (size_t j = 0; j < kMaxModes; ++j)
            if (used[j])
            {
                const double d = 2 * pi * (freq[i] - freq[j]) / fs;
                sum += out[j] * bandwidth[j] / std::sqrt (bandwidth[j] * bandwidth[j] + d * d);
            }
        share[i] = 1.0 / std::max (0.1, sum);
    }
}

void SympatheticReverb::renderNetwork (const double* inL, const double* inR, const double* backL, const double* backR, double* oL, double* oR, int n) noexcept
{
    std::fill (oL, oL + n, 0.0); std::fill (oR, oR + n, 0.0);
    constexpr size_t W = 8;
    for (size_t b = 0; b < kMaxModes; b += W)
    {
        bool any = false;
        for (size_t k = b; k < b + W; ++k) any = any || used[k];
        if (! any) continue;
        double c[W], s[W], g[W], o[W], p[W], q[W], aL[W], bL[W], aR[W], bR[W];
        for (size_t k = 0; k < W; ++k)
        {
            c[k] = cr[b + k]; s[k] = ci[b + k]; g[k] = gn[b + k]; o[k] = out[b + k]; p[k] = gc[b + k]; q[k] = gs[b + k];
            aL[k] = reL[b + k]; bL[k] = imL[b + k]; aR[k] = reR[b + k]; bR[k] = imR[b + k];
        }
        for (int i = 0; i < n; ++i)
        {
            for (size_t k = 0; k < W; ++k) { const double t = aL[k] * c[k] - bL[k] * s[k] + inL[i] * g[k] + backL[i] * p[k]; bL[k] = aL[k] * s[k] + bL[k] * c[k] + backL[i] * q[k]; aL[k] = t; }
            for (size_t k = 0; k < W; ++k) { const double t = aR[k] * c[k] - bR[k] * s[k] + inR[i] * g[k] + backR[i] * p[k]; bR[k] = aR[k] * s[k] + bR[k] * c[k] + backR[i] * q[k]; aR[k] = t; }
            double l = 0, r = 0;
            for (size_t k = 0; k < W; ++k) { l += aL[k] * o[k]; r += aR[k] * o[k]; }
            oL[i] += l; oR[i] += r;
        }
        for (size_t k = 0; k < W; ++k) { reL[b + k] = aL[k]; imL[b + k] = bL[k]; reR[b + k] = aR[k]; imR[b + k] = bR[k]; }
    }
}

// ---- per tick -----------------------------------------------------------------

void SympatheticReverb::updateTick (const ModMatrix& mod) noexcept
{
    const double dt = kTick / fs, a = 1.0 - std::exp (-dt / 0.02), slow = 1.0 - std::exp (-dt / 0.15);
    const bool first = len[0] == 0;
    auto s = [&] (double& c, double t, double k) { c += (first ? 1.0 : k) * (t - c); };
    auto m = [&mod] (double v, ModDest d) { return std::clamp (v + mod.get (d), 0.0, 1.0); };
    s (cur.size, m (target.size, ModDest::revSize), slow);
    s (cur.decay, std::clamp (target.decay * std::exp2 (4 * mod.get (ModDest::revDecay)), 0.1, 60.0), a);
    s (cur.preDelay, target.preDelay, slow);              s (cur.diffusion, target.diffusion, a);
    s (cur.damping, m (target.damping, ModDest::revDamping), a);
    s (cur.early, target.early, a);                       s (cur.late, target.late, a);
    s (cur.modDepth, target.freeze ? 0.0 : target.modDepth, a);   s (cur.modRate, target.modRate, a);
    s (cur.width, target.width, a);                       s (cur.sympathy, m (target.sympathy, ModDest::sympathy), a);
    s (cur.netDecay, std::clamp (target.netDecay * std::exp2 (4 * mod.get (ModDest::netDecay)), 0.05, 60.0), a);
    s (cur.netDamping, target.netDamping, a);             s (cur.overlap, target.overlap, a);
    s (cur.link, target.link, a);                         s (cur.feedback, m (target.feedback, ModDest::revFeedback), a);
    s (cur.bendRange, target.bendRange, a);
    cur.freeze = target.freeze; cur.mode = target.mode;
    for (size_t c = 0; c < bend.size(); ++c) s (bendCur[c], bend[c], a);

    updateNetwork();
    if (++ticks % 8 == 0) updateLoopGain();

    const auto& ch = characters[(size_t) cur.mode];
    const bool endless = cur.freeze || cur.mode == SpaceMode::infinite;
    const double scale = ch.line * 0.6 * std::exp2 (1.5 * cur.size);
    lfo += dt * cur.modRate; lfo -= std::floor (lfo);
    const double depth = 0.0012 * fs * cur.modDepth / std::max (1.0, cur.modRate);
    const double hfTime = std::max (0.05, cur.decay / (1.0 + 8.0 * cur.damping * cur.damping * ch.hf));
    double meanLoss = 0;
    for (size_t i = 0; i < kLines; ++i)
    {
        const double want = std::round (scale * ratios[i] * fs);
        if (first) len[i] = want;
        len[i] += slow * (want - len[i]);
        if (std::abs (want - len[i]) < 0.01) len[i] = want;        // whole samples lose nothing
        const double wobble = cur.modDepth < 1e-4 ? 0.0 : depth * std::sin (2 * pi * (lfo + (double) i * 0.6180339887));
        lenFrom[i] = first ? len[i] + wobble : lenTo[i];
        lenTo[i] = std::clamp (len[i] + wobble, 4.0, maxLine * fs - 4.0);

        const double d = len[i] / fs;
        const double g = endless ? 1.0 : std::pow (10.0, -3.0 * d / cur.decay);
        double lp = 0;                          // one pole with the right loss at 5 kHz
        const double R = cur.freeze ? 1.0 : std::pow (10.0, -3.0 * d * (1.0 / hfTime - 1.0 / cur.decay) * (cur.mode == SpaceMode::infinite ? 0.1 : 1.0));
        if (R < 0.99999)
        {
            const double cw = std::cos (2 * pi * 5000.0 / fs), q = 1 - R * R, p = 1 - R * R * cw;
            lp = (p - std::sqrt (std::max (0.0, p * p - q * q))) / q;
        }
        lineGain[i] = g; lineLp[i] = lp;
        meanLoss += (1.0 - g * g) / kLines;
    }
    const double loss = std::max (meanLoss, 0.004);
    outNorm = (cur.mode == SpaceMode::infinite ? 0.9 : 0.5) * std::pow (loss, 0.35);
    fbNorm = std::sqrt (loss) / 1.4;        // unity on average, whatever the decay
    inputGain = cur.freeze ? 0.0 : cur.mode == SpaceMode::infinite ? 0.5 : 1.0;
    erScale = ch.early * (0.6 + 0.6 * cur.size) * fs;
    preFrom = first ? cur.preDelay * fs : preLen; preLen = cur.preDelay * fs;
    for (size_t i = 0; i < 4; ++i)
        for (size_t c = 0; c < 2; ++c)
            diffuser[i + 4 * c].length = (size_t) std::max (1.0, ch.diffuse * fs * (0.45 + 0.37 * (double) i) * (c ? 1.063 : 1.0));

    // Energy that keeps piling up (Infinite, strong feedback) is held at full scale.
    loopScale = loopPeak > 1.0 ? 1.0 / loopPeak : 1.0;
    loopPeak = 0;

    // Howl guard. Some room and note combinations have a loop gain above one at a single
    // frequency. What returns may therefore never be louder than 18 dB below the latest input
    // level, and that limit itself falls. So the tail always dies, at any setting.
    const double fallTime = endless ? 600.0 : 1.6 * std::max (cur.decay, cur.netDecay);
    follower = std::max (inPeak, follower * std::exp (-ln1000 * dt / fallTime));
    guardFrom = guard;
    guard = std::min ({ 1.0, guard * 1.02 + 1e-6, 0.12 * follower / (backPeak + 1e-12) });
    inPeak = backPeak = 0;

    makeup = 2.2 * std::pow (std::max (1.0, 6900.0 * cur.netDecay), 0.22);
    directGain = std::cos (0.5 * pi * cur.sympathy);
    netGain = makeup * std::sin (0.5 * pi * cur.sympathy);
    showGain = netGain;
    if (clearLeft > 0 && --clearLeft == 0) empty = true;
}

// ---- the space ------------------------------------------------------------------

void SympatheticReverb::renderSpace (const double* inL, const double* inR, double* oL, double* oR, int n) noexcept
{
    const bool flushing = clearLeft > 0;
    const double feed = flushing ? 0.0 : inputGain, keep = flushing ? 0.0 : loopScale;
    const double muteStep = 1.0 - std::exp (-1.0 / (0.004 * fs)), early = cur.early * characters[(size_t) cur.mode].earlyGain;
    const double g = 0.75 * cur.diffusion;
    std::array<double, kLines> v, d, step;
    for (size_t k = 0; k < kLines; ++k)
    {
        step[k] = (lenTo[k] - lenFrom[k]) / kTick;
        d[k] = lenFrom[k] + step[k] * tick;
    }
    const double preStep = (preLen - preFrom) / kTick;
    double pre = preFrom + preStep * tick;
    for (int i = 0; i < n; ++i)
    {
        hpL += hpCoef * (inL[i] - hpL); hpR += hpCoef * (inR[i] - hpR);
        preL.push (feed * (inL[i] - hpL)); preR.push (feed * (inR[i] - hpR));
        pre += preStep;
        double eL = 0, eR = 0;
        for (size_t k = 0; k < tapG.size(); ++k)
        {
            eL += tapG[k] * preL.at ((size_t) (pre + tapL[k] * erScale));
            eR += tapG[k] * preR.at ((size_t) (pre + tapR[k] * erScale));
        }
        double l = preL.cubic (std::max (1.0, pre)), r = preR.cubic (std::max (1.0, pre));
        for (size_t k = 0; k < 4; ++k) { l = diffuser[k].process (l, g); r = diffuser[k + 4].process (r, g); }

        double sl = 0, sr = 0;
        for (size_t k = 0; k < kLines; ++k)
        {
            d[k] += step[k];
            const double x = line[k].cubic (d[k] - 1.0) * lineGain[k];
            lineState[k] = x + lineLp[k] * (lineState[k] - x);
            v[k] = lineState[k];
            loopPeak = std::max (loopPeak, std::abs (v[k]));
            // Two orthogonal sign patterns: left and right share no common sum.
            sl += (k & 1) ? -v[k] : v[k];
            sr += ((k >> 1) & 1) ? -v[k] : v[k];
        }
        hadamard (v);
        for (size_t k = 0; k < kLines; ++k)
            line[k].push (keep * v[k] + 0.35 * ((k & 1) ? r : l) * ((k & 4) ? -1.0 : 1.0));

        const double lL = sl * outNorm * cur.late, lR = sr * outNorm * cur.late;
        const auto slot = (size_t) (tick + i);
        xL[slot] = sl * fbNorm; xR[slot] = sr * fbNorm;           // what goes back to the network

        muteGain += muteStep * ((flushing ? 0.0 : 1.0) - muteGain);
        const double a = (lL + early * eL) * muteGain, b = (lR + early * eR) * muteGain;
        const double mid = 0.5 * (a + b), side = 0.5 * (a - b) * cur.width;
        oL[i] = mid + side; oR[i] = mid - side;
    }
}

void SympatheticReverb::process (const double* inL, const double* inR, double* oL, double* oR, int n, const ModMatrix& mod) noexcept
{
    int pos = 0;
    if (clearLeft == 0) empty = false;
    while (pos < n)
    {
        if (tick == 0) updateTick (mod);
        const int m = std::min (n - pos, kTick - tick);
        std::array<double, kTick> a, b;
        renderNetwork (inL + pos, inR + pos, fbL.data() + tick, fbR.data() + tick, netL.data(), netR.data(), m);  // written 64 samples ago
        for (int i = 0; i < m; ++i)
        {
            const auto k = (size_t) i;
            a[k] = directGain * inL[pos + i] + netGain * netL[k];
            b[k] = directGain * inR[pos + i] + netGain * netR[k];
        }
        renderSpace (a.data(), b.data(), oL + pos, oR + pos, m);

        // tanh bounds whatever returns, so the loop cannot run away numerically.
        const double link = 0.92 * std::sqrt (cur.link) * (1.0 - 0.6 * cur.feedback),
                     back = clearLeft > 0 ? 0.0 : kBack * (1.0 - link) * cur.feedback / std::max (1.0, netGain);
        for (int i = 0; i < m; ++i)
        {
            const auto k = (size_t) i, s = (size_t) (tick + i);
            const double l = link * netL[k] + back * xL[s], r = link * netR[k] + back * xR[s];
            const double hold = guardFrom + (guard - guardFrom) * (tick + i + 1) / kTick;
            inPeak = std::max ({ inPeak, std::abs (inL[pos + i]), std::abs (inR[pos + i]) });
            backPeak = std::max ({ backPeak, std::abs (l), std::abs (r) });
            fbL[s] = std::tanh (hold * l);
            fbR[s] = std::tanh (hold * r);
        }
        tick = (tick + m) % kTick;
        pos += m;
    }
}
} // namespace hs
