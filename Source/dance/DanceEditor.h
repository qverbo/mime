#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "DanceProcessor.h"

namespace dance
{
struct Palette
{
    static inline const juce::Colour bg     { 0xff0b0a10 };
    static inline const juce::Colour panel  { 0xff15131d };
    static inline const juce::Colour line   { 0xff2a2636 };
    static inline const juce::Colour text   { 0xffe9e6f2 };
    static inline const juce::Colour dim    { 0xff8a849c };
    static inline const juce::Colour lime   { 0xffc8ff2e };
    static inline const juce::Colour pink   { 0xffff3d8b };
};

class DanceLook : public juce::LookAndFeel_V4
{
public:
    DanceLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Typeface::Ptr wide, mono;
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& label);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
private:
    juce::String label;
    juce::AudioProcessorValueTreeState::SliderAttachment att;
};

class PresetCard : public juce::Component
{
public:
    std::function<void()> onClick;
    juce::String name, lane, desc;
    bool selected = false;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (onClick && contains (e.getPosition())) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
};

// Whole-song view of the uploaded beat's hits: overview strip + zoomed, editable 8-bar lane.
class BeatMapView : public juce::Component
{
public:
    explicit BeatMapView (DanceProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void tick();   // follow the playhead
private:
    double viewSeconds() const;
    juce::Rectangle<int> overviewArea() const { return getLocalBounds().reduced (8, 6).removeFromTop (12); }
    juce::Rectangle<int> laneArea() const { auto r = getLocalBounds().reduced (8, 6); r.removeFromTop (16); return r; }
    double xToTime (float x) const;
    float timeToX (double t) const;
    DanceProcessor& proc;
    double viewStart = 0.0;
};

class Scope : public juce::Component
{
public:
    explicit Scope (DanceProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    DanceProcessor& proc;
};
} // namespace dance

class DanceEditor : public juce::AudioProcessorEditor,
                    private juce::ChangeListener,
                    private juce::Timer
{
public:
    explicit DanceEditor (DanceProcessor&);
    ~DanceEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshCards(); repaint(); }
    void timerCallback() override;
    void refreshCards();
    void setChoice (const char* id, int v);

    DanceProcessor& proc;
    dance::DanceLook look;

    juce::TextButton scBtn { "SIDECHAIN" }, upBtn { "UPLOAD BEAT" }, clearBtn { "X" };
    juce::TextButton kickBtn { "KICK" }, subBtn { "808" }, bothBtn { "BOTH" };
    juce::TextButton tapBtn { "TAP" }, regenBtn { "REGENERATE" }, resetEditsBtn { "RESET EDITS" };
    juce::Slider barBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> barAtt;
    juce::ComboBox everyBox;
    juce::ToggleButton rideBtn { "808 RIDE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> everyAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> rideAtt;

    std::unique_ptr<dance::Knob> sens;
    std::vector<std::unique_ptr<dance::Knob>> fxKnobs, shapeKnobs, outKnobs;
    std::array<dance::PresetCard, 6> cards;
    dance::Scope scope { proc };
    dance::BeatMapView beatMap { proc };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DanceEditor)
};
