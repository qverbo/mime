#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include "BlownEngine.h"

namespace blown
{

struct Preset
{
    const char* name;
    const char* lane;     // the sound it's in the spirit of
    const char* blurb;    // what it does, plain English
    const char* bestOn;   // which target it shines on
    Style style;
    float drive, crush, bias, tone, subKeep, mix;
    // for matching presets to a beat: 0..1
    float energy, dark, heavy;
};

inline const std::array<Preset, 12>& presets()
{
    static const std::array<Preset, 12> p {{
        { "RAGE BLOWN", "Ken Carson / Whole Lotta Red lane",
          "Hard-clipped 808 that hits like it's breaking the speaker. Clean sub underneath so it still knocks.",
          "808", Style::Clip, 0.72f, 0.0f, 0.12f, 0.78f, 0.40f, 1.0f, 0.95f, 0.30f, 0.80f },
        { "OPIUM FUZZ", "Destroy Lonely / Homixide Gang lane",
          "Thick buzzing fuzz on the low end. Dark, heavy, a little nasty.",
          "808", Style::Fuzz, 0.58f, 0.0f, 0.20f, 0.55f, 0.50f, 0.85f, 0.75f, 0.60f, 0.70f },
        { "HAUNTED MOUND", "Sematary / Haunted Mound lane",
          "Clipped, crushed and folded until it sounds like a cursed tape. Maximum grime.",
          "Full Beat", Style::Destroy, 0.70f, 0.35f, 0.25f, 0.42f, 0.20f, 1.0f, 0.70f, 0.90f, 1.00f },
        { "PLUGG WARMTH", "pluggnb / plugg lane",
          "Soft tube glow. The 808 gets rounder and louder without sounding distorted.",
          "808", Style::Tube, 0.35f, 0.0f, 0.15f, 0.55f, 0.60f, 0.70f, 0.35f, 0.45f, 0.20f },
        { "MEMPHIS TAPE", "90s Memphis / SpaceGhostPurrp lane",
          "Worn cassette saturation with a little bit loss. Dusty, dark and smoky.",
          "Full Beat", Style::Tape, 0.55f, 0.28f, 0.10f, 0.28f, 0.40f, 0.90f, 0.40f, 0.95f, 0.50f },
        { "DRIFT PHONK", "drift phonk lane",
          "Blown phone-speaker 808. The sub gets swapped back in so it's loud AND huge.",
          "808", Style::Speaker, 0.82f, 0.0f, 0.15f, 0.72f, 0.55f, 1.0f, 0.90f, 0.45f, 0.95f },
        { "DIGICORE CRUSH", "glaive / digicore lane",
          "Crunchy bitcrushed clip. Glitchy, bright and digital.",
          "Kick", Style::Clip, 0.40f, 0.70f, 0.0f, 0.85f, 0.50f, 0.80f, 0.85f, 0.15f, 0.60f },
        { "HYPERPOP FOLD", "2hollis / hyperpop lane",
          "Wave-folded metallic ring. The 808 sings with weird glassy overtones.",
          "808", Style::Fold, 0.55f, 0.0f, 0.05f, 0.88f, 0.45f, 0.75f, 1.00f, 0.10f, 0.55f },
        { "SOUNDCLOUD '17", "2017 SoundCloud / Ski Mask lane",
          "Everything into the red. Lopsided clip with almost no clean sub left. Pure blown-out.",
          "Full Beat", Style::Clip, 0.90f, 0.0f, 0.35f, 0.58f, 0.10f, 1.0f, 0.80f, 0.55f, 1.00f },
        { "WITCH HOUSE", "elusin / Salem lane",
          "Rectified, an octave-up snarl on top of the low end. Eerie and hollow.",
          "808", Style::Rectify, 0.50f, 0.20f, 0.0f, 0.35f, 0.35f, 0.70f, 0.30f, 1.00f, 0.60f },
        { "DETROIT KNOCK", "Detroit lane",
          "Gritty bright tube push that makes the 808 cut through on phone speakers.",
          "808", Style::Tube, 0.68f, 0.0f, 0.40f, 0.72f, 0.30f, 0.90f, 0.70f, 0.35f, 0.65f },
        { "KICK SLAM", "underground trap kick crunch",
          "Short hard punch on each kick only. Adds smack and click without touching the 808 tail.",
          "Kick", Style::Clip, 0.65f, 0.10f, 0.20f, 0.80f, 0.30f, 0.90f, 0.80f, 0.40f, 0.70f },
    }};
    return p;
}

// What LISTEN learned about the beat.
struct BeatRead
{
    bool  valid = false;
    bool  has808 = false;
    float hz808 = 0.0f;       // 808 fundamental
    float kickHz = 0.0f;      // kick body
    float bpm = 0.0f;
    float dirt = 0.0f;        // 0 clean sine 808 .. 1 already saturated
    float darkness = 0.5f;    // 0 bright .. 1 dark
    float driveFit = 1.0f;    // preset drive multiplier
    int   picks[3] { 0, 1, 2 };
    juce::String summary;
};

BeatRead analyzeBeat (const float* mono, int numSamples, double sampleRate);

juce::String noteName (float hz);

} // namespace blown
