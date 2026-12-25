// The whole wet path: engines and the routing between them. Plain C++20, no JUCE.
#pragma once
#include "../Engines/HarmonicResonator/HarmonicResonator.h"
#include "../Engines/SympatheticReverb/SympatheticReverb.h"
#include "../Engines/SpectralCloud/SpectralCloud.h"

namespace hs
{
enum class Route { serial, parallel, hybrid, count };
inline constexpr std::array<const char*, (size_t) Route::count> kRouteNames { "Serial", "Parallel", "Hybrid" };

struct RoutingParams
{
    Route  route = Route::serial;
    // Used by Hybrid only; the other two routes have fixed connections.
    double inToReverb = 0.5, resToReverb = 1.0;
    double inToCloud = 0.0, resToCloud = 0.5, revToCloud = 0.5;
    double resonatorLevel = 1.0, reverbLevel = 1.0, cloudLevel = 1.0;   // linear gain into the wet mix
    bool   resonatorOn = true, reverbOn = false, cloudOn = false;
};

// Gains of all connections, as they are heard. The display draws the same numbers.
struct Connections { double inRev, resRev, inCloud, resCloud, revCloud, resOut, revOut, cloudOut; };

inline Connections connect (const RoutingParams& r) noexcept
{
    const double res = r.resonatorOn ? 1 : 0, rev = r.reverbOn ? 1 : 0, cloud = r.cloudOn ? 1 : 0;
    Connections c { 0, 0, 0, 0, 0, r.resonatorLevel * res, r.reverbLevel * rev, r.cloudLevel * cloud };
    if (r.route == Route::hybrid)
        c = { r.inToReverb, r.resToReverb * res, r.inToCloud, r.resToCloud * res, r.revToCloud * rev, c.resOut, c.revOut, c.cloudOut };
    else if (r.route == Route::parallel)
        c.inRev = c.inCloud = 1;
    else    // Serial: each engine hears the nearest active one before it, or else the input
    {
        (r.resonatorOn ? c.resRev : c.inRev) = 1;
        (r.reverbOn ? c.revCloud : r.resonatorOn ? c.resCloud : c.inCloud) = 1;
    }
    return c;
}

class HarmonicSpaceCore
{
public:
    HarmonicResonator resonator;
    SympatheticReverb reverb;
    SpectralCloud cloud;

    void prepare (double sampleRate) { fs = sampleRate; resonator.prepare (fs); reverb.prepare (fs); cloud.prepare (fs); snap(); tick = 0; }
    void reset() noexcept            { resonator.reset(); reverb.reset(); cloud.reset(); snap(); tick = 0; }
    void setRouting (const RoutingParams& p) noexcept { routing = p; }

    void noteOn (int c, int n, float v) noexcept { if (v <= 0) { noteOff (c, n); return; } resonator.noteOn (c, n, v); reverb.noteOn (c, n, v); cloud.noteOn (c, n); }
    void noteOff (int c, int n) noexcept         { resonator.noteOff (c, n);   reverb.noteOff (c, n);   cloud.noteOff (c, n); }
    void sustain (int c, bool d) noexcept        { resonator.sustain (c, d);   reverb.sustain (c, d);   cloud.sustain (c, d); }
    void pitchBend (int c, double x) noexcept    { resonator.pitchBend (c, x); reverb.pitchBend (c, x); cloud.pitchBend (c, x); }
    void allNotesOff() noexcept                  { resonator.allNotesOff();    reverb.allNotesOff();    cloud.allNotesOff(); }
    void clearTails() noexcept                   { resonator.fadeAll();        reverb.clear();          cloud.clear(); }

    void process (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept
    {
        // Same 64-sample grid as the engines, so that modulation reaches all of them on the same sample.
        for (int pos = 0; pos < n;)
        {
            const int m = std::min (n - pos, kControlTick - tick);
            run (inL + pos, inR + pos, outL + pos, outR + pos, m);
            tick = (tick + m) % kControlTick;
            pos += m;
        }
    }

private:
    using Gains = std::array<double, 8>;
    using Block = std::array<double, kControlTick>;
    Gains targets() const noexcept
    {
        const auto c = connect (routing);
        return { c.inRev, c.resRev, c.inCloud, c.resCloud, c.revCloud, c.resOut, c.revOut, c.cloudOut };
    }
    void snap() noexcept { gain = targets(); flushing = cloudIdle = false; }

    void run (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept
    {
        resonator.process (inL, inR, outL, outR, n);
        const auto t = targets();
        const double c = 1.0 - std::exp (-1.0 / (0.01 * fs));
        for (int i = 0; i < n; ++i)
            for (size_t g = 0; g < t.size(); ++g) { gain[g] += c * (t[g] - gain[g]); ramp[g][(size_t) i] = gain[g]; }
        auto mod = [this] (ModDest d) { return std::clamp (1.0 + resonator.modulation().get (d), 0.0, 2.0); };

        // An engine that is off costs nothing, and wakes up empty.
        const bool reverbSilent = ! routing.reverbOn && gain[6] < 1e-5;
        if (reverbSilent)
        {
            if (! reverb.isClear() && ! flushing) { reverb.clear(); flushing = true; }
            if (reverb.isClear()) flushing = false;
        }
        const bool runReverb = ! reverbSilent || ! reverb.isClear();
        const bool runCloud = routing.cloudOn || gain[7] > 1e-5;

        for (size_t i = 0; i < (size_t) n; ++i)
        {
            aL[i] = ramp[0][i] * inL[i] + ramp[1][i] * outL[i];
            aR[i] = ramp[0][i] * inR[i] + ramp[1][i] * outR[i];
            bL[i] = ramp[2][i] * inL[i] + ramp[3][i] * outL[i];
            bR[i] = ramp[2][i] * inR[i] + ramp[3][i] * outR[i];
            outL[i] *= ramp[5][i]; outR[i] *= ramp[5][i];
        }
        if (runReverb)
        {
            reverb.process (aL.data(), aR.data(), yL.data(), yR.data(), n, resonator.modulation());
            const double level = mod (ModDest::revLevel);
            for (size_t i = 0; i < (size_t) n; ++i)
            {
                revMod += 0.02 * (level - revMod);
                const double l = revMod * yL[i], r = revMod * yR[i];
                bL[i] += ramp[4][i] * l; bR[i] += ramp[4][i] * r;
                outL[i] += ramp[6][i] * l; outR[i] += ramp[6][i] * r;
            }
        }
        if (runCloud)
        {
            cloudIdle = false;
            cloud.process (bL.data(), bR.data(), yL.data(), yR.data(), n, resonator.modulation());
            const double level = mod (ModDest::cloudLevel);
            for (size_t i = 0; i < (size_t) n; ++i)
            {
                cloudMod += 0.02 * (level - cloudMod);
                outL[i] += ramp[7][i] * cloudMod * yL[i]; outR[i] += ramp[7][i] * cloudMod * yR[i];
            }
        }
        else if (! cloudIdle) { cloud.clearNow(); cloudIdle = true; }
    }

    RoutingParams routing;
    Gains gain {};
    std::array<Block, 8> ramp {};
    Block aL {}, aR {}, bL {}, bR {}, yL {}, yR {};
    double fs = 48000, revMod = 1, cloudMod = 1;
    int tick = 0;
    bool flushing = false, cloudIdle = false;
};
} // namespace hs
