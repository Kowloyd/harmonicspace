#include "PluginEditor.h"
using namespace juce;
using namespace theme;

namespace
{
constexpr int W = 1200, H = 800, headerHeight = 40;     // the body starts below the first 40 pixels
constexpr int slotTop = 324, slotStep = 38, slotsPerView = 8;
enum Page { pageSound, pageMod, pageSpace, pageCloud, pageRouting, pageHarmony, pageRhythm, pageFx, pagePresets, always = -1 };
struct Tab { const char* name; int page, width; };
constexpr Tab tabList[] { { "SOUND", pageSound, 116 }, { "HARMONY", pageHarmony, 126 }, { "SPACE", pageSpace, 116 }, { "CLOUD", pageCloud, 116 }, { "RHYTHM", pageRhythm, 122 },
                          { "MOD", pageMod, 106 }, { "FX", pageFx, 100 }, { "ROUTING", pageRouting, 126 }, { "PRESETS", pagePresets, 126 } };
const Rectangle<int> display { 20, 70, 880, 190 }, pageArea { 20, 275, 1160, 360 };
const Rectangle<int> envArea { 20, 275, 300, 360 }, matrixArea { 820, 275, 360, 360 };
Rectangle<int> lfoArea (int i) { return { 335 + (i % 2) * 238, 275 + (i / 2) * 183, 232, 177 }; }
Rectangle<int> lfoWave (int i) { return lfoArea (i).withTrimmedTop (32).removeFromLeft (128).removeFromTop (74).reduced (8, 2); }
const Rectangle<int> spaceArea { 20, 275, 640, 360 }, netArea { 675, 275, 505, 360 },
                     specArea { 20, 275, 560, 360 }, grainArea { 595, 275, 400, 360 }, texArea { 1010, 275, 170, 360 },
                     flowArea { 20, 275, 560, 360 }, sendArea { 595, 275, 350, 360 }, levelArea { 960, 275, 220, 360 };
const Rectangle<int> envCurve { 32, 307, 276, 104 };
}

HarmonicLook::HarmonicLook()
{
    setColour (Slider::textBoxTextColourId, text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Label::textColourId, dim);
    setColour (ComboBox::backgroundColourId, dark);   setColour (ComboBox::outlineColourId, edge);
    setColour (ComboBox::textColourId, text);         setColour (ComboBox::arrowColourId, petrolLight);
    setColour (PopupMenu::backgroundColourId, panel); setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedBackgroundColourId, petrol);
    setColour (TextButton::buttonColourId, dark);     setColour (TextButton::textColourOffId, text);
    setColour (TextButton::buttonOnColourId, petrol.darker (0.45f));
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (Slider::trackColourId, petrol.darker (0.45f)); setColour (Slider::backgroundColourId, dark);
    setColour (TooltipWindow::backgroundColourId, panel);
}

void HarmonicLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto r = Rectangle<int> (x, y, w, h).toFloat();
    const float size = jmin (r.getWidth(), r.getHeight()) - 6.0f, rad = size * 0.5f;
    const auto c = r.getCentre();
    const float a = a0 + pos * (a1 - a0);
    const Colour ring = s.isEnabled() ? petrol : edge;
    const bool centred = s.getMinimum() < 0 && std::abs (s.getMinimum() + s.getMaximum()) < 1e-6;
    const float from = centred ? 0.5f * (a0 + a1) : a0;

    Path track, value;
    track.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true);
    value.addCentredArc (c.x, c.y, rad, rad, 0, jmin (from, a), jmax (from, a), true);
    const PathStrokeType stroke (3.0f, PathStrokeType::curved, PathStrokeType::rounded);
    g.setColour (dark);   g.strokePath (track, stroke);
    g.setColour (ring);   g.strokePath (value, stroke);

    const auto cap = Rectangle<float> (size - 14, size - 14).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xff6a7178), c.x, cap.getY(), Colour (0xff32373c), c.x, cap.getBottom(), false));
    g.fillEllipse (cap);
    g.setColour (Colour (0xff474d53)); g.fillEllipse (cap.reduced (2.0f));
    Path mark; mark.addRoundedRectangle (-1.5f, -cap.getHeight() * 0.5f + 3, 3.0f, cap.getHeight() * 0.28f, 1.5f);
    g.setColour (s.isMouseOverOrDragging() ? petrolLight : text);
    g.fillPath (mark, AffineTransform::rotation (a).translated (c));
}

void HarmonicLook::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider&)
{
    // Modulation amount: the bar grows from the centre in either direction.
    const auto r = Rectangle<int> (x, y, w, h).toFloat();
    const float mid = r.getCentreX();
    g.setColour (dark); g.fillRect (r);
    g.setColour (petrol.darker (0.45f)); g.fillRect (jmin (mid, pos), r.getY(), std::abs (pos - mid), r.getHeight());
    g.setColour (petrolLight); g.fillRect (mid - 0.5f, r.getY(), 1.0f, r.getHeight());
}

void HarmonicLook::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? petrol.darker (0.45f) : dark);       g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on || over ? petrolLight : edge);         g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (on ? Colours::white : dim);               g.setFont (font (13.0f, true));
    g.drawText (b.getButtonText(), r, Justification::centred);
}

HarmonicSpaceEditor::HarmonicSpaceEditor (HarmonicSpaceProcessor& p)
    : AudioProcessorEditor (p), proc (p), keys (p.keyboard, MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&look);
    addAndMakeVisible (canvas);
    canvas.addAndMakeVisible (body);
    body.addChildComponent (grid); body.addChildComponent (browser);

    auto knob = [this] (const char* id, const char* name)
    {
        auto k = std::make_unique<Knob>();
        k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 84, 18);
        k->link = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.state, id, k->slider);
        auto* param = proc.state.getParameter (id);
        k->slider.setTextValueSuffix (param->getLabel().isEmpty() ? "" : " " + param->getLabel());
        k->slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        k->slider.setTitle (param->getName (64));
        k->label.setText (name, dontSendNotification);
        k->label.setJustificationType (Justification::centred);
        k->label.setFont (font (13.0f));
        k->id = id;
        k->slider.setPopupMenuEnabled (false);
        k->slider.onMenu = [this, raw = k.get()] { knobMenu (*raw); };
        body.addAndMakeVisible (k->slider); body.addAndMakeVisible (k->label);
        knobs.push_back (std::move (k));
    };
    auto group = [&] (const char* title, Rectangle<int> area, int columns, std::initializer_list<std::pair<const char*, const char*>> list, int onPage = 0, int inset = -1, int view = -1)
    {
        groups.push_back ({ title, area, (int) knobs.size(), (int) list.size(), columns, onPage, view, inset });
        for (auto& [id, name] : list) knob (id, name);
    };
    group ("HARMONICS", { 20, 275, 470, 360 }, 5, {
        { "harmonics", "Harmonics" }, { "density", "Density" }, { "odd", "Odd" }, { "even", "Even" }, { "tilt", "Tilt" },
        { "spread", "Spread" }, { "shift", "Shift" }, { "inharm", "Inharmonic" }, { "detune", "Detune" }, { "width", "Width" },
        { "random", "Random" }, { "motion", "Motion" }, { "motionRate", "Motion rate" } });
    group ("RESONANCE", { 505, 275, 380, 360 }, 4, {
        { "decay", "Decay" }, { "release", "Tail release" }, { "damping", "Damping" }, { "resonance", "Resonance" },
        { "excitation", "Excitation" }, { "attack", "Input attack" }, { "maxTails", "Tail memory" },
        { "velocity", "Velocity" }, { "bendRange", "Bend range" } });
    group ("OUTPUT", { 900, 275, 280, 360 }, 2, {
        { "input", "Input" }, { "wet", "Wet level" }, { "mix", "Dry / Wet" }, { "output", "Output" } });
    group ("ADSR ENVELOPE", envArea, 3, {
        { "envA", "Attack" }, { "envD", "Decay" }, { "envS", "Sustain" }, { "envR", "Release" }, { "envAmount", "Amount" } }, pageMod, -1, 0);
    group ("ENVELOPE 2", envArea, 3, { { "env2A", "Attack" }, { "env2D", "Decay" }, { "env2S", "Sustain" }, { "env2R", "Release" } }, pageMod, -1, 1);
    group ("ENVELOPE 3", envArea, 3, { { "env3A", "Attack" }, { "env3D", "Decay" }, { "env3S", "Sustain" }, { "env3R", "Release" } }, pageMod, -1, 2);
    group ("MACROS", { 915, 70, 265, 190 }, 4, { { "macro1", "1" }, { "macro2", "2" }, { "macro3", "3" }, { "macro4", "4" } }, always);

    // HARMONY
    group ("MORPH", { 20, 275, 270, 360 }, 3, { { "morph", "A - B - C" }, { "morphAmount", "Amount" }, { "morphTime", "Time" },
        { "morphCurve", "Curve" }, { "morphRandom", "Random" }, { "morphVelocity", "Velocity" } }, pageHarmony, 12);
    group ("BLOOM", { 305, 275, 270, 360 }, 3, { { "bloom", "Amount" }, { "bloomTime", "Time" }, { "bloomCurve", "Curve" },
        { "bloomLow", "From" }, { "bloomHigh", "To" }, { "bloomDensity", "Density" } }, pageHarmony, 12);
    group ("GLIDE", { 590, 275, 190, 360 }, 2, { { "glideTime", "Time" }, { "glideAmount", "Amount" }, { "glideCurve", "Curve" }, { "mpeRange", "MPE range" } }, pageHarmony, 12);
    group ("CHORD AND INTERVALS", { 795, 275, 385, 360 }, 3, { { "rootLevel", "Root bass" }, { "ivAmount", "Amount" }, { "ivBalance", "Balance" },
        { "ivSpread", "Spread" }, { "ivVoices", "Voices" }, { "ivUser", "User interval" } }, pageHarmony, 122);
    // RHYTHM
    group ("STEPS", { 20, 275, 560, 218 }, 1, {}, pageRhythm);
    group ("ARPEGGIATOR", { 20, 503, 560, 132 }, 6, { { "arpRate", "Rate" }, { "arpGate", "Gate" }, { "arpSwing", "Swing" }, { "arpOctaves", "Octaves" }, { "arpVelocity", "Fixed vel." } }, pageRhythm, 0);
    group ("GATE", { 595, 275, 585, 360 }, 7, {
        { "gateRate", "Rate" }, { "gateSteps", "Steps" }, { "gateSwing", "Swing" }, { "gateAttack", "Attack" }, { "gateRelease", "Release" }, { "gateProb", "Chance" }, { "gateThreshold", "Threshold" },
        { "euclidHits", "Euclid hits" }, { "euclidRotate", "Rotate" }, { "gateRes", "Resonator" }, { "gateRev", "Reverb" }, { "gateCloud", "Cloud" }, { "gateAll", "All" } }, pageRhythm, 64);
    // FX
    group ("FILTER AND EQ", { 20, 275, 300, 360 }, 3, { { "fxHp", "High pass" }, { "fxLp", "Low pass" }, { "fxLpRes", "Resonance" },
        { "fxEqFreq", "EQ freq" }, { "fxEqGain", "EQ gain" }, { "fxEqQ", "EQ Q" }, { "fxTilt", "Tilt" } }, pageFx, 0);
    group ("SATURATION", { 335, 275, 130, 360 }, 1, { { "satDrive", "Drive" }, { "satMix", "Mix" } }, pageFx, 40);
    group ("CHORUS", { 480, 275, 200, 360 }, 2, { { "choRate", "Rate" }, { "choDepth", "Depth" }, { "choMix", "Mix" } }, pageFx, 40);
    group ("DELAY", { 695, 275, 270, 360 }, 2, { { "dlyTime", "Time" }, { "dlyFeedback", "Feedback" }, { "dlyTone", "Tone" }, { "dlyMix", "Mix" } }, pageFx, 40);
    group ("FINISH", { 980, 275, 200, 360 }, 2, { { "fxDuck", "Ducking" }, { "fxDuckRelease", "Duck release" }, { "fxWidth", "Width" } }, pageFx, 40);

    group ("SPACE", spaceArea, 5, {
        { "revSize", "Size" }, { "revDecay", "Decay" }, { "revPre", "Pre-delay" }, { "revDiffusion", "Diffusion" }, { "revDamping", "Damping" },
        { "revEarly", "Early" }, { "revLate", "Late" }, { "revModDepth", "Mod depth" }, { "revModRate", "Mod rate" }, { "revWidth", "Width" } }, 2);
    group ("SYMPATHETIC NETWORK", netArea, 4, {
        { "sympathy", "Sympathy" }, { "netModes", "Modes" }, { "netDecay", "Decay" }, { "netDamping", "Damping" },
        { "netOverlap", "Overlap" }, { "netLink", "Link" }, { "revFeedback", "Feedback" } }, 2);
    group ("SPECTRUM", specArea, 6, {
        { "cloudBlur", "Blur" }, { "cloudHold", "Hold" }, { "cloudSmear", "Smear" }, { "cloudShift", "Shift" }, { "cloudPitch", "Pitch" }, { "cloudFocus", "Focus" },
        { "cloudDrift", "Drift" }, { "cloudDisperse", "Disperse" }, { "cloudRotate", "Rotate" }, { "cloudRotRate", "Rotate rate" }, { "cloudMorph", "Freeze morph" }, { "cloudFeed", "Freeze feed" } }, 3);
    group ("GRAINS", grainArea, 4, {
        { "grainMix", "Mix" }, { "grainSize", "Size" }, { "grainDensity", "Density" }, { "grainPosition", "Position" },
        { "grainPitch", "Pitch" }, { "grainRandom", "Random" }, { "grainSpread", "Spread" }, { "grainFeedback", "Feedback" } }, 3);
    group ("TEXTURE", texArea, 1, { { "cloudTexAmount", "Amount" } }, 3);
    group ("SIGNAL FLOW", flowArea, 1, {}, 4);
    group ("SENDS", sendArea, 3, {
        { "sendIn", "Input > Rev" }, { "sendRes", "Reson > Rev" }, { "cloudIn", "Input > Cloud" }, { "cloudRes", "Reson > Cloud" }, { "cloudRev", "Rev > Cloud" } }, 4);
    group ("LEVELS", levelArea, 2, { { "resLevel", "Resonator" }, { "revLevel", "Reverb" }, { "cloudLevel", "Cloud" } }, 4);

    auto combo = [this] (Combo& c, const String& id)
    {
        auto* choice = dynamic_cast<AudioParameterChoice*> (proc.state.getParameter (id));
        jassert (choice != nullptr);
        c.box.addItemList (choice->choices, 1);
        c.box.setTitle (choice->getName (64));
        c.link = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.state, id, c.box);
        body.addAndMakeVisible (c.box);
    };
    for (int i = 0; i < hs::kNumLfos; ++i)
    {
        const String id = "lfo" + String (i + 1);
        auto& l = lfos[(size_t) i];
        group (("LFO " + String (i + 1)).toRawUTF8(), lfoArea (i), 1, {}, 1);
        groups.back().first = (int) knobs.size(); groups.back().count = 1;
        knob ((id + "Rate").toRawUTF8(), "Rate");
        combo (l.shape, id + "Shape"); combo (l.sync, id + "Sync");
        l.retrig.link = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, id + "Retrig", l.retrig.button);
        l.retrig.button.setTooltip ("Restart this LFO with every note");
        body.addAndMakeVisible (l.retrig.button);
    }
    group ("MODULATION MATRIX", matrixArea, 1, {}, 1);
    for (int i = 0; i < hs::kNumModSlots; ++i)
    {
        const String id = "mod" + String (i + 1);
        auto& s = slots[(size_t) i];
        combo (s.source, id + "Src"); combo (s.dest, id + "Dst"); combo (s.curve, id + "Crv");
        s.curve.box.setTooltip ("Curve: linear, unipolar (0 to 1), squared, S");
        s.amount.setSliderStyle (Slider::LinearBar);
        s.link = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.state, id + "Amt", s.amount);
        s.amount.setTextValueSuffix (" %");
        s.amount.setDoubleClickReturnValue (true, 0.0);
        s.amount.setTitle ("Mod " + String (i + 1) + " Amount");
        body.addAndMakeVisible (s.amount);
    }
    combo (spaceMode, "revMode"); combo (route, "route"); combo (texture, "cloudTexture");
    for (auto& t : tabList)
    {
        auto* b = tabs.add (new TextButton (t.name));
        b->onClick = [this, target = t.page] { setPage (target); };
        canvas.addAndMakeVisible (b);
    }

    // HARMONY: switches and lists
    addToggle ("morphOn", "ON", pageHarmony, { 238, 281, 44, 22 });
    addToggle ("glideLegato", "LEGATO", pageHarmony, { 712, 281, 60, 22 });
    addToggle ("mpeOn", "MPE", pageHarmony, { 660, 281, 48, 22 });
    addToggle ("chordMode", "CHORD", pageHarmony, { 805, 308, 86, 24 });   addToggle ("chordMemory", "MEMORY", pageHarmony, { 897, 308, 86, 24 });
    addToggle ("scaleOn", "SCALE", pageHarmony, { 989, 308, 86, 24 });     addToggle ("scaleSnap", "SNAP KEYS", pageHarmony, { 1081, 308, 90, 24 });
    addCombo ("voicing", pageHarmony, { 805, 338, 118, 26 }); addCombo ("scaleRoot", pageHarmony, { 929, 338, 72, 26 }); addCombo ("scaleType", pageHarmony, { 1007, 338, 164, 26 });
    {
        const std::pair<const char*, const char*> intervals[] { { "ivOctave", "OCTAVE" }, { "ivFifth", "FIFTH" }, { "ivFourth", "FOURTH" }, { "ivMajor3", "MAJ 3" },
                                                                { "ivMinor3", "MIN 3" }, { "ivMajor2", "MAJ 2" }, { "ivMinor2", "MIN 2" }, { "ivUserOn", "USER" } };
        int i = 0;
        for (auto& [id, name] : intervals) { addToggle (id, name, pageHarmony, { 805 + (i % 4) * 92, 370 + (i / 4) * 27, 88, 23 }); ++i; }
    }
    // RHYTHM
    addToggle ("arpOn", "ON", pageRhythm, { 130, 507, 44, 22 }); addToggle ("arpHold", "HOLD", pageRhythm, { 178, 507, 52, 22 }); addToggle ("arpRetrig", "RETRIG", pageRhythm, { 234, 507, 62, 22 });
    addCombo ("arpMode", pageRhythm, { 304, 506, 160, 24 }); addCombo ("arpSync", pageRhythm, { 470, 506, 100, 24 });
    addToggle ("gateOn", "ON", pageRhythm, { 660, 281, 44, 22 }); addToggle ("gateHold", "HOLD", pageRhythm, { 708, 281, 52, 22 });
    addCombo ("gateMode", pageRhythm, { 605, 309, 138, 26 }); addCombo ("gateTrigger", pageRhythm, { 749, 309, 138, 26 });
    addCombo ("gateDirection", pageRhythm, { 893, 309, 138, 26 }); addCombo ("gateSync", pageRhythm, { 1037, 309, 134, 26 });
    addCombo ("ratioRes", pageRhythm, { 749, 341, 138, 26 }); addCombo ("ratioRev", pageRhythm, { 893, 341, 138, 26 }); addCombo ("ratioCloud", pageRhythm, { 1037, 341, 134, 26 });
    addButton ("RANDOM LANE", pageRhythm, { 350, 281, 104, 22 }, [this] { grid.randomise(); });
    addButton ("RESET LANE", pageRhythm, { 460, 281, 104, 22 }, [this] { grid.clearLane(); });
    {
        auto list = std::make_unique<ComboBox>();
        list->addItemList (StepGrid::patternNames(), 1);
        list->setTextWhenNothingSelected ("Load a pattern");
        list->setBounds (110, 280, 220, 24);
        auto* raw = list.get();
        raw->onChange = [this, raw] { if (raw->getSelectedId() > 0) grid.applyPattern (raw->getSelectedId() - 1); };
        body.addChildComponent (raw);
        items.push_back ({ std::move (list), nullptr, pageRhythm });
    }
    // FX
    addCombo ("satMode", pageFx, { 345, 309, 110, 26 }); addCombo ("choMode", pageFx, { 490, 309, 180, 26 });
    addCombo ("dlyMode", pageFx, { 705, 309, 122, 26 }); addCombo ("dlySync", pageFx, { 833, 309, 122, 26 });
    // MOD
    slotBank.onClick = [this] { slotView = 1 - slotView; slotBank.setButtonText (slotView == 0 ? "1-8" : "9-16"); updateVisibility(); };
    envelopeView.onClick = [this] { envView = (envView + 1) % 3; envelopeView.setButtonText ("ENV " + String (envView + 1)); updateVisibility(); };
    slotBank.setTooltip ("Show the other eight connections"); envelopeView.setTooltip ("Switch between the three envelopes");
    body.addChildComponent (slotBank); body.addChildComponent (envelopeView); body.addChildComponent (cloudFreeze);

    for (auto* b : { &engineOn, &reverbOn, &cloudOn, &freeze, &kill }) canvas.addAndMakeVisible (b);
    killLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "kill", kill);
    canvas.addAndMakeVisible (random);
    random.onClick = [this] { randomMenu(); };
    random.setTooltip ("Vary the sound. Right-click a knob to protect it.");
    browser.onPresetsChanged = [this] { fillPresetList(); };
    engineLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "engineOn", engineOn);
    freezeLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "freeze", freeze);
    reverbLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "revOn", reverbOn);
    cloudLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "cloudOn", cloudOn);
    cloudFreezeLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "cloudFreeze", cloudFreeze);
    canvas.addAndMakeVisible (clear);
    clear.onClick = [this] { proc.clearTail = true; };
    canvas.addAndMakeVisible (presets);
    presets.onChange = [this]
    {
        const int i = presets.getSelectedId() - 1;
        const auto& all = proc.presets.entries();
        if (! isPositiveAndBelow (i, (int) all.size())) return;
        const auto e = all[(size_t) i];
        if (e.factory) proc.setCurrentProgram (e.index); else proc.presets.load (e);
        if (page == pagePresets) browser.rebuild();
    };
    fillPresetList();

    body.addAndMakeVisible (keys);
    keys.setAvailableRange (24, 108);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, petrol);
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, petrol.withAlpha (0.35f));
    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffd3d6d8));

    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 3 / 2, H * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setSize (W, H);
    setPage (pageSound);
    startTimerHz (30);
}

HarmonicSpaceEditor::~HarmonicSpaceEditor() { stopTimer(); setLookAndFeel (nullptr); }

void HarmonicSpaceEditor::setPage (int p)
{
    page = p;
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (tabList[i].page == p, dontSendNotification);
    if (p == pagePresets) browser.rebuild();
    updateVisibility();
}

void HarmonicSpaceEditor::updateVisibility()
{
    const int p = page;
    spaceMode.box.setVisible (p == pageSpace); route.box.setVisible (p == pageRouting);
    texture.box.setVisible (p == pageCloud); cloudFreeze.setVisible (p == pageCloud);
    slotBank.setVisible (p == pageMod); envelopeView.setVisible (p == pageMod);
    grid.setVisible (p == pageRhythm); browser.setVisible (p == pagePresets);
    for (auto& i : items) i.component->setVisible (i.page == p);
    for (auto& gr : groups)
        for (int i = 0; i < gr.count; ++i)
        {
            knobs[(size_t) (gr.first + i)]->slider.setVisible (visible (gr));
            knobs[(size_t) (gr.first + i)]->label.setVisible (visible (gr));
        }
    for (auto& l : lfos)
        for (Component* c : std::initializer_list<Component*> { &l.shape.box, &l.sync.box, &l.retrig.button }) c->setVisible (p == pageMod);
    for (int i = 0; i < hs::kNumModSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        for (Component* c : std::initializer_list<Component*> { &s.source.box, &s.dest.box, &s.curve.box, &s.amount }) c->setVisible (p == pageMod && i / slotsPerView == slotView);
    }
    canvas.repaint();
}

// ---- small building blocks --------------------------------------------------------

void HarmonicSpaceEditor::addToggle (const String& id, const String& name, int onPage, Rectangle<int> area)
{
    auto b = std::make_unique<ToggleButton> (name);
    jassert (proc.state.getParameter (id) != nullptr);
    b->setTitle (proc.state.getParameter (id)->getName (64));
    b->setBounds (area);
    body.addChildComponent (*b);
    auto link = std::make_shared<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, id, *b);
    items.push_back ({ std::move (b), std::move (link), onPage });
}

void HarmonicSpaceEditor::addCombo (const String& id, int onPage, Rectangle<int> area)
{
    auto* choice = dynamic_cast<AudioParameterChoice*> (proc.state.getParameter (id));
    jassert (choice != nullptr);
    auto box = std::make_unique<ComboBox>();
    box->addItemList (choice->choices, 1);
    box->setTitle (choice->getName (64)); box->setTooltip (choice->getName (64));
    box->setBounds (area);
    body.addChildComponent (*box);
    auto link = std::make_shared<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.state, id, *box);
    items.push_back ({ std::move (box), std::move (link), onPage });
}

TextButton& HarmonicSpaceEditor::addButton (const String& name, int onPage, Rectangle<int> area, std::function<void()> action)
{
    auto b = std::make_unique<TextButton> (name);
    auto& ref = *b;
    b->setBounds (area);
    b->onClick = std::move (action);
    body.addChildComponent (*b);
    items.push_back ({ std::move (b), nullptr, onPage });
    return ref;
}

void HarmonicSpaceEditor::knobMenu (Knob& k)
{
    PopupMenu m;
    const int cc = proc.midiControllerFor (k.id);
    m.addSectionHeader (k.slider.getTitle());
    m.addItem (1, proc.isLearning (k.id) ? "Cancel MIDI Learn" : "MIDI Learn: move a controller");
    if (cc >= 0) m.addItem (2, "Remove MIDI CC " + String (cc));
    m.addItem (3, "Protect from Random", true, proc.isLocked (k.id));
    m.addSeparator();
    m.addItem (4, "Default value");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (k.slider), [safe = SafePointer<HarmonicSpaceEditor> (this), id = k.id] (int choice)
    {
        if (safe == nullptr) return;
        auto& p = safe->proc;
        if (choice == 1) p.startLearning (id);
        if (choice == 2) p.forgetMidi (id);
        if (choice == 3) p.setLocked (id, ! p.isLocked (id));
        if (choice == 4) if (auto* q = p.state.getParameter (id)) q->setValueNotifyingHost (q->getDefaultValue());
    });
}

void HarmonicSpaceEditor::randomMenu()
{
    PopupMenu m, strength;
    m.addSectionHeader ("Vary");
    const char* const names[] { "Harmonics", "Resonance", "Spectral Cloud", "Space, chorus and delay", "Modulation", "Rhythm and arpeggiator", "Everything" };
    for (int i = 0; i < numElementsInArray (names); ++i) m.addItem (i + 1, names[i]);
    for (int i = 1; i <= 4; ++i) strength.addItem (100 + i, String (i * 25) + " %", true, std::abs (randomAmount - 0.25f * (float) i) < 0.13f);
    m.addSeparator();
    m.addSubMenu ("Strength", strength);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (random), [safe = SafePointer<HarmonicSpaceEditor> (this)] (int choice)
    {
        if (safe == nullptr || choice == 0) return;
        if (choice > 100) safe->randomAmount = 0.25f * (float) (choice - 100);
        else safe->proc.randomise ((HarmonicSpaceProcessor::RandomGroup) (choice - 1), safe->randomAmount);
    });
}

void HarmonicSpaceEditor::fillPresetList()
{
    presets.clear (dontSendNotification);
    const auto& all = proc.presets.entries();
    bool userStarted = false;
    for (int i = 0; i < (int) all.size(); ++i)
    {
        if (! all[(size_t) i].factory && ! userStarted) { presets.addSectionHeading ("User"); userStarted = true; }
        presets.addItem (all[(size_t) i].name, i + 1);
    }
    presets.setText (proc.presets.currentName, dontSendNotification);
}

String HarmonicSpaceEditor::chordName() const
{
    const int root = proc.chordRoot.load(), type = proc.chordType.load();
    if (root < 0 || type == hs::kChordNone) return {};
    static const char* const notes[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const String name (notes[root % 12]);
    if (type == hs::kChordCluster) return name + " Cluster";
    if (type == hs::kChordCustom)  return name + " Custom";
    return isPositiveAndBelow (type, (int) hs::kChords.size()) ? name + " " + hs::kChords[(size_t) type].name : String();
}

void HarmonicSpaceEditor::paint (Graphics& g) { g.fillAll (anthracite); }

void HarmonicSpaceEditor::resized()
{
    canvas.setBounds (0, 0, W, H);
    canvas.setTransform (AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H));
    body.setBounds (0, headerHeight, W, H - headerHeight);
    int x = 20;
    for (int i = 0; i < tabs.size(); ++i) { tabs[i]->setBounds (x, 64, tabList[i].width, 30); x += tabList[i].width + 13; }
    presets.setBounds (256, 18, 230, 30);
    random.setBounds (494, 18, 86, 30);
    engineOn.setBounds (596, 18, 96, 30);
    reverbOn.setBounds (696, 18, 70, 30);
    cloudOn.setBounds (770, 18, 62, 30);
    freeze.setBounds (848, 18, 70, 30);
    clear.setBounds (922, 18, 66, 30);
    kill.setBounds (992, 18, 56, 30);
    grid.setBounds (30, 310, 540, 176);
    browser.setBounds (pageArea);
    slotBank.setBounds (matrixArea.getRight() - 64, 281, 54, 22);
    envelopeView.setBounds (envArea.getRight() - 72, 281, 62, 22);
    cloudFreeze.setBounds (specArea.getRight() - 82, 281, 72, 24);
    texture.box.setBounds (texArea.getX() + 10, 312, texArea.getWidth() - 20, 28);
    spaceMode.box.setBounds (spaceArea.getRight() - 160, 281, 150, 26);
    route.box.setBounds (flowArea.getRight() - 150, 281, 140, 26);
    keys.setBounds (20, 650, 1160, 92);
    keys.setKeyWidth (1160.0f / 50.0f);
    for (auto& gr : groups)
    {
        if (gr.count == 0) continue;
        auto in = gr.area.withTrimmedTop (32).reduced (8, 4);
        if (gr.inset >= 0) in.removeFromTop (gr.inset);
        else if (gr.page >= 2) in.removeFromTop (gr.area == texArea ? 60 : 12);
        if (gr.page == pageMod && gr.area == envArea) in.removeFromTop (108);
        else if (gr.page == pageMod) in = in.removeFromRight (92).withSizeKeepingCentre (92, 118);
        const int rows = (gr.count + gr.columns - 1) / gr.columns, w = in.getWidth() / gr.columns, h = in.getHeight() / rows;
        for (int i = 0; i < gr.count; ++i)
        {
            auto& k = *knobs[(size_t) (gr.first + i)];
            Rectangle<int> r (in.getX() + (i % gr.columns) * w, in.getY() + (i / gr.columns) * h, w, h);
            r = r.withSizeKeepingCentre (w, jmin (h, 150));
            k.label.setBounds (r.removeFromTop (18));
            k.slider.setBounds (r);
        }
    }
    for (int i = 0; i < hs::kNumLfos; ++i)
    {
        auto& l = lfos[(size_t) i];
        const auto a = lfoArea (i);
        l.retrig.button.setBounds (a.getRight() - 62, a.getY() + 6, 54, 21);
        l.shape.box.setBounds (a.getX() + 8, a.getY() + 110, 118, 26);
        l.sync.box.setBounds (a.getX() + 8, a.getY() + 142, 118, 26);
    }
    for (int i = 0; i < hs::kNumModSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        const int y = slotTop + 4 + (i % slotsPerView) * slotStep;
        s.source.box.setBounds (830, y, 98, 28);
        s.dest.box.setBounds (931, y, 104, 28);
        s.curve.box.setBounds (1038, y, 68, 28);
        s.amount.setBounds (1109, y, 64, 28);
    }
}

void HarmonicSpaceEditor::timerCallback()
{
    for (size_t i = 0; i < shown.size(); ++i)
    {
        const float v = proc.spectrum[i].load (std::memory_order_relaxed);
        shown[i] = jmax (v, shown[i] * 0.8f);
    }
    const int c = proc.midiCount.load();
    midiLight = c != lastMidi ? 1.0f : midiLight * 0.85f;
    lastMidi = c;
    if (presets.getText() != proc.presets.currentName) presets.setText (proc.presets.currentName, dontSendNotification);
    body.repaint (display);
    for (auto& k : knobs)
        if (k->slider.isVisible())
        {
            const auto wanted = proc.isLearning (k->id) ? warn : proc.isLocked (k->id) ? petrolLight : dim;
            if (k->label.findColour (Label::textColourId) != wanted) k->label.setColour (Label::textColourId, wanted);
        }
    if (page == pageRhythm)
    {
        grid.repaint();
        for (auto [rate, sync] : std::initializer_list<std::pair<const char*, const char*>> { { "Gate Rate", "gateSync" }, { "Arp Rate", "arpSync" } })
            knobFor (rate).setEnabled (param (sync) < 0.5f);
    }
    if (page == pageFx) knobFor ("Delay Time").setEnabled (param ("dlySync") < 0.5f);
    if (page == pageHarmony) body.repaint (930, 280, 240, 24);
    if (page == pageRouting)
    {
        const bool hybrid = param ("route") > 1.5f;     // the sends are fixed in the other two
        for (auto* n : { "Send Input", "Send Resonator", "Input to Cloud", "Resonator to Cloud", "Reverb to Cloud" }) knobFor (n).setEnabled (hybrid);
        body.repaint (flowArea.withTrimmedTop (34));
    }
    if (page == pageMod)
    {
        body.repaint (envCurve);
        for (int i = 0; i < hs::kNumLfos; ++i)
        {
            body.repaint (lfoWave (i));
            // A synced LFO ignores its Rate knob, so show that.
            const bool synced = param ("lfo" + String (i + 1) + "Sync") > 0.5f;
            for (auto& gr : groups)
                if (gr.area == lfoArea (i)) knobs[(size_t) gr.first]->slider.setEnabled (! synced);
        }
    }
    canvas.repaint (1060, 8, 140, 50);
}

void HarmonicSpaceEditor::paintHeader (Graphics& g)
{
    g.setColour (text); g.setFont (font (24.0f, true));
    g.drawText ("HARMONIC SPACE", 20, 12, 232, 40, Justification::centredLeft);
    g.setFont (font (13.0f));
    g.setColour (petrolLight.withAlpha (0.15f + 0.85f * midiLight)); g.fillEllipse (1066, 28, 10, 10);
    g.setColour (dim); g.drawText ("MIDI", 1080, 18, 34, 30, Justification::centredLeft);
    auto meter = [&g] (int y, float v)
    {
        const float db = Decibels::gainToDecibels (v, -60.0f);
        g.setColour (dark); g.fillRect (1116, y, 64, 5);
        g.setColour (db > -0.1f ? warn : petrol);
        g.fillRect (1116.0f, (float) y, 64.0f * jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f), 5.0f);
    };
    meter (26, proc.peakIn.load()); meter (37, proc.peakOut.load());
}

void HarmonicSpaceEditor::paintBody (Graphics& g)
{
    // spectrum: real energy stored in the resonators
    g.setColour (dark); g.fillRoundedRectangle (display.toFloat(), 5.0f);
    const auto plot = display.reduced (14, 10).withTrimmedBottom (18).toFloat();
    g.setFont (font (12.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = plot.getX() + plot.getWidth() * std::log10 (f / 20.0f) / 3.0f;
        g.setColour (edge.withAlpha (0.6f)); g.drawVerticalLine (roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (dim);
        g.drawText (f >= 1000 ? String (roundToInt (f / 1000)) + " kHz" : String (roundToInt (f)) + " Hz",
                    Rectangle<float> (x - 30, plot.getBottom() + 2, 60, 16), Justification::centred);
    }
    const float bw = plot.getWidth() / (float) shown.size();
    g.setGradientFill (ColourGradient (petrolLight, 0, plot.getY(), petrol.darker (0.6f), 0, plot.getBottom(), false));
    for (size_t i = 0; i < shown.size(); ++i)
    {
        const float h = plot.getHeight() * jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (shown[i], -90.0f) + 80.0f) / 80.0f);
        if (h > 0.5f) g.fillRect (plot.getX() + bw * (float) i + 1, plot.getBottom() - h, bw - 2, h);
    }
    g.setColour (text); g.setFont (font (13.0f));
    if (proc.held.load() + proc.tails.load() == 0)
        g.drawText ("Play a note to tune the resonances. The input signal makes them sound.", plot, Justification::centred);
    else
        g.drawText (String (proc.held.load()) + " notes   " + String (proc.tails.load()) + " tails   " + String (proc.partials.load()) + " partials   " + String (proc.modes.load()) + " modes   " + String (proc.grains.load()) + " grains",
                    plot.withHeight (18), Justification::centredRight);

    for (auto& gr : groups)
    {
        if (! visible (gr)) continue;
        const auto r = gr.area.toFloat();
        g.setGradientFill (ColourGradient (panel.brighter (0.06f), 0, r.getY(), panel, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (edge); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (petrolLight); g.setFont (font (14.0f, true));
        g.drawText (gr.title, gr.area.withHeight (30).withTrimmedLeft (14), Justification::centredLeft);
    }
    if (page == pageMod) paintModulation (g);
    if (page == pageRouting) paintRouting (g);
    if (page == pageHarmony)
    {
        g.setColour (text); g.setFont (font (14.0f, true));
        g.drawText (chordName(), 930, 280, 240, 24, Justification::centredRight);
    }
    if (page == pageRhythm)
    {
        g.setColour (dim); g.setFont (font (12.0f));
        g.drawText ("Speed: Res, Rev, Cloud", 605, 341, 140, 26, Justification::centredLeft);
    }
}

Slider& HarmonicSpaceEditor::knobFor (const char* title)
{
    for (auto& k : knobs) if (k->slider.getTitle() == title) return k->slider;
    jassertfalse; return knobs.front()->slider;
}

void HarmonicSpaceEditor::paintRouting (Graphics& g)
{
    // Drawn from the very gains the audio uses, so it always shows what is heard.
    auto c = proc.connections();
    if (param ("revOn") < 0.5f)   c.inRev = c.resRev = 0;            // nobody listens there
    if (param ("cloudOn") < 0.5f) c.inCloud = c.resCloud = c.revCloud = 0;
    g.setColour (dark); g.fillRoundedRectangle (flowArea.withTrimmedTop (38).reduced (12, 8).toFloat(), 5);
    const Rectangle<float> in (48, 445, 76, 40), res (200, 340, 124, 44), rev (270, 443, 124, 44), cloud (340, 546, 124, 44), out (482, 445, 76, 40);
    auto wire = [&g] (Point<float> a, Point<float> b, double gain, float bend, float sideways = 0.0f)
    {
        if (gain < 0.001) return;
        const float strength = jlimit (0.0f, 1.0f, ((float) Decibels::gainToDecibels (gain) + 48.0f) / 48.0f);
        Path p; p.startNewSubPath (a); p.quadraticTo ((a.x + b.x) * 0.5f + sideways, (a.y + b.y) * 0.5f + bend, b.x, b.y);
        Path arrow; const PathStrokeType stroke (1.0f + 2.0f * strength);
        stroke.createStrokedPath (arrow, p);
        g.setColour (petrolLight.withAlpha (0.25f + 0.75f * strength)); g.fillPath (arrow);
        const auto tip = p.getPointAlongPath (p.getLength()), before = p.getPointAlongPath (p.getLength() - 10.0f);
        Path head; head.addArrow (Line<float> (before, tip), 0.0f, 10.0f, 10.0f); g.fillPath (head);
    };
    const Point<float> from (in.getRight(), in.getCentreY()), to (out.getX(), out.getCentreY());
    wire (from, { res.getX(), res.getCentreY() }, proc.state.getRawParameterValue ("engineOn")->load() > 0.5f ? 1.0 : 0.0, -30);
    wire (from, { rev.getX(), rev.getCentreY() }, c.inRev, 0);
    wire (from, { cloud.getX(), cloud.getCentreY() }, c.inCloud, 40);
    wire ({ res.getCentreX() + 20, res.getBottom() }, { rev.getCentreX() - 20, rev.getY() }, c.resRev, 0);
    wire ({ rev.getCentreX() + 20, rev.getBottom() }, { cloud.getCentreX() - 10, cloud.getY() }, c.revCloud, 0);
    wire ({ res.getX() + 24, res.getBottom() }, { cloud.getX() + 16, cloud.getY() }, c.resCloud, 45, -85);
    wire ({ res.getRight(), res.getCentreY() }, to, c.resOut, -30);
    wire ({ rev.getRight(), rev.getCentreY() }, to, c.revOut, 0);
    wire ({ cloud.getRight(), cloud.getCentreY() }, to, c.cloudOut, 30);
    auto box = [&g] (Rectangle<float> r, const char* name, bool on)
    {
        g.setColour (on ? petrol.darker (0.45f) : panel); g.fillRoundedRectangle (r, 4);
        g.setColour (on ? petrolLight : edge); g.drawRoundedRectangle (r, 4, 1);
        g.setColour (on ? Colours::white : dim); g.setFont (font (14.0f, true)); g.drawText (name, r, Justification::centred);
    };
    box (in, "INPUT", true); box (out, "WET", true);
    box (res, "RESONATOR", param ("engineOn") > 0.5f); box (rev, "REVERB", param ("revOn") > 0.5f); box (cloud, "CLOUD", param ("cloudOn") > 0.5f);
}

void HarmonicSpaceEditor::paintModulation (Graphics& g)
{
    // ADSR drawn with the times of the knobs; the dot is the envelope of the latest note.
    g.setColour (dark); g.fillRoundedRectangle (envCurve.toFloat(), 4.0f);
    const auto r = envCurve.reduced (8).toFloat();
    const String env = envView == 0 ? String ("env") : "env" + String (envView + 1);
    const float a = std::sqrt (param (env + "A")), d = std::sqrt (param (env + "D")), rel = std::sqrt (param (env + "R")), sus = param (env + "S");
    const float unit = r.getWidth() / (a + d + rel + 0.6f);
    auto y = [&r] (float v) { return r.getBottom() - v * r.getHeight(); };
    Path p; p.startNewSubPath (r.getX(), y (0));
    float x = r.getX() + a * unit; p.lineTo (x, y (1));
    for (int i = 1; i <= 24; ++i) p.lineTo (x + d * unit * (float) i / 24, y (sus + (1 - sus) * std::exp (-5.0f * (float) i / 24)));
    x += (d + 0.6f) * unit; p.lineTo (x, y (sus));
    for (int i = 1; i <= 24; ++i) p.lineTo (x + rel * unit * (float) i / 24, y (sus * std::exp (-5.0f * (float) i / 24)));
    const bool active = envView > 0 || param ("envAmount") > 0.0005f;
    g.setColour (active ? petrolLight : edge.brighter (0.2f)); g.strokePath (p, PathStrokeType (2.0f));
    if (! active)
    {
        g.setColour (text); g.setFont (font (13.0f));
        g.drawText ("Turn up Amount to shape the level", r.withTrimmedLeft (r.getWidth() * 0.12f).withHeight (18), Justification::centredRight);
    }
    if (envView == 0) { g.setColour (text.withAlpha (0.5f)); g.drawHorizontalLine (roundToInt (y (proc.envelope.load())), r.getX(), r.getRight()); }

    for (int i = 0; i < hs::kNumLfos; ++i)
    {
        const auto w = lfoWave (i).toFloat();
        g.setColour (dark); g.fillRoundedRectangle (w, 4.0f);
        const auto in = w.reduced (5, 8);
        const auto shape = (hs::LfoShape) roundToInt (param ("lfo" + String (i + 1) + "Shape"));
        const bool isRandom = shape == hs::LfoShape::sampleHold || shape == hs::LfoShape::smoothRandom;
        const int cycles = isRandom ? 5 : 1;              // random shapes: a typical stretch
        Path q;
        for (int k = 0; k <= 100; ++k)
        {
            const double t = cycles * jmin (0.9999, k / 100.0), whole = std::floor (t);
            const auto v = (float) hs::lfoValue (shape, t - whole, i, (juce::int64) whole);
            const Point<float> pt (in.getX() + in.getWidth() * (float) k / 100, in.getCentreY() - v * in.getHeight() * 0.5f);
            if (k == 0) q.startNewSubPath (pt); else q.lineTo (pt);
        }
        g.setColour (petrol); g.strokePath (q, PathStrokeType (1.6f));
        const float px = isRandom ? in.getRight() : in.getX() + in.getWidth() * proc.lfoPhase[(size_t) i].load();
        g.setColour (Colours::white);
        g.fillEllipse (Rectangle<float> (7, 7).withCentre ({ px, in.getCentreY() - proc.lfoOutput[(size_t) i].load() * in.getHeight() * 0.5f }));
    }
    g.setColour (dim); g.setFont (font (12.0f));
    g.drawText ("Source", 834, 306, 100, 18, Justification::centredLeft);
    g.drawText ("Destination", 935, 306, 100, 18, Justification::centredLeft);
    g.drawText ("Curve", 1042, 306, 50, 18, Justification::centred);
    g.drawText ("Amount", 1109, 306, 64, 18, Justification::centred);
}
