#include "PluginEditor.h"

using namespace juce;

namespace
{
const Colour kPlate (0xff1b1c1f), kInk (0xffe9e6df), kDim (0xff8d8a84), kLedOff (0xff2c1d14),
             kAmber (0xffffb43a), kRed (0xffff4a3a);

Font font (float size, bool bold = true) { return Font (FontOptions (size, bold ? Font::bold : Font::plain)); }

void drawLed (Graphics& g, Rectangle<float> r, bool on, Colour c, bool round = true)
{
    if (on)
    {
        g.setColour (c.withAlpha (0.35f));
        g.fillEllipse (r.expanded (4.0f));
        g.setColour (c);
    }
    else g.setColour (kLedOff);
    round ? g.fillEllipse (r) : g.fillRoundedRectangle (r, 1.0f);
    if (on) { g.setColour (Colours::white.withAlpha (0.35f)); round ? g.fillEllipse (r.reduced (r.getWidth() * 0.32f)) : g.fillRect (r.reduced (r.getWidth() * 0.3f, r.getHeight() * 0.3f)); }
}

void drawHwButton (Graphics& g, Rectangle<float> r, const String& text, bool down)
{
    if (! down) { g.setColour (Colour (0xff0b0b0c)); g.fillRoundedRectangle (r.translated (0, 3), 4.0f); }
    else r = r.translated (0, 2);
    g.setGradientFill (ColourGradient (Colour (0xff4a4d53), r.getX(), r.getY(), Colour (0xff2e3034), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (Colours::white.withAlpha (0.18f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3, r.getRight() - 3);
    g.setColour (kInk);
    g.setFont (font (9.5f));
    g.drawText (text, r, Justification::centred);
}
} // namespace

namespace duress::ui
{
// ---------------------------------------------------------------- knobs
void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = bounds.getCentre();
    const float R = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    // scale 0..10
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 10.0f, sx = std::sin (a), sy = -std::cos (a);
        g.setColour (kInk);
        g.drawLine (c.x + sx * R * 0.71f, c.y + sy * R * 0.71f, c.x + sx * R * 0.80f, c.y + sy * R * 0.80f, i % 5 ? 1.0f : 2.0f);
        g.setColour (Colour (0xffbdb9b1));
        g.setFont (font (R * 0.13f));
        g.drawText (String (i), Rectangle<float> (R * 0.3f, R * 0.18f).withCentre ({ c.x + sx * R * 0.92f, c.y + sy * R * 0.92f }), Justification::centred);
    }
    // body
    const float br = R * 0.61f;
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - br, c.y - br + 3, br * 2, br * 2);
    ColourGradient grad (Colour (0xff5c5f66), c.x - br * 0.4f, c.y - br * 0.6f, Colour (0xff121315), c.x + br, c.y + br, true);
    grad.addColour (0.55, Colour (0xff2a2c30));
    g.setGradientFill (grad);
    g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
    g.setColour (Colour (0xff0a0a0b));
    g.drawEllipse (c.x - br, c.y - br, br * 2, br * 2, 2.0f);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawEllipse (c.x - br * 0.77f, c.y - br * 0.77f, br * 1.54f, br * 1.54f, 1.0f);
    // pointer
    const float a = a0 + (a1 - a0) * pos;
    Path p;
    p.addRoundedRectangle (-R * 0.03f, -br * 0.93f, R * 0.06f, br * 0.47f, R * 0.03f);
    g.setColour (kInk);
    g.fillPath (p, AffineTransform::rotation (a).translated (c));
}

Knob::Knob (DuressProcessor& p, const char* paramId, const String& n, int knobSize)
    : name (n), size (knobSize), param (p.apvts.getParameter (paramId))
{
    slider.setSliderStyle (Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    addAndMakeVisible (slider);
    readout.setJustificationType (Justification::centred);
    readout.setFont (font (11.0f));
    readout.setColour (Label::textColourId, kAmber.withAlpha (0.9f));
    readout.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (readout);
    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramId, slider);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    auto update = [this] { readout.setText (param->getCurrentValueAsText(), dontSendNotification); };
    slider.onValueChange = update;
    update();
}

void Knob::resized()
{
    slider.setBounds ((getWidth() - size) / 2, 0, size, size);
    readout.setBounds (0, size + 18, getWidth(), 16);
}

void Knob::paint (Graphics& g)
{
    g.setColour (kInk);
    g.setFont (font (11.0f));
    g.drawText (name, 0, size, getWidth(), 18, Justification::centred);
}

// ---------------------------------------------------------------- cycler
Cycler::Cycler (StringArray l, String b, Layout lay) : labels (std::move (l)), buttonText (std::move (b)), layout (lay) {}

Rectangle<int> Cycler::buttonArea() const
{
    return layout == Layout::buttonBelow ? Rectangle<int> (0, labels.size() * 15 + 10, 50, 30).withX ((getWidth() - 50) / 2)
                                         : Rectangle<int> (0, (labels.size() * 15 - 30) / 2, 50, 30);
}

Rectangle<int> Cycler::ledRow (int i) const
{
    const int x = layout == Layout::buttonBelow ? (getWidth() - 56) / 2 : 62;
    return { x, i * 15, 64, 13 };
}

void Cycler::paint (Graphics& g)
{
    const auto on = lit ? lit() : std::vector<bool> ((size_t) labels.size());
    for (int i = 0; i < labels.size(); ++i)
    {
        const auto r = ledRow (i);
        drawLed (g, Rectangle<float> ((float) r.getX(), (float) r.getCentreY() - 4.5f, 9.0f, 9.0f), on[(size_t) i], kAmber);
        g.setColour (on[(size_t) i] ? kInk : kDim);
        g.setFont (font (10.0f));
        g.drawText (labels[i], r.withTrimmedLeft (16), Justification::centredLeft);
    }
    drawHwButton (g, buttonArea().toFloat(), buttonText, down);
}

void Cycler::mouseDown (const MouseEvent& e)
{
    if (buttonArea().contains (e.getPosition()))
    {
        down = true;
        if (step) step (e.mods.isShiftDown() ? -1 : 1);
    }
    else
        for (int i = 0; i < labels.size(); ++i)
            if (ledRow (i).contains (e.getPosition()) && pick) pick (i);
    repaint();
}

void Cycler::mouseUp (const MouseEvent&) { down = false; repaint(); }

// ---------------------------------------------------------------- IN button
void InButton::paint (Graphics& g)
{
    const auto lamp = Rectangle<float> (14, 14).withCentre ({ (float) getWidth() * 0.5f, 10.0f });
    drawLed (g, lamp, on, kRed);
    drawHwButton (g, Rectangle<float> (0, 30, (float) getWidth(), 30), "IN", down);
}

// ---------------------------------------------------------------- panel
Panel::Panel (DuressProcessor& p)
    : proc (p),
      input (p, "input", "INPUT", 142), attack (p, "attack", "ATTACK", 124),
      release (p, "release", "RELEASE", 124), grit (p, "grit", "GRIT", 108), mix (p, "mix", "MIX", 108),
      output (p, "output", "OUTPUT", 142),
      ratio ({ "NUKE", "20:1", "10:1", "6:1", "4:1", "3:1", "2:1", "1:1" }, "RATIO", Cycler::Layout::buttonBelow),
      det ({ "HP", "BAND", "LINK" }, "DET", Cycler::Layout::buttonLeft),
      audio ({ "DIST 2", "DIST 3", "HP" }, "AUDIO", Cycler::Layout::buttonLeft),
      gritType ({ "DRIVE", "FUZZ", "CRUSH" }, "TYPE", Cycler::Layout::buttonBelow)
{
    for (auto* k : { &input, &attack, &release, &grit, &mix, &output }) { k->slider.setLookAndFeel (&look); addAndMakeVisible (k); }

    // drum presets (the processor's programs)
    for (int i = 0; i < p.getNumPrograms(); ++i) presets.addItem (p.getProgramName (i), i + 1);
    presets.setTextWhenNothingSelected ("Presets");
    presets.setColour (ComboBox::backgroundColourId, Colour (0xff111214));
    presets.setColour (ComboBox::outlineColourId, Colours::white.withAlpha (0.12f));
    presets.setColour (ComboBox::textColourId, kInk);
    presets.setColour (ComboBox::arrowColourId, kAmber);
    presets.setSelectedId (p.presetShown + 1, dontSendNotification);
    presets.onChange = [this]
    {
        if (presets.getSelectedId() > 0) { proc.setCurrentProgram (presets.getSelectedId() - 1); presetSnapshot = snapshot(); }
    };
    if (proc.presetShown >= 0) presetSnapshot = snapshot();
    addAndMakeVisible (presets);

    // RATIO: LEDs top to bottom NUKE .. 1:1, BRIT (after NUKE) lights all of them
    ratio.lit = [this] { const int r = (int) get ("ratio"); std::vector<bool> v (8); for (int i = 0; i < 8; ++i) v[(size_t) i] = r == 8 || r == 7 - i; return v; };
    ratio.step = [this] (int d) { set ("ratio", (float) (((int) get ("ratio") + d + 9) % 9)); };
    ratio.pick = [this] (int i) { set ("ratio", (float) (7 - i)); };

    // DET: HP, BAND, LINK; the button steps through every combination, starting from LINK alone
    static const int detStates[8][3] = { { 0, 0, 1 }, { 1, 0, 1 }, { 0, 1, 1 }, { 1, 1, 1 }, { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } };
    static const char* detIds[3] = { "detHp", "detBand", "link" };
    det.lit = [this] { return std::vector<bool> { get ("detHp") > 0.5f, get ("detBand") > 0.5f, get ("link") > 0.5f }; };
    det.step = [this] (int d)
    {
        int cur = 0;
        for (int s = 0; s < 8; ++s)
            if ((get ("detHp") > 0.5f) == (bool) detStates[s][0] && (get ("detBand") > 0.5f) == (bool) detStates[s][1] && (get ("link") > 0.5f) == (bool) detStates[s][2]) cur = s;
        const int n = (cur + d + 8) % 8;
        for (int b = 0; b < 3; ++b) set (detIds[b], (float) detStates[n][b]);
    };
    det.pick = [this] (int i) { set (detIds[i], get (detIds[i]) > 0.5f ? 0.0f : 1.0f); };

    // AUDIO: DIST 2, DIST 3, HP; the button steps off, D2, D3, HP, HP+D2, HP+D3
    static const int audStates[6][2] = { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } };
    audio.lit = [this] { const int d = (int) get ("dist"); return std::vector<bool> { d == 1, d == 2, get ("audioHp") > 0.5f }; };
    audio.step = [this] (int d)
    {
        int cur = 0;
        for (int s = 0; s < 6; ++s)
            if ((int) get ("dist") == audStates[s][0] && (get ("audioHp") > 0.5f) == (bool) audStates[s][1]) cur = s;
        const int n = (cur + d + 6) % 6;
        set ("dist", (float) audStates[n][0]);
        set ("audioHp", (float) audStates[n][1]);
    };
    audio.pick = [this] (int i)
    {
        if (i == 2) set ("audioHp", get ("audioHp") > 0.5f ? 0.0f : 1.0f);
        else set ("dist", (int) get ("dist") == i + 1 ? 0.0f : (float) (i + 1));
    };

    // GRIT TYPE: DRIVE, FUZZ, CRUSH
    gritType.lit = [this] { const int t = (int) get ("gritType"); return std::vector<bool> { t == 0, t == 1, t == 2 }; };
    gritType.step = [this] (int d) { set ("gritType", (float) (((int) get ("gritType") + d + 3) % 3)); };
    gritType.pick = [this] (int i) { set ("gritType", (float) i); };

    inButton.onClick = [this] { set ("active", get ("active") > 0.5f ? 0.0f : 1.0f); };

    for (auto* c : std::initializer_list<Component*> { &ratio, &det, &audio, &gritType, &inButton }) addAndMakeVisible (c);
    setSize (W, H);
    startTimerHz (30);
}

Panel::~Panel()
{
    for (auto* k : { &input, &attack, &release, &grit, &mix, &output }) k->slider.setLookAndFeel (nullptr);
}

float Panel::get (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

std::vector<float> Panel::snapshot() const
{
    std::vector<float> v;
    for (auto* prm : proc.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm); r && r->getParameterID() != "active") v.push_back (r->getValue());
    return v;
}

void Panel::set (const char* id, float plain)
{
    auto* p = proc.apvts.getParameter (id);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (plain));
    p->endChangeGesture();
}

void Panel::resized()
{
    input.setBounds (64, 62, 150, 200);
    attack.setBounds (222, 72, 140, 190);
    release.setBounds (370, 72, 140, 190);
    ratio.setBounds (528, 70, 90, 170);
    meterArea = { 640, 64, 84, 190 };
    det.setBounds (760, 90, 140, 45);
    audio.setBounds (760, 160, 140, 45);
    grit.setBounds (918, 80, 120, 180);
    gritType.setBounds (1040, 112, 80, 95);
    mix.setBounds (1124, 80, 120, 180);
    output.setBounds (1262, 62, 150, 200);
    inButton.setBounds (1406, 110, 50, 62);
    presets.setBounds (W - 300, 18, 180, 24);
}

void Panel::timerCallback()
{
    const float g = proc.meterGr.exchange (0.0f);
    grShown = jmax (g, grShown * 0.86f);
    inButton.on = get ("active") > 0.5f;
    if (proc.presetShown >= 0 && snapshot() != presetSnapshot)
    {
        proc.presetShown = -1;
        presets.setSelectedId (0, dontSendNotification);
    }
    repaint();
}

void Panel::paint (Graphics& g)
{
    // rack body and ears
    g.setGradientFill (ColourGradient (Colour (0xff2a2c30), 0, 0, Colour (0xff111214), 0, (float) H, false));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    g.setColour (kPlate);
    g.fillRect (46, 6, W - 92, H - 12);
    g.setColour (Colours::white.withAlpha (0.012f));
    for (int x = 46; x < W - 46; x += 3) g.drawVerticalLine (x, 6.0f, (float) H - 6);
    for (int side = 0; side < 2; ++side)
    {
        const float x = side ? (float) W - 46 : 0.0f;
        g.setGradientFill (ColourGradient (Colour (0xffb9bcc1), x, 0, Colour (0xff8e9196), x + 46, 0, false));
        g.fillRect (x, 0.0f, 46.0f, (float) H);
        g.setColour (Colour (0xff16171a));
        for (float y : { 26.0f, (float) H - 36 }) g.fillRoundedRectangle (x + 15, y, 16, 10, 5);
    }
    // brand row
    g.setColour (kInk);
    g.setFont (font (24.0f).withExtraKerningFactor (0.32f));
    g.drawText ("DURESS", 70, 16, 300, 30, Justification::centredLeft);
    g.setColour (kDim);
    g.setFont (font (10.0f).withExtraKerningFactor (0.18f));
    g.drawText (String::fromUTF8 ("DISTORTION COMPRESSOR  \xc2\xb7  DX-8"), 260, 18, 400, 26, Justification::centredLeft);
    g.setFont (font (9.0f).withExtraKerningFactor (0.18f));
    g.drawText ("PRESET", W - 380, 18, 72, 24, Justification::centredRight);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawHorizontalLine (50, 60.0f, (float) W - 60);

    // gain reduction meter
    g.setColour (Colour (0xff0c0c0d));
    g.fillRoundedRectangle (meterArea.toFloat(), 4.0f);
    static const int steps[8] = { 20, 15, 10, 6, 4, 3, 2, 1 };
    for (int i = 0; i < 8; ++i)
    {
        const bool on = grShown >= (float) steps[i] - 0.25f;
        const float y = (float) meterArea.getY() + 12 + (float) i * 15;
        drawLed (g, { (float) meterArea.getX() + 14, y + 2, 20, 7 }, on, steps[i] >= 15 ? kRed : kAmber, false);
        g.setColour (on ? kInk : kDim);
        g.setFont (font (10.0f));
        g.drawText (String (steps[i]), meterArea.getX() + 40, (int) y - 1, 30, 13, Justification::centredLeft);
    }
    g.setColour (kAmber);
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 13.0f, Font::bold)));
    g.drawText ((grShown >= 0.05f ? String::fromUTF8 ("\xe2\x88\x92") : String()) + String (grShown, 1), meterArea.getX(), meterArea.getY() + 136, meterArea.getWidth(), 18, Justification::centred);
    g.setColour (kDim);
    g.setFont (font (8.5f).withExtraKerningFactor (0.15f));
    g.drawText ("GAIN RED.", meterArea.getX(), meterArea.getY() + 160, meterArea.getWidth(), 14, Justification::centred);

    // separators
    g.setColour (Colours::white.withAlpha (0.07f));
    for (int x : { 516, 742, 906, 1252 }) g.drawVerticalLine (x, 70.0f, 250.0f);
    // the drum section's own label
    g.setColour (kDim);
    g.setFont (font (8.5f).withExtraKerningFactor (0.2f));
    g.drawText ("OUTPUT GRIT  /  PARALLEL", 918, 62, 326, 14, Justification::centred);
}
} // namespace duress::ui

// ---------------------------------------------------------------- editor
DuressEditor::DuressEditor (DuressProcessor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (755, 150, 2265, 450);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) duress::ui::Panel::W / duress::ui::Panel::H);
    setSize (duress::ui::Panel::W, duress::ui::Panel::H);
}

void DuressEditor::resized()
{
    const float s = (float) getWidth() / (float) duress::ui::Panel::W;
    panel.setTransform (AffineTransform::scale (s));
}
