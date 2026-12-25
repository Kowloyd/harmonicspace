// What happens to MIDI notes before they reach the engines. Plain C++20, no JUCE.
//
//   keys --> pedal / chord memory --> arpeggiator --> scale, voicing, added intervals --> engines
//
// Every note that was started is remembered together with the notes it produced, so a
// release always ends exactly those, whatever the settings are by then.
#pragma once
#include "../Modulation/ModMatrix.h"

namespace hs
{
// ---- chords and scales ------------------------------------------------------

struct ChordType { const char* name; std::uint16_t mask; };    // bit 0 = root, bit 7 = fifth ...
constexpr std::uint16_t chordMask (std::initializer_list<int> semitones)
{
    std::uint16_t m = 0;
    for (int s : semitones) m = (std::uint16_t) (m | (1u << (s % 12)));
    return m;
}
// Ordered by preference: the first match wins when a set of notes has several names.
inline constexpr std::array<ChordType, 27> kChords { {
    { "Major", chordMask ({ 0, 4, 7 }) },            { "Minor", chordMask ({ 0, 3, 7 }) },
    { "Diminished", chordMask ({ 0, 3, 6 }) },       { "Augmented", chordMask ({ 0, 4, 8 }) },
    { "Sus4", chordMask ({ 0, 5, 7 }) },             { "Sus2", chordMask ({ 0, 2, 7 }) },
    { "Major 7", chordMask ({ 0, 4, 7, 11 }) },      { "Minor 7", chordMask ({ 0, 3, 7, 10 }) },
    { "Dominant 7", chordMask ({ 0, 4, 7, 10 }) },   { "Minor Major 7", chordMask ({ 0, 3, 7, 11 }) },
    { "Half diminished", chordMask ({ 0, 3, 6, 10 }) }, { "Diminished 7", chordMask ({ 0, 3, 6, 9 }) },
    { "Major 6", chordMask ({ 0, 4, 7, 9 }) },       { "Minor 6", chordMask ({ 0, 3, 7, 9 }) },
    { "Dominant 7 Sus4", chordMask ({ 0, 5, 7, 10 }) }, { "Add 9", chordMask ({ 0, 2, 4, 7 }) },
    { "Minor Add 9", chordMask ({ 0, 2, 3, 7 }) },   { "Major 9", chordMask ({ 0, 2, 4, 7, 11 }) },
    { "Minor 9", chordMask ({ 0, 2, 3, 7, 10 }) },   { "Dominant 9", chordMask ({ 0, 2, 4, 7, 10 }) },
    { "6/9", chordMask ({ 0, 2, 4, 7, 9 }) },        { "Minor 11", chordMask ({ 0, 2, 3, 5, 7, 10 }) },
    { "Dominant 13", chordMask ({ 0, 2, 4, 7, 9, 10 }) }, { "Major 7 no 5", chordMask ({ 0, 4, 11 }) },
    { "Minor 7 no 5", chordMask ({ 0, 3, 10 }) },    { "Dominant 7 no 5", chordMask ({ 0, 4, 10 }) },
    { "Fifth", chordMask ({ 0, 7 }) } } };
constexpr int kChordNone = -1, kChordCluster = 1000, kChordCustom = 1001;

struct ChordResult { int root = -1, type = kChordNone; };       // root 0..11

inline ChordResult recogniseChord (std::uint16_t pitchClasses, int bass) noexcept
{
    int count = 0;
    for (int i = 0; i < 12; ++i) count += (pitchClasses >> i) & 1;
    if (count < 2) return { count == 1 ? bass : -1, kChordNone };
    auto rotated = [pitchClasses] (int root)
    { return (std::uint16_t) (((pitchClasses >> root) | (pitchClasses << (12 - root))) & 0xfff); };
    for (int pass = 0; pass < 2; ++pass)                        // the bass note is the likeliest root
        for (size_t t = 0; t < kChords.size(); ++t)
            for (int r = 0; r < 12; ++r)
                if ((pass == 0) == (r == bass) && rotated (r) == kChords[t].mask) return { r, (int) t };
    for (int r = 0; r < 12; ++r)
        if ((rotated (r) & 7) == 7) return { bass, kChordCluster };   // three neighbouring semitones
    return { bass, kChordCustom };
}

struct Scale { const char* name; std::uint16_t mask; };
inline constexpr std::array<Scale, 14> kScales { {
    { "Major", chordMask ({ 0, 2, 4, 5, 7, 9, 11 }) },       { "Minor", chordMask ({ 0, 2, 3, 5, 7, 8, 10 }) },
    { "Harmonic Minor", chordMask ({ 0, 2, 3, 5, 7, 8, 11 }) }, { "Melodic Minor", chordMask ({ 0, 2, 3, 5, 7, 9, 11 }) },
    { "Dorian", chordMask ({ 0, 2, 3, 5, 7, 9, 10 }) },      { "Phrygian", chordMask ({ 0, 1, 3, 5, 7, 8, 10 }) },
    { "Lydian", chordMask ({ 0, 2, 4, 6, 7, 9, 11 }) },      { "Mixolydian", chordMask ({ 0, 2, 4, 5, 7, 9, 10 }) },
    { "Locrian", chordMask ({ 0, 1, 3, 5, 6, 8, 10 }) },     { "Pentatonic Major", chordMask ({ 0, 2, 4, 7, 9 }) },
    { "Pentatonic Minor", chordMask ({ 0, 3, 5, 7, 10 }) },  { "Whole Tone", chordMask ({ 0, 2, 4, 6, 8, 10 }) },
    { "Double Harmonic", chordMask ({ 0, 1, 4, 5, 7, 8, 11 }) }, { "Octatonic", chordMask ({ 0, 2, 3, 5, 6, 8, 9, 11 }) } } };

inline int snapToScale (int note, int root, int scale) noexcept     // nearest, downwards when equal
{
    const auto mask = kScales[(size_t) scale].mask;
    for (int d = 0; d < 7; ++d)
        for (int s : { -d, d })
            if ((mask >> (((note + s - root) % 12 + 12) % 12)) & 1) return note + s;
    return note;
}

// ---- settings -----------------------------------------------------------------

enum class Voicing { asPlayed, open, wide, count };
enum class ArpMode { up, down, upDown, random, asPlayed, chord, octave, custom, count };
constexpr int kNumIntervals = 8;            // the last one is the user's
inline constexpr std::array<int, kNumIntervals> kIntervals { 12, 7, 5, 4, 3, 2, 1, 0 };

struct NotePathParams
{
    bool    chordMode = false, memory = false, scaleOn = false, snapPlayed = false;
    Voicing voicing = Voicing::asPlayed;
    double  rootLevel = 0;                  // adds the recognised root below the chord
    int     scaleRoot = 0, scale = 0;
    std::array<bool, kNumIntervals> interval {};
    int     userInterval = 9;
    double  amount = 0.7, balance = 0, spread = 0;
    int     maxAdded = 4;

    bool    arpOn = false, arpHold = false, arpRetrigger = true;
    ArpMode arpMode = ArpMode::up;
    int     arpDivision = 11, arpOctaves = 1;   // index into kDivisions
    double  arpRate = 8, arpGate = 0.6, arpSwing = 0, arpFixedVelocity = 0;
};

struct NoteEvent { bool on; int channel, note; float velocity; };

class NotePath
{
public:
    void reset() noexcept
    {
        numKeys = numSounding = numEvents = numArp = 0;
        for (auto& c : users) c.fill (0);
        pedal.fill (false); chord = {}; rootOn = false; order = 0;
        arpWas = false; position = 0; lastStep = -1; counter = 0; arpOpen = false;
    }
    void setParams (const NotePathParams& p) noexcept { params = p; }

    void noteOn (int channel, int note, float velocity) noexcept
    {
        if (velocity <= 0) { noteOff (channel, note); return; }
        if (latching() && ! anyKeyDown())               // a new chord replaces the remembered one
            for (int i = numKeys; --i >= 0;) if (keys[(size_t) i].latched) removeKey (i);
        for (int i = numKeys; --i >= 0;)
            if (keys[(size_t) i].channel == channel && keys[(size_t) i].note == note) removeKey (i);
        if (numKeys == (int) keys.size()) removeKey (0);
        if (numKeys == 0 && params.arpOn && (params.arpRetrigger || ! playing)) { position = 0; lastStep = -1; counter = 0; }
        keys[(size_t) numKeys++] = { channel, note, velocity, ++order, true, false, false };
        updateChord();
        if (! arpWas) start (0, channel, note, velocity);
        updateRoot();
    }

    void noteOff (int channel, int note) noexcept
    {
        for (int i = numKeys; --i >= 0;)
        {
            auto& k = keys[(size_t) i];
            if (k.channel != channel || k.note != note || ! k.down) continue;
            k.down = false;
            if (pedal[(size_t) channel]) k.pedalled = true;
            else if (latching()) k.latched = true;
            else removeKey (i);
        }
        updateChord(); updateRoot();
    }

    void sustain (int channel, bool down) noexcept
    {
        pedal[(size_t) channel] = down;
        if (down) return;
        for (int i = numKeys; --i >= 0;)
        {
            auto& k = keys[(size_t) i];
            if (! k.pedalled || k.channel != channel) continue;
            k.pedalled = false;
            if (latching()) k.latched = true; else removeKey (i);
        }
        updateChord(); updateRoot();
    }

    void allNotesOff() noexcept
    {
        pedal.fill (false);
        while (numKeys > 0) removeKey (numKeys - 1);
        stopArp(); updateChord(); updateRoot();
    }

    // Once per control tick. customPosition (0..1) picks the note in Custom mode.
    void tick (double dt, const Transport& transport, double customPosition) noexcept
    {
        if (! latching())
        {
            bool changed = false;
            for (int i = numKeys; --i >= 0;) if (keys[(size_t) i].latched) { removeKey (i); changed = true; }
            if (changed) updateChord();
        }
        if (params.arpOn != arpWas)
        {
            stopArp();
            for (int i = 0; i < numKeys; ++i)
            {
                const auto k = keys[(size_t) i];
                if (params.arpOn) stop (0, k.channel, k.note); else start (0, k.channel, k.note, k.velocity);
            }
            arpWas = params.arpOn; position = 0; lastStep = -1; counter = 0;
        }
        updateRoot();
        if (arpWas) runArp (dt, transport, customPosition);
    }

    // The caller takes the events after every call above.
    template <typename Fn> void drain (Fn&& handle) noexcept
    {
        for (int i = 0; i < numEvents; ++i) handle (events[(size_t) i]);
        numEvents = 0;
    }
    ChordResult currentChord() const noexcept { return chord; }
    int numKeysHeld() const noexcept { return numKeys; }

private:
    struct Key { int channel = 1, note = 0; float velocity = 0; std::uint32_t order = 0; bool down = false, pedalled = false, latched = false; };
    struct Sounding { int source = 0, channel = 1, note = 0, count = 0; std::array<std::uint8_t, kNumIntervals + 1> notes {}; };

    bool latching() const noexcept { return params.memory || (params.arpOn && params.arpHold); }
    bool anyKeyDown() const noexcept
    {
        for (int i = 0; i < numKeys; ++i) if (keys[(size_t) i].down || keys[(size_t) i].pedalled) return true;
        return false;
    }
    void removeKey (int i) noexcept
    {
        const auto k = keys[(size_t) i];
        for (int j = i; j + 1 < numKeys; ++j) keys[(size_t) j] = keys[(size_t) j + 1];
        --numKeys;
        if (! arpWas) stop (0, k.channel, k.note);
    }

    void emit (bool on, int channel, int note, float velocity) noexcept
    {
        if (numEvents < (int) events.size()) events[(size_t) numEvents++] = { on, channel, note, velocity };
    }
    // Two sources can ask for the same note: it ends with the last of them.
    void use (int channel, int note, float velocity) noexcept
    {
        if (users[(size_t) channel][(size_t) note]++ == 0) emit (true, channel, note, velocity);
    }
    void unuse (int channel, int note) noexcept
    {
        auto& u = users[(size_t) channel][(size_t) note];
        if (u > 0 && --u == 0) emit (false, channel, note, 0.0f);
    }

    void start (int source, int channel, int note, float velocity) noexcept
    {
        if (numSounding == (int) sounding.size()) return;
        Sounding s; s.source = source; s.channel = channel; s.note = note;
        int first = note;
        if (params.scaleOn && params.snapPlayed) first = snapToScale (first, params.scaleRoot, params.scale);
        if (params.chordMode && params.voicing != Voicing::asPlayed)
        {
            int rank = 0;
            for (int i = 0; i < numKeys; ++i) rank += keys[(size_t) i].note < note ? 1 : 0;
            if (params.voicing == Voicing::open && rank % 2 == 1) first += 12;
            if (params.voicing == Voicing::wide) first += rank == 0 ? -12 : rank >= 2 ? 12 : 0;
        }
        auto add = [&] (int n, float v)
        {
            if (n < 0 || n > 127 || v < 0.004f || s.count == (int) s.notes.size()) return;
            for (int i = 0; i < s.count; ++i) if (s.notes[(size_t) i] == n) return;
            s.notes[(size_t) s.count++] = (std::uint8_t) n;
            use (channel, n, std::min (1.0f, v));
        };
        add (first, velocity);
        int added = 0;
        for (size_t i = 0; i < kIntervals.size() && added < params.maxAdded; ++i)
        {
            if (! params.interval[i]) continue;
            const int semitones = i + 1 == kIntervals.size() ? params.userInterval : kIntervals[i];
            int n = first + semitones + 12 * (int) std::lround (params.spread * 0.5 * (added + 1));
            if (params.scaleOn) n = snapToScale (n, params.scaleRoot, params.scale);
            const bool wideOne = std::abs (semitones) >= 5;     // balance: narrow <-> wide intervals
            const double g = params.amount * (wideOne ? 1.0 + std::min (0.0, params.balance) : 1.0 - std::max (0.0, params.balance));
            add (n, (float) (velocity * g));
            ++added;
        }
        if (s.count > 0) sounding[(size_t) numSounding++] = s;
    }
    void stop (int source, int channel, int note) noexcept
    {
        for (int i = numSounding; --i >= 0;)
        {
            const auto s = sounding[(size_t) i];
            if (s.source != source || s.channel != channel || s.note != note) continue;
            sounding[(size_t) i] = sounding[(size_t) --numSounding];
            for (int k = 0; k < s.count; ++k) unuse (s.channel, s.notes[(size_t) k]);
        }
    }

    void updateChord() noexcept
    {
        if (numKeys == 0) { chord = {}; return; }
        std::uint16_t mask = 0; int lowest = 127;
        for (int i = 0; i < numKeys; ++i)
        {
            mask = (std::uint16_t) (mask | (1u << (keys[(size_t) i].note % 12)));
            lowest = std::min (lowest, keys[(size_t) i].note);
        }
        chord = recogniseChord (mask, lowest % 12); lowestKey = lowest;
    }
    void updateRoot() noexcept
    {
        const bool want = params.chordMode && params.rootLevel > 0.01 && numKeys > 1 && chord.root >= 0;
        int n = 0;
        if (want) { n = lowestKey - 1; while (n > 0 && n % 12 != chord.root) --n; }
        if (rootOn && (! want || n != rootNote)) { unuse (rootChannel, rootNote); rootOn = false; }
        if (want && ! rootOn)
        {
            rootOn = true; rootNote = n; rootChannel = keys[0].channel;
            use (rootChannel, rootNote, (float) params.rootLevel);
        }
    }

    void stopArp() noexcept
    {
        for (int i = 0; i < numArp; ++i) stop (1, arpChannel[(size_t) i], arpNote[(size_t) i]);
        numArp = 0; arpOpen = false;
    }
    void playArp (const Key& k, int octave) noexcept
    {
        const int n = k.note + 12 * octave;
        if (n > 127 || numArp == (int) arpNote.size()) return;
        const float v = k.velocity + (float) params.arpFixedVelocity * (0.8f - k.velocity);
        start (1, k.channel, n, v);
        arpChannel[(size_t) numArp] = k.channel; arpNote[(size_t) numArp++] = n;
    }
    void runArp (double dt, const Transport& t, double customPosition) noexcept
    {
        playing = t.playing;
        if (numKeys == 0) { stopArp(); lastStep = -1; counter = 0; position = 0; return; }
        const double beats = kDivisions[(size_t) params.arpDivision].beats;
        const bool locked = beats > 0 && t.playing && ! params.arpRetrigger;
        const double p = locked ? t.ppq / beats : position;
        position += dt * (beats > 0 ? t.bpm / (60.0 * beats) : params.arpRate);

        const auto step = (std::int64_t) std::floor (p);
        const double in = p - (double) step, late = (step & 1) ? 0.6 * params.arpSwing : 0.0;
        if (arpOpen && (step != lastStep || in >= late + params.arpGate * (1.0 - late)) && params.arpGate < 0.999) stopArp();
        if (step == lastStep || in < late) return;
        lastStep = step;
        stopArp();

        std::array<Key, 64> pool = keys;
        const auto n = numKeys;
        std::sort (pool.begin(), pool.begin() + n, [this] (const Key& a, const Key& b)
            { return params.arpMode == ArpMode::asPlayed ? a.order < b.order : a.note != b.note ? a.note < b.note : a.channel < b.channel; });
        const int octaves = params.arpOctaves, length = n * octaves;
        const int c = counter++;
        if (counter > 1000000) counter = 0;
        arpOpen = true;
        int at = c % length;
        switch (params.arpMode)
        {
            case ArpMode::down:   at = length - 1 - at; break;
            case ArpMode::upDown: if (length > 1) { at = c % (2 * length - 2); if (at >= length) at = 2 * length - 2 - at; } break;
            case ArpMode::random: at = std::min (length - 1, (int) (0.5 * (lfoRandom (9, c) + 1.0) * length)); break;
            case ArpMode::chord:  for (int i = 0; i < n; ++i) playArp (pool[(size_t) i], c % octaves); return;
            case ArpMode::octave: playArp (pool[(size_t) ((c / octaves) % n)], c % octaves); return;
            case ArpMode::custom: at = std::clamp ((int) std::lround (customPosition * (length - 1)), 0, length - 1); break;
            case ArpMode::up: case ArpMode::asPlayed: case ArpMode::count: break;
        }
        playArp (pool[(size_t) (at % n)], at / n);
    }

    NotePathParams params;
    std::array<Key, 64> keys {};
    std::array<Sounding, 128> sounding {};
    std::array<NoteEvent, 2048> events {};
    std::array<std::array<std::uint8_t, 128>, 17> users {};
    std::array<bool, 17> pedal {};
    std::array<int, 64> arpNote {}, arpChannel {};
    int numKeys = 0, numSounding = 0, numEvents = 0, numArp = 0;
    std::uint32_t order = 0;
    ChordResult chord;
    int lowestKey = 0, rootNote = 0, rootChannel = 1;
    bool rootOn = false, arpWas = false, arpOpen = false, playing = false;
    double position = 0;
    std::int64_t lastStep = -1;
    int counter = 0;
};
} // namespace hs
