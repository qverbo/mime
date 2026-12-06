#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include "BlownEngine.h"
#include "BlownPresets.h"

class BlownProcessor : public juce::AudioProcessor,
                       public juce::ChangeBroadcaster,
                       private juce::Timer
{
public:
    BlownProcessor();
    ~BlownProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BLOWN OUT"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- UI hooks
    void startListening();
    bool isListening() const { return listening; }
    float listenProgress() const { return engine.captureProgress(); }
    void setTarget (int t);
    int  getTarget() const { return (int) apvts.getRawParameterValue ("target")->load(); }
    void loadPreset (int index);
    int  getPresetIndex() const { return presetIndex; }
    const blown::BeatRead& getBeatRead() const { return beat; }
    bool isPick (int presetIndex) const;
    juce::String getStatus() const { return status; }

    static constexpr int historySize = 300;
    std::array<std::atomic<float>, historySize> histTarget {}, histAmount {}, histKick {};
    std::atomic<int> histWrite { 0 };

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void timerCallback() override;
    blown::Settings readSettings() const;
    void setParam (const char* id, float value);
    void setStatus (const juce::String& s) { status = s; sendChangeMessage(); }

    blown::Engine engine;
    blown::BeatRead beat;
    int presetIndex = 0;
    bool listening = false;
    std::atomic<float> subHz { 80.0f }, kickHz { 160.0f };
    float xover808 = 150.0f, xoverKick = 220.0f;
    juce::String status;

    int histAccum = 0, histChunk = 441;
    float hT = 0, hA = 0, hK = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BlownProcessor)
};
