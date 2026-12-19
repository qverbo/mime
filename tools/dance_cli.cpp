// Offline detector test for DANCE CHANCE!
//   dance_cli                -> synthetic torture beat, prints precision/recall per target
//   dance_cli <beat.wav>     -> prints detected hit times for a real beat
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/dance/DanceEngine.h"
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
    auto snare = [&] (double t, float g) { add (t, [&, g] (double x) { return g * (float) (0.6 * std::sin (6.2832 * 190 * x) * std::exp (-x * 25) + nz (rng) * std::exp (-x * 18)); }, 0.25); };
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

int main (int argc, char** argv)
{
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
    const char* names[] = { "KICK", "808", "BOTH" };
    int fails = 0;
    for (float sens : { 0.3f, 0.45f, 0.6f, 0.8f, 1.0f })
        for (int target = 0; target < 3; ++target)
        {
            Detector d; d.prepare (sr);
            std::vector<double> hits;
            for (size_t i = 0; i < beat.size(); ++i) if (d.tick (beat[i], sens, target)) hits.push_back (i / sr);
            std::vector<double> want;
            for (auto& t : truth) if ((target == 0 && t.kick) || (target == 1 && t.sub) || target == 2) want.push_back (t.t);
            int tp = 0; double lat = 0, worst = 0; std::vector<bool> used (hits.size());
            for (double w : want)
                for (size_t h = 0; h < hits.size(); ++h)
                    if (! used[h] && hits[h] >= w - 0.002 && hits[h] <= w + 0.045) { used[h] = true; ++tp; lat += hits[h] - w; worst = std::max (worst, hits[h] - w); break; }
            if (std::getenv ("DC_DEBUG") && sens == 0.6f && target == 2)
                for (double h : hits) { double best = 9; const Truth* bt = nullptr; for (auto& t : truth) if (std::abs (h - t.t) < std::abs (best)) { best = h - t.t; bt = &t; }
                    std::cout << "  hit " << h << " nearest " << (bt->kick ? "K" : "") << (bt->sub ? "8" : "") << " off " << 1000 * best << " ms\n"; }
            const int fp = (int) hits.size() - tp, fn = (int) want.size() - tp;
            std::cout << "sens " << sens << " " << names[target] << ": " << tp << "/" << want.size() << " found, " << fp << " false, " << fn
                      << " missed, avg delay " << (tp ? 1000 * lat / tp : 0) << " ms, worst " << 1000 * worst << " ms\n";
            if (sens == 0.6f && (fp > 1 || fn > 0)) ++fails;
        }
    return fails;
}
