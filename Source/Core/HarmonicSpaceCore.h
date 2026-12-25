// The whole wet path: engines and the routing between them. Plain C++20, no JUCE.
#pragma once
#include "../Engines/HarmonicResonator/HarmonicResonator.h"
#include "../Engines/SympatheticReverb/SympatheticReverb.h"
#include "../Engines/SpectralCloud/SpectralCloud.h"
#include "../Effects/MasterFx.h"
#include "../Harmony/NotePath.h"
#include "../Rhythm/RhythmGate.h"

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
    NotePath notes;
    RhythmGate rhythm;
    MasterFx fx;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        resonator.prepare (fs); reverb.prepare (fs); cloud.prepare (fs); fx.prepare (fs);
        clearState();
    }
    void reset() noexcept { resonator.reset(); reverb.reset(); cloud.reset(); fx.reset(); clearState(); }
    void setRouting (const RoutingParams& p) noexcept     { routing = p; }
    void setTransport (const Transport& t) noexcept       { transport = t; resonator.setTransport (t); }
    void setMacros (const std::array<double, 4>& m) noexcept { macros = m; }
    // MPE: channel 1 bends everything by bendRange, every other channel its own note by mpeRange.
    void setBend (bool mpeOn, double mpeSemitones, double bendSemitones) noexcept
    {
        if (mpeOn == mpe && std::abs (mpeSemitones - mpeRange) < 1e-9 && std::abs (bendSemitones - bendRange) < 1e-9) return;
        mpe = mpeOn; mpeRange = mpeSemitones; bendRange = bendSemitones;
        for (int c = 1; c <= 16; ++c) sendBend (c);
    }

    void noteOn (int c, int n, float v) noexcept { notes.noteOn (c, n, v); play(); }
    void noteOff (int c, int n) noexcept         { notes.noteOff (c, n); play(); }
    void sustain (int c, bool d) noexcept        { notes.sustain (c, d); play(); }
    void pitchBend (int c, double x) noexcept
    {
        wheel[(size_t) c] = x;
        if (mpe && c == 1) for (int i = 1; i <= 16; ++i) sendBend (i); else sendBend (c);
    }
    void timbre (double zeroToOne) noexcept      { cc74 = zeroToOne; }
    void allNotesOff() noexcept                  { notes.allNotesOff(); play(); resonator.allNotesOff(); reverb.allNotesOff(); cloud.allNotesOff(); }
    void clearTails() noexcept                   { resonator.fadeAll(); reverb.clear(); cloud.clear(); fx.clear(); }

    // in = dry input, out = the complete wet signal
    void process (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept
    {
        // Same 64-sample grid as the engines, so that modulation reaches all of them on the same sample.
        for (int pos = 0; pos < n;)
        {
            if (tick == 0) updateTick();
            const int m = std::min (n - pos, kControlTick - tick);
            for (int i = pos; i < pos + m; ++i) inputPeak = std::max ({ inputPeak, std::abs (inL[i]), std::abs (inR[i]) });
            run (inL + pos, inR + pos, outL + pos, outR + pos, m);
            fx.process (outL + pos, outR + pos, inL + pos, inR + pos, m);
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
    void clearState() noexcept
    {
        gain = targets(); flushing = cloudIdle = false; tick = 0; inputPeak = 0; cc74 = 0; wheel.fill (0);
        notes.reset(); rhythm.reset(); gateFrom = gateTo = rhythm.output; feedFrom = feedTo = rhythm.inputGain;
    }
    void sendBend (int c) noexcept
    {
        // The engines multiply by bendRange, so other ranges are expressed in parts of it.
        double x = wheel[(size_t) c];
        if (mpe && c > 1) x = (wheel[(size_t) c] * mpeRange + wheel[1] * bendRange) / std::max (0.01, bendRange);
        resonator.pitchBend (c, x); reverb.pitchBend (c, x); cloud.pitchBend (c, x);
    }
    void play() noexcept
    {
        notes.drain ([this] (const NoteEvent& e)
        {
            if (e.on)
            {
                resonator.noteOn (e.channel, e.note, e.velocity); reverb.noteOn (e.channel, e.note, e.velocity); cloud.noteOn (e.channel, e.note);
                rhythm.noteOn();
            }
            else { resonator.noteOff (e.channel, e.note); reverb.noteOff (e.channel, e.note); cloud.noteOff (e.channel, e.note); }
        });
    }
    // Everything that decides what the engines do in the next 64 samples.
    void updateTick() noexcept
    {
        const double dt = kControlTick / fs;
        auto& mod = resonator.modulation();
        notes.tick (dt, transport, 0.5 * (rhythm.modA + 1.0)); play();
        rhythm.tick (dt, transport, inputPeak, std::exp2 (4.0 * mod.get (ModDest::gateRate)));
        inputPeak = 0;
        gateFrom = gateTo; gateTo = rhythm.output;
        feedFrom = feedTo; feedTo = rhythm.inputGain;
        resonator.setGroups (rhythm.groups); cloud.setGroups (rhythm.groups);
        mod.setSource (ModSource::stepA, rhythm.modA); mod.setSource (ModSource::stepB, rhythm.modB);
        mod.setSource (ModSource::gate, rhythm.envelope()); mod.setSource (ModSource::timbre, cc74);
        for (size_t i = 0; i < macros.size(); ++i) mod.setSource ((ModSource) ((size_t) ModSource::macro1 + i), macros[i]);
        fx.updateTick (dt, transport, mod);
        if (transport.playing) transport.ppq += dt * transport.bpm / 60.0;
    }

    void run (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept
    {
        // Rhythmic gate: straight ramps across the tick, before (feed) and after (gate) the engines.
        auto rampOf = [this] (const std::array<double, kGatePlayers>& from, const std::array<double, kGatePlayers>& to, size_t p, size_t i)
        { return from[p] + (to[p] - from[p]) * (double) (tick + (int) i + 1) / kControlTick; };
        const auto count = (size_t) n;
        for (size_t i = 0; i < count; ++i)
        {
            const double g = rampOf (feedFrom, feedTo, 0, i);
            aL[i] = g * inL[i]; aR[i] = g * inR[i];
        }
        resonator.process (aL.data(), aR.data(), outL, outR, n);
        for (size_t i = 0; i < count; ++i) { const double g = rampOf (gateFrom, gateTo, 0, i); outL[i] *= g; outR[i] *= g; }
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
            const double feedRev = rampOf (feedFrom, feedTo, 1, i), feedCloud = rampOf (feedFrom, feedTo, 2, i);
            aL[i] *= feedRev; aR[i] *= feedRev; bL[i] *= feedCloud; bR[i] *= feedCloud;
        }
        if (runReverb)
        {
            reverb.process (aL.data(), aR.data(), yL.data(), yR.data(), n, resonator.modulation());
            const double level = mod (ModDest::revLevel);
            for (size_t i = 0; i < (size_t) n; ++i)
            {
                revMod += 0.02 * (level - revMod);
                const double g = revMod * rampOf (gateFrom, gateTo, 1, i), l = g * yL[i], r = g * yR[i];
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
                const double g = ramp[7][i] * cloudMod * rampOf (gateFrom, gateTo, 2, i);
                outL[i] += g * yL[i]; outR[i] += g * yR[i];
            }
        }
        else if (! cloudIdle) { cloud.clearNow(); cloudIdle = true; }
        for (size_t i = 0; i < count; ++i) { const double g = rampOf (gateFrom, gateTo, 3, i); outL[i] *= g; outR[i] *= g; }
    }

    RoutingParams routing;
    Transport transport;
    std::array<double, 4> macros {};
    std::array<double, 17> wheel {};
    std::array<double, kGatePlayers> gateFrom {}, gateTo {}, feedFrom {}, feedTo {};
    double inputPeak = 0, cc74 = 0, mpeRange = 48, bendRange = 2;
    bool mpe = false;
    Gains gain {};
    std::array<Block, 8> ramp {};
    Block aL {}, aR {}, bL {}, bR {}, yL {}, yR {};
    double fs = 48000, revMod = 1, cloudMod = 1;
    int tick = 0;
    bool flushing = false, cloudIdle = false;
};
} // namespace hs
