#include "PluginEditor.h"
using namespace juce;

namespace
{
constexpr int W = 1200, H = 760;
const Colour anthracite { 0xff1b1e21 }, panel { 0xff272b2f }, edge { 0xff3a4046 }, dark { 0xff121416 },
             petrol { 0xff1f9aa8 }, petrolLight { 0xff5fd3dc }, text { 0xffd8dcdf }, dim { 0xff939ba2 };
constexpr int slotTop = 324, slotStep = 38;
Font font (float size, bool bold = false) { return Font (FontOptions (size, bold ? Font::bold : Font::plain)); }
const Rectangle<int> display { 20, 70, 1160, 190 };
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
        canvas.addAndMakeVisible (k->slider); canvas.addAndMakeVisible (k->label);
        knobs.push_back (std::move (k));
    };
    auto group = [&] (const char* title, Rectangle<int> area, int columns, std::initializer_list<std::pair<const char*, const char*>> list, int onPage = 0)
    {
        groups.push_back ({ title, area, (int) knobs.size(), (int) list.size(), columns, onPage });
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
        { "envA", "Attack" }, { "envD", "Decay" }, { "envS", "Sustain" }, { "envR", "Release" }, { "envAmount", "Amount" } }, 1);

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
        canvas.addAndMakeVisible (c.box);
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
        canvas.addAndMakeVisible (l.retrig.button);
    }
    group ("MODULATION MATRIX", matrixArea, 1, {}, 1);
    for (int i = 0; i < hs::kNumModSlots; ++i)
    {
        const String id = "mod" + String (i + 1);
        auto& s = slots[(size_t) i];
        combo (s.source, id + "Src"); combo (s.dest, id + "Dst");
        s.amount.setSliderStyle (Slider::LinearBar);
        s.link = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.state, id + "Amt", s.amount);
        s.amount.setTextValueSuffix (" %");
        s.amount.setDoubleClickReturnValue (true, 0.0);
        s.amount.setTitle ("Mod " + String (i + 1) + " Amount");
        canvas.addAndMakeVisible (s.amount);
    }
    combo (spaceMode, "revMode"); combo (route, "route"); combo (texture, "cloudTexture");
    for (auto* t : { &tabSound, &tabSpace, &tabCloud, &tabMod, &tabRouting }) canvas.addAndMakeVisible (t);
    tabSound.onClick = [this] { setPage (0); };
    tabMod.onClick   = [this] { setPage (1); };
    tabSpace.onClick = [this] { setPage (2); };
    tabCloud.onClick = [this] { setPage (3); };
    tabRouting.onClick = [this] { setPage (4); };

    for (auto* b : { &engineOn, &reverbOn, &cloudOn, &freeze, &cloudFreeze }) canvas.addAndMakeVisible (b);
    engineLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "engineOn", engineOn);
    freezeLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "freeze", freeze);
    reverbLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "revOn", reverbOn);
    cloudLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "cloudOn", cloudOn);
    cloudFreezeLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, "cloudFreeze", cloudFreeze);
    canvas.addAndMakeVisible (clear);
    clear.onClick = [this] { proc.clearTail = true; };
    canvas.addAndMakeVisible (presets);
    for (int i = 0; i < proc.getNumPrograms(); ++i) presets.addItem (proc.getProgramName (i), i + 1);
    presets.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    presets.onChange = [this] { proc.setCurrentProgram (presets.getSelectedId() - 1); };

    canvas.addAndMakeVisible (keys);
    keys.setAvailableRange (24, 108);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, petrol);
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, petrol.withAlpha (0.35f));
    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffd3d6d8));

    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 3 / 2, H * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setSize (W, H);
    setPage (0);
    startTimerHz (30);
}

HarmonicSpaceEditor::~HarmonicSpaceEditor() { stopTimer(); setLookAndFeel (nullptr); }

void HarmonicSpaceEditor::setPage (int p)
{
    page = p;
    tabSound.setToggleState (p == 0, dontSendNotification);
    tabMod.setToggleState (p == 1, dontSendNotification);
    tabSpace.setToggleState (p == 2, dontSendNotification);
    tabCloud.setToggleState (p == 3, dontSendNotification);
    tabRouting.setToggleState (p == 4, dontSendNotification);
    spaceMode.box.setVisible (p == 2); route.box.setVisible (p == 4);
    texture.box.setVisible (p == 3); cloudFreeze.setVisible (p == 3);
    for (auto& gr : groups)
        for (int i = 0; i < gr.count; ++i)
        {
            knobs[(size_t) (gr.first + i)]->slider.setVisible (gr.page == p);
            knobs[(size_t) (gr.first + i)]->label.setVisible (gr.page == p);
        }
    for (auto& l : lfos)
        for (Component* c : std::initializer_list<Component*> { &l.shape.box, &l.sync.box, &l.retrig.button }) c->setVisible (p == 1);
    for (auto& s : slots)
        for (Component* c : std::initializer_list<Component*> { &s.source.box, &s.dest.box, &s.amount }) c->setVisible (p == 1);
    canvas.repaint();
}

void HarmonicSpaceEditor::paint (Graphics& g) { g.fillAll (anthracite); }

void HarmonicSpaceEditor::resized()
{
    canvas.setBounds (0, 0, W, H);
    canvas.setTransform (AffineTransform::scale ((float) getWidth() / W, (float) getHeight() / H));
    int x = 248;
    for (auto [t, width] : std::initializer_list<std::pair<Component*, int>> { { &tabSound, 64 }, { &tabSpace, 60 }, { &tabCloud, 64 }, { &tabMod, 50 }, { &tabRouting, 78 } })
    { t->setBounds (x, 20, width, 30); x += width + 4; }
    presets.setBounds (596, 20, 138, 30);
    engineOn.setBounds (744, 20, 88, 30);
    reverbOn.setBounds (836, 20, 64, 30);
    cloudOn.setBounds (904, 20, 56, 30);
    freeze.setBounds (964, 20, 62, 30);
    clear.setBounds (1030, 20, 56, 30);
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
        if (gr.page >= 2) in.removeFromTop (gr.area == texArea ? 60 : 12);
        if (gr.area == envArea) in.removeFromTop (108);
        else if (gr.page == 1) in = in.removeFromRight (92).withSizeKeepingCentre (92, 118);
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
        const int y = slotTop + 4 + i * slotStep;
        s.source.box.setBounds (832, y, 112, 28);
        s.dest.box.setBounds (950, y, 112, 28);
        s.amount.setBounds (1068, y, 100, 28);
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
    if (presets.getSelectedId() != proc.getCurrentProgram() + 1)
        presets.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    canvas.repaint (display);
    if (page == 4)
    {
        const bool hybrid = param ("route") > 1.5f;     // the sends are fixed in the other two
        for (auto* n : { "Send Input", "Send Resonator", "Input to Cloud", "Resonator to Cloud", "Reverb to Cloud" }) knobFor (n).setEnabled (hybrid);
        canvas.repaint (flowArea.withTrimmedTop (34));
    }
    if (page == 1)
    {
        canvas.repaint (envCurve);
        for (int i = 0; i < hs::kNumLfos; ++i)
        {
            canvas.repaint (lfoWave (i));
            // A synced LFO ignores its Rate knob, so show that.
            const bool synced = param ("lfo" + String (i + 1) + "Sync") > 0.5f;
            for (auto& gr : groups)
                if (gr.area == lfoArea (i)) knobs[(size_t) gr.first]->slider.setEnabled (! synced);
        }
    }
    canvas.repaint (1090, 10, 110, 50);
}

void HarmonicSpaceEditor::paintCanvas (Graphics& g)
{
    g.setColour (text);        g.setFont (font (24.0f, true));
    g.drawText ("HARMONIC SPACE", 20, 14, 232, 40, Justification::centredLeft);
    g.setFont (font (13.0f));
    g.setColour (petrolLight.withAlpha (0.15f + 0.85f * midiLight)); g.fillEllipse (1096, 30, 10, 10);
    g.setColour (dim); g.drawText ("MIDI", 1109, 20, 34, 30, Justification::centredLeft);

    // meters
    auto meter = [&g] (int y, float v)
    {
        const float db = Decibels::gainToDecibels (v, -60.0f);
        g.setColour (dark); g.fillRect (1144, y, 36, 5);
        g.setColour (db > -0.1f ? Colour (0xffd9603f) : petrol);
        g.fillRect (1144.0f, (float) y, 36.0f * jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f), 5.0f);
    };
    meter (27, proc.peakIn.load()); meter (38, proc.peakOut.load());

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
        if (gr.page != page) continue;
        const auto r = gr.area.toFloat();
        g.setGradientFill (ColourGradient (panel.brighter (0.06f), 0, r.getY(), panel, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (edge); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (petrolLight); g.setFont (font (14.0f, true));
        g.drawText (gr.title, gr.area.withHeight (30).withTrimmedLeft (14), Justification::centredLeft);
    }
    if (page == 1) paintModulation (g);
    if (page == 4) paintRouting (g);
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
    const float a = std::sqrt (param ("envA")), d = std::sqrt (param ("envD")), rel = std::sqrt (param ("envR")), sus = param ("envS");
    const float unit = r.getWidth() / (a + d + rel + 0.6f);
    auto y = [&r] (float v) { return r.getBottom() - v * r.getHeight(); };
    Path p; p.startNewSubPath (r.getX(), y (0));
    float x = r.getX() + a * unit; p.lineTo (x, y (1));
    for (int i = 1; i <= 24; ++i) p.lineTo (x + d * unit * (float) i / 24, y (sus + (1 - sus) * std::exp (-5.0f * (float) i / 24)));
    x += (d + 0.6f) * unit; p.lineTo (x, y (sus));
    for (int i = 1; i <= 24; ++i) p.lineTo (x + rel * unit * (float) i / 24, y (sus * std::exp (-5.0f * (float) i / 24)));
    const bool active = param ("envAmount") > 0.0005f;
    g.setColour (active ? petrolLight : edge.brighter (0.2f)); g.strokePath (p, PathStrokeType (2.0f));
    if (! active)
    {
        g.setColour (text); g.setFont (font (13.0f));
        g.drawText ("Turn up Amount to shape the level", r.withTrimmedLeft (r.getWidth() * 0.12f).withHeight (18), Justification::centredRight);
    }
    g.setColour (text.withAlpha (0.5f)); g.drawHorizontalLine (roundToInt (y (proc.envelope.load())), r.getX(), r.getRight());

    for (int i = 0; i < hs::kNumLfos; ++i)
    {
        const auto w = lfoWave (i).toFloat();
        g.setColour (dark); g.fillRoundedRectangle (w, 4.0f);
        const auto in = w.reduced (5, 8);
        const auto shape = (hs::LfoShape) roundToInt (param ("lfo" + String (i + 1) + "Shape"));
        const bool random = shape == hs::LfoShape::sampleHold || shape == hs::LfoShape::smoothRandom;
        const int cycles = random ? 5 : 1;              // random shapes: a typical stretch
        Path q;
        for (int k = 0; k <= 100; ++k)
        {
            const double t = cycles * jmin (0.9999, k / 100.0), whole = std::floor (t);
            const auto v = (float) hs::lfoValue (shape, t - whole, i, (juce::int64) whole);
            const Point<float> pt (in.getX() + in.getWidth() * (float) k / 100, in.getCentreY() - v * in.getHeight() * 0.5f);
            if (k == 0) q.startNewSubPath (pt); else q.lineTo (pt);
        }
        g.setColour (petrol); g.strokePath (q, PathStrokeType (1.6f));
        const float px = random ? in.getRight() : in.getX() + in.getWidth() * proc.lfoPhase[(size_t) i].load();
        g.setColour (Colours::white);
        g.fillEllipse (Rectangle<float> (7, 7).withCentre ({ px, in.getCentreY() - proc.lfoOutput[(size_t) i].load() * in.getHeight() * 0.5f }));
    }
    g.setColour (dim); g.setFont (font (12.0f));
    g.drawText ("Source", 836, 306, 100, 18, Justification::centredLeft);
    g.drawText ("Destination", 954, 306, 100, 18, Justification::centredLeft);
    g.drawText ("Amount", 1068, 306, 100, 18, Justification::centred);
}
