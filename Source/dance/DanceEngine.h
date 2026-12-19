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

// Real-time kick / 808 detector, rebuilt from what worked on real songs:
//  - kick cue = loudness jump in the 160-400 Hz band (the kick's pitch sweep passes through it; basslines
//    don't), plus the 65-160 Hz punch. 808 cue = jump in the 28-65 Hz sub.
//  - jumps measured in dB against a floor tied to the loudest recent hit (quiet intros and loud drops alike)
//  - adaptive threshold per cue: a hit must stand out from the recent onset "noise"
//  - fires at the top of each jump; reports a strength (1 = right at threshold) so the engine can apply
//    the song's tempo grid and groove before accepting it
class Detector
{
public:
    void prepare (double sampleRate);
    void reset();
    // returns a HitType mask (KickHit / SubHit / BothHit) filtered by target, or NoHit. sens 0..1.
    // Candidates down to 0.7x the threshold are returned so the engine can use the grid; check lastStrength.
    int tick (float x, float sens, int target);
    // samples between the drum's real start and when tick() reports it (covered by lookahead)
    int typicalDelay() const { return (int) (delaySec * rate); }

    float lastStrength = 0.0f; // how far the last hit cleared its threshold (1 = exactly)
    bool  lastSnareRisk = false; // kick that might be a snare: only accept where the groove has kicks
    float subEnv = 0.0f;       // current sub power (for 808 ride)
    float subRel = 0.0f;       // sub power relative to its running peak
    float level = 0.0f;        // kick/808 onset vs threshold (0..1) for the meter
    float lastRatio = 0.0f, lastSubD = 0.0f, lastPunchD = 0.0f, lastGrowth = 0.0f, lastPunchGrowth = 0.0f;   // test hooks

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
    struct Picker
    {
        float mean = 0.0f, dev = 0.05f, coef = 0.0f, mask = 0.0f, maskCoef = 0.0f;
        bool inPeak = false;
        float best = 0.0f, thrAtStart = 1.0f, above = 0.0f, since = 1.0e9f, lastBest = 0.0f;
        void prepare (float rate) { coef = std::exp (-1.0f / (1.5f * rate)); maskCoef = std::exp (-1.0f / (0.10f * rate)); reset(); }
        void reset() { mean = 0.0f; dev = 0.05f; mask = 0.0f; inPeak = false; best = 0.0f; above = 0.0f; since = 1.0e9f; lastBest = 0.0f; }
        // returns strength (>0) when a jump peaks, else 0
        float tick (float o, float k, float minJump, float refractory, float maxRise, float& levelOut, float& relOut);
    };

    Band sub, punch, body;
    Picker kickPick, subPick;
    // decision window: a jump is judged ~8 ms after it peaks, once we've seen both the sweep and the sub
    float pendK = 0.0f, pendS = 0.0f, pendAge = -1.0f;    // pending hit (strengths in each band)
    float kHold = 0.0f, sHold = 0.0f, pHold = 0.0f, holdCoef = 0.0f;   // recent peak of each band's onset vs threshold
    float pMean = 0.0f, pDev = 0.05f, statCoef = 0.0f;   // punch-band onset statistics
    float sinceKick = 1.0e9f;
    mime::dsp::DelayLine lowHist, punchHist;   // low-end / punch level ~30 ms ago
    int lowLag = 1;
    float sinceEmit = 1.0e9f, lastEmitStrength = 0.0f, decideDelay = 0.0f;
    float rate = 44100.0f, delaySec = 0.022f;
};

class DanceEngine
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels);
    void reset();
    void setSettings (const DanceSettings& s) { set = s; }

    // Song position for this block (from the host), used to judge live hits against the tempo grid.
    struct PlayInfo { bool valid = false; double ppq = 0.0; double beatsPerSample = 0.0; };

    // sc: sidechain beat (may be null). triggers: sample offsets inside this block (upload mode), each with a HitType.
    void process (juce::AudioBuffer<float>& main, const float* scL, const float* scR, int scSamples,
                  const std::vector<std::pair<int, int>>* triggers, const PlayInfo* play = nullptr);

    void manualHit() { manual.store (true); }
    std::vector<long long>* hitLog = nullptr;   // testing: absolute sample index of each accepted hit
    int latencySamples() const { return look; }

    std::atomic<float> envLevel { 0.0f };   // block max of the hit envelope
    std::atomic<float> detLevel { 0.0f };   // block max of the detector
    std::atomic<int>   hitCount { 0 };
    std::atomic<int>   lastHitType { 0 };
    std::atomic<float> scPeak { 0.0f };

private:
    void startHit (int type);
    bool acceptLive (float strength, bool snareRisk, const PlayInfo* play, int i);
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
    long long samplesDone = 0; int curI = 0;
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

    // live tempo grid + groove memory (2 bars of 16ths)
    std::array<float, 32> groove {};
    double gridOffset = 0.0;    // learned offset between the beat's drums and the host's grid (in 16ths)
};

} // namespace dance
