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

float Detector::Picker::tick (float o, float k, float minJump, float refractory, float maxRise, float& levelOut, float& relOut)
{
    since += 1.0f;
    mask *= maskCoef;
    const float thr = mean + k * dev + minJump + mask;
    relOut = o / jmax (1.0e-3f, mean + k * dev + minJump);   // vs the plain threshold (no masking)
    levelOut = jmax (levelOut, jmin (1.0f, relOut));

    float fired = 0.0f;
    if (! inPeak)
    {
        // inside the refractory window a clearly bigger jump still counts (a weak maybe-hit must not
        // block the real drum right behind it)
        if (o > 0.7f * thr && (since > refractory || o > 1.3f * lastBest)) { inPeak = true; best = o; thrAtStart = thr; above = 0.0f; }
    }
    else
    {
        above += 1.0f;
        best = jmax (best, o);
        if (o < 0.8f * best)
        {
            inPeak = false;
            fired = best / thrAtStart;
            if (fired >= 0.7f) { since = 0.0f; lastBest = best; if (fired >= 1.0f) mask = 0.5f * jmin (2.0f, fired); }
            else fired = 0.0f;
        }
        else if (above > maxRise) inPeak = false;   // still rising: a swell, not a drum
    }

    // learn the background onset level without letting the hits inflate it
    const float c = jmin (o, mean + 4.0f * dev);
    mean = c + coef * (mean - c);
    dev = jmax (0.01f, std::fabs (c - mean) + coef * (dev - std::fabs (c - mean)));
    return fired;
}

void Detector::prepare (double sampleRate)
{
    rate = (float) sampleRate;
    sub.prepare   (28.0f, 65.0f, 30.0f, 12.0f, rate);
    punch.prepare (65.0f, 160.0f, 45.0f, 9.0f, rate);
    body.prepare  (160.0f, 400.0f, 90.0f, 6.0f, rate);
    kickPick.prepare (rate);
    subPick.prepare (rate);
    holdCoef = std::exp (-1.0f / (0.012f * rate));
    statCoef = std::exp (-1.0f / (1.5f * rate));
    decideDelay = 0.011f * rate;
    lowLag = jmax (1, (int) (0.03f * rate));
    lowHist.prepare (lowLag + 2);
    punchHist.prepare (lowLag + 2);
    reset();
}

void Detector::reset()
{
    sub.reset(); punch.reset(); body.reset();
    kickPick.reset(); subPick.reset();
    lowHist.reset(); punchHist.reset();
    pendK = pendS = 0.0f; pendAge = -1.0f; kHold = sHold = pHold = 0.0f; pMean = 0.0f; pDev = 0.05f; sinceKick = 1.0e9f;
    sinceEmit = 1.0e9f; lastEmitStrength = 0.0f;
    subEnv = 0.0f; subRel = 0.0f; level = 0.0f; lastStrength = 0.0f;
}

int Detector::tick (float x, float sens, int target)
{
    const float dSub = sub.tick (x), dPunch = punch.tick (x), dBody = body.tick (x);
    subEnv = sub.env;
    subRel = sub.peak > 1.0e-9f ? sub.env / sub.peak : 0.0f;

    const float k = 2.0f + (1.0f - sens) * 2.5f;          // how far above the onset noise
    const float minJump = 0.54f + (1.0f - sens) * 0.8f;   // at least ~2-6 dB of jump

    level = 0.0f;
    float kRel = 0.0f, sRel = 0.0f;
    float fk = kickPick.tick (dBody + 0.5f * dPunch, k, minJump, 0.05f * rate, 0.02f * rate, level, kRel);
    const float fs = subPick.tick (dSub, k, minJump, 0.08f * rate, 0.03f * rate, level, sRel);
    kHold = jmax (kRel, kHold * holdCoef);
    sHold = jmax (sRel, sHold * holdCoef);
    // did the 65-160 Hz punch band jump too? (a kick's sweep goes through it; a snare's body doesn't)
    {
        const float pr = dPunch / jmax (1.0e-3f, pMean + 2.5f * pDev + 0.3f);
        pHold = jmax (pr, pHold * holdCoef);
        const float c = jmin (dPunch, pMean + 4.0f * pDev);
        pMean = c + statCoef * (pMean - c);
        pDev = jmax (0.01f, std::fabs (c - pMean) + statCoef * (pDev - std::fabs (c - pMean)));
    }
    sinceKick += 1.0f;
    const float lowNow = sub.env + punch.env;
    const float lowBefore = lowHist.read (lowLag - 1);
    lowHist.push (lowNow);
    const float punchBefore = punchHist.read (lowLag - 1);
    punchHist.push (punch.env);

    // a kick needs real low end behind it (rules out snares, claps, toms)
    if (fk > 0.0f)
    {
        const float lowPeak = jmax (sub.peak, punch.peak);
        if (lowPeak <= 1.0e-9f || (sub.env + punch.env) < 0.03f * lowPeak) fk = 0.0f;
    }

    // start or feed the pending decision
    if (fk > 0.0f || fs > 0.0f)
    {
        if (pendAge < 0.0f) { pendAge = 0.0f; pendK = 0.0f; pendS = 0.0f; }
        pendK = jmax (pendK, fk);
        pendS = jmax (pendS, fs);
    }
    sinceEmit += 1.0f;
    if (pendAge < 0.0f) return NoHit;
    pendK = jmax (pendK, jmin (kHold, pendK > 0.0f ? 99.0f : 0.0f));
    if ((pendAge += 1.0f) < decideDelay) return NoHit;

    // decide: compare the sweep-band jump with the sub jump around this hit
    const float K = jmax (pendK, kHold), S = jmax (pendS, sHold);
    pendAge = -1.0f;
    lastRatio = S / jmax (1.0e-3f, K); lastPunchD = K; lastSubD = S;
    // a kick adds low end: the 28-160 Hz level now vs ~30 ms ago (a snare over a bassline or 808 adds ~none)
    const float growth = lowNow / jmax (1.0e-12f, lowBefore + 0.02f * jmax (sub.peak, punch.peak));
    lastGrowth = growth;
    lastPunchGrowth = punch.env / jmax (1.0e-12f, punchBefore + 0.02f * punch.peak);
    lastRatio = pHold;
    // Rules fitted on real songs + the synthetic torture beat:
    //  - the low end has to grow (or the punch band jump) for it to be a kick at all
    //  - if the 65-160 Hz band barely grew, it could be a snare over a ringing 808/bass: flag it, and the
    //    engine only lets it through on a 16th slot where real kicks keep landing
    const float pg = lastPunchGrowth;
    // kicks keep sub/sweep under ~0.2 (real songs + synth); 808s sit around 1-6. Boundary at 1.5.
    const bool kick = pendK > 0.0f && S <= 1.5f * K && (growth >= 0.6f || pHold >= 0.5f) && pg >= 0.6f;
    lastSnareRisk = kick && pg < 1.1f;
    bool eight = S >= 0.7f && (S > 1.5f * K || pendK <= 0.0f);              // sub dominates: an 808
    if (eight && ! kick)
    {
        if (sinceKick < 0.1f * rate && S < 2.0f) eight = false;              // the sub bloom of a kick we just had
        if (target == (int) Target::Both && S < 1.3f) eight = false;         // in BOTH, only clear 808s (not bass notes)
    }
    int type = NoHit;
    if (kick) type |= KickHit;
    if (eight || (kick && S >= 1.0f && S >= 0.9f * K)) type |= SubHit;   // kick with a big 808 under it
    float strength = 0.0f;
    int out = NoHit;
    if (target == (int) Target::Kick)         { if (type & KickHit) { out = KickHit; strength = pendK; } }
    else if (target == (int) Target::Eight08) { if (type & SubHit)  { out = SubHit;  strength = S; } }
    else if (type != NoHit)                   { out = type; strength = jmax (pendK, (type & SubHit) ? S : 0.0f); }
    if (kick) sinceKick = 0.0f;
    if (out == NoHit || strength < 0.7f) return NoHit;

    // a new hit is allowed after the gap, or sooner if it's clearly stronger than the last one reported
    if (sinceEmit <= 0.045f * rate && strength <= 1.3f * lastEmitStrength) return NoHit;
    sinceEmit = 0.0f; lastEmitStrength = strength; lastStrength = strength;
    return out;
}

// ------------------------------------------------------------------ Engine
void DanceEngine::prepare (double sampleRate, int maxBlock, int numChannels)
{
    rate = (float) sampleRate;
    numCh = juce::jlimit (1, 2, numChannels);
    look = jmax (1, (int) (0.028f * rate));       // lookahead covers the detector's decision time, so the dip lands on the drum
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
    groove.fill (0.0f); gridOffset = 0.0;
}

bool DanceEngine::acceptLive (float strength, bool snareRisk, const PlayInfo* play, int i)
{
    if (play == nullptr || ! play->valid || play->beatsPerSample <= 0.0)
        return strength >= 1.0f && ! snareRisk;   // no tempo info (transport stopped / standalone)

    // where on the song's 16th grid did this drum start?
    const double raw16 = (play->ppq + (double) (i - det.typicalDelay()) * play->beatsPerSample) * 4.0;
    const double pos16 = raw16 - gridOffset;
    const double r = std::round (pos16);
    const double dist = std::abs (pos16 - r);
    const int slot = (int) ((((long long) r) % 32 + 32) % 32);

    if (snareRisk && ! (dist < 0.36 && groove[(size_t) slot] > 0.6f && strength >= 1.0f))
        return false;   // snare-like: only on a slot where real kicks keep landing
    float need;
    if (dist < 0.36) need = groove[(size_t) slot] > 0.6f ? 0.95f : 1.0f;  // on the grid (a touch easier if this slot keeps hitting)
    else             need = groove[(size_t) slot] > 0.6f ? 1.2f : 1.45f; // off the grid: has to be obvious
    if (strength < need) return false;

    // learn: how the beat's drums sit against the host grid, and which slots form the groove
    if (strength > 1.2f && dist < 0.45)
        gridOffset = juce::jlimit (-0.45, 0.45, gridOffset + 0.2 * (pos16 - r));
    if (! snareRisk)   // only confident hits teach the groove
    {
        for (auto& g : groove) g *= 0.985f;
        groove[(size_t) slot] += 0.35f * (1.0f - groove[(size_t) slot]);
    }
    return true;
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
    if (hitLog != nullptr) hitLog->push_back (samplesDone + curI);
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
                           const std::vector<std::pair<int, int>>* triggers, const PlayInfo* play)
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
        curI = i;
        if (useSc)
        {
            const float x = scR != nullptr ? 0.5f * (scL[i] + scR[i]) : scL[i];
            scPk = jmax (scPk, std::fabs (x));
            if (const int t = det.tick (x, set.sens, set.target))
                if (acceptLive (det.lastStrength, det.lastSnareRisk && (t & KickHit) && ! (t & SubHit), play, i)) startHit (t);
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

    samplesDone += n;
    envLevel.store (envMax);
    detLevel.store (detMax);
    scPeak.store (scPk);
}

} // namespace dance
