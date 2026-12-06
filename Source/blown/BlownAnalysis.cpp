#include "BlownPresets.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <numeric>

namespace blown
{

juce::String noteName (float hz)
{
    if (hz <= 0.0f) return "-";
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int midi = juce::roundToInt (69.0f + 12.0f * std::log2 (hz / 440.0f));
    return juce::String (names[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
}

namespace
{
struct Spectrum
{
    int order, size;
    juce::dsp::FFT fft;
    std::vector<float> win, work;

    explicit Spectrum (int o) : order (o), size (1 << o), fft (o)
    {
        win.resize ((size_t) size);
        for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (size - 1));
        work.resize ((size_t) size * 2);
    }

    // magnitude spectrum of x[start .. start+size), zero padded past the end
    void magnitudes (const float* x, int n, int start, std::vector<float>& out)
    {
        std::fill (work.begin(), work.end(), 0.0f);
        for (int i = 0; i < size; ++i)
        {
            const int j = start + i;
            if (j >= 0 && j < n) work[(size_t) i] = x[j] * win[(size_t) i];
        }
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
        out.assign (work.begin(), work.begin() + size / 2);
    }
};

float peakHz (const std::vector<float>& mag, double binHz, float lo, float hi)
{
    const int a = juce::jmax (1, (int) (lo / binHz)), b = juce::jmin ((int) mag.size() - 2, (int) (hi / binHz));
    int best = a;
    for (int k = a; k <= b; ++k) if (mag[(size_t) k] > mag[(size_t) best]) best = k;
    // parabolic interpolation
    const float l = mag[(size_t) best - 1], c = mag[(size_t) best], r = mag[(size_t) best + 1];
    const float den = l - 2.0f * c + r;
    const float off = std::fabs (den) > 1e-12f ? 0.5f * (l - r) / den : 0.0f;
    return (float) (((float) best + juce::jlimit (-0.5f, 0.5f, off)) * binHz);
}

float magAt (const std::vector<float>& mag, double binHz, float hz)
{
    const int k = juce::roundToInt (hz / binHz);
    float m = 0.0f;
    for (int j = k - 1; j <= k + 1; ++j)
        if (j > 0 && j < (int) mag.size()) m = juce::jmax (m, mag[(size_t) j]);
    return m;
}
} // namespace

BeatRead analyzeBeat (const float* x, int n, double sr)
{
    BeatRead r;
    if (x == nullptr || n < (int) (sr * 3.0)) return r;

    // ---------------- low-band envelope + onsets (10 ms hops)
    mime::dsp::SVF lp1, lp2;
    lp1.set (160.0f, 0.707f, (float) sr);
    lp2.set (160.0f, 0.707f, (float) sr);
    const int hop = juce::jmax (1, (int) (sr * 0.01));
    const int frames = n / hop;
    std::vector<float> env ((size_t) frames, 0.0f), envHi ((size_t) frames, 0.0f);
    mime::dsp::SVF hp1;
    hp1.set (2000.0f, 0.707f, (float) sr);
    for (int f = 0; f < frames; ++f)
    {
        double acc = 0.0, accHi = 0.0;
        for (int i = f * hop; i < (f + 1) * hop; ++i)
        {
            lp1.tick (x[i]); lp2.tick (lp1.low); acc += (double) lp2.low * lp2.low;
            hp1.tick (x[i]); accHi += (double) hp1.high * hp1.high;
        }
        env[(size_t) f] = (float) std::sqrt (acc / hop);
        envHi[(size_t) f] = (float) std::sqrt (accHi / hop);
    }
    const float envMax = *std::max_element (env.begin(), env.end());
    if (envMax < 1e-4f) { r.summary = "Couldn't hear any low end. Play a section with the 808 and kick in it."; return r; }

    std::vector<float> flux ((size_t) frames, 0.0f);
    for (int f = 2; f < frames; ++f)
        flux[(size_t) f] = juce::jmax (0.0f, std::log (env[(size_t) f] + 1e-4f) - std::log (env[(size_t) f - 2] + 1e-4f));
    const float fMean = std::accumulate (flux.begin(), flux.end(), 0.0f) / (float) frames;
    float fVar = 0.0f;
    for (auto v : flux) fVar += (v - fMean) * (v - fMean);
    const float fThr = fMean + 1.5f * std::sqrt (fVar / (float) frames);

    std::vector<int> onsets;
    int last = -100;
    for (int f = 2; f < frames - 1; ++f)
    {
        const float v = flux[(size_t) f];
        if (v > fThr && v >= flux[(size_t) f - 1] && v >= flux[(size_t) f + 1] && f - last > 8
            && env[(size_t) juce::jmin (frames - 1, f + 2)] > 0.2f * envMax)
        { onsets.push_back (f); last = f; }
    }

    // ---------------- tempo: autocorrelation of an onset curve built from the low end AND the hats/snare
    std::vector<float> tflux ((size_t) frames, 0.0f);
    {
        float lowSum = 1e-9f, hiSum = 1e-9f;
        std::vector<float> hiFlux ((size_t) frames, 0.0f);
        for (int f = 2; f < frames; ++f)
            hiFlux[(size_t) f] = juce::jmax (0.0f, std::log (envHi[(size_t) f] + 1e-4f) - std::log (envHi[(size_t) f - 2] + 1e-4f));
        for (int f = 0; f < frames; ++f) { lowSum += flux[(size_t) f]; hiSum += hiFlux[(size_t) f]; }
        for (int f = 0; f < frames; ++f) tflux[(size_t) f] = flux[(size_t) f] / lowSum + hiFlux[(size_t) f] / hiSum;
    }
    {
        const int lagLo = (int) (60.0 / 185.0 / 0.01), lagHi = (int) (60.0 / 65.0 / 0.01);
        const int maxLag = juce::jmin (frames - 1, lagHi * 4);
        std::vector<double> ac ((size_t) maxLag + 1, 0.0);
        for (int lag = lagLo; lag <= maxLag; ++lag)
        {
            double a = 0.0;
            for (int f = lag; f < frames; ++f) a += (double) tflux[(size_t) f] * tflux[(size_t) f - lag];
            ac[(size_t) lag] = a / (double) (frames - lag);
        }
        auto acAt = [&] (int lag) { return lag <= maxLag ? ac[(size_t) lag] : 0.0; };
        float bestScore = 0.0f; int bestLag = 0;
        for (int lag = lagLo; lag <= lagHi && lag <= maxLag; ++lag)
        {
            // a real beat period also lines up at 2x and 4x (bars), a polyrhythm doesn't
            const double comb = acAt (lag) + 0.6 * juce::jmax (acAt (2 * lag - 1), acAt (2 * lag), acAt (2 * lag + 1))
                              + 0.35 * juce::jmax (acAt (4 * lag - 2), acAt (4 * lag), acAt (4 * lag + 2));
            const float bpm = (float) (60.0 / (lag * 0.01));
            const float w = std::exp (-0.5f * std::pow (std::log2 (bpm / 140.0f) / 0.9f, 2.0f)); // mild pull toward common rap tempos
            const float sc = (float) comb * w;
            if (sc > bestScore) { bestScore = sc; bestLag = lag; }
        }
        if (bestLag > 0) r.bpm = (float) (60.0 / (bestLag * 0.01));
    }

    // ---------------- spectra: kick (at the hit) vs 808 (the sustain after the hit)
    const int bigOrder = sr > 50000.0 ? 14 : 13;
    Spectrum big (bigOrder), small (sr > 50000.0 ? 12 : 11);
    const double binBig = sr / big.size, binSmall = sr / small.size;
    std::vector<float> mag, acc808 ((size_t) (big.size / 2), 0.0f), accKick ((size_t) (small.size / 2), 0.0f);
    int n808 = 0, nKick = 0;
    std::vector<float> sustainRatios;

    for (size_t oi = 0; oi < onsets.size(); ++oi)
    {
        const int f = onsets[oi];
        const int nextOnset = oi + 1 < onsets.size() ? onsets[oi + 1] : frames;
        const int s0 = f * hop;
        const int sustainStart = s0 + (int) (0.07 * sr);
        // low-band energy at the hit vs 70-250 ms after
        float hitE = 0.0f, tailE = 0.0f;
        for (int j = f; j < juce::jmin (frames, f + 4); ++j) hitE = juce::jmax (hitE, env[(size_t) j]);
        int cnt = 0;
        for (int j = f + 7; j < juce::jmin (juce::jmin (frames, f + 25), nextOnset - 1); ++j) { tailE += env[(size_t) j]; ++cnt; }
        tailE = cnt > 0 ? tailE / (float) cnt : 0.0f;
        const float ratio = hitE > 0 ? tailE / hitE : 0.0f;
        if (cnt >= 5) sustainRatios.push_back (ratio);

        small.magnitudes (x, n, s0 - (int) (0.005 * sr), mag);
        for (size_t k = 0; k < mag.size(); ++k) accKick[k] += mag[k];
        ++nKick;

        if (cnt >= 5 && ratio > 0.35f && sustainStart + big.size / 2 < n)
        {
            big.magnitudes (x, n, sustainStart, mag);
            for (size_t k = 0; k < mag.size(); ++k) acc808[k] += mag[k];
            ++n808;
        }
    }

    std::vector<float> sorted = sustainRatios;
    std::sort (sorted.begin(), sorted.end());
    const float medianSustain = sorted.empty() ? 0.0f : sorted[sorted.size() / 2];
    r.has808 = n808 >= juce::jmax (2, (int) onsets.size() / 4) && medianSustain > 0.25f;

    if (n808 > 0)
    {
        float f0 = peakHz (acc808, binBig, 25.0f, 160.0f);
        // an 808 whose 2nd harmonic is louder than its fundamental: drop an octave
        if (f0 * 0.5f >= 25.0f && magAt (acc808, binBig, f0 * 0.5f) > 0.5f * magAt (acc808, binBig, f0))
            f0 *= 0.5f;
        r.hz808 = f0;
        if (f0 > 130.0f) r.has808 = false;

        const float fund = magAt (acc808, binBig, f0) + 1e-9f;
        float harm = 0.0f;
        for (int h = 2; h <= 6; ++h) harm += magAt (acc808, binBig, f0 * (float) h);
        r.dirt = juce::jlimit (0.0f, 1.0f, (harm / fund) / 0.9f);
    }
    if (nKick > 0) r.kickHz = peakHz (accKick, binSmall, 40.0f, 200.0f);

    // ---------------- brightness: spectral centroid of the whole capture
    {
        double num = 0.0, den = 0.0;
        for (int s = 0; s + big.size < n; s += big.size)
        {
            big.magnitudes (x, n, s, mag);
            for (size_t k = 1; k < mag.size(); ++k)
            {
                const double hz = (double) k * binBig;
                if (hz < 100.0 || hz > 16000.0) continue;
                num += hz * mag[k]; den += mag[k];
            }
        }
        const float centroid = den > 0 ? (float) (num / den) : 1500.0f;
        r.darkness = juce::jlimit (0.0f, 1.0f, 1.0f - std::log (centroid / 700.0f) / std::log (4500.0f / 700.0f));
    }

    // ---------------- fit
    r.driveFit = juce::jlimit (0.7f, 1.15f, 1.15f - 0.45f * r.dirt);

    const float tempoE = r.bpm > 0 ? juce::jlimit (0.0f, 1.0f, (r.bpm - 70.0f) / 100.0f) : 0.5f;
    const float beatE = 0.6f * tempoE + 0.4f * (1.0f - r.darkness);
    const float wantHeavy = 0.3f + 0.6f * (1.0f - r.dirt);
    std::vector<std::pair<float, int>> scored;
    const auto& P = presets();
    for (int i = 0; i < (int) P.size(); ++i)
    {
        const auto& p = P[(size_t) i];
        float s = -(std::fabs (p.energy - beatE) + std::fabs (p.dark - r.darkness) + 0.5f * std::fabs (p.heavy - wantHeavy));
        if (! r.has808 && juce::String (p.bestOn) == "808") s -= 0.4f;
        scored.push_back ({ s, i });
    }
    std::sort (scored.begin(), scored.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    for (int i = 0; i < 3; ++i) r.picks[i] = scored[(size_t) i].second;

    // ---------------- summary
    juce::StringArray bits;
    if (r.has808 && r.hz808 > 0) bits.add ("808 around " + juce::String (juce::roundToInt (r.hz808)) + " Hz (" + noteName (r.hz808) + ")");
    else bits.add ("no long 808 tails found, kick mode will work best");
    if (r.bpm > 0) bits.add ("~" + juce::String (juce::roundToInt (r.bpm)) + " BPM");
    bits.add (r.darkness > 0.62f ? "dark beat" : r.darkness < 0.38f ? "bright beat" : "balanced tone");
    if (r.has808)
        bits.add (r.dirt > 0.55f ? "808 is already dirty, presets back off a bit"
                 : r.dirt < 0.2f ? "808 is clean, presets push harder" : "808 has some grit already");
    r.summary = bits.joinIntoString (" · ");
    r.valid = true;
    return r;
}

} // namespace blown
