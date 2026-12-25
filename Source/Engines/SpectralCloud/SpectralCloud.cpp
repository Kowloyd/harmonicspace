#include "SpectralCloud.h"

namespace hs
{
namespace
{
constexpr double pi = 3.14159265358979323846;
float hash (std::uint32_t x) noexcept
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return (float) (x / 4294967295.0);
}
double wrap (double p) noexcept { return p - 2 * pi * std::round (p / (2 * pi)); }
}

void SpectralCloud::prepare (double sampleRate)
{
    fs = sampleRate;
    size = 2048;
    while (size * 50000.0 / 2048.0 < fs) size *= 2;       // the same window length in time at every rate
    hop = size / 4;
    bins = std::min (size / 2 - 1, (int) (20000.0 * size / fs));
    const auto n = (size_t) size, b = (size_t) size / 2 + 1;
    for (auto* v : { &window, &inL, &inR, &re, &im }) v->assign (n, 0.0);
    for (auto* v : { &outL, &outR }) v->assign (2 * n, 0.0);
    twRe.resize (n / 2); twIm.resize (n / 2); bitrev.resize (n);
    int bits = 0; while ((1 << bits) < size) ++bits;
    for (int i = 0; i < size; ++i)
    {
        window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * pi * i / size);
        int r = 0; for (int k = 0; k < bits; ++k) if (i & (1 << k)) r |= 1 << (bits - 1 - k);
        bitrev[(size_t) i] = r;
    }
    for (size_t i = 0; i < n / 2; ++i) { twRe[i] = std::cos (2 * pi * (double) i / size); twIm[i] = -std::sin (2 * pi * (double) i / size); }
    for (auto& c : ch)
    {
        for (auto* v : { &c.lastPhase, &c.mag, &c.freq, &c.frozenMag, &c.frozenFreq, &c.phase, &c.outMag, &c.outFreq, &c.outBest, &c.shown, &c.work, &c.specRe, &c.specIm }) v->assign (b, 0.0);
        c.sum.assign (b + 1, 0.0);
        c.histMag.assign (b * kHistory, 0.0f); c.histFreq.assign (b * kHistory, 0.0f);
    }
    comb.assign (b, 1.0); combTarget.assign (b, 1.0);
    hashA.resize (b); hashB.resize (b); logPos.resize (b);
    for (size_t k = 0; k < b; ++k)
    {
        hashA[k] = hash ((std::uint32_t) k * 2 + 1); hashB[k] = hash ((std::uint32_t) k * 2 + 2);
        logPos[k] = (float) std::clamp (std::log2 (std::max (1.0, (double) k * fs / size / 40.0)) / 9.0, 0.0, 1.0);
    }
    size_t tape = 1; while (tape < (size_t) (4.0 * fs)) tape *= 2;
    tapeL.assign (tape, 0.0f); tapeR.assign (tape, 0.0f); tapeMask = tape - 1;
    reset();
}

void SpectralCloud::wipe() noexcept
{
    for (auto* v : { &inL, &inR, &outL, &outR, &re, &im }) std::fill (v->begin(), v->end(), 0.0);
    for (auto& c : ch)
    {
        for (auto* v : { &c.mag, &c.frozenMag, &c.work, &c.outMag, &c.shown, &c.specRe, &c.specIm }) std::fill (v->begin(), v->end(), 0.0);
        std::fill (c.histMag.begin(), c.histMag.end(), 0.0f);
    }
    for (auto& g : grains) g.on = false;
    recorded = 0; grainL = grainR = 0;                    // the tape itself need not be erased
}

void SpectralCloud::reset() noexcept
{
    wipe();
    tick = frameTick = frame = inPos = outPos = 0; tapePos = 0; untilNext = 0; seed = 1;
    groups.fill (1);
    rotPhase = time = 0; muteGain = 1; clearing = wasFrozen = frozenNow = false;
    for (auto& k : keys) k.fill (0);
    bend.fill (0); bendUsed.fill (0); pedal.fill (false); keysDown = 0; combDirty = combActive = false;
    std::fill (comb.begin(), comb.end(), 1.0); std::fill (combTarget.begin(), combTarget.end(), 1.0);
    for (auto& c : ch) for (auto* v : { &c.lastPhase, &c.phase, &c.freq, &c.frozenFreq }) std::fill (v->begin(), v->end(), 0.0);
    cur = target;
}

// ---- notes: they decide which frequencies Focus lets through ------------------------

void SpectralCloud::noteOn (int c, int n) noexcept
{
    auto& k = keys[(size_t) c][(size_t) n];
    if (k == 0) ++keysDown;
    k = 1; combDirty = true;
}
void SpectralCloud::noteOff (int c, int n) noexcept
{
    auto& k = keys[(size_t) c][(size_t) n];
    if (k != 1) return;
    if (pedal[(size_t) c]) k = 2;
    else { k = 0; --keysDown; combDirty = true; }
}
void SpectralCloud::sustain (int c, bool down) noexcept
{
    pedal[(size_t) c] = down;
    if (! down) for (auto& k : keys[(size_t) c]) if (k == 2) { k = 0; --keysDown; combDirty = true; }
}
void SpectralCloud::allNotesOff() noexcept
{
    for (auto& c : keys) c.fill (0);
    pedal.fill (false); keysDown = 0;
}

void SpectralCloud::updateComb() noexcept
{
    for (size_t c = 1; c < bend.size(); ++c)
        if (std::abs (bend[c] - bendUsed[c]) > 1e-3) { bendUsed[c] = bend[c]; combDirty = combDirty || keysDown > 0; }
    // After the last key is released its chord stays, so that a tail or freeze keeps its harmony.
    if (combDirty && keysDown > 0)
    {
        std::fill (combTarget.begin(), combTarget.end(), 0.0);
        for (size_t c = 1; c < keys.size(); ++c)
            for (int n = 0; n < 128; ++n)
            {
                if (keys[c][(size_t) n] == 0) continue;
                const double f0 = 440.0 * std::exp2 ((n - 69 + bendUsed[c] * cur.bendRange) / 12.0) * size / fs;   // in bins
                int harmonic = 0;     // 128 per note: enough for the ear, and low notes with pitch bend stay cheap
                for (double f = f0; f < bins - 3 && harmonic < 128; f += f0, ++harmonic)
                    for (int k = std::max (1, (int) f - 2); k <= (int) f + 3; ++k)
                    {
                        const double d = (k - f) / 1.3;
                        combTarget[(size_t) k] = std::max (combTarget[(size_t) k], std::exp (-d * d));
                    }
            }
        combActive = true;
    }
    combDirty = false;
    if (combActive) for (size_t k = 0; k < comb.size(); ++k) comb[k] += 0.3 * (combTarget[k] - comb[k]);
}

// ---- transform --------------------------------------------------------------------------

void SpectralCloud::fft (bool inverse, bool secondHalf) noexcept
{
    if (! secondHalf) for (size_t i = 0; i < re.size(); ++i)
    {
        const auto j = (size_t) bitrev[i];
        if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    const auto n = re.size();
    const double sign = inverse ? -1.0 : 1.0;
    for (size_t half = secondHalf ? 64 : 1; half < (secondHalf ? n : 64); half *= 2)
    {
        const size_t stride = n / (2 * half);
        for (size_t start = 0; start < n; start += 2 * half)
            for (size_t k = 0; k < half; ++k)
            {
                const double wr = twRe[k * stride], wi = sign * twIm[k * stride];
                const size_t a = start + k, b = a + half;
                const double xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
            }
    }
}

void SpectralCloud::analyseBegin() noexcept      // both channels in one complex FFT
{
    for (int i = 0; i < size; ++i)
    {
        const auto s = (size_t) ((inPos + i) & (size - 1)), k = (size_t) i;
        re[k] = inL[s] * window[k]; im[k] = inR[s] * window[k];
    }
    fft (false, false);
}

void SpectralCloud::analyseEnd() noexcept
{
    fft (false, true);
    for (int k = 1; k <= bins; ++k)
    {
        const auto a = (size_t) k, b = (size_t) (size - k);
        ch[0].specRe[a] = 0.5 * (re[a] + re[b]); ch[0].specIm[a] = 0.5 * (im[a] - im[b]);
        ch[1].specRe[a] = 0.5 * (im[a] + im[b]); ch[1].specIm[a] = 0.5 * (re[b] - re[a]);
    }
}

void SpectralCloud::measure (int channel) noexcept
{
    auto& c = ch[(size_t) channel];
    const auto stride = c.mag.size();
    const double hopTime = hop / fs, norm = 4.0 / size;       // magnitude 1 = a sine of amplitude 1
    const double blurTime = 4.0 * cur.blur * cur.blur;
    const double up = 1.0 - std::exp (-hopTime / (blurTime + 1e-4));
    const double down = std::min (up, 1.0 - std::exp (-hopTime * 6.9078 / (cur.hold + 1e-4)));
    const bool frozen = frozenNow;
    const double feed = cur.feed * cur.feed * 0.25;
    const bool moved = std::abs (cur.pitch) > 1e-6 || std::abs (cur.shift) > 1e-6 || (cur.texture != Texture::off && cur.texAmount > 0);
    // 1. measure: level and exact frequency of every bin
    const auto now = (size_t) (frame % kHistory) * stride;
    for (int k = 1; k <= bins; ++k)
    {
        const auto i = (size_t) k;
        const double m = norm * std::sqrt (c.specRe[i] * c.specRe[i] + c.specIm[i] * c.specIm[i]);
        const double ph = m > 1e-9 ? std::atan2 (c.specIm[i], c.specRe[i]) : c.lastPhase[i];
        const double f = k + wrap (ph - c.lastPhase[i] - 0.5 * pi * k) / (0.5 * pi);      // hop = size / 4
        c.lastPhase[i] = ph;
        c.histMag[now + i] = (float) m; c.histFreq[now + i] = (float) f;

        // 2. dispersion, blur and hold
        const int late = (int) (cur.disperse * (kHistory - 1) * (0.65 * logPos[i] + 0.35 * hashA[i]));
        const auto from = (size_t) ((frame - late + kHistory * 1024) % kHistory) * stride + i;
        const double x = c.histMag[from], old = c.mag[i];
        c.mag[i] += (x > old ? up : down) * (x - old);
        if (x > 0.3 * c.mag[i]) c.freq[i] = c.histFreq[from];
        if (! moved && late == 0 && x > 4 * old) c.phase[i] = ph - 0.5 * pi * c.freq[i];   // attacks keep their shape

        // 3. freeze
        if (frozen && ! wasFrozen) { c.frozenMag[i] = c.mag[i]; c.frozenFreq[i] = c.freq[i]; }
        else if (frozen && x > c.frozenMag[i])
        {
            c.frozenMag[i] += feed * (x - c.frozenMag[i]);
            if (feed > 0) c.frozenFreq[i] += feed * (c.freq[i] - c.frozenFreq[i]);
        }
        c.work[i] = frozen ? c.mag[i] + cur.morph * (c.frozenMag[i] - c.mag[i]) : c.mag[i];
    }

}

void SpectralCloud::shape (int channel) noexcept
{
    auto& c = ch[(size_t) channel];
    const bool frozen = frozenNow;
    const double ratio = std::exp2 (cur.pitch / 12.0), shiftBins = cur.shift * size / fs;
    const auto tex = cur.texture; const double t = tex == Texture::off ? 0.0 : cur.texAmount;
    std::fill (c.outMag.begin(), c.outMag.end(), 0.0); std::fill (c.outBest.begin(), c.outBest.end(), 0.0);

    // 4. smear: mean power over a band that widens with frequency
    const double smear = std::max (cur.smear, tex == Texture::air ? 0.5 * t : 0.0);
    if (smear > 1e-3)
    {
        c.sum[0] = c.sum[1] = 0;
        for (int k = 1; k <= bins; ++k) c.sum[(size_t) k + 1] = c.sum[(size_t) k] + c.work[(size_t) k] * c.work[(size_t) k];
    }

    // 5. shape and move
    auto put = [&] (double position, double level) noexcept
    {
        const int to = (int) std::lround (position);
        if (to < 1 || to > bins || level < 1e-9) return;
        const auto j = (size_t) to;
        c.outMag[j] += level;
        if (level > c.outBest[j]) { c.outBest[j] = level; c.outFreq[j] = position; }
    };
    const double hz = fs / size, vowel = 0.5 + 0.5 * std::sin (2 * pi * 0.11 * time);
    const auto epoch = (std::uint32_t) (time / 0.35);
    for (int k = 1; k <= bins; ++k)
    {
        const auto i = (size_t) k;
        double m = c.work[i];
        double f = frozen && cur.morph > 0.5 ? c.frozenFreq[i] : c.freq[i];
        if (smear > 1e-3)
        {
            const int w = 1 + (int) (smear * smear * 0.35 * k + smear * 3); const int a = std::max (1, k - w), b = std::min (bins, k + w);
            const double s = std::sqrt ((c.sum[(size_t) b + 1] - c.sum[(size_t) a]) / (b - a + 1));
            if (s > 1.5 * m) f = k + (double) hashB[i] - 0.5;          // energy that was not here before
            m += std::min (1.0, 3 * smear) * (s - m);
        }
        if (m < 1e-8) continue;
        m *= (1.0 - cur.focus * (1.0 - comb[i])) * groups[(size_t) ((int) (logPos[i] * 24) & 3)];
        if (cur.rotate > 0)
            m *= 1.0 - cur.rotate * (0.5 - 0.5 * std::cos (2 * pi * (2.0 * logPos[i] - rotPhase + 0.5 * channel)));
        if (cur.drift > 0)
            f *= 1.0 + 0.012 * cur.drift * std::sin (2 * pi * ((0.05 + 0.15 * hashA[i]) * time + hashB[i]));

        const double freqHz = k * hz;
        double p = f * ratio + shiftBins;
        const double left = c.work[i - 1], right = c.work[i + 1 < c.work.size() ? i + 1 : i];
        const bool isPeak = c.work[i] >= left && c.work[i] >= right;
        switch (t > 0 ? tex : Texture::off)
        {
            case Texture::metallic:     // stretched partials, dull parts between them removed
                p *= std::pow (std::max (1.0, freqHz / 200.0), 0.12 * t);
                m *= isPeak ? 1.0 + 0.6 * t : 1.0 - 0.6 * t; break;
            case Texture::glass:        // thin peaks, bright, with their octave
                m *= (isPeak ? 1.0 + t : 1.0 - 0.9 * t) * std::pow (std::clamp (freqHz / 900.0, 0.15, 5.0), 0.6 * t);
                put (2 * p, 0.6 * t * m); break;
            case Texture::air:          // the phase becomes noise further down
                m *= (1.0 + 1.2 * t) * std::pow (std::clamp (freqHz / 1500.0, 0.05, 4.0), 0.7 * t); break;
            case Texture::choir:        // two vowels that slowly change places
            {
                auto bump = [freqHz] (double centre, double width) { const double d = (freqHz - centre) / width; return std::exp (-0.5 * d * d); };
                const double ah = bump (730, 130) + 0.6 * bump (1190, 150) + 0.3 * bump (2600, 260) + 0.15 * bump (3300, 300);
                const double oh = bump (430, 110) + 0.55 * bump (820, 130) + 0.2 * bump (2500, 260) + 0.12 * bump (3200, 300);
                m *= 1.0 - t + t * (0.12 + 2.4 * (vowel * ah + (1 - vowel) * oh));
                p *= 1.0 + 0.006 * t * std::sin (2 * pi * (5.1 * time + 0.3 * hashA[i] + 0.25 * channel)); break;
            }
            case Texture::bell:         // partials of a struck bar above every sound
                put (2.756 * p, 0.6 * t * m); put (5.404 * p, 0.35 * t * m); m *= 1.0 - 0.4 * t; break;
            case Texture::shimmer:
                put (2 * p, 0.8 * t * m); put (3 * p, 0.3 * t * m); m *= 1.0 - 0.3 * t; break;
            case Texture::abstract:     // bands that open, close and jump
            {
                const auto band = (std::uint32_t) (logPos[i] * 24);
                const float h = hash (band * 977 + epoch * 131 + 7);
                m *= 1.0 + t * ((h > 0.5f ? 1.6 : 0.03) - 1.0);
                p *= std::exp2 (t * std::round (4 * (hash (band * 577 + epoch * 71) - 0.5)) * 5.0 / 12.0); break;
            }
            case Texture::off: case Texture::count: break;
        }
        put (p, m);
    }

    // 6. running phases
    for (int k = 1; k <= bins; ++k)
    {
        const auto i = (size_t) k;
        const double m = c.outMag[i];
        c.shown[i] = m;
        if (m <= 0) { c.specRe[i] = c.specIm[i] = 0; continue; }
        c.phase[i] = wrap (c.phase[i] + 0.5 * pi * c.outFreq[i]);
        const double ph = tex == Texture::air && t > 0 ? c.phase[i] + t * 2 * pi * (rnd() - 0.5) : c.phase[i];
        c.specRe[i] = m * std::cos (ph); c.specIm[i] = m * std::sin (ph);
    }
}

void SpectralCloud::synthesiseBegin() noexcept
{
    std::fill (re.begin(), re.end(), 0.0); std::fill (im.begin(), im.end(), 0.0);
    const auto &l = ch[0], &r = ch[1];
    for (int k = 1; k <= bins; ++k)
    {
        const auto a = (size_t) k, b = (size_t) (size - k);
        re[a] = l.specRe[a] - r.specIm[a]; im[a] = l.specIm[a] + r.specRe[a];
        re[b] = l.specRe[a] + r.specIm[a]; im[b] = r.specRe[a] - l.specIm[a];
    }
    fft (true, false);
}

void SpectralCloud::synthesiseEnd() noexcept
{
    fft (true, true);
    const size_t mask = outL.size() - 1;
    // Step 5 gathers the three bins of a sine in one bin (sum = 2), and Hann windows overlap to 2:
    // 1/8 is exact for a sine. Noise adds up less, so the value sits a little (1.5 dB) above.
    const double g = 0.149;
    for (int i = 0; i < size; ++i)
    {
        const auto k = (size_t) i, o = ((size_t) outPos + k) & mask;
        outL[o] += g * re[k] * window[k]; outR[o] += g * im[k] * window[k];
    }
}

// ---- grains -------------------------------------------------------------------------------

void SpectralCloud::startGrain() noexcept
{
    for (auto& g : grains)
    {
        if (g.on) continue;
        const double rand = cur.random;
        const double length = std::max (0.005, cur.grainSize * (1.0 + 0.6 * rand * (rnd() - 0.5))) * fs;
        g.step = std::exp2 ((cur.grainPitch + 0.35 * rand * (rnd() - 0.5)) / 12.0);
        // Far enough back that a grain playing faster than the tape never overtakes it.
        const double need = std::max (0.0, (g.step - 1.0) * length) + 4;
        double back = cur.position * fs + rand * rnd() * (0.05 + 0.5 * cur.position) * fs + need;
        back = std::min (back, (double) tapeMask - 8 - length);
        if (back + 4 > (double) recorded) return;            // nothing recorded there yet
        g.pos = back; g.phase = 0; g.inc = 1.0 / length;
        const double angle = 0.25 * pi * (1 + cur.spread * (2 * rnd() - 1)), level = 1 - 0.5 * rand * rnd();
        g.gl = std::sqrt (2.0) * std::cos (angle) * level; g.gr = std::sqrt (2.0) * std::sin (angle) * level;
        g.on = true;
        return;
    }
}

void SpectralCloud::renderGrains (double& l, double& r) noexcept
{
    l = r = 0;
    for (auto& g : grains)
    {
        if (! g.on) continue;
        const auto i = (size_t) g.pos; const auto f = (float) (g.pos - (double) i);
        const size_t a = (tapePos - i) & tapeMask, b = (a - 1) & tapeMask;
        const double w = 4 * g.phase * (1 - g.phase), e = w * w * (g.phase < 1 ? 1.0 : 0.0);
        l += g.gl * e * (tapeL[a] + f * (tapeL[b] - tapeL[a]));
        r += g.gr * e * (tapeR[a] + f * (tapeR[b] - tapeR[a]));
        g.pos -= g.step - 1.0;                               // measured from the moving tape head
        g.phase += g.inc;
        if (g.phase >= 1 || g.pos < 1) g.on = false;
    }
}

// ---- control ---------------------------------------------------------------------------------

void SpectralCloud::updateTick (const ModMatrix& mod) noexcept
{
    const double dt = kTick / fs, a = 1.0 - std::exp (-dt / 0.02);
    auto s = [a] (double& c, double t) { c += a * (t - c); };
    auto unit = [&mod] (double v, ModDest d) { return std::clamp (v + mod.get (d), 0.0, 1.0); };
    s (cur.morph, unit (target.morph, ModDest::cloudMorph)); s (cur.feed, target.feed);
    s (cur.blur, unit (target.blur, ModDest::cloudBlur));    s (cur.hold, target.hold);
    s (cur.smear, target.smear);
    s (cur.shift, std::clamp (target.shift + 1000 * mod.get (ModDest::cloudShift), -4000.0, 4000.0));
    s (cur.pitch, std::clamp (target.pitch + 24 * mod.get (ModDest::cloudPitch), -48.0, 48.0));
    s (cur.focus, unit (target.focus, ModDest::cloudFocus)); s (cur.drift, target.drift);
    s (cur.disperse, unit (target.disperse, ModDest::cloudDisperse));
    s (cur.rotate, target.rotate); s (cur.rotRate, target.rotRate);
    s (cur.texAmount, unit (target.texAmount, ModDest::cloudTexture));
    s (cur.grainMix, unit (target.grainMix, ModDest::grainMix));
    s (cur.grainSize, std::clamp (target.grainSize * std::exp2 (4 * mod.get (ModDest::grainSize)), 0.005, 0.5));
    s (cur.density, std::clamp (target.density * std::exp2 (4 * mod.get (ModDest::grainDensity)), 0.5, 100.0));
    s (cur.position, std::clamp (target.position + 3 * mod.get (ModDest::grainPosition), 0.0, 3.0));
    s (cur.grainPitch, std::clamp (target.grainPitch + 24 * mod.get (ModDest::grainPitch), -36.0, 36.0));
    s (cur.random, target.random); s (cur.spread, target.spread); s (cur.feedback, target.feedback);
    cur.texture = target.texture; cur.bendRange = target.bendRange;
    if (cur.rotate < 1e-4) cur.rotate = 0;
    if (cur.drift < 1e-4) cur.drift = 0;
    // 0.41 = mean square of the grain window; keeps the level whatever size and density.
    grainNorm = 1.4 / std::sqrt (std::max (1.0, 0.41 * cur.density * cur.grainSize));
    loopNorm = 1.0 / std::max (1.0, 0.54 * cur.density * cur.grainSize);    // for grains that add up in phase
    rotPhase += dt * cur.rotRate; rotPhase -= std::floor (rotPhase);
    time += dt;

    if (clearing && muteGain < 1e-3) { wipe(); clearing = false; }

    switch (frameTick)
    {
        case 0: frozenNow = target.freeze; updateComb(); analyseBegin(); break;
        case 1: analyseEnd(); break;
        case 2: measure (0); break;
        case 3: measure (1); wasFrozen = frozenNow; ++frame; break;
        case 4: shape (0); break;
        case 5: shape (1); break;
        case 6: synthesiseBegin(); break;
        case 7: synthesiseEnd(); break;
        default: break;
    }
    frameTick = (frameTick + 1) % (hop / kTick);
}

void SpectralCloud::process (const double* xL, const double* xR, double* yL, double* yR, int n, const ModMatrix& mod) noexcept
{
    const double muteStep = 1.0 - std::exp (-1.0 / (0.003 * fs));
    const auto mask = (size_t) size - 1, outMask = outL.size() - 1;
    for (int i = 0; i < n; ++i)
    {
        if (tick == 0) updateTick (mod);
        tick = (tick + 1) % kTick;

        // A frozen cloud also stops the tape, so the grains keep playing the same moment.
        if (! target.freeze)
        {
            const double back = 0.9 * cur.feedback * loopNorm / grainNorm;
            tapePos = (tapePos + 1) & tapeMask;
            tapeL[tapePos] = (float) std::tanh (xL[i] + back * grainL);
            tapeR[tapePos] = (float) std::tanh (xR[i] + back * grainR);
            recorded = std::min (recorded + 1, tapeMask);
        }
        else for (auto& g : grains) if (g.on) g.pos -= 1.0;   // the head stands still

        if (cur.grainMix > 1e-4 || cur.feedback > 1e-4)
        {
            if ((untilNext -= 1.0) <= 0)
            {
                startGrain();
                untilNext += fs / cur.density * (1.0 + cur.random * 1.6 * (rnd() - 0.5));
            }
            renderGrains (grainL, grainR);
            grainL *= grainNorm; grainR *= grainNorm;
        }
        else grainL = grainR = 0;

        inL[(size_t) inPos] = xL[i] + cur.grainMix * (grainL - xL[i]);
        inR[(size_t) inPos] = xR[i] + cur.grainMix * (grainR - xR[i]);
        inPos = (int) (((size_t) inPos + 1) & mask);

        muteGain += muteStep * ((clearing ? 0.0 : 1.0) - muteGain);
        const auto o = (size_t) outPos;
        yL[i] = outL[o] * muteGain; yR[i] = outR[o] * muteGain;
        outL[o] = outR[o] = 0;
        outPos = (int) ((o + 1) & outMask);
    }
}
} // namespace hs
