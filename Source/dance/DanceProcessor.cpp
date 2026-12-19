#include "DanceProcessor.h"
#include "DanceEditor.h"

using namespace dance;
using dance::KickHit;
using dance::SubHit;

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
    p.push_back (std::make_unique<AudioParameterInt>    (ParameterID { "beatbar", 1 }, "Beat Starts At Bar", 1, 512, 1));
    return { p.begin(), p.end() };
}

DanceProcessor::DanceProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    triggers.reserve (256);
    seed = juce::Random::getSystemRandom().nextInt64();
    bank = generateBank (seed, 140.0, (int) Target::Both);
    status = "Send your beat to the sidechain (or hit UPLOAD BEAT), then pick a preset. Hit TAP to test without a beat.";
    startTimerHz (20);
}

DanceProcessor::~DanceProcessor()
{
    stopTimer();
    cancelLoad.store (true);
    loader.stopThread (6000);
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

    // ---- where are we in the song?
    dance::DanceEngine::PlayInfo play;
    double bpm = 0.0, ppq = 0.0;
    bool playing = false, havePos = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm(); b.hasValue() && *b > 20.0) { bpm = *b; hostBpm.store (bpm); }
            playing = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition(); p.hasValue()) { ppq = *p; havePos = true; }
            else if (auto ts = pos->getTimeInSeconds(); ts.hasValue() && bpm > 0.0) { ppq = *ts * bpm / 60.0; havePos = true; }
        }
    if (playing && havePos && bpm > 0.0)
    {
        play.valid = true;
        play.ppq = ppq;
        play.beatsPerSample = bpm / 60.0 / sr;
    }

    // ---- uploaded beat: fire the hits that fall inside this block
    triggers.clear();
    if (set.source == (int) dance::Source::Upload && play.valid)
    {
        const double barOffsetBeats = 4.0 * (double) (juce::jmax (1, (int) apvts.getRawParameterValue ("beatbar")->load()) - 1);
        const double t0 = (ppq - barOffsetBeats) * 60.0 / bpm;   // seconds into the beat file at this block's start
        const double t1 = t0 + n / sr;
        playInBeat.store (t0);
        const juce::SpinLock::ScopedTryLockType lock (hitLock);
        if (lock.isLocked() && ! audioHits.empty())
        {
            auto it = std::lower_bound (audioHits.begin(), audioHits.end(), t0, [] (const Hit& h, double t) { return h.t < t; });
            for (; it != audioHits.end() && it->t < t1; ++it)
            {
                const int off = juce::jlimit (0, n - 1, (int) ((it->t - t0) * sr));
                triggers.push_back ({ off, it->type });
            }
        }
    }
    else playInBeat.store (-1.0);

    auto main = getBusBuffer (buffer, false, 0);
    engine.setSettings (set);
    engine.process (main, scL, scR, scN, &triggers, &play);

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
    cancelLoad.store (true);
    loader.stopThread (6000);
    cancelLoad.store (false);
    if (f != beatFile) { addedHits.clear(); removedHits.clear(); }
    beatFile = f;
    loader.file = f;
    loadDone.store (false);
    loader.startThread();
    if (auto* p = apvts.getParameter ("source"); p != nullptr && switchToUpload)
    { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) Source::Upload)); p->endChangeGesture(); }
    setStatus ("Listening to all of " + f.getFileName() + "...");
}

void DanceProcessor::clearBeat()
{
    cancelLoad.store (true);
    loader.stopThread (6000);
    cancelLoad.store (false);
    beatFile = juce::File();
    analysis = {};
    addedHits.clear(); removedHits.clear();
    rebuildHits();
    setStatus ("Beat cleared.");
}

void DanceProcessor::Loader::run()
{
    BeatAnalysis result;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
    if (rd == nullptr || rd->sampleRate <= 0.0 || rd->lengthInSamples <= 0)
        result.error = "Couldn't read that file. Try a WAV, AIFF, FLAC or MP3.";
    else
    {
        const double rate = rd->sampleRate;
        const int skip = mp3StartDelay (file);   // MP3 encoder delay: line hits up with what FL plays
        const juce::int64 len = juce::jmin<juce::int64> (rd->lengthInSamples, (juce::int64) (rate * 720.0));
        std::vector<float> mono ((size_t) juce::jmax<juce::int64> (0, len - skip));
        const int chunk = 65536;
        juce::AudioBuffer<float> buf (2, chunk);
        for (juce::int64 pos = skip; pos < len && ! threadShouldExit(); pos += chunk)
        {
            const int num = (int) juce::jmin<juce::int64> (chunk, len - pos);
            buf.clear();
            rd->read (&buf, 0, num, pos, true, true);
            const float* l = buf.getReadPointer (0);
            const float* r = buf.getReadPointer (1);
            const bool stereo = rd->numChannels > 1;
            for (int i = 0; i < num; ++i)
                mono[(size_t) (pos - skip + i)] = stereo ? 0.5f * (l[i] + r[i]) : l[i];
        }
        if (threadShouldExit()) return;
        result = analyseBeat (mono, rate, &owner.cancelLoad);
    }
    if (threadShouldExit() || owner.cancelLoad.load()) return;
    {
        const juce::ScopedLock sl (owner.resultLock);
        owner.pendingResult = std::move (result);
    }
    owner.loadDone.store (true);
}

void DanceProcessor::rebuildHits()
{
    const float sens = apvts.getRawParameterValue ("sens")->load();
    std::vector<Hit> hits;
    for (const auto& c : analysis.select (sens))
    {
        bool removed = false;
        for (double r : removedHits) if (std::abs (r - c.t) < 0.04) { removed = true; break; }
        if (! removed) hits.push_back ({ c.t, c.type, false });
    }
    for (double a : addedHits)
    {
        bool dup = false;
        for (auto& h : hits) if (std::abs (h.t - a) < 0.03) { dup = true; break; }
        if (! dup) hits.push_back ({ a, KickHit, true });
    }
    std::sort (hits.begin(), hits.end(), [] (const Hit& x, const Hit& y) { return x.t < y.t; });
    uiHits = hits;
    {
        const juce::SpinLock::ScopedLockType l (hitLock);
        audioHits.swap (hits);   // the old vector is freed below, outside the lock
    }
    lastSens = sens;
    sendChangeMessage();
}

double DanceProcessor::gridSecondsFor (double t) const
{
    if (analysis.bpm <= 0.0) return t;
    const double six = 60.0 / analysis.bpm / 4.0;
    return analysis.gridPhase + std::round ((t - analysis.gridPhase) / six) * six;
}

void DanceProcessor::toggleHitAt (double t, double tolerance)
{
    int best = -1; double bd = tolerance;
    for (size_t i = 0; i < uiHits.size(); ++i)
        if (std::abs (uiHits[i].t - t) < bd) { bd = std::abs (uiHits[i].t - t); best = (int) i; }
    if (best >= 0)
    {
        const auto h = uiHits[(size_t) best];
        if (h.manual)
            addedHits.erase (std::remove_if (addedHits.begin(), addedHits.end(), [&] (double a) { return std::abs (a - h.t) < 0.03; }), addedHits.end());
        else
            removedHits.push_back (h.t);
    }
    else
    {
        const double g = juce::jlimit (0.0, juce::jmax (0.0, analysis.seconds), gridSecondsFor (t));
        removedHits.erase (std::remove_if (removedHits.begin(), removedHits.end(), [&] (double r) { return std::abs (r - g) < 0.04; }), removedHits.end());
        addedHits.push_back (g);
    }
    rebuildHits();
}

void DanceProcessor::resetEdits()
{
    addedHits.clear(); removedHits.clear();
    rebuildHits();
    setStatus ("Edits cleared: back to the detected hits.");
}

void DanceProcessor::timerCallback()
{
    if (loadDone.exchange (false))
    {
        {
            const juce::ScopedLock sl (resultLock);
            analysis = std::move (pendingResult);
            pendingResult = {};
        }
        if (analysis.error.isNotEmpty()) { const auto e = analysis.error; analysis = {}; rebuildHits(); setStatus (e); return; }
        rebuildHits();
        int k = 0, e8 = 0;
        for (auto& h : uiHits) { if (h.type & KickHit) ++k; else if (h.type & SubHit) ++e8; }
        setStatus ("Found " + juce::String (k) + " kicks and " + juce::String (e8) + " 808s across the whole beat ("
                   + juce::String (analysis.bpm, 1) + " BPM). Press play in FL: the dips follow your song position.");
        lastWarnBpm = 0.0;
    }
    if (std::abs (apvts.getRawParameterValue ("sens")->load() - lastSens) > 1.0e-4f && analysis.seconds > 0.0)
        rebuildHits();

    // the uploaded beat has to play at the project tempo for the dips to line up
    const double host = hostBpm.load();
    if (analysis.bpm > 0.0 && host > 0.0 && std::abs (host - lastWarnBpm) > 0.05
        && (int) apvts.getRawParameterValue ("source")->load() == (int) Source::Upload)
    {
        lastWarnBpm = host;
        const double r = host / analysis.bpm;
        const bool match = std::abs (r - 1.0) < 0.015 || std::abs (r - 2.0) < 0.03 || std::abs (r - 0.5) < 0.008;
        if (! match)
            setStatus ("Heads up: the beat is about " + juce::String (analysis.bpm, 1) + " BPM but your project is "
                       + juce::String (host, 1) + " BPM. Set the project tempo to match or the dips won't line up.");
    }
}

// ------------------------------------------------------------------ state
void DanceProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("seed", juce::String (seed), nullptr);
    state.setProperty ("selected", selected, nullptr);
    state.setProperty ("beat", beatFile.getFullPathName(), nullptr);
    auto join = [] (const std::vector<double>& v) { juce::StringArray a; for (double x : v) a.add (juce::String (x, 5)); return a.joinIntoString (","); };
    state.setProperty ("added", join (addedHits), nullptr);
    state.setProperty ("removed", join (removedHits), nullptr);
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
            auto split = [] (const juce::String& str) { std::vector<double> v; for (auto& t : juce::StringArray::fromTokens (str, ",", "")) if (t.isNotEmpty()) v.push_back (t.getDoubleValue()); return v; };
            addedHits = split (tree.getProperty ("added").toString());
            removedHits = split (tree.getProperty ("removed").toString());
            sendChangeMessage();
        }
}

juce::AudioProcessorEditor* DanceProcessor::createEditor() { return new DanceEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DanceProcessor(); }
