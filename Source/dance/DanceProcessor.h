#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "DanceEngine.h"
#include "DancePresets.h"
#include "BeatMap.h"

class DanceProcessor : public juce::AudioProcessor,
                       public juce::ChangeBroadcaster,
                       private juce::Timer
{
public:
    DanceProcessor();
    ~DanceProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "DANCE CHANCE!"; }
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

    // ---- UI hooks (message thread)
    void regenerate();
    void applyPreset (int index);
    int  selectedPreset() const { return selected; }
    const std::array<dance::Preset, 6>& getBank() const { return bank; }
    void loadBeat (const juce::File& f, bool switchToUpload = true);
    void clearBeat();
    void tapHit() { engine.manualHit(); }
    juce::String getStatus() const { return status; }
    juce::String beatName() const { return beatFile.existsAsFile() ? beatFile.getFileName() : juce::String(); }
    bool isAnalysing() const { return loader.isThreadRunning(); }

    // uploaded-beat hit map (seconds from the start of the beat file)
    struct Hit { double t; int type; bool manual; };
    const std::vector<Hit>& getHits() const { return uiHits; }
    double beatSeconds() const { return analysis.seconds; }
    double beatBpm() const { return analysis.bpm; }
    double gridSecondsFor (double t) const;   // snap a time to the beat's 16th grid
    void toggleHitAt (double t, double tolerance);
    void resetEdits();
    // playhead position inside the beat file (seconds), or -1 when not playing
    double playPositionInBeat() const { return playInBeat.load(); }

    float envLevel() const { return engine.envLevel.load(); }
    int hitCount() const { return engine.hitCount.load(); }

    static constexpr int historySize = 300;
    std::array<std::atomic<float>, historySize> histEnv {}, histDet {};
    std::atomic<int> histWrite { 0 };

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    class Loader : public juce::Thread
    {
    public:
        explicit Loader (DanceProcessor& p) : juce::Thread ("DanceChanceLoader"), owner (p) {}
        void run() override;
        juce::File file;
        DanceProcessor& owner;
    };

    void timerCallback() override;
    dance::DanceSettings readSettings() const;
    void rebuildHits();
    void setStatus (const juce::String& s) { status = s; sendChangeMessage(); }

    dance::DanceEngine engine;
    std::vector<std::pair<int, int>> triggers;
    double sr = 44100.0;
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<double> playInBeat { -1.0 };

    // audio-thread copy of the hit map (swapped under the lock; audio thread only try-locks)
    juce::SpinLock hitLock;
    std::vector<Hit> audioHits;

    // message thread
    std::vector<Hit> uiHits;
    dance::BeatAnalysis analysis;
    std::vector<double> addedHits, removedHits;   // your edits, kept across re-analysis
    float lastSens = -1.0f;
    double lastWarnBpm = 0.0;

    // upload analysis
    Loader loader { *this };
    std::atomic<bool> cancelLoad { false };
    juce::CriticalSection resultLock;
    dance::BeatAnalysis pendingResult;
    std::atomic<bool> loadDone { false };
    juce::File beatFile;

    // presets
    std::array<dance::Preset, 6> bank;
    juce::int64 seed = 1;
    int selected = -1;

    int histAccum = 0, histChunk = 441;
    float histEnvMax = 0, histDetMax = 0;
    juce::String status;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DanceProcessor)
};
