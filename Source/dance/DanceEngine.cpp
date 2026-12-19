#include "DanceEngine.h"
#include <cmath>

namespace dance
{

using juce::jmax;
using juce::jmin;

static inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

// ------------------------------------------------------------------ Detector
void Detector::Band::prepare (float lo, float hi, float smoothHz, float lagMs, float r)
{
    hp.set (lo, 0.707f, r);
    lp1.set (hi, 0.707f, r);
    lp2.set (hi, 0.707f, r);
    sm1.set (smoothHz, 0.707f, r);
    sm2.set (smoothHz, 0.707f, r);
    lag = jmax (1, (int) (lagMs * 0.001f * r));
    hist.prepare (lag + 2);
    peakDecay = std::exp (-1.0f / (6.0f * r));     // loudest-hit memory fades over ~6 s
    reset();
}

void Detector::Band::reset()
{
    hp.reset(); lp1.reset(); lp2.reset(); sm1.reset(); sm2.reset(); hist.reset();
    env = 0.0f; peak = 1.0e-9f;
}

float Detector::Band::tick (float x)
{
    hp.tick (x);
    lp1.tick (hp.high);
    lp2.tick (lp1.low);
    const float b = lp2.low;
    sm1.tick (b * b);
    sm2.tick (sm1.low);
    env = jmax (0.0f, sm2.low);
    peak = jmax (env, peak * peakDecay);
    // floor ~17 dB under the loudest recent hit: tails, fades and soft swells can't fake a big jump
    const float lg = std::log (env + 0.02f * peak + 1.0e-10f);
    const float before = hist.read (lag - 1);
    hist.push (lg);
    return jmax (0.0f, lg - before);
}

void Detector::prepare (double sampleRate)
{
    rate = (float) sampleRate;
    sub.prepare   (28.0f, 65.0f, 40.0f, 10.0f, rate);
    punch.prepare (65.0f, 160.0f, 40.0f, 9.0f, rate);
    click.prepare (2000.0f, 7000.0f, 120.0f, 5.0f, rate);
    statCoef = std::exp (-1.0f / (1.2f * rate));
    maskCoef = std::exp (-1.0f / (0.12f * rate));
    reset();
}

void Detector::reset()
{
    sub.reset(); punch.reset(); click.reset();
    mean = 0.0f; dev = 0.05f; inPeak = false; best = 0.0f; above = 0.0f; since = 1.0e9f;
    maxSubD = maxPunchD = maxClickD = 0.0f; classifyIn = -1.0f; mask = 0.0f;
    subEnv = 0.0f; subRel = 0.0f; level = 0.0f;
}

int Detector::tick (float x, float sens, int target)
{
    const float dSub = sub.tick (x), dPunch = punch.tick (x), dClick = click.tick (x);
    subEnv = sub.env;
    subRel = sub.peak > 1.0e-9f ? sub.env / sub.peak : 0.0f;

    // one low-end onset curve: punch (helped by the beater click) or sub, whichever jumps harder
    const float o = jmax (dPunch + (dPunch > 0.3f ? 0.3f * jmin (dClick, 3.0f) : 0.0f), dSub);

    const float k = 1.2f + (1.0f - sens) * 2.5f;          // how far above the onset noise
    const float minJump = 0.3f + (1.0f - sens) * 0.8f;    // at least ~2-6 dB of jump
    const float gateFrac = 0.01f + (1.0f - sens) * 0.09f; // vs the loudest recent low end (power)
    const float lowNow = sub.env + punch.env, lowPeak = jmax (sub.peak, punch.peak);
    const bool loud = lowNow > 1.0e-8f && lowNow > gateFrac * lowPeak;

    // masking: right after a hit, a new one must jump harder (stops kick/808 beating from double-firing)
    mask *= maskCoef;
    const float thr = mean + k * dev + minJump + mask;
    level = jmin (1.0f, o / jmax (1.0e-3f, thr));
    since += 1.0f;

    if (! inPeak)
    {
        if (o > thr && loud && since > 0.075f * rate && classifyIn < 0.0f)
        { inPeak = true; best = o; above = 0.0f; maxSubD = dSub; maxPunchD = dPunch; maxClickD = dClick; subAtOnset = sub.env; }
    }
    else
    {
        above += 1.0f;
        best = jmax (best, o);
        maxSubD = jmax (maxSubD, dSub); maxPunchD = jmax (maxPunchD, dPunch); maxClickD = jmax (maxClickD, dClick);
        if (o < 0.8f * best)
        { inPeak = false; since = 0.0f; classifyIn = 0.007f * rate; mask = 1.2f; }
        else if (above > 0.025f * rate)
        {
            // still rising after 25 ms: a swell or a soft bass note, not a drum (unless it's huge)
            inPeak = false;
            if (best > 2.5f * thr) { since = 0.0f; classifyIn = 0.007f * rate; mask = 1.2f; }
        }
    }

    // learn the background onset level without letting the hits inflate it
    const float c = jmin (o, mean + 4.0f * dev);
    mean = c + statCoef * (mean - c);
    dev = jmax (0.01f, std::fabs (c - mean) + statCoef * (dev - std::fabs (c - mean)));

    if (classifyIn < 0.0f) return NoHit;
    if ((classifyIn -= 1.0f) > 0.0f) return NoHit;
    classifyIn = -1.0f;

    // what landed? compare each band with its own recent hits:
    //  kick  -> punch band near its usual hit level
    //  808   -> sub band arrived with this hit (grew from where it was) and is near its usual level
    const float subRelNow = sub.env / (sub.peak + 1.0e-12f);
    const float punchRelNow = punch.env / (punch.peak + 1.0e-12f);
    const float growth = sub.env / (subAtOnset + 0.02f * sub.peak + 1.0e-12f);
    lastRatio = sub.env / (punch.env + 1.0e-12f); lastSubD = subRelNow; lastPunchD = punchRelNow; lastGrowth = growth;

    if (jmax (subRelNow, punchRelNow) < 0.2f) return NoHit;   // too weak vs the real drums: bass note, ghost, bleed
    int type = NoHit;
    if (punchRelNow > 0.62f) type |= KickHit;
    if (subRelNow > 0.18f && growth > 1.4f) type |= SubHit;
    if (type == NoHit) type = subRelNow > punchRelNow ? SubHit : KickHit;

    if (target == (int) Target::Kick)    return (type & KickHit) ? KickHit : NoHit;
    if (target == (int) Target::Eight08) return (type & SubHit) ? SubHit : NoHit;
    return type;
}

// ------------------------------------------------------------------ Engine
void DanceEngine::prepare (double sampleRate, int maxBlock, int numChannels)
{
    rate = (float) sampleRate;
    numCh = juce::jlimit (1, 2, numChannels);
    look = jmax (1, (int) (0.036f * rate));       // lookahead covers the detector's decision time, so the dip lands on the drum
    maxWarp = jmax (1, (int) (0.008f * rate));
    det.prepare (sampleRate);
    for (auto& c : ch) c.vox.prepare (look + maxWarp + 4);
    envDelay.prepare (look + 2);
    const size_t n = (size_t) jmax (maxBlock, 512);
    envBuf.assign (n, 0.0f); gainBuf.assign (n, 1.0f); warpBuf.assign (n, 0.0f);
    chopCoef = std::exp (-1.0f / (0.0015f * rate));
    warpCoef = std::exp (-1.0f / (0.035f * rate));
    reset();
}

void DanceEngine::reset()
{
    det.reset();
    for (auto& c : ch) c.reset();
    envDelay.reset();
    stage = 0; env = 0.0f; attackFrom = 0.0f; phase = 0.0f; holdLeft = 0.0f; holdT = 0.0f;
    maxSub = 0.0f; riding = false; hitCounter = 0; chopGain = 1.0f; warpEnv = 0.0f;
}

void DanceEngine::startHit (int type)
{
    ++hitCounter;
    const int div = set.every == 0 ? 1 : (set.every == 1 ? 2 : 4);
    if ((hitCounter - 1) % div != 0) return;

    stage = 1;
    phase = 0.0f;
    attackFrom = env;
    riding = set.ride808 && set.source == (int) Source::Sidechain && set.target != (int) Target::Kick;
    hitCount.fetch_add (1);
    lastHitType.store (type);
}

float DanceEngine::nextEnv()
{
    switch (stage)
    {
        case 1:
            phase += attInc;
            env = attackFrom + (1.0f - attackFrom) * jmin (1.0f, phase);
            if (phase >= 1.0f) { env = 1.0f; stage = 2; holdLeft = holdSamples; holdT = 0.0f; maxSub = det.subEnv; }
            break;
        case 2:
        {
            env = 1.0f;
            holdT += 1.0f;
            maxSub = jmax (maxSub, det.subEnv);
            holdLeft -= 1.0f;
            const bool ride = riding && det.subRel > 0.1f && det.subEnv > 0.25f * maxSub && holdT < holdMax;
            if (holdLeft <= 0.0f && ! ride) { stage = 3; phase = 0.0f; }
            break;
        }
        case 3:
        {
            phase += relInc;
            const float r = 1.0f - phase;
            if (r <= 0.0f) { env = 0.0f; stage = 0; }
            else env = std::pow (r, relPow);
            break;
        }
        default: env = 0.0f; break;
    }
    return env;
}

void DanceEngine::process (juce::AudioBuffer<float>& main, const float* scL, const float* scR, int scSamples,
                           const std::vector<std::pair<int, int>>* triggers)
{
    const int n = main.getNumSamples();
    const int chans = jmin (numCh, main.getNumChannels());
    if (n <= 0 || chans <= 0) return;
    if ((size_t) n > envBuf.size()) { envBuf.resize ((size_t) n); gainBuf.resize ((size_t) n); warpBuf.resize ((size_t) n); }

    attInc = 1.0f / jmax (1.0f, set.attackMs * 0.001f * rate);
    relInc = 1.0f / jmax (1.0f, set.releaseMs * 0.001f * rate);
    holdSamples = set.holdMs * 0.001f * rate;
    holdMax = 0.7f * rate;
    relPow = 0.4f + set.curve * 2.6f;

    const bool upload = set.source == (int) Source::Upload;
    const bool useSc = ! upload && scL != nullptr && scSamples >= n;
    const bool man = manual.exchange (false);
    size_t trigIdx = 0;

    float envMax = 0.0f, detMax = 0.0f, scPk = 0.0f;

    // ---- pass 1: detect hits and build the per-sample control curves
    for (int i = 0; i < n; ++i)
    {
        if (useSc)
        {
            const float x = scR != nullptr ? 0.5f * (scL[i] + scR[i]) : scL[i];
            scPk = jmax (scPk, std::fabs (x));
            if (const int t = det.tick (x, set.sens, set.target)) startHit (t);
            detMax = jmax (detMax, det.level);
        }
        if (upload && triggers != nullptr)
        {
            while (trigIdx < triggers->size() && (*triggers)[trigIdx].first <= i)
            {
                const int t = (*triggers)[trigIdx].second;
                const bool wanted = set.target == (int) Target::Both
                                 || (set.target == (int) Target::Kick && (t & KickHit))
                                 || (set.target == (int) Target::Eight08 && (t & SubHit));
                if (wanted) startHit (t);
                ++trigIdx;
            }
        }
        if (man && i == 0) startHit (KickHit);

        float e = nextEnv();
        if (upload) { envDelay.push (e); e = envDelay.read (look); }   // timeline hits: line up with delayed vocal

        envBuf[(size_t) i] = e;
        envMax = jmax (envMax, e);

        const float chopTarget = e > 0.4f ? 1.0f - set.chop : 1.0f;
        chopGain = chopTarget + chopCoef * (chopGain - chopTarget);
        gainBuf[(size_t) i] = dbToGain (-set.duckDb * e) * chopGain;

        warpEnv = e + warpCoef * (warpEnv - e);
        warpBuf[(size_t) i] = warpEnv;
    }

    // ---- pass 2: shape the vocal
    const float outG = dbToGain (set.outputDb);
    for (int c = 0; c < chans; ++c)
    {
        auto& s = ch[(size_t) c];
        float* d = main.getWritePointer (c);
        for (int i = 0; i < n; ++i)
        {
            s.vox.push (d[i]);
            const float e = envBuf[(size_t) i];
            const float dry = s.vox.read (look);
            float y = dry;

            if (set.warp > 0.001f)
            {
                const float dl = (float) look + set.warp * warpBuf[(size_t) i] * (float) maxWarp;
                const int i0 = (int) dl;
                const float fr = dl - (float) i0;
                const float a = s.vox.read (i0), b = s.vox.read (i0 + 1);
                y = a + (b - a) * fr;
            }

            if (set.filter > 0.001f)
            {
                if ((i & 15) == 0)
                    s.lp.set (18000.0f * std::pow (220.0f / 18000.0f, set.filter * e), 0.85f, rate);
                s.lp.tick (y);
                y = s.lp.low;
            }

            if (const float amt = set.drive * e; amt > 0.001f)
            {
                const float pre = 1.0f + amt * 14.0f;
                const float sat = std::tanh (pre * y) / std::pow (pre, 0.7f);
                y += (sat - y) * jmin (1.0f, amt * 2.0f);
            }

            if (const float amt = set.crush * e; amt > 0.001f)
            {
                const int hold = 1 + (int) (amt * 16.0f);
                if (++s.holdCount >= hold) { s.holdCount = 0; s.held = y; }
                const float levels = std::pow (2.0f, 12.0f - amt * 9.0f);
                const float cr = std::round (s.held * levels) / levels;
                y += (cr - y) * jmin (1.0f, amt * 1.6f);
            }
            else
            {
                s.held = y; s.holdCount = 0;
            }

            y *= gainBuf[(size_t) i];
            d[i] = (dry + (y - dry) * set.mix) * outG;
        }
    }
    for (int c = chans; c < main.getNumChannels(); ++c)
        main.copyFrom (c, 0, main, 0, 0, n);

    envLevel.store (envMax);
    detLevel.store (detMax);
    scPeak.store (scPk);
}

} // namespace dance
