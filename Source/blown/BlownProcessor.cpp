#include "BlownProcessor.h"
#include "BlownEditor.h"

using namespace blown;

juce::AudioProcessorValueTreeState::ParameterLayout BlownProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
    auto ms  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; });
    auto hz  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; });
    auto db  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; });
    auto skew = [] (float lo, float hi, float centre) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r; };

    Settings d;
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Distort", targetNames(), d.target));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "style", 1 }, "Style", styleNames(), d.style));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "drive", 1 }, "Drive", NormalisableRange<float> (0, 1), d.drive, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "crush", 1 }, "Crush", NormalisableRange<float> (0, 1), d.crush, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "bias", 1 }, "Sag", NormalisableRange<float> (0, 1), d.bias, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "tone", 1 }, "Tone", NormalisableRange<float> (0, 1), d.tone, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "subkeep", 1 }, "Sub Keep", NormalisableRange<float> (0, 1), d.subKeep, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 1), d.mix, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24, 12), d.outputDb, db));
    p.push_back (std::make_unique<AudioParameterBool>   (ParameterID { "autogain", 1 }, "Auto Gain", d.autoGain));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "xover", 1 }, "Band Top", skew (60.0f, 400.0f, 150.0f), d.xoverHz, hz));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "sens", 1 }, "Kick Sensitivity", NormalisableRange<float> (0, 1), d.sens, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "hold", 1 }, "Kick Length", skew (10.0f, 400.0f, 90.0f), d.holdMs, ms));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "sparekick", 1 }, "Spare Kick", NormalisableRange<float> (0, 1), d.spareKick, pct));
    p.push_back (std::make_unique<AudioParameterBool>   (ParameterID { "solo", 1 }, "Solo Target", false));
    return { p.begin(), p.end() };
}

BlownProcessor::BlownProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    status = "Put BLOWN OUT on your beat. Hit LISTEN and play it so it can find the 808 and kick, then pick what to distort and a preset.";
    startTimerHz (15);
}

bool BlownProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out;
}

void BlownProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    listening = false;
    engine.prepare (sampleRate, samplesPerBlock, juce::jmax (1, getMainBusNumOutputChannels()));
    setLatencySamples (engine.getLatencySamples());
    histChunk = juce::jmax (64, (int) (sampleRate * 0.015));
}

Settings BlownProcessor::readSettings() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    Settings s;
    s.target = (int) v ("target");  s.style = (int) v ("style");
    s.drive = v ("drive");          s.crush = v ("crush");        s.bias = v ("bias");
    s.tone = v ("tone");            s.subKeep = v ("subkeep");    s.mix = v ("mix");
    s.outputDb = v ("output");      s.autoGain = v ("autogain") > 0.5f;
    s.xoverHz = v ("xover");        s.sens = v ("sens");          s.holdMs = v ("hold");
    s.spareKick = v ("sparekick");  s.solo = v ("solo") > 0.5f;
    s.subHz = subHz.load();         s.kickHz = kickHz.load();
    return s;
}

void BlownProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, buffer.getNumSamples());

    auto main = getBusBuffer (buffer, false, 0);
    engine.setSettings (readSettings());
    engine.process (main);

    hT = juce::jmax (hT, engine.meterTarget.load());
    hA = juce::jmax (hA, engine.meterAmount.load());
    hK = juce::jmax (hK, engine.meterKick.load());
    histAccum += buffer.getNumSamples();
    if (histAccum >= histChunk)
    {
        const int w = histWrite.load();
        histTarget[(size_t) w].store (hT);
        histAmount[(size_t) w].store (hA);
        histKick[(size_t) w].store (hK);
        histWrite.store ((w + 1) % historySize);
        histAccum = 0; hT = hA = hK = 0;
    }
}

void BlownProcessor::setParam (const char* id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void BlownProcessor::setTarget (int t)
{
    setParam ("target", (float) t);
    if (t == (int) Target::Eight08)
    {
        setParam ("xover", xover808);
        setStatus ("808 mode: only the low end gets distorted. The rest of the beat stays clean. Turn up Spare Kick to keep the kick out of it.");
    }
    else if (t == (int) Target::Kick)
    {
        setParam ("xover", xoverKick);
        setStatus ("KICK mode: each kick gets a short burst of distortion. Kick Length sets how long, Sensitivity sets how many hits it catches.");
    }
    else
        setStatus ("FULL BEAT mode: the whole beat goes through the distortion. Sub Keep keeps the low end from turning to mush.");
}

void BlownProcessor::loadPreset (int index)
{
    const auto& P = presets();
    presetIndex = juce::jlimit (0, (int) P.size() - 1, index);
    const auto& p = P[(size_t) presetIndex];
    const float fit = beat.valid ? beat.driveFit : 1.0f;
    setParam ("style", (float) (int) p.style);
    setParam ("drive", juce::jlimit (0.0f, 1.0f, p.drive * fit));
    setParam ("crush", p.crush);
    setParam ("bias", p.bias);
    setParam ("tone", p.tone);
    setParam ("subkeep", p.subKeep);
    setParam ("mix", p.mix);
    apvts.state.setProperty ("preset", presetIndex, nullptr);

    juce::String s = juce::String (p.name) + ": " + p.blurb + " Best on: " + p.bestOn + ".";
    if (beat.valid && std::abs (fit - 1.0f) > 0.04f)
        s << (fit < 1.0f ? " Drive pulled back because your 808 is already dirty." : " Drive pushed a little because your 808 is clean.");
    setStatus (s);
}

bool BlownProcessor::isPick (int i) const
{
    if (! beat.valid) return false;
    for (int k : beat.picks) if (k == i) return true;
    return false;
}

void BlownProcessor::startListening()
{
    if (listening) { engine.cancelCapture(); listening = false; setStatus ("Stopped listening."); return; }
    engine.startCapture (8.0);
    listening = true;
    setStatus ("Listening... play the beat (a part with the 808 and drums). Takes 8 seconds of audio.");
}

void BlownProcessor::timerCallback()
{
    if (! listening) return;
    if (engine.captureDone())
    {
        listening = false;
        beat = analyzeBeat (engine.capturedAudio().data(), engine.capturedSamples(), engine.getSampleRate());
        engine.cancelCapture();
        if (! beat.valid)
        {
            setStatus (beat.summary.isNotEmpty() ? beat.summary : juce::String ("Couldn't read the beat. Try again on a fuller section."));
            return;
        }
        if (beat.hz808 > 0.0f)
        {
            xover808 = juce::jlimit (90.0f, 220.0f, beat.hz808 * 2.6f);
            subHz.store (juce::jlimit (45.0f, 110.0f, beat.hz808 * 1.4f));
        }
        if (beat.kickHz > 0.0f)
        {
            kickHz.store (juce::jlimit (100.0f, 250.0f, beat.kickHz * 2.0f));
            xoverKick = juce::jlimit (150.0f, 300.0f, beat.kickHz * 3.0f);
        }
        auto& st = apvts.state;
        st.setProperty ("readValid", true, nullptr);
        st.setProperty ("has808", beat.has808, nullptr);
        st.setProperty ("hz808", beat.hz808, nullptr);
        st.setProperty ("kickHz", beat.kickHz, nullptr);
        st.setProperty ("bpm", beat.bpm, nullptr);
        st.setProperty ("dirt", beat.dirt, nullptr);
        st.setProperty ("dark", beat.darkness, nullptr);
        st.setProperty ("fit", beat.driveFit, nullptr);
        st.setProperty ("picks", juce::String (beat.picks[0]) + "," + juce::String (beat.picks[1]) + "," + juce::String (beat.picks[2]), nullptr);
        st.setProperty ("summary", beat.summary, nullptr);

        // re-apply the band for the current target with what we learned
        const int t = getTarget();
        if (t == (int) Target::Eight08) setParam ("xover", xover808);
        else if (t == (int) Target::Kick) setParam ("xover", xoverKick);

        juce::String s = "Got it: " + beat.summary + ". Starred presets fit this beat.";
        if (! beat.has808 && t == (int) Target::Eight08) s << " Try KICK or FULL BEAT.";
        setStatus (s);
    }
    else
        sendChangeMessage(); // progress
}

void BlownProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    apvts.state.setProperty ("preset", presetIndex, nullptr);
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void BlownProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    auto& st = apvts.state;
    presetIndex = st.getProperty ("preset", 0);
    if ((bool) st.getProperty ("readValid", false))
    {
        beat.valid = true;
        beat.has808 = st.getProperty ("has808", false);
        beat.hz808 = (float) (double) st.getProperty ("hz808", 0.0);
        beat.kickHz = (float) (double) st.getProperty ("kickHz", 0.0);
        beat.bpm = (float) (double) st.getProperty ("bpm", 0.0);
        beat.dirt = (float) (double) st.getProperty ("dirt", 0.0);
        beat.darkness = (float) (double) st.getProperty ("dark", 0.5);
        beat.driveFit = (float) (double) st.getProperty ("fit", 1.0);
        beat.summary = st.getProperty ("summary").toString();
        auto picks = juce::StringArray::fromTokens (st.getProperty ("picks").toString(), ",", "");
        for (int i = 0; i < 3 && i < picks.size(); ++i) beat.picks[i] = picks[i].getIntValue();
        if (beat.hz808 > 0) { xover808 = juce::jlimit (90.0f, 220.0f, beat.hz808 * 2.6f); subHz.store (juce::jlimit (45.0f, 110.0f, beat.hz808 * 1.4f)); }
        if (beat.kickHz > 0) { kickHz.store (juce::jlimit (100.0f, 250.0f, beat.kickHz * 2.0f)); xoverKick = juce::jlimit (150.0f, 300.0f, beat.kickHz * 3.0f); }
        status = "Beat read: " + beat.summary;
    }
    sendChangeMessage();
}

juce::AudioProcessorEditor* BlownProcessor::createEditor() { return new BlownEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BlownProcessor(); }
