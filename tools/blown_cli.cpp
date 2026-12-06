// Offline test for BLOWN OUT: builds a synthetic trap beat (808 + kick + hats), runs the
// beat read, then renders every target mode and checks the right parts get distorted.
//   blown_cli [beat.wav] [outdir]
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/blown/BlownEngine.h"
#include "../Source/blown/BlownPresets.h"

using namespace blown;

static constexpr double sr = 44100.0;

struct Beat { juce::AudioBuffer<float> mix, eight, kick, hats; };

static Beat makeBeat (float bpm, float f808, double seconds)
{
    const int n = (int) (sr * seconds);
    Beat b;
    for (auto* buf : { &b.mix, &b.eight, &b.kick, &b.hats }) { buf->setSize (2, n); buf->clear(); }
    const double beat = 60.0 / bpm;
    juce::Random rnd (7);
    // kick on 1 and the "and" of 2, 808 starts with each kick and rings
    for (double t = 0.0; t < seconds; t += beat * 2.0)
    {
        for (double off : { 0.0, beat * 1.5 })
        {
            const int s0 = (int) ((t + off) * sr);
            double ph = 0.0, ph8 = 0.0;
            for (int i = 0; i < (int) (sr * 0.9) && s0 + i < n; ++i)
            {
                const double tt = i / sr;
                const double fk = 55.0 + 180.0 * std::exp (-tt * 40.0);
                ph += 2.0 * juce::MathConstants<double>::pi * fk / sr;
                const float k = (float) (std::sin (ph) * std::exp (-tt * 18.0) * 0.8);
                ph8 += 2.0 * juce::MathConstants<double>::pi * f808 / sr;
                const float e = (float) (std::sin (ph8) * 0.5 * std::exp (-tt * 2.2) * juce::jmin (1.0, tt * 200.0));
                for (int c = 0; c < 2; ++c) { b.kick.addSample (c, s0 + i, k); b.eight.addSample (c, s0 + i, e); }
            }
        }
    }
    // snare/clap on the backbeat
    for (double t = beat; t < seconds; t += beat * 2.0)
    {
        const int s0 = (int) (t * sr);
        float z = 0;
        for (int i = 0; i < (int) (sr * 0.15) && s0 + i < n; ++i)
        {
            const float w = rnd.nextFloat() * 2.0f - 1.0f;
            z = 0.6f * z + 0.4f * w;
            const float v = (w - z) * 0.35f * std::exp (-(float) i / (float) (sr * 0.045));
            for (int c = 0; c < 2; ++c) b.hats.addSample (c, s0 + i, v);
        }
    }
    // 16th hats
    for (double t = 0.0; t < seconds; t += beat / 4.0)
    {
        const int s0 = (int) (t * sr);
        float z1 = 0;
        for (int i = 0; i < (int) (sr * 0.04) && s0 + i < n; ++i)
        {
            const float w = rnd.nextFloat() * 2.0f - 1.0f;
            const float h = (w - z1) * 0.12f * std::exp (-(float) i / (float) (sr * 0.012));
            z1 = w;
            for (int c = 0; c < 2; ++c) b.hats.addSample (c, s0 + i, h);
        }
    }
    for (auto* part : { &b.eight, &b.kick, &b.hats })
        for (int c = 0; c < 2; ++c) b.mix.addFrom (c, 0, *part, c, 0, n);
    return b;
}

static float bandRms (const juce::AudioBuffer<float>& b, float lo, float hi, int start, int len)
{
    // 4th-order band (two cascaded 2-pole stages each side) so loud lows don't leak in
    mime::dsp::SVF a1, a2, h1, h2;
    a1.set (hi, 0.707f, (float) sr); a2.set (hi, 0.707f, (float) sr);
    h1.set (lo, 0.707f, (float) sr); h2.set (lo, 0.707f, (float) sr);
    double acc = 0; int cnt = 0;
    const float* d = b.getReadPointer (0);
    for (int i = 0; i < start + len && i < b.getNumSamples(); ++i)
    {
        h1.tick (d[i]); h2.tick (h1.high); a1.tick (h2.high); a2.tick (a1.low);
        if (i >= start) { acc += (double) a2.low * a2.low; ++cnt; }
    }
    return cnt ? (float) std::sqrt (acc / cnt) : 0.0f;
}

static void writeWav (const juce::AudioBuffer<float>& b, const juce::File& f)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    if (w) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in, Settings s, int& latency)
{
    Engine e;
    e.prepare (sr, 512, 2);
    e.setSettings (s);
    e.reset();
    latency = e.getLatencySamples();
    juce::AudioBuffer<float> out (in);
    for (int pos = 0; pos < out.getNumSamples(); pos += 512)
    {
        const int len = juce::jmin (512, out.getNumSamples() - pos);
        juce::AudioBuffer<float> blk (out.getArrayOfWritePointers(), 2, pos, len);
        e.process (blk);
    }
    return out;
}

int main (int argc, char** argv)
{
    juce::File outDir = argc > 2 ? juce::File (argv[2]) : juce::File::getCurrentWorkingDirectory().getChildFile ("blown_out");
    outDir.createDirectory();
    int fails = 0;
    auto check = [&] (bool ok, const juce::String& what) { std::printf ("  [%s] %s\n", ok ? " ok " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; };
    // ---------------- beat read
    struct Case { float bpm, f808; };
    for (auto c : { Case { 150.0f, 49.0f }, Case { 140.0f, 41.2f }, Case { 75.0f, 58.3f } })
    {
        auto b = makeBeat (c.bpm, c.f808, 10.0);
        std::vector<float> mono ((size_t) b.mix.getNumSamples());
        for (int i = 0; i < b.mix.getNumSamples(); ++i) mono[(size_t) i] = b.mix.getSample (0, i);
        auto r = analyzeBeat (mono.data(), (int) mono.size(), sr);
        std::printf ("beat %.0f bpm / 808 %.1f Hz -> %s\n", c.bpm, c.f808, r.summary.toRawUTF8());
        std::printf ("   hz808=%.1f kick=%.1f bpm=%.1f dirt=%.2f dark=%.2f fit=%.2f picks=%s,%s,%s\n", r.hz808, r.kickHz, r.bpm, r.dirt, r.darkness, r.driveFit,
                     presets()[(size_t) r.picks[0]].name, presets()[(size_t) r.picks[1]].name, presets()[(size_t) r.picks[2]].name);
        check (r.valid && r.has808, "finds an 808");
        check (std::fabs (r.hz808 - c.f808) < 3.0f, "808 pitch within 3 Hz");
        const float bpmErr = juce::jmin (std::fabs (r.bpm - c.bpm), std::fabs (r.bpm - c.bpm * 2), std::fabs (r.bpm - c.bpm * 0.5f));
        check (bpmErr < 4.0f, "tempo (or half/double) within 4 BPM");
    }
    {
        // a beat with no 808
        auto b = makeBeat (150.0f, 49.0f, 10.0);
        b.mix.clear();
        for (auto* part : { &b.kick, &b.hats }) for (int ch = 0; ch < 2; ++ch) b.mix.addFrom (ch, 0, *part, ch, 0, b.mix.getNumSamples());
        std::vector<float> mono ((size_t) b.mix.getNumSamples());
        for (int i = 0; i < b.mix.getNumSamples(); ++i) mono[(size_t) i] = b.mix.getSample (0, i);
        auto r = analyzeBeat (mono.data(), (int) mono.size(), sr);
        std::printf ("kick+hats only -> %s\n", r.summary.toRawUTF8());
        check (r.valid && ! r.has808, "no 808 detected on a beat without one");
    }

    // ---------------- render modes
    auto b = makeBeat (150.0f, 49.0f, 8.0);
    if (argc > 1 && juce::File (argv[1]).existsAsFile())
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[1]))); rd)
        {
            b.mix.setSize (2, (int) rd->lengthInSamples);
            rd->read (&b.mix, 0, (int) rd->lengthInSamples, 0, true, true);
            std::printf ("using %s\n", argv[1]);
        }
    }
    writeWav (b.mix, outDir.getChildFile ("00_dry.wav"));
    const int n = b.mix.getNumSamples();

    for (int t = 0; t < 3; ++t)
    {
        const auto& pr = presets()[0];
        Settings s;
        s.target = t; s.style = (int) pr.style; s.drive = pr.drive; s.crush = pr.crush; s.bias = pr.bias;
        s.tone = pr.tone; s.subKeep = pr.subKeep; s.mix = pr.mix; s.xoverHz = 130.0f; s.subHz = 68.0f;
        int lat = 0;
        auto out = render (b.mix, s, lat);
        writeWav (out, outDir.getChildFile ("mode_" + targetNames()[t].replace (" ", "_") + ".wav"));

        bool finite = true; float peak = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = out.getSample (c, i); finite &= std::isfinite (v); peak = juce::jmax (peak, std::fabs (v)); }
        std::printf ("mode %s: latency %d, peak %.2f\n", targetNames()[t].toRawUTF8(), lat, peak);
        check (finite, "output finite");
        check (peak < 4.0f, "output peak sane");

        // hats region: 8-16 kHz energy compared at the same (latency-aligned) spot
        juce::AudioBuffer<float> aligned (2, n); aligned.clear();
        for (int c = 0; c < 2; ++c) aligned.copyFrom (c, 0, out, c, lat, n - lat);
        const float hatsIn = bandRms (b.mix, 7000.0f, 16000.0f, (int) sr, n - (int) sr * 2);
        const float hatsOut = bandRms (aligned, 7000.0f, 16000.0f, (int) sr, n - (int) sr * 2);
        const float hatsChange = 20.0f * std::log10 ((hatsOut + 1e-9f) / (hatsIn + 1e-9f));
        // distortion products, measured on the 808 alone (the kick and hats would hide them):
        // 130-1000 Hz vs the same settings with Mix at 0 (same filters, no distortion)
        juce::AudioBuffer<float> lowOnly (b.eight);
        Settings clean = s; clean.mix = 0.0f;
        int l2 = 0;
        auto wetLow = render (lowOnly, s, l2), refLow = render (lowOnly, clean, l2);
        const float hIn = bandRms (refLow, 140.0f, 1000.0f, (int) sr, n - (int) sr * 2);
        const float hOut = bandRms (wetLow, 140.0f, 1000.0f, (int) sr, n - (int) sr * 2);
        const float harmonicsDb = 20.0f * std::log10 ((hOut + 1e-9f) / (hIn + 1e-9f));
        std::printf ("   hats change %.2f dB, 808 harmonics (140-1k) +%.1f dB\n", hatsChange, harmonicsDb);
        if (t != (int) Target::Kick) check (harmonicsDb > 15.0f, "adds audible harmonics to the 808");
        if (t != (int) Target::Full)
            check (std::fabs (hatsChange) < 1.5f, "hi-hats left alone");

        if (t == (int) Target::Kick)
        {
            // change vs the Mix=0 render: right on the kicks vs in the 808 tail between kicks
            auto ref = render (b.mix, clean, l2);
            const double beat = 60.0 / 150.0;
            double nearE = 0, farE = 0; int nearN = 0, farN = 0;
            for (double tt = beat * 2; tt < 7.0; tt += beat * 2.0)
            {
                const int k0 = (int) (tt * sr) + lat;
                for (int i = k0; i < k0 + (int) (0.06 * sr); ++i) { const float d = out.getSample (0, i) - ref.getSample (0, i); nearE += d * d; ++nearN; }
                for (int i = k0 + (int) (0.3 * sr); i < k0 + (int) (0.5 * sr); ++i) { const float d = out.getSample (0, i) - ref.getSample (0, i); farE += d * d; ++farN; }
            }
            const float ratio = (float) (10.0 * std::log10 ((nearE / nearN + 1e-12) / (farE / farN + 1e-12)));
            std::printf ("   change on kicks vs between kicks: %.1f dB\n", ratio);
            check (ratio > 20.0f, "only the kick hits get distorted");
        }
    }

    // ---------------- every preset, every style: stable output
    for (int i = 0; i < (int) presets().size(); ++i)
    {
        const auto& pr = presets()[(size_t) i];
        Settings s;
        s.target = (int) Target::Eight08; s.style = (int) pr.style; s.drive = pr.drive; s.crush = pr.crush; s.bias = pr.bias;
        s.tone = pr.tone; s.subKeep = pr.subKeep; s.mix = pr.mix; s.xoverHz = 130.0f;
        int lat = 0;
        auto out = render (b.mix, s, lat);
        float peak = 0; bool ok = true;
        for (int c = 0; c < 2; ++c) for (int j = 0; j < n; ++j) { const float v = out.getSample (c, j); ok &= std::isfinite (v); peak = juce::jmax (peak, std::fabs (v)); }
        juce::String fn = juce::String (i + 1).paddedLeft ('0', 2) + "_" + juce::String (pr.name).replace (" ", "_").replace ("'", "") + ".wav";
        writeWav (out, outDir.getChildFile (fn));
        check (ok && peak < 4.0f && peak > 0.05f, juce::String (pr.name) + " peak " + juce::String (peak, 2));
    }

    std::printf ("\n%s (%d failures). WAVs in %s\n", fails == 0 ? "ALL PASSED" : "FAILURES", fails, outDir.getFullPathName().toRawUTF8());
    return fails == 0 ? 0 : 1;
}
