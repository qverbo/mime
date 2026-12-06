#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <vector>
#include "../dsp/Filters.h"

namespace blown
{

// What gets distorted.
enum class Target : int { Eight08 = 0, Kick, Full };

inline juce::StringArray targetNames() { return { "808", "Kick", "Full Beat" }; }

enum class Style : int
{
    Tube = 0, Tape, Clip, Fuzz, Fold, Rectify, Speaker, Destroy, NumStyles
};

inline juce::StringArray styleNames()
{
    return { "Tube", "Tape", "Hard Clip", "Fuzz", "Fold", "Rectify", "Blown Speaker", "Destroy" };
}

struct Settings
{
    int   target = (int) Target::Eight08;
    int   style = (int) Style::Clip;
    float drive = 0.6f;       // 0..1
    float crush = 0.0f;       // 0..1 bit/rate reduction
    float bias = 0.1f;        // 0..1 asymmetry (even harmonics, "sag")
    float tone = 0.7f;        // 0 dark .. 1 open
    float subKeep = 0.35f;    // 0..1 how much clean sub replaces the distorted sub
    float mix = 1.0f;         // 0..1
    float outputDb = 0.0f;
    bool  autoGain = true;
    float xoverHz = 150.0f;   // top of the 808 / kick band
    float sens = 0.5f;        // kick detector sensitivity
    float holdMs = 90.0f;     // how long each kick stays distorted
    float spareKick = 0.0f;   // 808 / full modes: keep the kick clean
    bool  solo = false;       // hear only the targeted part
    // set by the beat read (not user knobs)
    float subHz = 80.0f;
    float kickHz = 160.0f;
};

class Engine
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels);
    void reset();
    void setSettings (const Settings& s) { set = s; }
    void process (juce::AudioBuffer<float>& buffer);
    int  getLatencySamples() const;

    // ---- beat capture for the analyzer (audio thread writes, message thread reads once done)
    void startCapture (double seconds);
    void cancelCapture() { capState.store (0); }
    bool captureDone() const { return capState.load() == 2; }
    bool capturing() const { return capState.load() == 1; }
    float captureProgress() const { return capLen > 0 ? (float) capPos.load() / (float) capLen : 0.0f; }
    const std::vector<float>& capturedAudio() const { return capBuf; }
    int capturedSamples() const { return capPos.load(); }
    double getSampleRate() const { return rate; }

    // meters (block maxima)
    std::atomic<float> meterTarget { 0.0f };   // level of the targeted part (0..1, relative)
    std::atomic<float> meterAmount { 0.0f };   // how much distortion is being applied (0..1)
    std::atomic<float> meterKick { 0.0f };     // kick gate
    std::atomic<int>   kickCount { 0 };

private:
    float shape (int style, float x, float drive) const;
    void  detect (const float* const* in, int chans, int n);

    Settings set;
    double rate = 44100.0;
    float osRate = 176400.0f;
    int numCh = 2;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;

    // ---- base-rate detection + lookahead
    mime::dsp::SVF kHP, kLP1, kLP2, kSm1, kSm2;
    mime::dsp::DelayLine kHist;
    std::array<mime::dsp::DelayLine, 2> look;
    int lookahead = 1, kLag = 1;
    float kPeak = 1e-4f, kPeakDecay = 0.9999f, since = 1e9f;
    bool armed = true;
    int stage = 0;               // 0 idle 1 attack 2 hold 3 release
    float gate = 0.0f, holdLeft = 0.0f;
    std::vector<float> ctrl, gateBuf;

    // ---- oversampled per channel
    struct Ch
    {
        mime::dsp::LR4 xo;
        mime::dsp::SVF toneLP, subWet, subDry, spkHP, spkLP;
        mime::dsp::DCBlocker dc;
        float held = 0.0f; int holdCount = 0;
        void reset() { xo.reset(); toneLP.reset(); subWet.reset(); subDry.reset(); spkHP.reset(); spkLP.reset(); dc.reset(); held = 0; holdCount = 0; }
    };
    std::array<Ch, 2> ch;
    float lastXover = -1, lastTone = -1, lastSub = -1;

    float fullW = 0.0f, fullCoef = 0.0f, ctrlZ = 0.0f, ctrlCoef = 0.0f;
    float inPow = 0.01f, preGain = 1.0f, inCoef = 0, preCoef = 0;
    float dryPow = 1e-6f, wetPow = 1e-6f, agCoef = 0, agSmooth = 0, agGain = 1.0f;

    // ---- capture
    std::vector<float> capBuf;
    std::atomic<int> capState { 0 }, capPos { 0 };
    int capLen = 0;
};

} // namespace blown
