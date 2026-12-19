#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <array>
#include <vector>
#include "../dsp/Filters.h"

namespace dance
{

enum class Target : int { Kick = 0, Eight08, Both };
enum class Source : int { Sidechain = 0, Upload };

enum HitType : int { NoHit = 0, KickHit = 1, SubHit = 2, BothHit = 3 };

struct DanceSettings
{
    int   source = (int) Source::Sidechain;
    int   target = (int) Target::Both;
    float sens = 0.6f;          // 0..1
    int   every = 0;            // 0 every hit, 1 every 2nd, 2 every 4th

    // what a hit does to the vocal (all 0..1 except duck)
    float duckDb = 9.0f;        // 0..30 dB of dip
    float crush = 0.0f;
    float drive = 0.0f;
    float filter = 0.0f;
    float chop = 0.0f;
    float warp = 0.0f;

    // hit shape
    float attackMs = 3.0f;
    float holdMs = 20.0f;
    float releaseMs = 180.0f;
    float curve = 0.5f;         // 0 = dip lingers, 1 = snaps back then eases
    bool  ride808 = true;       // hold the dip while an 808 keeps ringing

    float mix = 1.0f;
    float outputDb = 0.0f;
};

// Real-time kick / 808 detector, built for dense modern beats.
//  - sub (28-65 Hz), punch (65-160 Hz) and click (2-7 kHz) bands, each with a ripple-free power envelope
//  - onset = how fast a band's loudness jumps in dB (with a floor tied to the loudest recent hit),
//    so quiet intros and loud drops detect the same and decaying tails can't fake a jump
//  - adaptive threshold: a hit must stand out from the recent onset "noise" (mean + spread)
//  - peak picking fires once per drum; then ~10 ms later it checks where the energy sits:
//    kicks sweep down through the punch band, 808s sit in the sub. Lookahead hides that wait.
//  Sustained bass lines, 808 tails, snares and hats don't trigger it.
class Detector
{
public:
    void prepare (double sampleRate);
    void reset();
    // returns a HitType mask (KickHit | SubHit) filtered by target. sens 0..1
    int tick (float x, float sens, int target);
    // samples between the drum's real start and when tick() reports it (covered by lookahead)
    int typicalDelay() const { return (int) (0.030f * rate); }

    float subEnv = 0.0f;       // current sub power (for 808 ride)
    float subRel = 0.0f;       // sub power relative to its running peak
    float level = 0.0f;        // onset strength vs threshold (0..1) for the meter
    float lastRatio = 0.0f, lastSubD = 0.0f, lastPunchD = 0.0f, lastGrowth = 0.0f;   // classifier inputs (for testing)

private:
    struct Band
    {
        mime::dsp::SVF hp, lp1, lp2, sm1, sm2;
        mime::dsp::DelayLine hist;
        float env = 0.0f, peak = 1.0e-9f, peakDecay = 0.9999f;
        int lag = 1;
        void prepare (float lo, float hi, float smoothHz, float lagMs, float rate);
        void reset();
        float tick (float x);  // positive jump in log power
    };

    Band sub, punch, click;
    float mean = 0.0f, dev = 0.05f, statCoef = 0.0f;
    bool  inPeak = false;
    float best = 0.0f, above = 0.0f, since = 1.0e9f;
    float maxSubD = 0.0f, maxPunchD = 0.0f, maxClickD = 0.0f;
    float subAtOnset = 0.0f;
    float classifyIn = -1.0f, mask = 0.0f, maskCoef = 0.0f;
    float rate = 44100.0f;
};

class DanceEngine
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels);
    void reset();
    void setSettings (const DanceSettings& s) { set = s; }

    // sc: sidechain beat (may be null). triggers: sample offsets inside this block (upload mode), each with a HitType.
    void process (juce::AudioBuffer<float>& main, const float* scL, const float* scR, int scSamples,
                  const std::vector<std::pair<int, int>>* triggers);

    void manualHit() { manual.store (true); }
    int latencySamples() const { return look; }

    std::atomic<float> envLevel { 0.0f };   // block max of the hit envelope
    std::atomic<float> detLevel { 0.0f };   // block max of the detector
    std::atomic<int>   hitCount { 0 };
    std::atomic<int>   lastHitType { 0 };
    std::atomic<float> scPeak { 0.0f };

private:
    void startHit (int type);
    float nextEnv();

    DanceSettings set;
    float rate = 44100.0f;
    int numCh = 2, look = 441, maxWarp = 352;
    Detector det;

    // hit envelope
    int stage = 0;               // 0 idle, 1 attack, 2 hold, 3 release
    float env = 0.0f, attackFrom = 0.0f, phase = 0.0f, holdLeft = 0.0f, holdT = 0.0f, holdMax = 0.0f;
    float maxSub = 0.0f, attInc = 0.01f, relInc = 0.001f, holdSamples = 0.0f, relPow = 1.0f;
    bool  riding = false;
    int   hitCounter = 0;
    std::atomic<bool> manual { false };

    std::vector<float> envBuf, gainBuf, warpBuf;
    mime::dsp::DelayLine envDelay;     // upload mode: line the envelope up with the delayed vocal

    struct Ch
    {
        mime::dsp::DelayLine vox;
        mime::dsp::SVF lp;
        float held = 0.0f; int holdCount = 0;
        void reset() { vox.reset(); lp.reset(); held = 0; holdCount = 0; }
    };
    std::array<Ch, 2> ch;
    float chopGain = 1.0f, chopCoef = 0.0f, warpEnv = 0.0f, warpCoef = 0.0f;
};

} // namespace dance
