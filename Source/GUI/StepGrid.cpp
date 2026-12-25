#include "StepGrid.h"
using namespace juce;
using namespace theme;

namespace
{
// Bit 0 = first step.
struct Pattern { const char* name; std::uint16_t on, accent; float length; int ratchetStep; };
constexpr Pattern patterns[] {
    { "Every step",       0xffff, 0x1111, 0.50f, 0 },
    { "Breathing half",   0x00ff, 0x0000, 1.00f, 0 },
    { "Off beats",        0x4444, 0x0000, 0.80f, 0 },
    { "Four on the floor", 0x1111, 0x1111, 0.90f, 0 },
    { "Trance",           0xdb6d, 0x0101, 0.60f, 0 },
    { "Tresillo",         0x4949, 0x0101, 0.70f, 0 },
    { "Son clave",        0x1449, 0x0001, 0.60f, 0 },
    { "Stutter end",      0xf111, 0x1000, 0.55f, 16 },
    { "Cinematic pulse",  0x0101, 0x0001, 1.00f, 0 },
    { "Broken machine",   0x9a53, 0x8010, 0.35f, 8 },
    { "Granular rain",    0xefb7, 0x2084, 0.20f, 12 },
    { "Slow doors",       0x0f0f, 0x0000, 1.00f, 0 } };
}

StepGrid::StepGrid (HarmonicSpaceProcessor& p) : proc (p)
{
    for (int s = 0; s < hs::kSteps; ++s)
        for (int l = 0; l < hs::kLanes; ++l)
        {
            params[(size_t) s][(size_t) l] = proc.state.getParameter ("st" + String (s + 1) + hs::kLaneIds[l]);
            jassert (param (s, l) != nullptr);
        }
    for (int l = 0; l < hs::kLanes; ++l)
    {
        auto* b = tabs.add (new TextButton (hs::kLaneNames[l]));
        b->onClick = [this, l] { showLane (l); };
        addAndMakeVisible (b);
    }
    showLane (0);
}

void StepGrid::showLane (int l)
{
    lane = l;
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (i == l, dontSendNotification);
    repaint();
}

void StepGrid::resized()
{
    auto top = getLocalBounds().removeFromTop (26);
    const int w = top.getWidth() / hs::kLanes;
    for (auto* b : tabs) b->setBounds (top.removeFromLeft (w).reduced (2, 0));
}

Rectangle<float> StepGrid::cell (int step) const
{
    const auto r = getLocalBounds().withTrimmedTop (32).toFloat();
    const float w = r.getWidth() / hs::kSteps;
    return { r.getX() + w * (float) step + 2, r.getY(), w - 4, r.getHeight() - 16 };
}

void StepGrid::paint (Graphics& g)
{
    const int length = roundToInt (proc.state.getRawParameterValue ("gateSteps")->load());
    const int hits = roundToInt (proc.state.getRawParameterValue ("euclidHits")->load());
    const int turn = roundToInt (proc.state.getRawParameterValue ("euclidRotate")->load());
    const int now = proc.currentStep.load();
    for (int s = 0; s < hs::kSteps; ++s)
    {
        const auto c = cell (s);
        const bool used = s < length;
        g.setColour (s == now && used ? edge : dark); g.fillRoundedRectangle (c, 3);
        const auto range = param (s, lane)->getNormalisableRange();
        const float v = value (s, lane);
        // With Euclid active the hits decide, not the Gate lane: show what is really played.
        const bool plays = hits > 0 ? used && hs::euclid ((s + turn) % length, jmin (hits, length), length) : value (s, 0) > 0.5f;
        g.setColour ((plays ? petrol : edge).withMultipliedAlpha (used ? 1.0f : 0.35f));
        if (lane == 0 || lane == 5)
        {
            const bool on = lane == 0 ? plays : v > 0.5f;
            if (on) g.fillRoundedRectangle (c.reduced (3), 3);
        }
        else if (lane >= 6)             // bipolar
        {
            const float mid = c.getCentreY(), h = v * 0.5f * (c.getHeight() - 6);
            g.fillRect (c.getX() + 3, h > 0 ? mid - h : mid, c.getWidth() - 6, jmax (1.0f, std::abs (h)));
        }
        else
        {
            const float part = (v - range.start) / (range.end - range.start), h = jmax (2.0f, part * (c.getHeight() - 6));
            g.fillRoundedRectangle (c.getX() + 3, c.getBottom() - 3 - h, c.getWidth() - 6, h, 2);
        }
        g.setColour (used ? text : dim); g.setFont (font (11.0f));
        const String label = lane == 4 ? "x" + String (roundToInt (v)) : lane == 0 || lane == 5 ? String (s + 1) : String (roundToInt (v * 100));
        g.drawText (label, Rectangle<float> (c.getX() - 2, c.getBottom() + 1, c.getWidth() + 4, 15), Justification::centred);
    }
}

void StepGrid::set (int step, int l, float v)
{
    auto* p = param (step, l);
    const float n = p->convertTo0to1 (jlimit (p->getNormalisableRange().start, p->getNormalisableRange().end, v));
    if (std::abs (n - p->getValue()) < 1.0e-6f) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture();
}

void StepGrid::edit (const MouseEvent& e, bool first)
{
    const auto r = getLocalBounds().withTrimmedTop (32).toFloat();
    if (first && e.position.y < r.getY()) return;
    const int s = jlimit (0, hs::kSteps - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * (float) hs::kSteps));
    const auto c = cell (s);
    const float part = jlimit (0.0f, 1.0f, (c.getBottom() - e.position.y) / c.getHeight());
    if (lane == 0 || lane == 5)
    {
        if (first) drawOn = value (s, lane) < 0.5f;
        set (s, lane, drawOn ? 1.0f : 0.0f);
    }
    else
    {
        const auto range = param (s, lane)->getNormalisableRange();
        float v = range.start + part * (range.end - range.start);
        if (lane >= 6 && std::abs (v) < 0.05f) v = 0;
        set (s, lane, v);
    }
    repaint();
}
void StepGrid::mouseDown (const MouseEvent& e) { edit (e, true); }
void StepGrid::mouseDrag (const MouseEvent& e) { edit (e, false); }
void StepGrid::mouseUp (const MouseEvent&) {}

void StepGrid::randomise()
{
    auto& rng = Random::getSystemRandom();
    for (int s = 0; s < hs::kSteps; ++s)
    {
        const auto range = param (s, lane)->getNormalisableRange();
        if (proc.isLocked (param (s, lane)->paramID)) continue;
        set (s, lane, lane == 0 ? (rng.nextFloat() < 0.6f ? 1.0f : 0.0f) : lane == 5 ? (rng.nextFloat() < 0.25f ? 1.0f : 0.0f)
                    : lane == 4 ? (rng.nextFloat() < 0.75f ? 1.0f : 2.0f + (float) rng.nextInt (3))
                                : range.start + rng.nextFloat() * (range.end - range.start));
    }
    repaint();
}
void StepGrid::clearLane()
{
    for (int s = 0; s < hs::kSteps; ++s) set (s, lane, param (s, lane)->convertFrom0to1 (param (s, lane)->getDefaultValue()));
    repaint();
}

StringArray StepGrid::patternNames()
{
    StringArray a;
    for (auto& p : patterns) a.add (p.name);
    return a;
}
void StepGrid::applyPattern (int index)
{
    if (! isPositiveAndBelow (index, numElementsInArray (patterns))) return;
    const auto& p = patterns[index];
    for (int s = 0; s < hs::kSteps; ++s)
    {
        set (s, 0, (p.on >> s) & 1 ? 1.0f : 0.0f);
        set (s, 1, 1.0f);
        set (s, 2, p.length);
        set (s, 3, 1.0f);
        set (s, 4, s + 1 == p.ratchetStep ? 3.0f : 1.0f);
        set (s, 5, (p.accent >> s) & 1 ? 1.0f : 0.0f);
    }
    for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "gateSteps", 16.0f }, { "euclidHits", 0.0f } })
        if (auto* q = proc.state.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v));
    repaint();
}
