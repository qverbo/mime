#include "DanceEditor.h"
#include "BinaryData.h"

using namespace dance;
using P = Palette;

// ------------------------------------------------------------------ look
DanceLook::DanceLook()
{
    wide = juce::Typeface::createSystemTypefaceFor (BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
    mono = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
    setColour (juce::ComboBox::backgroundColourId, P::panel);
    setColour (juce::ComboBox::outlineColourId, P::line);
    setColour (juce::ComboBox::textColourId, P::text);
    setColour (juce::ComboBox::arrowColourId, P::lime);
    setColour (juce::PopupMenu::backgroundColourId, P::panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, P::lime.withAlpha (0.25f));
    setColour (juce::PopupMenu::textColourId, P::text);
    setColour (juce::ToggleButton::textColourId, P::text);
    setColour (juce::ToggleButton::tickColourId, P::lime);
    setColour (juce::ToggleButton::tickDisabledColourId, P::dim);
    setColour (juce::TextButton::textColourOffId, P::text);
    setColour (juce::TextButton::textColourOnId, P::bg);
    setColour (juce::Slider::textBoxTextColourId, P::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void DanceLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (5.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);

    juce::Path track, val;
    track.addCentredArc (c.x, c.y, r, r, 0, a0, a1, true);
    val.addCentredArc (c.x, c.y, r, r, 0, a0, ang, true);
    g.setColour (P::line);
    g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (P::lime);
    g.strokePath (val, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (P::panel.brighter (0.15f));
    g.fillEllipse (c.x - r * 0.68f, c.y - r * 0.68f, r * 1.36f, r * 1.36f);
    g.setColour (P::text);
    const juce::Point<float> tip (c.x + std::sin (ang) * r * 0.55f, c.y - std::cos (ang) * r * 0.55f);
    g.drawLine ({ c.getPointOnCircumference (r * 0.15f, ang), tip }, 2.0f);
}

void DanceLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const auto accent = b.getProperties().contains ("pink") ? P::pink : P::lime;
    g.setColour (on ? accent : (over ? P::panel.brighter (0.2f) : P::panel));
    if (down) g.setColour (accent.withAlpha (0.7f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? accent : P::line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

juce::Font DanceLook::getTextButtonFont (juce::TextButton&, int h)
{
    return juce::Font (juce::FontOptions (wide).withHeight (juce::jmin (12.0f, h * 0.45f)));
}

// ------------------------------------------------------------------ knob
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& l)
    : label (l), att (s, id, slider)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider.setDoubleClickReturnValue (true, s.getParameter (id)->convertFrom0to1 (s.getParameter (id)->getDefaultValue()));
    addAndMakeVisible (slider);
}

void Knob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (16)); }

void Knob::paint (juce::Graphics& g)
{
    g.setColour (P::dim);
    if (auto* lf = dynamic_cast<DanceLook*> (&getLookAndFeel()))
        g.setFont (juce::Font (juce::FontOptions (lf->wide).withHeight (10.0f)));
    g.drawText (label.toUpperCase(), getLocalBounds().removeFromTop (16), juce::Justification::centred);
}

// ------------------------------------------------------------------ preset card
void PresetCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const bool over = isMouseOver();
    g.setColour (selected ? P::lime.withAlpha (0.12f) : (over ? P::panel.brighter (0.1f) : P::panel));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (selected ? P::lime : (over ? P::pink.withAlpha (0.7f) : P::line));
    g.drawRoundedRectangle (r, 8.0f, selected ? 2.0f : 1.0f);

    auto* lf = dynamic_cast<DanceLook*> (&getLookAndFeel());
    auto ib = getLocalBounds().reduced (12, 10);
    g.setColour (selected ? P::lime : P::text);
    if (lf) g.setFont (juce::Font (juce::FontOptions (lf->wide).withHeight (14.0f)));
    g.drawText (name.toUpperCase(), ib.removeFromTop (20), juce::Justification::centredLeft, true);
    g.setColour (P::pink);
    if (lf) g.setFont (juce::Font (juce::FontOptions (lf->mono).withHeight (11.0f)));
    g.drawText (lane, ib.removeFromTop (16), juce::Justification::centredLeft, true);
    g.setColour (P::dim);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawFittedText (desc, ib.withTrimmedTop (4), juce::Justification::topLeft, 3, 0.9f);
}

// ------------------------------------------------------------------ scope
void Scope::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (P::panel);
    g.fillRoundedRectangle (r, 6.0f);
    const int N = DanceProcessor::historySize;
    const int w0 = proc.histWrite.load();
    const float dx = r.getWidth() / (float) (N - 1);

    juce::Path det, env;
    for (int i = 0; i < N; ++i)
    {
        const int idx = (w0 + i) % N;
        const float x = r.getX() + i * dx;
        const float yd = r.getBottom() - 4 - proc.histDet[(size_t) idx].load() * (r.getHeight() - 8);
        const float ye = r.getY() + 4 + proc.histEnv[(size_t) idx].load() * (r.getHeight() - 8);  // dip hangs down from the top
        if (i == 0) { det.startNewSubPath (x, yd); env.startNewSubPath (x, ye); }
        else        { det.lineTo (x, yd); env.lineTo (x, ye); }
    }
    g.setColour (P::pink.withAlpha (0.75f));
    g.strokePath (det, juce::PathStrokeType (1.2f));
    g.setColour (P::lime);
    g.strokePath (env, juce::PathStrokeType (2.0f));
    g.setColour (P::dim);
    g.setFont (juce::Font (juce::FontOptions (10.0f)));
    g.drawText ("DIP", r.reduced (6, 3).toNearestInt(), juce::Justification::topRight);
    g.drawText ("DRUMS", r.reduced (6, 3).toNearestInt(), juce::Justification::bottomRight);
}

// ------------------------------------------------------------------ editor
DanceEditor::DanceEditor (DanceProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    auto& s = proc.apvts;

    for (auto* b : { &scBtn, &upBtn, &kickBtn, &subBtn, &bothBtn, &tapBtn, &regenBtn, &clearBtn })
        addAndMakeVisible (b);
    regenBtn.getProperties().set ("pink", true);
    tapBtn.getProperties().set ("pink", true);

    scBtn.onClick = [this] { setChoice ("source", (int) Source::Sidechain); };
    upBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Pick your beat", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile()) proc.loadBeat (f);
                else if (proc.beatName().isNotEmpty()) setChoice ("source", (int) Source::Upload);
            });
    };
    clearBtn.onClick = [this] { proc.clearBeat(); setChoice ("source", (int) Source::Sidechain); };
    kickBtn.onClick = [this] { setChoice ("target", (int) Target::Kick); };
    subBtn.onClick  = [this] { setChoice ("target", (int) Target::Eight08); };
    bothBtn.onClick = [this] { setChoice ("target", (int) Target::Both); };
    tapBtn.onClick  = [this] { proc.tapHit(); };
    regenBtn.onClick = [this] { proc.regenerate(); };

    everyBox.addItemList ({ "Every hit", "Every 2nd", "Every 4th" }, 1);
    addAndMakeVisible (everyBox);
    everyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, "every", everyBox);
    addAndMakeVisible (rideBtn);
    rideAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "ride", rideBtn);

    sens = std::make_unique<Knob> (s, "sens", "Sensitivity");
    addAndMakeVisible (*sens);
    auto mk = [&] (std::vector<std::unique_ptr<Knob>>& v, std::initializer_list<std::pair<const char*, const char*>> list)
    {
        for (auto& [id, name] : list) { v.push_back (std::make_unique<Knob> (s, id, name)); addAndMakeVisible (*v.back()); }
    };
    mk (fxKnobs, { { "duck", "Duck" }, { "crush", "Crush" }, { "drive", "Drive" }, { "filter", "Filter" }, { "chop", "Chop" }, { "warp", "Warp" } });
    mk (shapeKnobs, { { "attack", "Attack" }, { "hold", "Hold" }, { "release", "Release" }, { "curve", "Curve" } });
    mk (outKnobs, { { "mix", "Mix" }, { "output", "Output" } });

    for (int i = 0; i < 6; ++i)
    {
        cards[(size_t) i].onClick = [this, i] { proc.applyPreset (i); };
        addAndMakeVisible (cards[(size_t) i]);
    }
    addAndMakeVisible (scope);

    refreshCards();
    proc.addChangeListener (this);
    setSize (980, 640);
    startTimerHz (30);
}

DanceEditor::~DanceEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void DanceEditor::setChoice (const char* id, int v)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v));
        prm->endChangeGesture();
    }
}

void DanceEditor::refreshCards()
{
    const auto& bank = proc.getBank();
    for (size_t i = 0; i < cards.size(); ++i)
    {
        cards[i].name = bank[i].name;
        cards[i].lane = bank[i].lane;
        cards[i].desc = bank[i].desc;
        cards[i].selected = proc.selectedPreset() == (int) i;
        cards[i].repaint();
    }
}

void DanceEditor::timerCallback()
{
    const int src = (int) proc.apvts.getRawParameterValue ("source")->load();
    const int tgt = (int) proc.apvts.getRawParameterValue ("target")->load();
    scBtn.setToggleState (src == (int) Source::Sidechain, juce::dontSendNotification);
    upBtn.setToggleState (src == (int) Source::Upload, juce::dontSendNotification);
    kickBtn.setToggleState (tgt == (int) Target::Kick, juce::dontSendNotification);
    subBtn.setToggleState (tgt == (int) Target::Eight08, juce::dontSendNotification);
    bothBtn.setToggleState (tgt == (int) Target::Both, juce::dontSendNotification);
    clearBtn.setVisible (proc.beatName().isNotEmpty());
    scope.repaint();
    repaint (patternArea);
}

void DanceEditor::paint (juce::Graphics& g)
{
    g.fillAll (P::bg);
    auto b = getLocalBounds();

    // header
    auto head = b.removeFromTop (70).reduced (24, 0);
    g.setColour (P::lime);
    g.setFont (juce::Font (juce::FontOptions (look.wide).withHeight (30.0f)));
    g.drawText ("DANCE CHANCE!", head.removeFromLeft (420), juce::Justification::centredLeft);
    g.setColour (P::dim);
    g.setFont (juce::Font (juce::FontOptions (look.mono).withHeight (12.0f)));
    g.drawText ("drums move the vocal  /  qverbo", head, juce::Justification::centredRight);
    g.setColour (P::line);
    g.drawHorizontalLine (70, 24.0f, (float) getWidth() - 24.0f);

    // section labels
    g.setColour (P::dim);
    g.setFont (juce::Font (juce::FontOptions (look.wide).withHeight (10.0f)));
    g.drawText ("BEAT", 24, 82, 200, 14, juce::Justification::left);
    g.drawText ("REACT TO", 24, 166, 200, 14, juce::Justification::left);
    g.drawText ("PRESETS", 330, 82, 200, 14, juce::Justification::left);
    g.drawText ("WHAT A HIT DOES", 24, 452, 300, 14, juce::Justification::left);
    g.drawText ("HIT SHAPE", 520, 452, 200, 14, juce::Justification::left);
    g.drawText ("OUT", 840, 452, 100, 14, juce::Justification::left);

    // beat file name
    g.setColour (P::text);
    g.setFont (juce::Font (juce::FontOptions (look.mono).withHeight (11.0f)));
    const auto nm = proc.beatName();
    g.drawText (nm.isEmpty() ? "no beat uploaded" : nm, 24, 140, 250, 16, juce::Justification::left, true);

    // uploaded pattern strip (2 bars of 16ths)
    if (! patternArea.isEmpty())
    {
        const float cw = patternArea.getWidth() / 32.0f;
        const int cur = proc.playStep();
        for (int i = 0; i < 32; ++i)
        {
            auto cell = juce::Rectangle<float> (patternArea.getX() + i * cw, (float) patternArea.getY(), cw - 1.5f, (float) patternArea.getHeight());
            const auto m = proc.patternStep (i);
            g.setColour (i == cur ? P::text.withAlpha (0.35f) : (i % 4 == 0 ? P::line.brighter (0.2f) : P::line));
            g.fillRoundedRectangle (cell, 2.0f);
            if (m & 1) { g.setColour (P::lime); g.fillRoundedRectangle (cell.withTrimmedBottom (cell.getHeight() * 0.5f), 2.0f); }
            if (m & 2) { g.setColour (P::pink); g.fillRoundedRectangle (cell.withTrimmedTop (cell.getHeight() * 0.5f), 2.0f); }
        }
    }

    // status
    auto st = getLocalBounds().removeFromBottom (34).reduced (24, 0);
    g.setColour (P::line);
    g.drawHorizontalLine (getHeight() - 34, 24.0f, (float) getWidth() - 24.0f);
    g.setColour (P::text.withAlpha (0.85f));
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawFittedText (proc.getStatus(), st, juce::Justification::centredLeft, 2, 0.9f);
}

void DanceEditor::resized()
{
    // left column
    scBtn.setBounds (24, 100, 120, 32);
    upBtn.setBounds (150, 100, 120, 32);
    clearBtn.setBounds (276, 104, 24, 24);
    kickBtn.setBounds (24, 184, 80, 32);
    subBtn.setBounds (108, 184, 80, 32);
    bothBtn.setBounds (192, 184, 80, 32);
    everyBox.setBounds (24, 226, 120, 26);
    rideBtn.setBounds (154, 226, 120, 26);
    sens->setBounds (24, 262, 90, 90);
    tapBtn.setBounds (130, 290, 70, 32);
    scope.setBounds (24, 362, 278, 60);
    patternArea = { 24, 428, 278, 14 };

    // presets
    const int cx = 330, cy = 102, cw = 196, ch = 140, gap = 10;
    for (int i = 0; i < 6; ++i)
        cards[(size_t) i].setBounds (cx + (i % 3) * (cw + gap), cy + (i / 3) * (ch + gap), cw, ch);
    regenBtn.setBounds (cx, cy + 2 * (ch + gap), 3 * cw + 2 * gap, 34);

    // knob rows
    const int ky = 470, kw = 78, kh = 100;
    for (size_t i = 0; i < fxKnobs.size(); ++i)    fxKnobs[i]->setBounds (24 + (int) i * kw, ky, kw, kh);
    for (size_t i = 0; i < shapeKnobs.size(); ++i) shapeKnobs[i]->setBounds (520 + (int) i * kw, ky, kw, kh);
    for (size_t i = 0; i < outKnobs.size(); ++i)   outKnobs[i]->setBounds (840 + (int) i * 60, ky, 60, kh);
}
