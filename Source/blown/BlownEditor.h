#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "BlownProcessor.h"

namespace blownui
{
    namespace col
    {
        const juce::Colour bg     { 0xff0b0908 };
        const juce::Colour panel  { 0xff141110 };
        const juce::Colour raised { 0xff1d1816 };
        const juce::Colour line   { 0xff2e2522 };
        const juce::Colour text   { 0xfff3e9e4 };
        const juce::Colour dim    { 0xff8c7a73 };
        const juce::Colour accent { 0xffff3d1f };
        const juce::Colour hot    { 0xffffb08f };
        const juce::Colour amber  { 0xffffa21f };
    }

    struct Fonts
    {
        juce::Typeface::Ptr goth, wide, mono;
        static Fonts& get();
        juce::Font gothic (float h) const { return juce::Font (juce::FontOptions (goth).withHeight (h)); }
        juce::Font label  (float h, float track = 0.1f) const { return juce::Font (juce::FontOptions (wide).withHeight (h).withKerningFactor (track)); }
        juce::Font num    (float h) const { return juce::Font (juce::FontOptions (mono).withHeight (h)); }
    };

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();
        void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
        void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::get().label (10.5f, 0.06f); }
        juce::Font getPopupMenuFont() override { return Fonts::get().label (11.0f, 0.05f); }
        juce::Label* createSliderTextBox (juce::Slider&) override;
    };

    class Scope;
    class TargetPad;
    class PresetCard;
}

class BlownEditor : public juce::AudioProcessorEditor,
                    private juce::ChangeListener,
                    private juce::Timer
{
public:
    explicit BlownEditor (BlownProcessor&);
    ~BlownEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refresh();

    struct Knob
    {
        juce::Slider slider;
        juce::String name;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    Knob& addKnob (const char* id, const juce::String& name, const juce::String& tip);

    BlownProcessor& proc;
    blownui::LookAndFeel lnf;
    juce::TooltipWindow tips { this, 500 };

    std::unique_ptr<blownui::Scope> scope;
    std::vector<std::unique_ptr<blownui::TargetPad>> pads;
    std::vector<std::unique_ptr<blownui::PresetCard>> cards;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Knob*> mainKnobs, detectKnobs;

    juce::TextButton listenButton { "LISTEN" };
    juce::ComboBox styleBox;
    juce::ToggleButton autoGain { "AUTO GAIN" }, solo { "SOLO TARGET" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> styleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> agAtt, soloAtt;

    juce::Rectangle<int> header, statusArea, padArea, scopeArea, presetArea, knobArea, sideArea;
    juce::String status;
    int tickCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlownEditor)
};
