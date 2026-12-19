#include "BeatMap.h"
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <map>
#include <cstdio>
#include <cstdlib>

namespace dance
{

namespace
{
    struct Frames
    {
        std::vector<float> lowFlux, subFlux, punchFlux, bodyFlux, clickFlux, fullFlux, subE, punchE;
        double fps = 0.0;      // frames per second
        double t0 = 0.0;       // time of frame 0's centre
    };

    // spectral features, one frame every ~5.8 ms
    Frames computeFrames (const std::vector<float>& x, double sr, const std::atomic<bool>* cancel)
    {
        Frames F;
        const int order = sr > 60000.0 ? 12 : 11;
        const int n = 1 << order, hop = n / 8;
        const int total = (int) x.size();
        if (total < n * 2) return F;
        const int numFrames = (total - n) / hop + 1;
        F.fps = sr / hop;
        F.t0 = (n * 0.5) / sr;

        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) n), buf ((size_t) n * 2);
        for (int i = 0; i < n; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) n);

        const double binHz = sr / n;
        auto bin = [binHz] (double hz) { return (int) std::lround (hz / binHz); };
        const int kSub0 = std::max (1, bin (28)), kSub1 = std::max (kSub0, bin (65));
        // punch band stops at 130 Hz: snare bodies (150-250 Hz) leak into anything higher
        const int kPun0 = kSub1 + 1, kPun1 = std::max (kPun0, bin (130));
        const int kBod0 = std::max (kPun1 + 1, bin (160)), kBod1 = std::max (kBod0, bin (400));
        const int kClk0 = bin (1500), kClk1 = bin (6000);
        const int kTop = bin (10000);

        std::vector<float> L ((size_t) kTop + 2), L1 ((size_t) kTop + 2, 0.0f), L2 ((size_t) kTop + 2, 0.0f), E ((size_t) kTop + 2);
        for (auto* v : { &F.lowFlux, &F.subFlux, &F.punchFlux, &F.bodyFlux, &F.clickFlux, &F.fullFlux, &F.subE, &F.punchE })
            v->assign ((size_t) numFrames, 0.0f);

        for (int f = 0; f < numFrames; ++f)
        {
            if (cancel != nullptr && (f & 255) == 0 && cancel->load()) return {};
            const float* src = x.data() + (size_t) f * (size_t) hop;
            for (int i = 0; i < n; ++i) buf[(size_t) i] = src[i] * win[(size_t) i];
            std::fill (buf.begin() + n, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k <= kTop; ++k)
            {
                const float m = buf[(size_t) k] * (2.0f / (float) n);
                E[(size_t) k] = m * m;
                L[(size_t) k] = std::log1p (1000.0f * m);
            }
            // superflux: compare with the max of neighbouring bins two frames back, so pitch wobble and
            // vibrato in the bass don't count as new hits, only real jumps in level do
            auto flux = [&] (int a, int b, bool wide)
            {
                float s = 0.0f;
                for (int k = a; k <= b; ++k)
                {
                    float prev = L2[(size_t) k];
                    if (wide) prev = std::max ({ prev, L2[(size_t) std::max (0, k - 1)], L2[(size_t) k + 1] });
                    s += std::max (0.0f, L[(size_t) k] - prev);
                }
                return s;
            };
            F.subFlux[(size_t) f]   = flux (kSub0, kSub1, true);
            F.punchFlux[(size_t) f] = flux (kPun0, kPun1, true);
            F.bodyFlux[(size_t) f]  = flux (kBod0, kBod1, true);
            F.lowFlux[(size_t) f]   = F.subFlux[(size_t) f] + F.punchFlux[(size_t) f];
            F.clickFlux[(size_t) f] = flux (kClk0, kClk1, false) / (float) std::max (1, kClk1 - kClk0 + 1);
            F.fullFlux[(size_t) f]  = flux (1, kTop, false) / (float) kTop;
            float se = 0, pe = 0;
            for (int k = kSub0; k <= kSub1; ++k) se += E[(size_t) k];
            for (int k = kPun0; k <= kPun1; ++k) pe += E[(size_t) k];
            F.subE[(size_t) f] = se; F.punchE[(size_t) f] = pe;
            L2 = L1; L1 = L;
        }
        return F;
    }

    std::vector<float> movingMedian (const std::vector<float>& v, int half)
    {
        // block-wise approximation (exact median per 1/4-window step), fast enough for a song
        std::vector<float> out (v.size(), 0.0f);
        const int step = std::max (1, half / 4);
        std::vector<float> tmp;
        for (int c = 0; c < (int) v.size(); c += step)
        {
            const int a = std::max (0, c - half), b = std::min ((int) v.size(), c + half + 1);
            tmp.assign (v.begin() + a, v.begin() + b);
            std::nth_element (tmp.begin(), tmp.begin() + (long) tmp.size() / 2, tmp.end());
            const float m = tmp[tmp.size() / 2];
            for (int i = c; i < std::min ((int) v.size(), c + step); ++i) out[(size_t) i] = m;
        }
        return out;
    }


    // Biquad (RBJ) for zero-phase offline filtering
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        static Biquad make (bool high, double f, double sr)
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678);
            const double a0 = 1.0 + al;
            Biquad q;
            if (high) { q.b0 = (1 + c) / 2 / a0; q.b1 = -(1 + c) / a0; q.b2 = q.b0; }
            else      { q.b0 = (1 - c) / 2 / a0; q.b1 = (1 - c) / a0;  q.b2 = q.b0; }
            q.a1 = -2 * c / a0; q.a2 = (1 - al) / a0;
            return q;
        }
        double tick (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

    // Exact drum start: where 40-400 Hz energy rises fastest near the spectral estimate.
    // Zero-phase (forward + backward) so the answer isn't shifted by the filters.
    double refineOnset (const std::vector<float>& x, double sr, double tc, double back = 0.03, double fwd = 0.045)
    {
        const int pad = (int) (0.08 * sr), look0 = (int) (back * sr), look1 = (int) (fwd * sr), d = std::max (1, (int) (0.002 * sr));
        const int c = (int) (tc * sr);
        const int a = std::max (0, c - look0 - d - pad), b = std::min ((int) x.size(), c + look1 + pad);
        if (b - a < 4 * d) return tc;
        std::vector<double> y ((size_t) (b - a));
        for (int i = a; i < b; ++i) y[(size_t) (i - a)] = x[(size_t) i];
        auto run = [&y] (Biquad q, bool reverse)
        {
            if (! reverse) for (auto& v : y) v = q.tick (v);
            else for (auto it = y.rbegin(); it != y.rend(); ++it) *it = q.tick (*it);
        };
        for (bool rev : { false, true }) { run (Biquad::make (true, 40.0, sr), rev); run (Biquad::make (false, 400.0, sr), rev); }
        for (auto& v : y) v = std::abs (v);
        const double k = std::exp (-1.0 / (0.002 * sr));
        double z = 0; for (auto& v : y) { z = v + k * (z - v); v = z; }
        z = 0; for (auto it = y.rbegin(); it != y.rend(); ++it) { z = *it + k * (z - *it); *it = z; }
        int best = c; double bestSlope = -1e30;
        const int i0 = std::max (a + d, c - look0), i1 = std::min (b, c + look1);
        for (int i = i0; i < i1; ++i)
        {
            const double sl = y[(size_t) (i - a)] - y[(size_t) (i - a - d)];
            if (sl > bestSlope) { bestSlope = sl; best = i; }
        }
        // walk back to the start of that rise (the earliest point still rising at half that speed)
        while (best - 1 >= i0 && y[(size_t) (best - 1 - a)] - y[(size_t) (best - 1 - a - d)] > 0.5 * bestSlope) --best;
        return best / sr;
    }

    double estimateTempo (const std::vector<float>& o, double fps)
    {
        const int N = (int) o.size();
        const int maxLag = (int) (fps * 60.0 / 50.0 * 4.0) + 2;
        if (N < maxLag * 2) return 0.0;
        std::vector<double> ac ((size_t) maxLag, 0.0);
        const double mean = std::accumulate (o.begin(), o.end(), 0.0) / N;
        for (int lag = 1; lag < maxLag; ++lag)
        {
            double s = 0.0;
            for (int i = 0; i + lag < N; i += 2) s += (o[(size_t) i] - mean) * (o[(size_t) (i + lag)] - mean);
            ac[(size_t) lag] = s;
        }
        auto at = [&] (double lag) {
            const int i = (int) lag; const double fr = lag - i;
            if (i + 1 >= maxLag || i < 1) return 0.0;
            return ac[(size_t) i] * (1 - fr) + ac[(size_t) i + 1] * fr;
        };
        double best = -1e30, bestBpm = 0.0;
        for (double bpm = 70.0; bpm <= 180.0; bpm += 0.05)
        {
            const double beat = 60.0 / bpm * fps;
            const double s = at (beat) + 0.5 * at (beat * 2.0) + 0.5 * at (beat * 4.0) + 0.25 * at (beat * 0.5);
            if (s > best) { best = s; bestBpm = bpm; }
        }
        return bestBpm;
    }
}

int mp3StartDelay (const juce::File& file)
{
    if (! file.hasFileExtension ("mp3")) return 0;
    juce::MemoryBlock head;
    if (auto in = file.createInputStream()) in->readIntoMemoryBlock (head, 16384);
    const auto* d = static_cast<const unsigned char*> (head.getData());
    const int n = (int) head.getSize();
    // LAME / Lavc info tag: encoder delay lives 21 bytes after the 4-char encoder name
    for (int i = 0; i + 24 < n; ++i)
        if ((d[i] == 'L' && d[i + 1] == 'A' && d[i + 2] == 'M' && d[i + 3] == 'E')
         || (d[i] == 'L' && d[i + 1] == 'a' && d[i + 2] == 'v' && (d[i + 3] == 'c' || d[i + 3] == 'f')))
        {
            const int enc = (d[i + 21] << 4) | (d[i + 22] >> 4);
            if (enc > 0 && enc < 3000) return enc + 529;   // + the decoder's own delay
            break;
        }
    return 1105;   // standard LAME delay (576 + 529)
}

BeatAnalysis analyseBeat (const std::vector<float>& mono, double sr, const std::atomic<bool>* cancel)
{
    BeatAnalysis A;
    A.seconds = (double) mono.size() / sr;
    if (A.seconds < 2.0) { A.error = "That file is too short to analyse."; return A; }

    const Frames F = computeFrames (mono, sr, cancel);
    if (F.lowFlux.empty()) { if (! (cancel && cancel->load())) A.error = "Couldn't analyse that file."; return A; }
    const int N = (int) F.lowFlux.size();
    const double fps = F.fps;
    auto frameTime = [&F, fps] (int f) { return F.t0 + f / fps; };

    auto typical = [] (const std::vector<float>& v, double pct)
    {
        std::vector<float> nz; nz.reserve (v.size());
        for (float x : v) if (x > 0.0f) nz.push_back (x);
        if (nz.empty()) return 1.0e-9f;
        const size_t k = std::min (nz.size() - 1, (size_t) (pct * (double) nz.size()));
        std::nth_element (nz.begin(), nz.begin() + (long) k, nz.end());
        return std::max (1.0e-9f, nz[k]);
    };
    const float bodyRef = typical (F.bodyFlux, 0.5), punchRef = typical (F.punchFlux, 0.5), subRef = typical (F.subFlux, 0.5);
    const float clickRef = typical (F.clickFlux, 0.95);
    std::vector<float> lowE ((size_t) N);
    for (int i = 0; i < N; ++i) lowE[(size_t) i] = F.subE[(size_t) i] + F.punchE[(size_t) i];
    // local low-end reference (loudest in the surrounding +-3 s), so quiet intros aren't gated out
    std::vector<float> lowLocal ((size_t) N);
    {
        const int w = (int) (3.0 * fps), step = std::max (1, w / 8);
        for (int c = 0; c < N; c += step)
        {
            float m = 0.0f;
            for (int j = std::max (0, c - w); j < std::min (N, c + w); j += 2) m = std::max (m, lowE[(size_t) j]);
            for (int i = c; i < std::min (N, c + step); ++i) lowLocal[(size_t) i] = m;
        }
    }

    // Two onset curves.
    //  kick: kicks pitch-sweep down through 160-400 Hz on the hit; bass notes don't. That band is what
    //        separates a kick from a bassline sitting in the same low range.
    //  808:  jump in the sub (28-65 Hz).
    std::vector<float> oKick ((size_t) N), oSub ((size_t) N);
    for (int i = 0; i < N; ++i)
    {
        oKick[(size_t) i] = F.bodyFlux[(size_t) i] / bodyRef + 0.5f * F.punchFlux[(size_t) i] / punchRef;
        oSub[(size_t) i]  = F.subFlux[(size_t) i] / subRef;
    }

    struct Peak { int f; float s; float rel = 0; };
    auto pickPeaks = [&] (const std::vector<float>& o, bool needLow)
    {
        const auto med = movingMedian (o, (int) (0.6 * fps));
        const int pre = std::max (1, (int) (0.035 * fps));
        std::vector<Peak> pk;
        for (int i = 1; i < N - 1; ++i)
        {
            const float sv = o[(size_t) i] - med[(size_t) i];
            if (sv <= 0.0f) continue;
            bool isMax = true;
            for (int j = std::max (0, i - pre); j <= std::min (N - 1, i + pre) && isMax; ++j)
                if ((j < i && o[(size_t) j] >= o[(size_t) i]) || (j > i && o[(size_t) j] > o[(size_t) i])) isMax = false;
            if (! isMax) continue;
            if (needLow)
            {
                float lowAfter = 0.0f;
                for (int j = i; j <= std::min (N - 1, i + (int) (0.06 * fps)); ++j) lowAfter = std::max (lowAfter, lowE[(size_t) j]);
                if (lowAfter < 0.04f * lowLocal[(size_t) i]) continue;   // no low end behind it: snare, clap, tom
                // a kick sweeps through 65-160 Hz, so that band gets clearly louder than just before.
                // A snare over a ringing 808 or bassline doesn't add much there.
                float pAfter = 0.0f, pBefore = 0.0f; int nb = 0;
                for (int j = i; j <= std::min (N - 1, i + (int) (0.04 * fps)); ++j) pAfter = std::max (pAfter, F.punchE[(size_t) j]);
                for (int j = std::max (0, i - (int) (0.045 * fps)); j <= std::max (0, i - (int) (0.012 * fps)); ++j) { pBefore += F.punchE[(size_t) j]; ++nb; }
                pBefore /= (float) std::max (1, nb);
                if (pAfter < 4.0f * pBefore) continue;   // kicks: 7-30x here; snares over an 808: ~2x
            }
            pk.push_back ({ i, sv });
        }
        // strength vs the strongest hits nearby (+-6 s), robust to one freak peak
        const int P = (int) pk.size(), win = (int) (6.0 * fps);
        int lo = 0, hi = 0; std::vector<float> tmp;
        for (int i = 0; i < P; ++i)
        {
            while (pk[(size_t) lo].f < pk[(size_t) i].f - win) ++lo;
            while (hi < P && pk[(size_t) hi].f <= pk[(size_t) i].f + win) ++hi;
            tmp.clear(); for (int j = lo; j < hi; ++j) tmp.push_back (pk[(size_t) j].s);
            std::sort (tmp.rbegin(), tmp.rend());
            const size_t k = std::min<size_t> (3, tmp.size());
            float ref = 0; for (size_t j = 0; j < k; ++j) ref += tmp[j]; ref /= (float) k;
            pk[(size_t) i].rel = pk[(size_t) i].s / std::max (1e-9f, ref);
        }
        return pk;
    };

    auto kicks = pickPeaks (oKick, true);
    auto subs  = pickPeaks (oSub, false);
    if (kicks.empty() && subs.empty()) { A.error = "No drum hits found in that file."; return A; }

    // tempo + grid (from both curves)
    {
        std::vector<float> both ((size_t) N);
        for (int i = 0; i < N; ++i) both[(size_t) i] = oKick[(size_t) i] + 0.5f * oSub[(size_t) i];
        A.bpm = estimateTempo (both, fps);
        // half-time trap at "70" is really 140 with kicks on 16ths of 140: a too-coarse grid would call
        // those off-grid, a finer one costs nothing. So keep the grid at 95+ BPM.
        if (A.bpm > 0.0 && A.bpm < 95.0) A.bpm *= 2.0;
    }
    // fine-tune tempo and phase together on the kick candidates (a 0.05 BPM error drifts 60 ms over a song)
    double six = 0.0;
    if (A.bpm > 0.0)
    {
        auto fit = [&] (double bpm, double& phOut)
        {
            const double sx = 60.0 / bpm / 4.0;
            double best = -1.0;
            for (int k = 0; k < 64; ++k)
            {
                const double ph = sx * k / 64.0;
                double sc = 0.0;
                for (auto& p : kicks)
                {
                    const double u = (frameTime (p.f) - ph) / sx;
                    const double d = (u - std::round (u)) * sx;
                    sc += std::min (1.0f, p.rel) * std::exp (-(d * d) / (2.0 * 0.010 * 0.010));
                }
                if (sc > best) { best = sc; phOut = ph; }
            }
            return best;
        };
        double bestScore = -1.0, bestBpm = A.bpm, bestPh = 0.0;
        for (double b = A.bpm - 0.6; b <= A.bpm + 0.6; b += 0.01)
        {
            double ph = 0.0;
            const double sc = fit (b, ph);
            if (sc > bestScore) { bestScore = sc; bestBpm = b; bestPh = ph; }
        }
        A.bpm = bestBpm; A.gridPhase = bestPh;
        six = 60.0 / A.bpm / 4.0;
    }
    auto gridOf = [&] (double t, double& dist) -> long long
    {
        const double u = (t - A.gridPhase) / six;
        const double r = std::round (u);
        dist = std::abs (u - r) * six;
        return (long long) r;
    };

    // pattern memory: drums repeat bar after bar. For each 16th slot, how strong are the hits in the
    // same slot over the surrounding bars? A hit that fits the groove gets a lift; a stray one doesn't.
    auto patternBoost = [&] (std::vector<Peak>& pk)
    {
        if (six <= 0.0) return std::vector<float> (pk.size(), 1.0f);
        std::map<long long, float> slot;    // grid index -> best rel
        for (auto& p : pk) { double d; const auto g = gridOf (frameTime (p.f), d); if (d < 0.3 * six) slot[g] = std::max (slot[g], p.rel); }
        std::vector<float> out (pk.size(), 1.0f);
        for (size_t i = 0; i < pk.size(); ++i)
        {
            double d; const auto g = gridOf (frameTime (pk[i].f), d);
            float sum = 0; int cnt = 0;
            for (int bar = -4; bar <= 4; ++bar)
            {
                if (bar == 0) continue;
                auto it = slot.find (g + bar * 16);
                sum += it != slot.end() ? std::min (1.0f, it->second) : 0.0f; ++cnt;
            }
            out[i] = sum / (float) cnt;   // 0..1: how often this slot hits nearby
        }
        return out;
    };
    const auto kickPat = patternBoost (kicks);
    const auto subPat = patternBoost (subs);

    auto gridWeight = [&] (int f)
    {
        if (six <= 0.0) return 1.0f;
        double d; gridOf (frameTime (f), d);
        return (float) (0.45 + 0.55 * std::exp (-(d * d) / (2.0 * (0.15 * six) * (0.15 * six))));
    };

    const double timeFix = 0.012;
    // kicks
    for (size_t i = 0; i < kicks.size(); ++i)
    {
        const auto& p = kicks[i];
        BeatCandidate c;
        c.t = std::max (0.0, refineOnset (mono, sr, frameTime (p.f) - timeFix));
        c.rel = p.rel; c.grid = gridWeight (p.f); c.pattern = kickPat[i];
        c.score = std::pow (std::min (1.5f, p.rel), 0.7f) * c.grid;
        if (six > 0.0) { double d; c.slot = gridOf (frameTime (p.f), d); c.onGrid = d < 0.3 * six; }
        c.type = 1;
        A.candidates.push_back (c);
    }
    // 808s: a sub jump that keeps ringing (looked ahead 150-350 ms) and has no kick sweep on it
    for (size_t i = 0; i < subs.size(); ++i)
    {
        const auto& p = subs[i];
        const int f = p.f;
        float subAttack = 0, bodyJ = 0;
        for (int j = f; j <= std::min (N - 1, f + (int) (0.06 * fps)); ++j) subAttack = std::max (subAttack, F.subE[(size_t) j]);
        for (int j = std::max (0, f - 2); j <= std::min (N - 1, f + (int) (0.015 * fps)); ++j) bodyJ = std::max (bodyJ, oKick[(size_t) j]);
        double tail = 0; int tn = 0;
        for (int j = f + (int) (0.15 * fps); j <= std::min (N - 1, f + (int) (0.35 * fps)); ++j) { tail += F.subE[(size_t) j]; ++tn; }
        const float sustain = tn > 0 ? (float) (tail / tn) / std::max (1e-12f, subAttack) : 0.0f;
        if (sustain < 0.3f) continue;
        const double t = std::max (0.0, refineOnset (mono, sr, frameTime (f) - timeFix));
        // landing with a kick? mark that kick as kick+808 instead of adding a second hit
        bool merged = false;
        for (auto& c : A.candidates)
            if ((c.type & 1) && std::abs (c.t - t) < 0.05) { c.type |= 2; merged = true; break; }
        if (merged) continue;
        BeatCandidate c;
        c.t = t;
        c.rel = p.rel; c.grid = gridWeight (f); c.pattern = subPat[i];
        c.score = std::pow (std::min (1.5f, p.rel), 0.7f) * c.grid * 0.85f;
        if (six > 0.0) { double d; c.slot = gridOf (frameTime (f), d); c.onGrid = d < 0.3 * six; }
        c.type = 2;
        A.candidates.push_back (c);
    }
    // timing pass: the grid is exact now. Learn how far drums sit from it in this song, then look for
    // each on-grid hit's start around that spot (spectral estimates can be early by a window's worth)
    if (six > 0.0)
    {
        std::vector<double> offs;
        for (auto& c : A.candidates)
            if (c.onGrid && c.rel > 0.5f) offs.push_back (c.t - (A.gridPhase + (double) c.slot * six));
        if (offs.size() >= 8)
        {
            std::nth_element (offs.begin(), offs.begin() + (long) offs.size() / 2, offs.end());
            const double m = offs[offs.size() / 2];
            for (auto& c : A.candidates)
                if (c.onGrid)
                    c.t = std::max (0.0, refineOnset (mono, sr, A.gridPhase + (double) c.slot * six + m, 0.022, 0.022));
        }
    }
    std::sort (A.candidates.begin(), A.candidates.end(), [] (const BeatCandidate& x, const BeatCandidate& y) { return x.t < y.t; });
    // two candidates can land on the same onset after re-timing: keep the stronger
    {
        std::vector<BeatCandidate> dedup;
        for (auto& c : A.candidates)
        {
            if (! dedup.empty() && c.t - dedup.back().t < 0.03)
            { if (c.score > dedup.back().score) { c.type |= dedup.back().type; dedup.back() = c; } else dedup.back().type |= c.type; }
            else dedup.push_back (c);
        }
        A.candidates.swap (dedup);
    }
    juce::ignoreUnused (clickRef);
    return A;
}

std::vector<BeatCandidate> BeatAnalysis::select (float sens) const
{
    const float thr = 0.68f - 0.4f * juce::jlimit (0.0f, 1.0f, sens);
    // pass 1: confident hits
    std::map<long long, int> confident;
    for (const auto& c : candidates)
        if (c.onGrid && c.score >= thr * 1.15f) confident[c.slot] = 1;
    // pass 2: judge every hit against how often its 16th slot hits in the 4 bars either side
    std::vector<BeatCandidate> out;
    for (auto c : candidates)
    {
        float occ = 0.0f;
        if (c.onGrid)
        {
            int hits = 0;
            for (int bar = -4; bar <= 4; ++bar)
                if (bar != 0 && confident.count (c.slot + bar * 16)) ++hits;
            occ = (float) hits / 8.0f;
        }
        c.pattern = occ;
        const float final = c.score * (0.6f + 0.9f * occ);
        if (final >= thr) { c.score = final; out.push_back (c); }
    }
    return out;
}

} // namespace dance
