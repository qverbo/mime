#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <vector>

namespace dance
{

// Whole-song drum analysis for an uploaded beat. Sees the entire file at once (no real-time limits):
//  1. low-end onset curve from the spectrum (35-160 Hz), pitch-wobble resistant ("superflux")
//  2. local peak picking against a centred, moving threshold
//  3. each candidate scored against the loudest hits around it (+-6 s), so quiet sections still count
//  4. tempo + 16th-note grid measured from the song; off-grid blips (bass notes) need to be much stronger
//  5. kick vs 808 judged by looking ahead: beater click / punch vs sub that keeps ringing
struct BeatCandidate
{
    double t = 0.0;        // seconds from the start of the file (the drum's real start)
    float score = 0.0f;    // 0..1+, already includes the grid prior
    int type = 1;          // HitType mask: 1 kick, 2 808, 3 both
    float rel = 0, grid = 0, pattern = 0;   // score parts (for tuning / display)
    long long slot = 0;    // 16th-note index on the song's grid
    bool onGrid = false;
};

struct BeatAnalysis
{
    std::vector<BeatCandidate> candidates;
    double seconds = 0.0;
    double bpm = 0.0;          // tempo measured from the file
    double gridPhase = 0.0;    // seconds to the first 16th of the measured grid
    juce::String error;

    // hits for this sensitivity (0..1). Two passes: confident hits teach the groove (which 16ths hit bar
    // after bar), then borderline hits are judged against that groove.
    std::vector<BeatCandidate> select (float sens) const;
};

// MP3s start with ~1105 samples of encoder + decoder delay that JUCE's reader keeps but DAWs strip.
// Returns how many decoded samples to skip so hit times match what the DAW plays (0 for non-MP3).
int mp3StartDelay (const juce::File& file);

BeatAnalysis analyseBeat (const std::vector<float>& mono, double sampleRate, const std::atomic<bool>* cancel = nullptr);

} // namespace dance
