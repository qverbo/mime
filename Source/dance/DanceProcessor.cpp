#include "DanceProcessor.h"
#include "DanceEditor.h"

using namespace dance;

static juce::StringArray targetNames() { return { "Kick", "808", "Both" }; }

juce::AudioProcessorValueTreeState::ParameterLayout DanceProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
    auto ms  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; });
    auto db  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });
    auto skew = [] (float lo, float hi, float centre) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r; };

    DanceSettings d;
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "source", 1 }, "Beat Source", StringArray { "Sidechain", "Upload" }, d.source));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "React To", targetNames(), d.target));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "sens", 1 }, "Sensitivity", NormalisableRange<float> (0, 1), d.sens, pct));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "every", 1 }, "Hits", StringArray { "Every hit", "Every 2nd", "Every 4th" }, d.every));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "duck", 1 }, "Duck", NormalisableRange<float> (0, 30), d.duckDb, db));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "crush", 1 }, "Crush", NormalisableRange<float> (0, 1), d.crush, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "drive", 1 }, "Drive", NormalisableRange<float> (0, 1), d.drive, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "filter", 1 }, "Filter Dip", NormalisableRange<float> (0, 1), d.filter, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "chop", 1 }, "Chop", NormalisableRange<float> (0, 1), d.chop, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "warp", 1 }, "Warp", NormalisableRange<float> (0, 1), d.warp, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "attack", 1 }, "Attack", skew (0.2f, 50.0f, 5.0f), d.attackMs, ms));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "hold", 1 }, "Hold", skew (0.0f, 300.0f, 50.0f), d.holdMs, ms));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "release", 1 }, "Release", skew (20.0f, 1500.0f, 250.0f), d.releaseMs, ms));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "curve", 1 }, "Curve", NormalisableRange<float> (0, 1), d.curve, pct));
    p.push_back (std::make_unique<AudioParameterBool>   (ParameterID { "ride", 1 }, "808 Ride", d.ride808));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 1), d.mix, pct));
    p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24, 12), d.outputDb, db));
    return { p.begin(), p.end() };
}

DanceProcessor::DanceProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    triggers.reserve (64);
    seed = juce::Random::getSystemRandom().nextInt64();
    bank = generateBank (seed, 140.0, (int) Target::Both);
    status = "Send your beat to the sidechain (or hit UPLOAD BEAT), then pick a preset. Hit TAP to test without a beat.";
    startTimerHz (20);
}

DanceProcessor::~DanceProcessor()
{
    stopTimer();
    loader.stopThread (4000);
}

bool DanceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != out) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! (sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo())) return false;
    }
    return true;
}

void DanceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    engine.prepare (sampleRate, samplesPerBlock, juce::jmax (1, getMainBusNumOutputChannels()));
    setLatencySamples (engine.latencySamples());
    histChunk = juce::jmax (64, (int) (sampleRate * 0.01));
    lastStep = -1;
}

DanceSettings DanceProcessor::readSettings() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    DanceSettings s;
    s.source = (int) v ("source");  s.target = (int) v ("target");  s.sens = v ("sens");
    s.every = (int) v ("every");    s.duckDb = v ("duck");          s.crush = v ("crush");
    s.drive = v ("drive");          s.filter = v ("filter");        s.chop = v ("chop");
    s.warp = v ("warp");            s.attackMs = v ("attack");      s.holdMs = v ("hold");
    s.releaseMs = v ("release");    s.curve = v ("curve");          s.ride808 = v ("ride") > 0.5f;
    s.mix = v ("mix");              s.outputDb = v ("output");
    return s;
}

void DanceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const auto set = readSettings();

    const float* scL = nullptr; const float* scR = nullptr; int scN = 0;
    if (getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
        {
            auto sc = getBusBuffer (buffer, true, 1);
            scL = sc.getReadPointer (0);
            scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : nullptr;
            scN = sc.getNumSamples();
        }

    // ---- uploaded beat: fire the detected drum pattern against the song position
    triggers.clear();
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm(); bpm && *bpm > 20.0) hostBpm.store (*bpm);
            auto ppq = pos->getPpqPosition();
            playing = pos->getIsPlaying() && ppq.hasValue();
            if (playing && set.source == (int) Source::Upload)
            {
                const double beatsPerSample = hostBpm.load() / 60.0 / sr;
                for (int i = 0; i < n; ++i)
                {
                    const auto step = (juce::int64) std::floor ((*ppq + i * beatsPerSample) * 4.0 + 1.0e-6);
                    if (step == lastStep) continue;
                    const bool jumped = lastStep >= 0 && (step < lastStep || step > lastStep + 2);
                    lastStep = step;
                    const auto idx = (int) (((step % 32) + 32) % 32);
                    curStep.store (idx);
                    if (jumped && i > 0) continue;
                    const uint8_t m = pattern[(size_t) idx].load();
                    if (m == 0) continue;
                    int type = (m & 1) ? KickHit : SubHit;
                    if (set.target == (int) Target::Eight08 && (m & 2)) type = SubHit;
                    triggers.push_back ({ i, type });
                }
            }
        }
    if (! playing) { lastStep = -1; curStep.store (-1); }

    auto main = getBusBuffer (buffer, false, 0);
    engine.setSettings (set);
    engine.process (main, scL, scR, scN, &triggers);

    histEnvMax = juce::jmax (histEnvMax, engine.envLevel.load());
    histDetMax = juce::jmax (histDetMax, engine.detLevel.load());
    histAccum += n;
    if (histAccum >= histChunk)
    {
        const int w = histWrite.load();
        histEnv[(size_t) w].store (histEnvMax);
        histDet[(size_t) w].store (histDetMax);
        histWrite.store ((w + 1) % historySize);
        histAccum = 0; histEnvMax = 0; histDetMax = 0;
    }
}

// ------------------------------------------------------------------ presets
void DanceProcessor::regenerate()
{
    seed = juce::Random::getSystemRandom().nextInt64();
    bank = generateBank (seed, hostBpm.load(), (int) apvts.getRawParameterValue ("target")->load());
    selected = -1;
    setStatus ("Fresh batch of six, timed to " + juce::String (juce::roundToInt (hostBpm.load())) + " BPM. Click one to try it.");
}

void DanceProcessor::applyPreset (int index)
{
    if (index < 0 || index >= (int) bank.size()) return;
    const auto& pr = bank[(size_t) index];
    auto set = [this] (const char* id, float v)
    {
        if (auto* p = apvts.getParameter (id))
        { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); }
    };
    const auto& s = pr.s;
    set ("target", (float) s.target); set ("every", (float) s.every);
    set ("duck", s.duckDb);  set ("crush", s.crush);   set ("drive", s.drive);
    set ("filter", s.filter); set ("chop", s.chop);    set ("warp", s.warp);
    set ("attack", s.attackMs); set ("hold", s.holdMs); set ("release", s.releaseMs);
    set ("curve", s.curve);  set ("ride", s.ride808 ? 1.0f : 0.0f);
    selected = index;
    setStatus (pr.name + "  -  " + pr.desc);
}

// ------------------------------------------------------------------ upload
void DanceProcessor::loadBeat (const juce::File& f, bool switchToUpload)
{
    if (! f.existsAsFile()) { setStatus ("Couldn't find that file."); return; }
    loader.stopThread (4000);
    loader.file = f;
    loader.sens = apvts.getRawParameterValue ("sens")->load();
    beatFile = f;
    loadDone.store (false);
    loader.startThread();
    if (auto* p = apvts.getParameter ("source"); p != nullptr && switchToUpload)
    { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) Source::Upload)); p->endChangeGesture(); }
    setStatus ("Listening to " + f.getFileName() + "...");
}

void DanceProcessor::clearBeat()
{
    loader.stopThread (4000);
    beatFile = juce::File();
    { const juce::ScopedLock sl (onsetLock); onsets.clear(); }
    for (auto& s : pattern) s.store (0);
    foldedBpm = 0.0;
    setStatus ("Beat cleared.");
}

void DanceProcessor::Loader::run()
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
    std::vector<Onset> found;
    double secs = 0.0;
    juce::String err;
    if (rd == nullptr || rd->sampleRate <= 0.0 || rd->lengthInSamples <= 0)
        err = "Couldn't read that file. Try a WAV, AIFF, FLAC or MP3.";
    else
    {
        const double rate = rd->sampleRate;
        const juce::int64 len = juce::jmin<juce::int64> (rd->lengthInSamples, (juce::int64) (rate * 600.0));
        secs = (double) len / rate;
        Detector kickDet, subDet;
        kickDet.prepare (rate); subDet.prepare (rate);
        const int chunk = 65536;
        juce::AudioBuffer<float> buf (2, chunk);
        for (juce::int64 pos = 0; pos < len && ! threadShouldExit(); pos += chunk)
        {
            const int num = (int) juce::jmin<juce::int64> (chunk, len - pos);
            buf.clear();
            rd->read (&buf, 0, num, pos, true, true);
            const float* l = buf.getReadPointer (0);
            const float* r = buf.getReadPointer (1);
            for (int i = 0; i < num; ++i)
            {
                const float x = rd->numChannels > 1 ? 0.5f * (l[i] + r[i]) : l[i];
                // report the drum's real start, not when the detector decided (so it snaps to the right 16th)
                const double t = juce::jmax (0.0, (double) (pos + i - kickDet.typicalDelay()) / rate);
                if (kickDet.tick (x, sens, (int) Target::Kick)) found.push_back ({ t, KickHit });
                if (subDet.tick (x, sens, (int) Target::Eight08)) found.push_back ({ t, SubHit });
            }
        }
        if (! threadShouldExit() && found.empty())
            err = "No kicks or 808s found in that file. Try raising Sensitivity and loading it again.";
    }
    if (threadShouldExit()) return;
    {
        const juce::ScopedLock sl (owner.onsetLock);
        owner.pendingOnsets = std::move (found);
        owner.pendingSeconds = secs;
        owner.loadError = err;
    }
    owner.loadDone.store (true);
}

void DanceProcessor::foldPattern()
{
    const double bpm = hostBpm.load();
    const double six = 60.0 / bpm / 4.0;
    std::array<int, 32> kick {}, sub {};
    {
        const juce::ScopedLock sl (onsetLock);
        for (const auto& o : onsets)
        {
            const auto step = (juce::int64) std::floor (o.t / six + 0.5);
            const auto idx = (size_t) (step % 32);
            (o.type == KickHit ? kick : sub)[idx]++;
        }
    }
    const int pairs = juce::jmax (1, (int) std::ceil (beatSeconds / (32.0 * six)));
    const int need = juce::jmax (1, (int) std::round (0.3 * pairs));   // a step counts if it hits in 30% of the 2-bar loops
    int nk = 0, ns = 0;
    for (size_t i = 0; i < 32; ++i)
    {
        const uint8_t m = (uint8_t) ((kick[i] >= need ? 1 : 0) | (sub[i] >= need ? 2 : 0));
        pattern[i].store (m);
        nk += (m & 1); ns += (m & 2) ? 1 : 0;
    }
    foldedBpm = bpm;
    setStatus (beatFile.getFileName() + ": found " + juce::String (nk) + " kick and " + juce::String (ns) + " 808 steps per 2 bars at "
               + juce::String (juce::roundToInt (bpm)) + " BPM. Line the beat up with bar 1 of your song and press play.");
}

void DanceProcessor::timerCallback()
{
    if (loadDone.exchange (false))
    {
        juce::String err;
        {
            const juce::ScopedLock sl (onsetLock);
            onsets = pendingOnsets;
            beatSeconds = pendingSeconds;
            err = loadError;
        }
        if (err.isNotEmpty()) { setStatus (err); return; }
        foldPattern();
    }
    // project tempo changed: re-fold the uploaded beat
    if (beatFile.existsAsFile() && foldedBpm > 0.0 && std::abs (hostBpm.load() - foldedBpm) > 0.5)
        foldPattern();
}

// ------------------------------------------------------------------ state
void DanceProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("seed", juce::String (seed), nullptr);
    state.setProperty ("selected", selected, nullptr);
    state.setProperty ("beat", beatFile.getFullPathName(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void DanceProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("seed"))
            {
                seed = tree.getProperty ("seed").toString().getLargeIntValue();
                bank = generateBank (seed, hostBpm.load(), (int) apvts.getRawParameterValue ("target")->load());
                selected = juce::jlimit (-1, 5, (int) tree.getProperty ("selected", -1));
            }
            const juce::String path = tree.getProperty ("beat").toString();
            if (path.isNotEmpty() && juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
                loadBeat (juce::File (path), false);
            sendChangeMessage();
        }
}

juce::AudioProcessorEditor* DanceProcessor::createEditor() { return new DanceEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DanceProcessor(); }
