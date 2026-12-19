# MIME

**Reads the beat. Makes the voice shine.**

MIME is a vocal distortion/saturation plugin (VST3, Windows). It listens to your beat, figures out what's already going on in it (how distorted, how dark, how wide, where it's crowded), then builds a set of distortion presets made for *that* beat. Each preset comes with a plain-English explanation and an artist lane it's in the spirit of.

## Install (FL Studio, Windows)

1. Download `MIME-Windows.zip` from the latest **Release** (or from the **Actions** tab → newest run → *Artifacts*).
2. Unzip it and copy the `MIME.vst3` folder to `C:\Program Files\Common Files\VST3\`.
3. In FL Studio, open **Options → Manage plugins → Find installed plugins**, then search for **MIME**.
4. Put MIME on your **vocal** mixer insert.

There's also a standalone `MIME Standalone.exe` if you want to open it outside FL.

## Let MIME hear the beat

**Easiest:** drag your beat's audio file (WAV/MP3/FLAC/AIFF) onto the MIME window, or click **LOAD BEAT FILE**.

**Live (sidechain):**
1. Select your **beat's** mixer track, then right-click the arrow at the bottom of MIME's **vocal** track → **Sidechain to this track**.
2. Open MIME's plugin wrapper (the gear icon in the top-left of the plugin window) → **Processing** tab, and set the sidechain input to the beat's track.
3. Hit **LISTEN** and play the beat. A fuller section works best. MIME listens for up to 20 seconds; click again to finish early (it needs at least 4s).

## Using the presets

- **Click a card** to load it. The details panel explains what it does, why it fits your beat, and what it's best for.
- **🔒 Lock** the cards you like, then hit **REGENERATE** to roll new ones into the other slots. It avoids repeating what you just saw.
- **MORE LIKE THIS** fills the unlocked slots with variations of the selected preset: dirtier, cleaner, wider, darker, brighter, weirder.
- Everything is saved with your FL project, including the beat read and the presets.

## The knobs

| Knob | What it does |
|---|---|
| **Style** | Main flavor: Tube (warm), Tape (soft), Clip (blown speaker), Fold (metallic ring), Crush (digital/lo-fi), Fuzz (buzzy pedal) |
| **Texture** | What happens to the top end: Clean, Sheen (polish), Crush (digital sparkle), Octave (glassy shimmer), Fold (metallic) |
| **Drive** | How hard the main distortion is pushed |
| **Mix** | Distorted vs clean voice. Lower keeps the words clear |
| **Body** | Warmth in the low end (never harsh) |
| **Air** | Amount of top-end texture |
| **Focus** | Narrows the distortion; all the way up gives a busted-radio sound |
| **Haze** | Smears the distortion into a ghostly tail |
| **Width** | Spreads the distortion out (the clean voice stays centered and it's mono-safe) |
| **Tone** | Darker ↔ brighter distortion |
| **Fizz** | Turns down harsh fizz only when it builds up; aimed where your beat is crowded |
| **Low Cut** | Cleans rumble before anything gets distorted |
| **Auto Gain** | Keeps output loudness matched to input so louder doesn't fool you |

Under the hood: 4x oversampling, a phase-matched 3-band split (low/mid/high), and input level tracking, so presets behave the same whether your vocal was recorded hot or quiet.

## Building from source

```
cmake -B build
cmake --build build --config Release --target MIME_VST3
```

JUCE 8 is downloaded automatically. Pushing to `main` builds Windows on GitHub Actions; pushing a `v*` tag also publishes a Release.

---

# FILIPINA RAGE

**Crunches your vocal every time the 808 (or the kick) hits.** Dedicated to my beautiful girlfriend.

Pick what triggers it at the top of the scope: **808** for trap and rage (long booming bass hits), or **KICK** for dance, house and four-on-the-floor (short punchy hits; works even with a bassline under the kick). Clicking either one loads matching timing.

Put it on your vocal, feed the beat (or just the 808 track) into its sidechain, and the vocal gets distorted only when the 808 lands. Between hits the vocal stays clean, or as dirty as you set **Idle**.

## Setup (FL Studio)
1. Download `FILIPINA-RAGE.vst3` from the latest Release and drag it into `C:\Program Files\Common Files\VST3\`, then rescan.
2. Put FILIPINA RAGE on your **vocal** insert.
3. Select the **808** (or beat) mixer track, then right-click the arrow at the bottom of the vocal track → **Sidechain to this track**.
4. In FILIPINA RAGE's wrapper (gear icon) → **Processing**, set the sidechain input to that track.
5. Pick **808** or **KICK**, play the beat and hit **LEARN**. It finds your 808 or kick and tunes the detector in about 6 seconds.

**Tip for KICK mode:** if your kick is on its own mixer track, sidechain just that track. Detection is then basically perfect. On a full beat, keep Sensitivity around 40%; higher can start catching bass notes.

## Controls
| | |
|---|---|
| **Crunch type** | Tube, Tape, Clip, Fuzz, Fold, Crush, Octave, Megaphone, Destroy |
| **Amount** | How hard the crunch hits |
| **Hit Mix** | How much crunched voice you hear during a hit |
| **Slam** | Extra volume push on every hit |
| **Idle** | Crunch between hits (0 = clean) |
| **Attack / Hold / Release** | How fast it grabs, how long it stays, how long it fades |
| **Mode** | *Hit*: every 808 fires a crunch. *Follow*: the crunch rides the 808's volume (long 808s keep crunching) |
| **Trigger On** | 808 (long bass hits) or KICK (short punchy hits) |
| **Sensitivity** | Higher = quieter hits trigger too |
| **808 / Kick Freq** | Where the detector listens (LEARN sets it) |
| **Hear detector** | Hear what the detector hears, for tuning. Turn it off after! |
| **TAP** | Fire a hit by hand to audition the crunch |

---

# HEX GATE

Tempo-synced vocal glitcher. Sixteen steps around the sigil; each one can stutter, roll, reverse, tape-stop, drop or jump an octave, gate, or scatter. Locks to FL's tempo and only glitches while the song plays.

- **Paint** steps with the brush (click, drag, right-click to erase).
- **Pattern bank**: pick a style (Glitch, Haunt, Chop, Fill, Chaos), hit **REGEN** for six new patterns, click one to load it, lock the ones you love.
- **Chaos** adds random glitches every bar. **Grid** sets step size (1/8, 1/16, 1/32). **Repeats** sets stutter speed. **Smooth** sets how hard the edits cut. **Swing** grooves it.

Tip: put HEX GATE on a vocal ad-lib bus or the last word of a phrase, and use the **Fill** style for end-of-bar edits.

---

# POSSESSION

Effects for vocal layers. Put one on each layer track, pick its **role** (Double, Harmony, Ad-lib, Whisper, Low), and it rolls six presets built for that role: doublers, chorus/flanger combos, phasers, tape wobble, ghost tails with shimmer, dirt, lo-fi, width and autopan.

- **Beat:** drag the beat file onto POSSESSION (or LOAD BEAT) and presets adapt to it.
- **Lead vocal:** route the lead into POSSESSION's sidechain (same routing as FILIPINA RAGE). The layer ducks while the lead sings, spreads wider around it (**Bloom**), and the ghost tail fills the gaps when the lead stops.
- **REGEN / lock / MORE LIKE THIS** work like MIME. Presets are level-matched so you can compare them fairly.

---

# DANCE CHANCE!

Makes your vocal dance with the drums. Put it **last on your main vocal track**. It finds the kicks and 808s in your beat and, on every hit, moves the vocal: the classic dance-music duck, plus crush, drive, filter dip, chop and tape-warp.

**Give it the beat (pick one):**
- **Upload (most accurate):** press **UPLOAD BEAT** and pick the beat file (WAV, AIFF, FLAC, MP3). It analyses the whole song once and shows every hit in the **BEAT MAP** (green = kick, pink = 808). Press play in FL and the dips follow your song position, including breakdowns, half-time sections and fills. If the beat doesn't start on bar 1 of your project, set **STARTS AT BAR**. The beat has to play at the project tempo (it warns you if the tempos don't match).
  - **Edit the map:** click the lane to add a kick (it snaps to the 16th grid) or click a hit to remove it. Scroll, or click the top strip, to move around. **RESET EDITS** goes back to what was detected. Edits are saved with your project.
- **Sidechain (live):** select your **beat's** mixer track, right-click the arrow at the bottom of the **vocal** track → **Sidechain to this track**. Then in DANCE CHANCE!'s wrapper (gear icon) → **Processing**, set the sidechain input to the beat's track, and press **SIDECHAIN**. If your drums are on their own track, sidechain just that. Live detection uses your project tempo while FL is playing to sort real kicks from bass notes and snares.

**Then:**
- **REACT TO:** KICK, 808 or BOTH. **Hits:** every hit, every 2nd or every 4th.
- **Presets:** six cards, each from a different style (Club Pump, Hyperpop Crunch, Rage Slam, Jersey Chop, Underwater, Tape Wobble, Glitch Kiss, Phonk Smash, Sub Ride, Rave Gate, Melt, Breathing Room). **REGENERATE** rolls six new ones. Release times lock to your project tempo.
- **What a hit does:** Duck (dB of dip), Crush, Drive, Filter, Chop, Warp (pitch bend).
- **Hit shape:** Attack, Hold, Release, Curve (low = the dip lingers, high = snaps back). **808 RIDE** keeps the dip down for as long as the 808 rings (sidechain mode).
- **Sensitivity:** 60% is the tested default. Raise it if quiet kicks are missed, lower it if extra hits sneak in.
- **TAP** fires a hit by hand to test sounds with no beat.

**How the detection works**
- A kick's pitch sweeps down through **160-400 Hz** when it hits; a bassline sitting in the same low range doesn't. That band is the main kick cue. A real kick also adds energy in the 65-130 Hz punch band (7-30x in testing), which a snare over a ringing 808 doesn't (about 2x). 808s are judged by the sub (28-65 Hz).
- **Upload** sees the whole song: tempo and 16th-note grid measured to 0.01 BPM, a two-pass groove check (confident hits teach which 16ths hit bar after bar, then borderline hits are judged against that), and each hit's exact start found on the waveform. MP3 encoder delay is removed so hits line up with what FL plays.
- **Sidechain** decides within ~20 ms of each hit; the plugin reports 28 ms of latency (FL compensates) so dips still land on the drum. With FL playing it also learns the groove: snare-like hits only count on 16ths where real kicks keep landing.

**Tested on** a real witch house / techno track (177 hand-checked kicks, the answer key checked against the spectrogram) and a synthetic torture beat (quiet intro, bassline, snares, hats, solo 808s, kick+808 hits, 808 glides):

| | Real track | Synthetic beat |
|---|---|---|
| Upload | 175/177 kicks, 2 false, within 1 ms | 40/44 kicks, 0 false |
| Sidechain (FL playing) | 166/177 kicks, 4 false, ~7 ms early | 44/44 kicks, 6 false (gliding 808s) |

**Known limits:** live 808 mode misses 808s that retrigger at the same pitch and level (there's no jump to hear) and treats a hard-attack gliding 808 as a kick; use Upload for 808-heavy beats. Very quiet intro kicks buried under a bassline can be missed; add them in the beat map.

Tests: `tools/dance_cli.cpp` (detector, synthetic beat, `--song <audio> <key>` for real tracks) and `tools/dance_proc_test.cpp` (the full plugin driven like FL Studio). Build with `-DMIME_BUILD_CLI=ON`.
