#include "BlownEditor.h"
#include "BinaryData.h"

using namespace blownui;
using blown::Target;

// ============================================================ fonts / look

Fonts& Fonts::get()
{
    static Fonts f = []
    {
        Fonts x;
        x.goth = juce::Typeface::createSystemTypefaceFor (BinaryData::GrenzeGotischSemiBold_ttf, BinaryData::GrenzeGotischSemiBold_ttfSize);
        x.wide = juce::Typeface::createSystemTypefaceFor (BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
        x.mono = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
        return x;
    }();
    return f;
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, col::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, col::raised);
    setColour (juce::TooltipWindow::textColourId, col::text);
    setColour (juce::TooltipWindow::outlineColourId, col::line);
    setColour (juce::PopupMenu::backgroundColourId, col::raised);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.35f));
    setColour (juce::PopupMenu::highlightedTextColourId, col::text);
    setColour (juce::ComboBox::textColourId, col::text);
    setColour (juce::ComboBox::arrowColourId, col::accent);
    setColour (juce::TextButton::textColourOffId, col::text);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 3.0f;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const float alpha = s.isEnabled() ? 1.0f : 0.35f;

    // arc track + value
    juce::Path track, val;
    track.addCentredArc (c.x, c.y, r, r, 0, a0, a1, true);
    val.addCentredArc (c.x, c.y, r, r, 0, a0, ang, true);
    g.setColour (col::line.brighter (0.15f).withMultipliedAlpha (alpha));
    g.strokePath (track, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::ColourGradient hotGrad (col::amber, c.x - r, c.y + r, col::accent, c.x + r, c.y - r, false);
    g.setGradientFill (hotGrad);
    g.setOpacity (alpha);
    g.strokePath (val, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setOpacity (1.0f);

    // body
    const float br = r - 7.0f;
    juce::ColourGradient body (col::raised.brighter (0.2f), c.x, c.y - br, col::bg, c.x, c.y + br, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
    g.setColour (col::line.brighter (0.3f).withMultipliedAlpha (alpha));
    g.drawEllipse (c.x - br, c.y - br, br * 2, br * 2, 1.0f);

    // pointer
    g.setColour ((s.isMouseOverOrDragging() ? col::hot : col::text).withMultipliedAlpha (alpha));
    const float p0 = br * 0.35f, p1 = br - 3.0f;
    g.drawLine (c.x + std::sin (ang) * p0, c.y - std::cos (ang) * p0, c.x + std::sin (ang) * p1, c.y - std::cos (ang) * p1, 2.0f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool prime = b.getProperties().getWithDefault ("prime", false);
    const float pulse = (float) (double) b.getProperties().getWithDefault ("progress", -1.0);
    juce::Colour fill = prime ? col::accent.withAlpha (down ? 0.5f : over ? 0.38f : 0.26f) : col::panel.brighter (over ? 0.05f : 0.0f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 3.0f);
    if (pulse >= 0.0f)
    {
        g.setColour (col::accent.withAlpha (0.55f));
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, pulse)), 3.0f);
    }
    g.setColour (prime ? col::accent : col::line.brighter (over ? 0.4f : 0.1f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (col::text);
    g.setFont (Fonts::get().label (juce::jmin (11.0f, b.getHeight() * 0.34f), 0.14f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto box = r.removeFromLeft (r.getHeight()).reduced (5.0f);
    g.setColour (b.getToggleState() ? col::accent : col::panel);
    g.fillRoundedRectangle (box, 2.0f);
    g.setColour (b.getToggleState() ? col::accent : col::line.brighter (over ? 0.5f : 0.2f));
    g.drawRoundedRectangle (box, 2.0f, 1.0f);
    g.setColour (b.getToggleState() ? col::text : col::dim.brighter (0.2f));
    g.setFont (Fonts::get().label (9.0f, 0.12f));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (4), juce::Justification::centredLeft);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (box.isMouseOver (true) ? col::accent : col::line.brighter (0.2f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (col::accent);
    g.fillPath (arrow);
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (Fonts::get().num (11.0f));
    l->setColour (juce::Label::textColourId, col::text.withAlpha (0.85f));
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setJustificationType (juce::Justification::centred);
    return l;
}

// ============================================================ components

namespace blownui
{

class Scope : public juce::Component
{
public:
    explicit Scope (BlownProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

        auto plot = r.reduced (12.0f, 10.0f).withTrimmedTop (16.0f).withTrimmedBottom (2.0f);
        auto& F = Fonts::get();
        const int t = proc.getTarget();
        g.setFont (F.label (8.5f, 0.14f));
        g.setColour (col::dim);
        g.drawText (t == (int) Target::Full ? "WHOLE BEAT" : t == (int) Target::Kick ? "LOW END  /  KICK HITS" : "LOW END  /  808",
                    r.reduced (12.0f, 8.0f).removeFromTop (12.0f), juce::Justification::centredLeft);
        g.setColour (col::accent);
        g.drawText ("DISTORTED", r.reduced (12.0f, 8.0f).removeFromTop (12.0f), juce::Justification::centredRight);

        // grid
        g.setColour (col::line.withAlpha (0.6f));
        for (int i = 1; i < 4; ++i)
        {
            const float y = plot.getY() + plot.getHeight() * (float) i / 4.0f;
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        }

        const int N = BlownProcessor::historySize;
        const int w0 = proc.histWrite.load();
        float peak = 1e-3f;
        for (int i = 0; i < N; ++i) peak = juce::jmax (peak, proc.histTarget[(size_t) i].load());
        scale += ((1.0f / peak) - scale) * 0.08f;

        juce::Path level, dist;
        const float dx = plot.getWidth() / (float) (N - 1);
        level.startNewSubPath (plot.getX(), plot.getBottom());
        dist.startNewSubPath (plot.getX(), plot.getBottom());
        for (int i = 0; i < N; ++i)
        {
            const int k = (w0 + i) % N;
            const float lv = juce::jlimit (0.0f, 1.0f, proc.histTarget[(size_t) k].load() * scale * 0.92f);
            const float am = juce::jlimit (0.0f, 1.0f, proc.histAmount[(size_t) k].load());
            const float x = plot.getX() + dx * (float) i;
            level.lineTo (x, plot.getBottom() - lv * plot.getHeight());
            dist.lineTo (x, plot.getBottom() - lv * am * plot.getHeight());

            if (t != (int) Target::Full && proc.histKick[(size_t) k].load() > 0.5f)
            {
                g.setColour (col::text.withAlpha (t == (int) Target::Kick ? 0.5f : 0.18f));
                g.fillRect (x, plot.getY() - 4.0f, juce::jmax (1.0f, dx), 3.0f);
            }
        }
        level.lineTo (plot.getRight(), plot.getBottom()); level.closeSubPath();
        dist.lineTo (plot.getRight(), plot.getBottom());  dist.closeSubPath();

        g.setColour (col::dim.withAlpha (0.25f));
        g.fillPath (level);
        juce::ColourGradient hot (col::accent.withAlpha (0.9f), plot.getX(), plot.getY(), col::amber.withAlpha (0.55f), plot.getX(), plot.getBottom(), false);
        g.setGradientFill (hot);
        g.fillPath (dist);

        if (proc.isListening())
        {
            g.setColour (col::bg.withAlpha (0.55f));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (col::text);
            g.setFont (F.label (12.0f, 0.2f));
            g.drawText ("LISTENING  " + juce::String (juce::roundToInt (proc.listenProgress() * 100.0f)) + "%", r, juce::Justification::centred);
        }
    }

private:
    BlownProcessor& proc;
    float scale = 1.0f;
};

class TargetPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    TargetPad (BlownProcessor& p, int t, juce::String title, juce::String sub) : proc (p), target (t), name (std::move (title)), desc (std::move (sub))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition())) proc.setTarget (target); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    void paint (juce::Graphics& g) override
    {
        const bool on = proc.getTarget() == target;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (on ? col::raised : col::panel);
        g.fillRoundedRectangle (r, 4.0f);
        if (on)
        {
            juce::ColourGradient glow (col::accent.withAlpha (0.22f), r.getCentreX(), r.getBottom(), juce::Colours::transparentBlack, r.getCentreX(), r.getY(), false);
            g.setGradientFill (glow);
            g.fillRoundedRectangle (r, 4.0f);
        }
        g.setColour (on ? col::accent : col::line.brighter (isMouseOver() ? 0.4f : 0.1f));
        g.drawRoundedRectangle (r, 4.0f, on ? 1.5f : 1.0f);

        auto& F = Fonts::get();
        auto inner = r.reduced (12.0f, 10.0f);
        g.setColour (on ? col::text : col::dim.brighter (0.3f));
        g.setFont (F.label (name.length() > 4 ? 15.0f : 24.0f, 0.06f));
        g.drawText (name, inner.removeFromTop (44.0f), juce::Justification::centredLeft);
        g.setColour (on ? col::hot.withAlpha (0.85f) : col::dim);
        g.setFont (F.num (10.5f));
        g.drawFittedText (desc, inner.toNearestInt(), juce::Justification::topLeft, 4, 1.0f);

        // live dot
        const float lv = on ? juce::jlimit (0.0f, 1.0f, activity) : 0.0f;
        g.setColour (col::accent.withAlpha (0.25f + 0.75f * lv));
        g.fillEllipse (r.getRight() - 18.0f, r.getY() + 12.0f, 7.0f, 7.0f);
    }

    float activity = 0.0f;

private:
    BlownProcessor& proc;
    int target;
    juce::String name, desc;
};

class PresetCard : public juce::Component, public juce::SettableTooltipClient
{
public:
    PresetCard (BlownProcessor& p, int i) : proc (p), index (i)
    {
        const auto& pr = blown::presets()[(size_t) i];
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip (juce::String (pr.blurb) + "\nBest on: " + pr.bestOn);
    }

    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition())) proc.loadPreset (index); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto& pr = blown::presets()[(size_t) index];
        const bool sel = proc.getPresetIndex() == index;
        const bool pick = proc.isPick (index);
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (sel ? col::raised.brighter (0.05f) : col::panel);
        g.fillRoundedRectangle (r, 3.0f);
        if (sel)
        {
            g.setColour (col::accent);
            g.fillRect (r.getX(), r.getY() + 6.0f, 2.5f, r.getHeight() - 12.0f);
        }
        g.setColour (sel ? col::accent : pick ? col::amber.withAlpha (0.6f) : col::line.brighter (isMouseOver() ? 0.45f : 0.08f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);

        auto& F = Fonts::get();
        auto inner = r.reduced (11.0f, 8.0f);
        auto top = inner.removeFromTop (16.0f);
        g.setColour (sel ? col::text : col::text.withAlpha (0.8f));
        g.setFont (F.label (10.0f, 0.08f));
        g.drawText (pr.name, top, juce::Justification::centredLeft);
        if (pick)
        {
            g.setColour (col::amber);
            g.setFont (F.label (7.5f, 0.15f));
            g.drawText ("FITS", top, juce::Justification::centredRight);
        }
        inner.removeFromTop (4.0f);
        g.setColour (col::dim);
        g.setFont (F.num (9.5f));
        g.drawFittedText (pr.lane, inner.removeFromTop (26.0f).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        g.setColour (col::dim.withAlpha (0.8f));
        g.setFont (F.label (7.0f, 0.12f));
        g.drawText (juce::String (blown::styleNames()[(int) pr.style]).toUpperCase() + "   " + juce::String (pr.bestOn).toUpperCase(),
                    inner, juce::Justification::bottomLeft);
    }

private:
    BlownProcessor& proc;
    int index;
};

} // namespace blownui

// ============================================================ editor

BlownEditor::Knob& BlownEditor::addKnob (const char* id, const juce::String& name, const juce::String& tip)
{
    auto k = std::make_unique<Knob>();
    k->name = name;
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    k->slider.setTooltip (tip);
    k->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    addAndMakeVisible (k->slider);
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
    knobs.push_back (std::move (k));
    return *knobs.back();
}

BlownEditor::BlownEditor (BlownProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    scope = std::make_unique<Scope> (proc);
    addAndMakeVisible (*scope);

    const char* padTitles[] = { "808", "KICK", "FULL BEAT" };
    const char* padDesc[] = {
        "Distorts only the low end. Hi-hats, melody and snare stay clean.",
        "A burst of distortion on every kick hit. Nothing else gets touched.",
        "The whole beat goes through it. Lo-fi, blown-out, crushed.",
    };
    for (int i = 0; i < 3; ++i)
    {
        pads.push_back (std::make_unique<TargetPad> (proc, i, padTitles[i], padDesc[i]));
        addAndMakeVisible (*pads.back());
    }

    for (int i = 0; i < (int) blown::presets().size(); ++i)
    {
        cards.push_back (std::make_unique<PresetCard> (proc, i));
        addAndMakeVisible (*cards.back());
    }

    listenButton.getProperties().set ("prime", true);
    listenButton.setTooltip ("Play your beat and click. BLOWN OUT listens for 8 seconds to find the 808, the kick and the tempo, then tunes itself and stars the presets that fit.");
    listenButton.onClick = [this] { proc.startListening(); refresh(); };
    addAndMakeVisible (listenButton);

    styleBox.addItemList (blown::styleNames(), 1);
    styleBox.setTooltip ("The type of distortion.");
    addAndMakeVisible (styleBox);
    styleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "style", styleBox);

    autoGain.setTooltip ("Keeps the distorted part about as loud as the clean part, so you're judging the sound, not the volume.");
    solo.setTooltip ("Hear only the part being distorted (the 808 band, or the kicks).");
    addAndMakeVisible (autoGain);
    addAndMakeVisible (solo);
    agAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "autogain", autoGain);
    soloAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "solo", solo);

    mainKnobs.push_back (&addKnob ("drive", "DRIVE", "How hard it's pushed."));
    mainKnobs.push_back (&addKnob ("crush", "CRUSH", "Bit and sample-rate reduction. Digital, lo-fi grit."));
    mainKnobs.push_back (&addKnob ("bias", "SAG", "Lopsided distortion. Adds a thicker, sagging, broken-amp sound."));
    mainKnobs.push_back (&addKnob ("tone", "TONE", "Darker to the left, more fizz and bite to the right."));
    mainKnobs.push_back (&addKnob ("subkeep", "SUB KEEP", "Swaps the distorted sub for the clean one so the low end stays heavy."));
    mainKnobs.push_back (&addKnob ("mix", "MIX", "Distorted vs clean."));
    mainKnobs.push_back (&addKnob ("output", "OUTPUT", "Final volume."));
    detectKnobs.push_back (&addKnob ("xover", "BAND TOP", "808 / KICK modes: everything below this frequency gets distorted. LISTEN sets it for your 808."));
    detectKnobs.push_back (&addKnob ("sens", "SENSITIVITY", "How easily a kick is detected. Too high and it catches 808 notes too."));
    detectKnobs.push_back (&addKnob ("hold", "KICK LENGTH", "KICK mode: how long each kick stays distorted."));
    detectKnobs.push_back (&addKnob ("sparekick", "SPARE KICK", "808 / FULL modes: keeps the kick clean while everything around it gets dirty."));

    proc.addChangeListener (this);
    status = proc.getStatus();
    setSize (1000, 630);
    startTimerHz (30);
    refresh();
}

BlownEditor::~BlownEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void BlownEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    status = proc.getStatus();
    refresh();
}

void BlownEditor::refresh()
{
    const int t = proc.getTarget();
    listenButton.setButtonText (proc.isListening() ? "STOP" : "LISTEN");
    listenButton.getProperties().set ("progress", proc.isListening() ? (double) proc.listenProgress() : -1.0);
    listenButton.repaint();
    detectKnobs[0]->slider.setEnabled (t != (int) Target::Full);
    detectKnobs[2]->slider.setEnabled (t == (int) Target::Kick);
    detectKnobs[3]->slider.setEnabled (t != (int) Target::Kick);
    for (auto& c : cards) c->repaint();
    for (auto& pd : pads) pd->repaint();
    repaint (statusArea);
}

void BlownEditor::timerCallback()
{
    const float k = proc.histKick[(size_t) ((proc.histWrite.load() + BlownProcessor::historySize - 1) % BlownProcessor::historySize)].load();
    const float a = proc.histAmount[(size_t) ((proc.histWrite.load() + BlownProcessor::historySize - 1) % BlownProcessor::historySize)].load();
    for (int i = 0; i < (int) pads.size(); ++i)
    {
        auto& pd = *pads[(size_t) i];
        const float want = i == (int) Target::Kick ? k : a;
        pd.activity += (want - pd.activity) * 0.4f;
        pd.repaint (pd.getWidth() - 24, 6, 20, 20);
    }
    scope->repaint();
    if (proc.isListening()) refresh();

    if (++tickCount % 15 == 0) refresh(); // knob enable states follow automation of the target
}

void BlownEditor::paint (juce::Graphics& g)
{
    auto& F = Fonts::get();
    g.fillAll (col::bg);

    // header
    {
        auto h = header.toFloat();
        juce::ColourGradient hg (col::accent.withAlpha (0.12f), h.getX(), h.getY(), juce::Colours::transparentBlack, h.getX() + 520.0f, h.getY(), false);
        g.setGradientFill (hg);
        g.fillRect (h);

        // blown speaker mark
        const juce::Point<float> c (h.getX() + 38.0f, h.getCentreY());
        for (int i = 0; i < 4; ++i)
        {
            const float rr = 22.0f - (float) i * 5.5f;
            g.setColour (i == 3 ? col::accent : col::text.withAlpha (0.25f + 0.15f * (float) i));
            g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, i == 0 ? 1.6f : 1.0f);
        }
        juce::Path crack;
        crack.startNewSubPath (c.x - 3, c.y - 21);
        crack.lineTo (c.x + 2, c.y - 12); crack.lineTo (c.x - 4, c.y - 5); crack.lineTo (c.x + 5, c.y + 3);
        crack.lineTo (c.x + 1, c.y + 11); crack.lineTo (c.x + 7, c.y + 21);
        g.setColour (col::accent);
        g.strokePath (crack, juce::PathStrokeType (1.6f));

        g.setColour (col::text);
        g.setFont (F.gothic (46.0f));
        g.drawText ("Blown Out", juce::Rectangle<float> (h.getX() + 74.0f, h.getY() + 2.0f, 260.0f, h.getHeight()), juce::Justification::centredLeft);
        g.setColour (col::dim);
        g.setFont (F.label (8.5f, 0.24f));
        g.drawText ("BEAT DISTORTION  /  808  KICK  FULL", juce::Rectangle<float> (h.getX() + 290.0f, h.getY(), 340.0f, h.getHeight()), juce::Justification::centredLeft);

        g.setColour (col::line);
        g.drawHorizontalLine (header.getBottom(), 0.0f, (float) getWidth());
    }

    // status
    g.setColour (col::text.withAlpha (0.82f));
    g.setFont (F.num (11.5f));
    g.drawFittedText (status, statusArea.reduced (2, 0), juce::Justification::centredLeft, 2, 1.0f);

    // section labels
    auto sectionLabel = [&] (juce::Rectangle<int> area, const juce::String& text)
    {
        g.setColour (col::dim);
        g.setFont (F.label (8.0f, 0.24f));
        g.drawText (text, area.getX(), area.getY() - 16, area.getWidth(), 12, juce::Justification::centredLeft);
    };
    sectionLabel (padArea, "WHAT TO DISTORT");
    sectionLabel (presetArea, "PRESETS");
    sectionLabel (sideArea, "STYLE");

    // knob panel
    g.setColour (col::panel);
    g.fillRoundedRectangle (knobArea.toFloat(), 4.0f);
    g.setColour (col::line);
    g.drawRoundedRectangle (knobArea.toFloat().reduced (0.5f), 4.0f, 1.0f);
    if (! detectKnobs.empty())
    {
        const int x = detectKnobs.front()->slider.getX() - 8;
        g.drawVerticalLine (x, (float) knobArea.getY() + 14.0f, (float) knobArea.getBottom() - 14.0f);
        g.setColour (col::dim);
        g.setFont (F.label (7.5f, 0.24f));
        g.drawText ("SOUND", knobArea.getX() + 14, knobArea.getY() + 8, 120, 12, juce::Justification::centredLeft);
        g.drawText ("DETECTION", x + 14, knobArea.getY() + 8, 120, 12, juce::Justification::centredLeft);
    }
    for (auto& k : knobs)
    {
        auto b = k->slider.getBounds();
        g.setColour (k->slider.isEnabled() ? col::text.withAlpha (0.8f) : col::dim.withAlpha (0.5f));
        g.setFont (F.label (8.0f, 0.14f));
        g.drawText (k->name, b.getX() - 6, b.getY() - 14, b.getWidth() + 12, 12, juce::Justification::centred);
    }
}

void BlownEditor::resized()
{
    auto r = getLocalBounds();
    header = r.removeFromTop (68);
    listenButton.setBounds (header.getRight() - 170, header.getCentreY() - 18, 150, 36);

    r.reduce (20, 0);
    statusArea = r.removeFromTop (44);

    r.removeFromTop (18);
    auto row = r.removeFromTop (138);
    padArea = row.removeFromLeft (510);
    const int pw = (padArea.getWidth() - 20) / 3;
    for (int i = 0; i < 3; ++i)
        pads[(size_t) i]->setBounds (padArea.getX() + i * (pw + 10), padArea.getY(), pw, padArea.getHeight());
    row.removeFromLeft (14);
    scopeArea = row;
    scope->setBounds (scopeArea);

    r.removeFromTop (30);
    presetArea = r.removeFromTop (172);
    const int cols = 6, rows = 2, gap = 8;
    const int cw = (presetArea.getWidth() - gap * (cols - 1)) / cols, chh = (presetArea.getHeight() - gap) / rows;
    for (int i = 0; i < (int) cards.size(); ++i)
        cards[(size_t) i]->setBounds (presetArea.getX() + (i % cols) * (cw + gap), presetArea.getY() + (i / cols) * (chh + gap), cw, chh);

    r.removeFromTop (28);
    auto bottom = r.removeFromTop (128);
    sideArea = bottom.removeFromLeft (150);
    styleBox.setBounds (sideArea.getX(), sideArea.getY(), sideArea.getWidth(), 30);
    autoGain.setBounds (sideArea.getX(), sideArea.getY() + 44, sideArea.getWidth(), 24);
    solo.setBounds (sideArea.getX(), sideArea.getY() + 72, sideArea.getWidth(), 24);
    bottom.removeFromLeft (14);
    knobArea = bottom;

    auto ka = knobArea.reduced (10, 0).withTrimmedTop (36).withTrimmedBottom (6);
    const int kw = (ka.getWidth() - 16) / (int) knobs.size();
    int x = ka.getX();
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        if (knobs[i].get() == detectKnobs.front()) x += 16;
        knobs[i]->slider.setBounds (x, ka.getY(), kw, ka.getHeight());
        x += kw;
    }
}
