#include "BlownEngine.h"

namespace blown
{

using namespace mime::dsp;

static inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

static inline float kneeClip (float u, float knee, float ceiling)
{
    const float a = std::fabs (u);
    const float t = knee * ceiling;
    if (a <= t) return u;
    const float r = ceiling - t;
    const float y = t + r * std::tanh ((a - t) / r);
    return u < 0 ? -y : y;
}

static constexpr double kMaxCaptureSeconds = 12.0;

void Engine::prepare (double sampleRate, int maxBlock, int numChannels)
{
    rate = sampleRate;
    numCh = juce::jlimit (1, 2, numChannels);
    os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numCh, 2,
            juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os->initProcessing ((size_t) maxBlock);
    osRate = (float) sampleRate * 4.0f;

    ctrl.assign ((size_t) maxBlock + 16, 0.0f);
    gateBuf.assign ((size_t) maxBlock + 16, 0.0f);

    // the detector reacts ~8 ms late, so the audio is delayed 10 ms to catch the kick's very first transient
    lookahead = juce::jmax (1, (int) std::round (0.010 * rate));
    for (auto& d : look) d.prepare (lookahead + 2);
    kLag = juce::jmax (1, (int) (0.015 * rate));
    kHist.prepare (kLag + 2);
    kSm1.set (40.0f, 0.707f, (float) rate);
    kSm2.set (40.0f, 0.707f, (float) rate);
    kPeakDecay = std::exp (-1.0f / (8.0f * (float) rate));

    for (auto& c : ch)
    {
        c.dc.prepare (osRate);
        c.spkHP.set (110.0f, 0.707f, osRate);
        c.spkLP.set (3800.0f, 0.9f, osRate);
    }
    lastXover = lastTone = lastSub = -1.0f;

    fullCoef = std::exp (-1.0f / (0.03f * osRate));
    ctrlCoef = std::exp (-1.0f / (0.0004f * osRate));
    inCoef   = std::exp (-1.0f / (0.6f * osRate));
    preCoef  = std::exp (-1.0f / (0.3f * osRate));
    agCoef   = std::exp (-1.0f / (0.1f * osRate));
    agSmooth = std::exp (-1.0f / (0.4f * osRate));

    // capture buffer is allocated here, never on the audio thread
    capState.store (0);
    capBuf.assign ((size_t) (kMaxCaptureSeconds * sampleRate) + 16, 0.0f);
    capLen = 0; capPos.store (0);

    reset();
}

void Engine::reset()
{
    for (auto& c : ch) c.reset();
    for (auto& d : look) d.reset();
    if (os) os->reset();
    kHP.reset(); kLP1.reset(); kLP2.reset(); kSm1.reset(); kSm2.reset(); kHist.reset();
    kPeak = 1e-4f; since = 1e9f; armed = true; stage = 0; gate = 0; holdLeft = 0;
    fullW = set.target == (int) Target::Full ? 1.0f : 0.0f;
    ctrlZ = 0; inPow = 0.01f; preGain = 1.0f; dryPow = wetPow = 1e-6f; agGain = 1.0f;
}

int Engine::getLatencySamples() const
{
    return lookahead + (os ? (int) std::round (os->getLatencyInSamples()) : 0);
}

void Engine::startCapture (double seconds)
{
    capState.store (0);
    capLen = juce::jlimit (1, (int) capBuf.size(), (int) (seconds * rate));
    capPos.store (0);
    capState.store (1);
}

// ------------------------------------------------------------------ detection (base rate)

void Engine::detect (const float* const* in, int chans, int n)
{
    // the kick "punch" band: above most 808 sub energy, below the snare
    kHP.set (set.kickHz * 0.65f, 0.707f, (float) rate);
    kLP1.set (set.kickHz * 1.6f, 0.707f, (float) rate);
    kLP2.set (set.kickHz * 1.6f, 0.707f, (float) rate);

    const float onsetThr = 1.5f + (1.0f - set.sens) * 1.5f;
    const float loudGate = 0.8f - 0.5f * set.sens;
    const float refractory = 0.08f * (float) rate;
    const float attackInc = 1.0f / juce::jmax (1.0f, 0.0008f * (float) rate);
    const float holdSamples = set.holdMs * 0.001f * (float) rate;
    const float relCoef = std::exp (-1.0f / (0.012f * (float) rate));

    const bool capOn = capState.load() == 1;
    float blockPeak = 0.0f;
    float maxGate = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        float mono = 0.0f;
        for (int c = 0; c < chans; ++c) mono += in[c][i];
        mono /= (float) chans;
        blockPeak = juce::jmax (blockPeak, std::fabs (mono));

        kHP.tick (mono); kLP1.tick (kHP.high); kLP2.tick (kLP1.low);
        const float kb = kLP2.low;
        kSm1.tick (kb * kb); kSm2.tick (kSm1.low);
        const float k = std::sqrt (juce::jmax (0.0f, kSm2.low));
        const float before = kHist.read (kLag - 1);
        kHist.push (k);
        kPeak = juce::jmax (k, kPeak * kPeakDecay);
        const float rise = k / (before + 0.02f * kPeak + 1e-6f);
        const bool loud = kPeak > 0.002f && k > loudGate * kPeak;

        since += 1.0f;
        if (armed && loud && rise > onsetThr && since > refractory)
        {
            armed = false; since = 0.0f; stage = 1;
            kickCount.fetch_add (1);
        }
        else if (! armed && rise < 1.1f) armed = true;

        switch (stage)
        {
            case 1: gate += attackInc; if (gate >= 1.0f) { gate = 1.0f; stage = 2; holdLeft = holdSamples; } break;
            case 2: if ((holdLeft -= 1.0f) <= 0.0f) stage = 3; break;
            case 3: gate *= relCoef; if (gate < 0.001f) { gate = 0.0f; stage = 0; } break;
            default: break;
        }
        gateBuf[(size_t) i] = gate;
        maxGate = juce::jmax (maxGate, gate);

        float c = 1.0f;
        if (set.target == (int) Target::Kick) c = gate;
        else c = 1.0f - set.spareKick * gate;
        ctrl[(size_t) i] = c;
    }

    // capture the beat (skip silence so pressing LISTEN before play still works)
    if (capOn && blockPeak > 0.001f)
    {
        int pos = capPos.load();
        const int room = capLen - pos;
        const int take = juce::jmin (room, n);
        for (int i = 0; i < take; ++i)
        {
            float mono = 0.0f;
            for (int c = 0; c < chans; ++c) mono += in[c][i];
            capBuf[(size_t) (pos + i)] = mono / (float) chans;
        }
        pos += take;
        capPos.store (pos);
        if (pos >= capLen) capState.store (2);
    }

    meterKick.store (maxGate);
}

// ------------------------------------------------------------------ waveshapers

float Engine::shape (int style, float x, float d) const
{
    switch ((Style) style)
    {
        case Style::Tube:
        {
            const float g = dbToGain (d * 30.0f);
            return std::tanh (g * x) / std::pow (g, 0.5f);
        }
        case Style::Tape:
        {
            const float g = dbToGain (d * 24.0f);
            return std::atan (g * x * 1.2f) * 0.8f / std::pow (g, 0.5f);
        }
        case Style::Clip:
        {
            const float g = dbToGain (d * 36.0f), u = g * x;
            return (u >= 0 ? kneeClip (u, 0.8f, 0.8f) : kneeClip (u, 0.9f, 1.0f)) / std::pow (g, 0.45f);
        }
        case Style::Fuzz:
        {
            const float g = dbToGain (d * 34.0f), a = std::tanh (g * x);
            return (0.7f * a + 0.45f * std::fabs (a)) / std::pow (g, 0.5f);
        }
        case Style::Fold:
        {
            const float g = 1.0f + d * 7.0f;
            return std::sin (g * x * 1.5707963f) / (1.5707963f * std::pow (g, 0.35f));
        }
        case Style::Rectify:
        {
            const float g = dbToGain (d * 28.0f), a = std::tanh (g * x);
            return (0.45f * a + 0.95f * std::fabs (a)) / std::pow (g, 0.45f);
        }
        case Style::Speaker:
        {
            const float g = dbToGain (4.0f + d * 34.0f), u = g * x;
            return (u >= 0 ? kneeClip (u, 0.5f, 0.6f) : kneeClip (u, 0.7f, 0.9f)) / std::pow (g, 0.4f);
        }
        case Style::Destroy:
        {
            const float g = dbToGain (d * 40.0f);
            const float y = kneeClip (g * x, 0.4f, 1.0f);
            return kneeClip (std::sin (y * 2.6f) * 1.4f, 0.6f, 0.9f) / std::pow (g, 0.3f);
        }
        case Style::NumStyles:
        default: break;
    }
    return x;
}

// ------------------------------------------------------------------ process

void Engine::process (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    const int chans = juce::jmin (numCh, buffer.getNumChannels());
    if (n == 0 || chans == 0 || os == nullptr) return;
    if ((int) ctrl.size() < n) { ctrl.resize ((size_t) n); gateBuf.resize ((size_t) n); }

    detect (buffer.getArrayOfReadPointers(), chans, n);

    // lookahead delay
    for (int c = 0; c < chans; ++c)
    {
        auto* d = buffer.getWritePointer (c);
        auto& dl = look[(size_t) c];
        for (int i = 0; i < n; ++i) { dl.push (d[i]); d[i] = dl.read (lookahead); }
    }

    // filter coefficients only when knobs move
    const float toneHz = 350.0f * std::pow (20000.0f / 350.0f, set.tone);
    for (auto& c : ch)
    {
        if (std::abs (set.xoverHz - lastXover) > 1e-3f) c.xo.set (set.xoverHz, osRate);
        if (std::abs (set.tone - lastTone) > 1e-5f) c.toneLP.set (toneHz, 0.6f, osRate);
        if (std::abs (set.subHz - lastSub) > 1e-3f) { c.subWet.set (set.subHz, 0.707f, osRate); c.subDry.set (set.subHz, 0.707f, osRate); }
    }
    lastXover = set.xoverHz; lastTone = set.tone; lastSub = set.subHz;

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) chans, (size_t) n);
    auto up = os->processSamplesUp (block);
    const int un = (int) up.getNumSamples();
    float* data[2] = { up.getChannelPointer (0), chans > 1 ? up.getChannelPointer (1) : nullptr };

    const float fullTarget = set.target == (int) Target::Full ? 1.0f : 0.0f;
    const float biasAmt = set.bias * 0.35f;
    const bool crushOn = set.crush > 0.001f || set.style == (int) Style::Destroy;
    const float crushAmt = set.style == (int) Style::Destroy ? juce::jmax (0.3f, set.crush) : set.crush;
    const float step = 2.0f / std::pow (2.0f, 16.0f - 13.0f * crushAmt);
    const int holdLen = 1 + (int) (crushAmt * crushAmt * 40.0f * osRate / 176400.0f);
    const float outG = dbToGain (set.outputDb);
    const float biasDC = shape (set.style, biasAmt, set.drive); // static offset of the shaper, removed before the DC blocker

    float maxT = 0.0f, maxAmt = 0.0f;

    for (int i = 0; i < un; ++i)
    {
        fullW = fullTarget + fullCoef * (fullW - fullTarget);
        const float cTarget = ctrl[(size_t) juce::jmin (n - 1, i >> 2)];
        ctrlZ = cTarget + ctrlCoef * (ctrlZ - cTarget);
        const float m = set.mix * ctrlZ;

        float tgt[2] {}, rest[2] {};
        float mono = 0.0f;
        for (int c = 0; c < chans; ++c)
        {
            auto& s = ch[(size_t) c];
            s.xo.tick (data[c][i]);
            tgt[c]  = s.xo.low + fullW * s.xo.high;
            rest[c] = (1.0f - fullW) * s.xo.high;
            mono += tgt[c];
        }
        mono /= (float) chans;

        // ride the level so presets hit the same whether the 808 is quiet or slammed
        inPow = mono * mono + inCoef * (inPow - mono * mono);
        if (inPow > 4.0e-6f)
        {
            const float want = juce::jlimit (0.25f, 10.0f, 0.15f / std::sqrt (inPow));
            preGain = want + preCoef * (preGain - want);
        }
        maxT = juce::jmax (maxT, std::fabs (mono));

        float wet[2] {};
        for (int c = 0; c < chans; ++c)
        {
            auto& s = ch[(size_t) c];
            float y = (shape (set.style, tgt[c] * preGain + biasAmt, set.drive) - biasDC) / preGain;
            y = s.dc.tick (y);

            if (crushOn)
            {
                if (--s.holdCount <= 0) { s.holdCount = holdLen; s.held = std::round (y * preGain / step) * step / preGain; }
                y = s.held;
            }
            if (set.style == (int) Style::Speaker)
            {
                s.spkHP.tick (y); s.spkLP.tick (s.spkHP.high);
                y = s.spkLP.low * 1.8f;
            }

            s.toneLP.tick (y);
            y = s.toneLP.low;

            // swap the distorted sub for the clean one so the low end stays solid
            s.subWet.tick (y); s.subDry.tick (tgt[c]);
            y = y + set.subKeep * (s.subDry.low - s.subWet.low);
            wet[c] = y;
        }

        // auto gain: match wet loudness to the dry part it replaces (learned while distortion is active)
        if (ctrlZ > 0.3f)
        {
            float dp = 0, wp = 0;
            for (int c = 0; c < chans; ++c) { dp += tgt[c] * tgt[c]; wp += wet[c] * wet[c]; }
            dryPow = dp + agCoef * (dryPow - dp);
            wetPow = wp + agCoef * (wetPow - wp);
            if (dryPow > 1e-9f)
            {
                const float want = juce::jlimit (0.1f, 4.0f, std::sqrt (dryPow / (wetPow + 1e-12f)));
                agGain = want + agSmooth * (agGain - want);
            }
        }
        const float ag = set.autoGain ? agGain : 1.0f;
        maxAmt = juce::jmax (maxAmt, m);

        for (int c = 0; c < chans; ++c)
        {
            const float part = tgt[c] * (1.0f - m) + wet[c] * m * ag;
            const float y = ((set.solo ? 0.0f : rest[c]) + part) * outG;
            data[c][i] = std::isfinite (y) ? y : 0.0f;
        }
    }

    os->processSamplesDown (block);

    meterTarget.store (maxT);
    meterAmount.store (maxAmt);
}

} // namespace blown
