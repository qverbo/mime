#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include "DanceEngine.h"

namespace dance
{

struct Preset
{
    juce::String name, lane, desc;
    DanceSettings s;
};

struct Style
{
    const char* names[3];
    const char* lane;
    const char* desc;
    float duck[2], crush[2], drive[2], filter[2], chop[2], warp[2];
    float attack[2], hold[2], relBeats[2], curve[2];
    int target;      // -1 = keep the user's choice
    bool ride;
};

// relBeats = release length in beats at the project tempo, so every preset breathes with the song.
inline const std::array<Style, 12>& styles()
{
    static const std::array<Style, 12> s {{
        { { "Club Pump", "Big Room Pump", "Disco Breath" }, "French house pump",
          "The classic: the vocal ducks on every kick and swells back in time.",
          { 8, 14 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 2, 6 }, { 0, 20 }, { 0.5f, 0.9f }, { 0.2f, 0.45f }, -1, true },
        { { "Breathing Room", "Pocket Clear", "Soft Nudge" }, "Clean pop mix trick",
          "A small, invisible dip so the kick punches through without losing the vocal.",
          { 2.5f, 5 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 3, 8 }, { 0, 10 }, { 0.25f, 0.45f }, { 0.5f, 0.7f }, -1, true },
        { { "Hyperpop Crunch", "Gecs Grind", "Candy Crush" }, "Hyperpop",
          "Dips and goes digital on every hit. Bit-crush plus a little grit.",
          { 6, 10 }, { 0.4f, 0.8f }, { 0.2f, 0.5f }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 1, 3 }, { 10, 40 }, { 0.3f, 0.5f }, { 0.4f, 0.7f }, -1, false },
        { { "Rage Slam", "Opium Hit", "Blown Out" }, "Rage / underground",
          "Every hit slams the vocal into saturation. Loud, angry, short dip.",
          { 4, 8 }, { 0, 0.15f }, { 0.6f, 1 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0.5f, 2 }, { 15, 50 }, { 0.25f, 0.5f }, { 0.6f, 0.9f }, -1, false },
        { { "Jersey Chop", "Bounce Cut", "Club Stutter" }, "Jersey club bounce",
          "The vocal gets chopped out on each kick. Bouncy, rhythmic, dancey.",
          { 0, 4 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0.7f, 1 }, { 0, 0 }, { 0.5f, 1.5f }, { 30, 70 }, { 0.1f, 0.2f }, { 0.8f, 1 }, (int) Target::Kick, false },
        { { "Underwater", "Muffle Dip", "Sub Merge" }, "Filtered dance dip",
          "The vocal goes muffled on the hit and opens back up. Feels like a breath.",
          { 3, 7 }, { 0, 0 }, { 0, 0 }, { 0.5f, 0.85f }, { 0, 0 }, { 0, 0 }, { 2, 6 }, { 0, 30 }, { 0.5f, 1 }, { 0.3f, 0.6f }, -1, true },
        { { "Tape Wobble", "Warp Dip", "Sped-Up Bend" }, "Tape bend / sped-up",
          "The vocal pitch bends down on every hit, like someone grabbing the tape.",
          { 3, 6 }, { 0, 0 }, { 0, 0 }, { 0, 0.2f }, { 0, 0 }, { 0.5f, 1 }, { 3, 8 }, { 10, 40 }, { 0.4f, 0.7f }, { 0.3f, 0.6f }, -1, true },
        { { "Glitch Kiss", "Drain Byte", "Error Hit" }, "Glitchy cloud rap",
          "Crushed and chopped on the hit. Broken, glitchy, digital.",
          { 2, 6 }, { 0.6f, 1 }, { 0, 0.2f }, { 0, 0 }, { 0.3f, 0.6f }, { 0, 0.3f }, { 0.5f, 2 }, { 15, 45 }, { 0.15f, 0.3f }, { 0.6f, 0.9f }, -1, false },
        { { "Phonk Smash", "Drift Crush", "Cowbell Choke" }, "Drift phonk",
          "Dirty, dark and squashed: drive plus a filter dip on every hit.",
          { 6, 10 }, { 0, 0.2f }, { 0.5f, 0.9f }, { 0.3f, 0.5f }, { 0, 0 }, { 0, 0 }, { 1, 4 }, { 10, 40 }, { 0.3f, 0.6f }, { 0.4f, 0.7f }, -1, true },
        { { "Sub Ride", "808 Lean", "Low End Lift" }, "Trap 808 duck",
          "Follows your 808s: the dip lasts as long as the 808 rings out.",
          { 6, 12 }, { 0, 0 }, { 0, 0.15f }, { 0, 0.2f }, { 0, 0 }, { 0, 0 }, { 3, 8 }, { 0, 20 }, { 0.3f, 0.5f }, { 0.4f, 0.6f }, (int) Target::Eight08, true },
        { { "Rave Gate", "Trance Cut", "Strobe" }, "Trance gate",
          "Hard on/off gating locked to the drums. Big festival energy.",
          { 0, 3 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0.9f, 1 }, { 0, 0 }, { 0.5f, 1 }, { 40, 90 }, { 0.15f, 0.25f }, { 0.9f, 1 }, -1, false },
        { { "Melt", "Dream Sink", "Haze Dip" }, "Dreamy / ethereal",
          "Soft focus: a filtered, slightly bent, lightly crushed dip that floats.",
          { 5, 9 }, { 0.1f, 0.3f }, { 0, 0 }, { 0.3f, 0.5f }, { 0, 0 }, { 0.3f, 0.6f }, { 4, 10 }, { 10, 40 }, { 0.6f, 1 }, { 0.2f, 0.45f }, -1, true },
    }};
    return s;
}

// Six different styles, each with randomised settings. Same seed + bpm = same bank.
inline std::array<Preset, 6> generateBank (juce::int64 seed, double bpm, int currentTarget)
{
    juce::Random rng (seed);
    auto r = [&rng] (const float (&range)[2]) { return range[0] + (range[1] - range[0]) * rng.nextFloat(); };
    const double beatMs = 60000.0 / juce::jlimit (50.0, 220.0, bpm);

    std::array<int, 12> order {};
    for (int i = 0; i < 12; ++i) order[(size_t) i] = i;
    for (int i = 11; i > 0; --i) std::swap (order[(size_t) i], order[(size_t) rng.nextInt (i + 1)]);

    std::array<Preset, 6> bank;
    for (size_t i = 0; i < bank.size(); ++i)
    {
        const auto& st = styles()[(size_t) order[i]];
        Preset p;
        p.name = st.names[rng.nextInt (3)];
        p.lane = st.lane;
        p.desc = st.desc;
        auto& s = p.s;
        s.duckDb = r (st.duck);   s.crush = r (st.crush);   s.drive = r (st.drive);
        s.filter = r (st.filter); s.chop = r (st.chop);     s.warp = r (st.warp);
        s.attackMs = r (st.attack); s.holdMs = r (st.hold);
        s.releaseMs = (float) juce::jlimit (30.0, 1500.0, r (st.relBeats) * beatMs);
        s.curve = r (st.curve);
        s.target = st.target >= 0 ? st.target : currentTarget;
        s.ride808 = st.ride;
        s.every = rng.nextFloat() < 0.15f ? 1 : 0;   // sometimes only every other hit
        if (s.every == 1) p.desc += " Hits every other drum.";
        bank[i] = p;
    }
    return bank;
}

} // namespace dance
