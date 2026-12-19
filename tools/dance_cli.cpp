// Offline detector test for DANCE CHANCE!
//   dance_cli                -> synthetic torture beat, prints precision/recall per target
//   dance_cli <beat.wav>     -> prints detected hit times for a real beat
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/dance/DanceEngine.h"
#include "../Source/dance/BeatMap.h"
#include <fstream>
#include <iostream>
#include <random>
#include <cstdlib>

using namespace dance;

struct Truth { double t; bool kick, sub; };

static void synth (std::vector<float>& out, std::vector<Truth>& truth, double sr)
{
    const double bpm = 140, beat = 60.0 / bpm, six = beat / 4;
    const int bars = 16;
    out.assign ((size_t) (sr * (bars * 4 * beat + 2)), 0.0f);
    std::mt19937 rng (7); std::uniform_real_distribution<float> nz (-1, 1);
    auto add = [&] (double t, auto fn, double len) {
        const int s0 = (int) (t * sr), n = (int) (len * sr);
        for (int i = 0; i < n && s0 + i < (int) out.size(); ++i) out[(size_t) (s0 + i)] += fn (i / sr);
    };
    auto kick = [&] (double t, float g) { double ph = 0; add (t, [=] (double x) mutable {
        const double f = 50 + 110 * std::exp (-x * 35); ph += f / sr;
        return g * (float) (std::sin (6.2832 * ph) * std::exp (-x * 9) + 0.3 * (x < 0.003 ? 1 : 0) * std::sin (6.2832 * 3000 * x)); }, 0.45); };
    auto eight08 = [&] (double t, float g, double len, double f0, double f1) { double ph = 0; add (t, [=] (double x) mutable {
        const double f = f1 + (f0 - f1) * std::exp (-x * 3); ph += f / sr;
        const double env = std::min (1.0, x / 0.004) * std::exp (-x * 1.6) * std::min (1.0, (len - x) / 0.006);
        return g * (float) std::tanh (1.6 * std::sin (6.2832 * ph) * env); }, len); };
    // snare: 190 Hz body + noise high-passed around 200 Hz (like a real snare's wires; no sub/low rumble)
    auto snare = [&] (double t, float g) { float y1 = 0, x1 = 0; const float a = std::exp (-2.0f * 3.14159f * 200.0f / (float) sr);
        add (t, [&, g, y1, x1, a] (double x) mutable { const float w = nz (rng); const float hp = a * (y1 + w - x1); x1 = w; y1 = hp;
            return g * (float) (0.6 * std::sin (6.2832 * 190 * x) * std::exp (-x * 25) + hp * std::exp (-x * 18)); }, 0.25); };
    auto hat = [&] (double t, float g) { float lp = 0; add (t, [&, g, lp] (double x) mutable { float w = nz (rng); float hp = w - lp; lp = w; return g * hp * (float) std::exp (-x * 70); }, 0.06); };

    for (int bar = 0; bar < bars; ++bar)
    {
        const double b0 = 0.2 + bar * 4 * beat;
        const bool intro = bar < 4;                 // quiet intro, -20 dB, with a sustained bass line
        const float g = intro ? 0.1f : 1.0f;
        for (int s = 0; s < 16; ++s) hat (b0 + s * six, g * (intro ? 0.25f : 0.35f));
        if (! intro) { snare (b0 + beat, 0.5f); snare (b0 + 3 * beat, 0.5f); }
        if (intro)
        {
            // soft-attack bass line (should NOT trigger)
            for (int q = 0; q < 4; ++q) { const double f = q % 2 ? 62 : 49; add (b0 + q * beat, [=] (double x) {
                return 0.05f * (float) (std::min (1.0, x / 0.06) * std::sin (6.2832 * f * x)); }, beat); }
            for (int s : { 0, 8 }) { kick (b0 + s * six, g); truth.push_back ({ b0 + s * six, true, false }); }
        }
        else
        {
            // trap-ish: kicks with syncopation, 808s alone, 808s with kicks, one glide
            const int kicks[] = { 0, 6, 10 };
            for (int s : kicks) kick (b0 + s * six, 0.9f);
            truth.push_back ({ b0, true, true });  eight08 (b0, 0.6f, 3 * six, 45, 45);              // kick + 808
            truth.push_back ({ b0 + 6 * six, true, false });
            truth.push_back ({ b0 + 10 * six, true, false });
            truth.push_back ({ b0 + 3 * six, false, true }); eight08 (b0 + 3 * six, 0.55f, 0.25, 45, 45);  // 808 alone
            const bool glide = bar % 2;
            truth.push_back ({ b0 + 13 * six, false, true }); eight08 (b0 + 13 * six, 0.55f, 3 * six, glide ? 70 : 41, 41);
        }
    }
    std::sort (truth.begin(), truth.end(), [] (auto& a, auto& b) { return a.t < b.t; });
}


// ---- real song scoring:  dance_cli --song <audio> <key.txt>
struct Key { std::vector<double> kicks, unsure; std::vector<std::pair<double,double>> wins; };
static Key readKey (const char* path)
{
    Key k; std::ifstream f (path); int nk, nu, nw; f >> nk >> nu >> nw;
    k.kicks.resize ((size_t) nk); k.unsure.resize ((size_t) nu); k.wins.resize ((size_t) nw);
    for (auto& v : k.kicks) f >> v; for (auto& v : k.unsure) f >> v; for (auto& w : k.wins) f >> w.first >> w.second;
    return k;
}
struct Score { int tp = 0, fp = 0, fn = 0; double off = 0; };
static Score score (const std::vector<double>& hits, const Key& key, double tol = 0.025)
{
    Score s; std::vector<bool> used (hits.size(), false);
    for (double k : key.kicks)
    {
        int best = -1; double bd = tol;
        for (size_t h = 0; h < hits.size(); ++h) if (! used[h] && std::abs (hits[h] - k) < bd) { bd = std::abs (hits[h] - k); best = (int) h; }
        if (best >= 0) { used[(size_t) best] = true; ++s.tp; s.off += hits[(size_t) best] - k; } else ++s.fn;
    }
    for (size_t h = 0; h < hits.size(); ++h)
    {
        if (used[h]) continue;
        bool inWin = false; for (auto& w : key.wins) if (hits[h] >= w.first && hits[h] < w.second) inWin = true;
        if (! inWin) continue;
        bool uns = false; for (double u : key.unsure) if (std::abs (hits[h] - u) < 0.05) uns = true;
        if (! uns) ++s.fp;
    }
    return s;
}
static void report (const char* name, const Score& s, size_t nk)
{
    std::cout << name << ": " << s.tp << "/" << nk << " kicks found, " << s.fp << " false, " << s.fn << " missed, avg offset "
              << (s.tp ? 1000 * s.off / s.tp : 0) << " ms\n";
}
static int songMode (const char* audio, const char* keyPath)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (audio)));
    if (! rd) { std::cout << "can't read audio\n"; return 1; }
    const int len = (int) rd->lengthInSamples; const double sr = rd->sampleRate;
    juce::AudioBuffer<float> b (2, len); rd->read (&b, 0, len, 0, true, true);
    const int skip = mp3StartDelay (juce::File::getCurrentWorkingDirectory().getChildFile (audio));
    std::cout << "mp3 start delay: " << skip << " samples\n";
    std::vector<float> mono ((size_t) (len - skip));
    for (int i = skip; i < len; ++i) mono[(size_t) (i - skip)] = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
    const Key key = readKey (keyPath);

    const auto A = analyseBeat (mono, sr);
    std::cout << "upload analysis: tempo " << A.bpm << " BPM, " << A.candidates.size() << " candidates" << (A.error.isEmpty() ? "" : " ERROR " + A.error).toStdString() << "\n";
    for (float sens : { 0.3f, 0.45f, 0.6f, 0.75f, 0.9f })
    {
        std::vector<double> hk, hb;
        for (auto& c : A.select (sens)) { hb.push_back (c.t); if (c.type & 1) hk.push_back (c.t); }
        report (("  upload sens " + juce::String (sens, 2) + " KICK").toRawUTF8(), score (hk, key), key.kicks.size());
        report (("  upload sens " + juce::String (sens, 2) + " BOTH").toRawUTF8(), score (hb, key), key.kicks.size());
    }
    const char* tn[] = { "KICK", "808", "BOTH" };
    const double bpm = std::getenv ("DC_BPM") ? std::atof (std::getenv ("DC_BPM")) : A.bpm;
    for (int useGrid : { 0, 1 })
    for (float sens : { 0.45f, 0.6f, 0.75f })
        for (int target : { 0, 2 })
        {
            // run the real engine with a DC "vocal": the dip shows up as gain < 1
            DanceEngine e; e.prepare (sr, 512, 1);
            DanceSettings st; st.target = target; st.sens = sens; st.duckDb = 12; st.attackMs = 0.5f; st.holdMs = 5; st.releaseMs = 30; st.ride808 = false;
            e.setSettings (st);
            juce::AudioBuffer<float> v (1, 512);
            std::vector<double> hits; std::vector<long long> log; e.hitLog = &log;
            for (int pos = 0; pos + 512 <= (int) mono.size(); pos += 512)
            {
                for (int i = 0; i < 512; ++i) v.setSample (0, i, 1.0f);
                DanceEngine::PlayInfo pi; pi.valid = useGrid == 1; pi.ppq = pos / sr * bpm / 60.0; pi.beatsPerSample = bpm / 60.0 / sr;
                e.process (v, mono.data() + pos, nullptr, 512, nullptr, &pi);
            }
            // the dip starts lookahead samples after the hit is accepted relative to the delayed vocal:
            // in song time the dip lands at (accept sample - lookahead)
            for (auto h : log) hits.push_back ((double) (h - e.latencySamples()) / sr);
            report (("  live" + juce::String (useGrid ? " +grid" : "      ") + " sens " + juce::String (sens, 2) + " " + tn[target]).toRawUTF8(), score (hits, key, 0.03), key.kicks.size());
        }
    if (std::getenv ("DC_RAW"))
    {
        Detector d; d.prepare (sr);
        for (int i = 0; i < (int) mono.size(); ++i)
            if (int h = d.tick (mono[(size_t) i], std::getenv ("DC_SENS") ? (float) std::atof (std::getenv ("DC_SENS")) : 0.6f, 2)) std::cout << "raw " << i / sr << " " << d.lastStrength << " " << h << " " << d.lastPunchD << " " << d.lastSubD << " " << d.lastGrowth << " " << d.lastRatio << " " << d.lastPunchGrowth << "\n";
    }
    if (std::getenv ("DC_SEL"))
        for (auto& c : A.select (0.6f)) std::cout << "sel " << c.t << " " << c.score << " " << c.type << " " << c.rel << " " << c.grid << " " << c.pattern << "\n";
    if (std::getenv ("DC_DUMP"))
    {
        for (auto& c : A.candidates) std::cout << "cand " << c.t << " " << c.score << " " << c.type << " " << c.rel << " " << c.grid << " " << c.pattern << "\n";
    }
    return 0;
}

int main (int argc, char** argv)
{
    if (argc > 3 && juce::String (argv[1]) == "--decode")
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])));
        juce::AudioBuffer<float> b (1, (int) rd->lengthInSamples); rd->read (&b, 0, b.getNumSamples(), 0, true, false);
        std::ofstream o (argv[3], std::ios::binary); o.write ((const char*) b.getReadPointer (0), b.getNumSamples() * 4);
        std::cout << rd->sampleRate << " " << rd->lengthInSamples << "\n"; return 0;
    }
    if (argc > 3 && juce::String (argv[1]) == "--song") return songMode (argv[2], argv[3]);
    const double sr = 44100;
    std::vector<float> beat; std::vector<Truth> truth;
    if (argc > 1)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])));
        if (! rd) { std::cout << "can't read\n"; return 1; }
        juce::AudioBuffer<float> b (2, (int) rd->lengthInSamples); rd->read (&b, 0, b.getNumSamples(), 0, true, true);
        Detector d; d.prepare (rd->sampleRate);
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (int h = d.tick (0.5f * (b.getSample (0, i) + b.getSample (1, i)), 0.6f, (int) Target::Both))
                std::cout << (h == KickHit ? "K " : "8 ") << i / rd->sampleRate << "\n";
        return 0;
    }
    synth (beat, truth, sr);
    if (std::getenv ("DC_CLASSIFY"))
    {
        Detector d; d.prepare (sr);
        for (size_t i = 0; i < beat.size(); ++i)
            if (int h = d.tick (beat[i], 0.6f, 2)) { const double t = i / sr; double best = 9; const Truth* bt = &truth[0];
                for (auto& tr : truth) if (std::abs (t - tr.t) < std::abs (best)) { best = t - tr.t; bt = &tr; }
                std::cout << (bt->kick ? "K" : "") << (bt->sub ? "8" : "") << " off " << int (1000 * best) << " got " << h
                          << " ratio " << d.lastRatio << " subRel " << d.lastSubD << " punchRel " << d.lastPunchD << " grow " << d.lastGrowth << "\n"; }
        return 0;
    }
    // ---- timing: does the dip land on the drum once the host compensates latency?
    {
        DanceEngine e; e.prepare (sr, 512, 2);
        DanceSettings st; st.target = (int) Target::Both; st.duckDb = 12; st.attackMs = 1; st.holdMs = 20; st.releaseMs = 150; st.ride808 = false;
        e.setSettings (st);
        std::vector<float> gain (beat.size());
        juce::AudioBuffer<float> v (2, 512);
        for (size_t pos = 0; pos + 512 <= beat.size(); pos += 512)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) v.setSample (c, i, 0.5f);
            e.process (v, beat.data() + pos, nullptr, 512, nullptr);
            for (int i = 0; i < 512; ++i) gain[pos + (size_t) i] = v.getSample (0, i) / 0.5f;
        }
        const int L = e.latencySamples();
        double sum = 0, worst = 0; int cnt = 0;
        for (auto& t : truth)
        {
            const int s0 = (int) (t.t * sr) + L;   // host shifts our output back by L
            for (int i = s0 - (int) (0.03 * sr); i < s0 + (int) (0.08 * sr) && i < (int) gain.size(); ++i)
                if (gain[(size_t) i] < 0.7f) { const double off = (i - s0) / sr * 1000; sum += off; worst = std::max (worst, std::abs (off)); ++cnt; break; }
        }
        std::cout << "dip timing: " << cnt << "/" << truth.size() << " hits dip, avg " << sum / std::max (1, cnt) << " ms from the drum, worst " << worst << " ms\n";
    }
    // ---- stress: every effect maxed, odd block sizes, check for NaN / blowups
    {
        DanceEngine e; e.prepare (sr, 512, 2);
        DanceSettings st; st.duckDb = 30; st.crush = 1; st.drive = 1; st.filter = 1; st.chop = 1; st.warp = 1; st.attackMs = 0.2f; st.releaseMs = 20; st.curve = 1; st.every = 1;
        e.setSettings (st);
        std::mt19937 rng (3); std::uniform_real_distribution<float> nz (-1, 1);
        size_t pos = 0; float peak = 0; bool bad = false; int blk = 0;
        while (pos + 1500 < beat.size())
        {
            const int n = 1 + (blk++ * 37) % 1400;   // includes blocks bigger than prepare() said
            juce::AudioBuffer<float> v (2, n);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) v.setSample (c, i, 0.8f * nz (rng));
            if (blk % 50 == 0) { st.warp = nz (rng) * 0.5f + 0.5f; st.filter = 1 - st.filter; e.setSettings (st); }
            e.process (v, beat.data() + pos, beat.data() + pos, n, nullptr);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float y = v.getSample (c, i); if (! std::isfinite (y)) bad = true; peak = std::max (peak, std::abs (y)); }
            pos += (size_t) n;
        }
        std::cout << "stress: " << (bad ? "NaN/inf FOUND" : "all finite") << ", peak " << peak << ", hits " << e.hitCount.load() << "\n";
        if (bad || peak > 4.0f) return 10;
    }
    if (std::getenv ("DC_SYNWAV"))
    {
        juce::WavAudioFormat wav; juce::File f ("/home/claude/beat/synth.wav"); f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 1, 24, {}, 0));
        const float* ch[1] = { beat.data() }; w->writeFromFloatArrays (ch, 1, (int) beat.size()); w.reset();
        std::ofstream k ("/home/claude/beat/synth_key.txt");
        int nk = 0, nu = 0; for (auto& t : truth) (t.kick ? nk : nu)++;
        k << nk << " " << nu << " 1\n"; for (auto& t : truth) if (t.kick) k << t.t << "\n"; for (auto& t : truth) if (! t.kick) k << t.t << "\n";
        k << 0 << " " << beat.size() / sr << "\n";
        return 0;
    }
    if (std::getenv ("DC_KS"))
    {
        Detector d; d.prepare (sr);
        for (size_t i = 0; i < beat.size(); ++i)
            if (int h = d.tick (beat[i], 0.6f, 2)) { const double t = i / sr; double best = 9; const Truth* bt = &truth[0];
                for (auto& tr : truth) if (std::abs (t - tr.t) < std::abs (best)) { best = t - tr.t; bt = &tr; }
                std::cout << "ks " << (bt->kick ? "K" : "") << (bt->sub ? "8" : "") << " " << int (1000 * best) << " " << d.lastPunchD << " " << d.lastSubD << " " << h << " " << d.lastGrowth << " " << d.lastRatio << " " << d.lastStrength << " " << d.lastPunchGrowth << "\n"; }
        return 0;
    }
    const char* names[] = { "KICK", "808", "BOTH" };
    int fails = 0;
    for (int useGrid : { 0, 1 })
    for (float sens : { 0.45f, 0.6f, 0.75f })
        for (int target = 0; target < 3; ++target)
        {
            DanceEngine e; e.prepare (sr, 512, 1);
            DanceSettings st; st.target = target; st.sens = sens; st.ride808 = false; e.setSettings (st);
            std::vector<long long> log; e.hitLog = &log;
            juce::AudioBuffer<float> v (1, 512);
            for (size_t pos = 0; pos + 512 <= beat.size(); pos += 512)
            {
                v.clear();
                DanceEngine::PlayInfo pi; pi.valid = useGrid == 1; pi.ppq = pos / sr * 140.0 / 60.0; pi.beatsPerSample = 140.0 / 60.0 / sr;
                e.process (v, beat.data() + pos, nullptr, 512, nullptr, &pi);
            }
            std::vector<double> hits;
            for (auto h : log) hits.push_back ((double) (h - e.latencySamples()) / sr);
            std::vector<double> want;
            for (auto& t : truth) if ((target == 0 && t.kick) || (target == 1 && t.sub) || target == 2) want.push_back (t.t);
            int tp = 0; std::vector<bool> used (hits.size());
            for (double w : want)
                for (size_t h = 0; h < hits.size(); ++h)
                    if (! used[h] && std::abs (hits[h] - w) < 0.03) { used[h] = true; ++tp; break; }
            const int fp = (int) hits.size() - tp, fn = (int) want.size() - tp;
            std::cout << (useGrid ? "+grid " : "      ") << "sens " << sens << " " << names[target] << ": " << tp << "/" << want.size() << " found, " << fp << " false, " << fn << " missed\n";
            if (useGrid && sens == 0.6f && target == 0 && (fp > 2 || fn > 1)) ++fails;
            if (std::getenv ("DC_SYNDBG") && useGrid && sens == 0.6f)
            {
                for (size_t h = 0; h < hits.size(); ++h) if (! used[h])
                {
                    double best = 9; const Truth* bt = &truth[0];
                    for (auto& tr : truth) if (std::abs (hits[h] - tr.t) < std::abs (best)) { best = hits[h] - tr.t; bt = &tr; }
                    std::cout << "   false " << names[target] << " near " << (bt->kick ? "K" : "") << (bt->sub ? "8" : "") << " " << int (1000 * best) << " ms\n";
                }
                for (double w : want) { bool f = false; for (double h : hits) if (std::abs (h - w) < 0.03) f = true;
                    if (! f) { const Truth* bt = &truth[0]; for (auto& tr : truth) if (std::abs (tr.t - w) < 1e-6) bt = &tr;
                        double nb = 9; for (double h : hits) if (std::abs (h - w) < std::abs (nb)) nb = h - w;
                        std::cout << "   miss " << names[target] << " " << (bt->kick ? "K" : "") << (bt->sub ? "8" : "") << " at " << w << " nearest hit " << int (1000 * nb) << " ms\n"; } }
            }
        }
    return fails;
}
