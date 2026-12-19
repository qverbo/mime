// End-to-end test of the DANCE CHANCE! processor, the way FL Studio drives it:
//   dance_proc_test <beat audio> <key.txt> <bpm>
// Uploads the beat, plays the song through processBlock with a fake playing transport,
// and checks where the vocal dips land. Then repeats in sidechain mode.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include "../Source/dance/DanceProcessor.h"
#include <fstream>
#include <iostream>

struct FakeHead : juce::AudioPlayHead
{
    double bpm = 120, sr = 48000; juce::int64 samplePos = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm); p.setIsPlaying (playing);
        p.setTimeInSamples (samplePos); p.setTimeInSeconds (samplePos / sr);
        p.setPpqPosition (samplePos / sr * bpm / 60.0);
        return p;
    }
};

static std::vector<double> readKey (const char* path, std::vector<std::pair<double,double>>& wins, std::vector<double>& uns)
{
    std::ifstream f (path); int nk, nu, nw; f >> nk >> nu >> nw;
    std::vector<double> k ((size_t) nk); for (auto& v : k) f >> v;
    uns.resize ((size_t) nu); for (auto& v : uns) f >> v;
    wins.resize ((size_t) nw); for (auto& w : wins) f >> w.first >> w.second;
    return k;
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::cout << "usage: dance_proc_test <beat> <key> <bpm>\n"; return 1; }
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File beat = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    std::vector<std::pair<double,double>> wins; std::vector<double> uns;
    const auto key = readKey (argv[2], wins, uns);
    const double bpm = juce::String (argv[3]).getDoubleValue();

    // decode the beat the way FL plays it (gapless: skip the MP3 delay) for the sidechain run
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (beat));
    const double sr = rd->sampleRate;
    const int skip = dance::mp3StartDelay (beat);
    const int len = (int) rd->lengthInSamples - skip;
    juce::AudioBuffer<float> audio (2, len); rd->read (&audio, 0, len, skip, true, true);

    int fails = 0;
    for (int mode : { 1, 0 })   // 1 = upload, 0 = sidechain
    {
        DanceProcessor proc;
        FakeHead head; head.bpm = bpm; head.sr = sr;
        proc.setPlayHead (&head);
        proc.enableAllBuses();
        proc.prepareToPlay (sr, 512);
        auto setP = [&] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        setP ("target", 0); setP ("duck", 12); setP ("attack", 0.5f); setP ("hold", 5); setP ("release", 30); setP ("ride", 0);
        setP ("crush", 0); setP ("drive", 0); setP ("filter", 0); setP ("chop", 0); setP ("warp", 0); setP ("mix", 1); setP ("output", 0);
        if (mode == 1)
        {
            proc.loadBeat (beat);
            for (int i = 0; i < 600 && proc.getHits().empty(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            std::cout << "upload: " << proc.getHits().size() << " hits after analysis. status: " << proc.getStatus() << "\n";
        }
        else setP ("source", 0);
        std::cout << "latency " << proc.getLatencySamples() << " samples\n";

        // play: main bus = DC "vocal" (so the gain shows directly), sidechain = the beat
        const int block = 512;
        juce::AudioBuffer<float> buf (4, block);
        std::vector<float> gain ((size_t) len, 1.0f);
        juce::MidiBuffer midi;
        for (int pos = 0; pos + block <= len; pos += block)
        {
            head.samplePos = pos;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) buf.setSample (c, i, 0.5f);
            for (int c = 0; c < 2; ++c) buf.copyFrom (2 + c, 0, audio, c, pos, block);
            proc.processBlock (buf, midi);
            for (int i = 0; i < block; ++i) gain[(size_t) (pos + i)] = buf.getSample (0, i) / 0.5f;
        }
        // host latency compensation: shift our output back by the reported latency
        const int L = proc.getLatencySamples();
        std::vector<double> dips;
        bool in = false;
        for (int i = L; i < len; ++i)
        {
            const bool d = gain[(size_t) i] < 0.8f;
            if (d && ! in) dips.push_back ((i - L) / sr);
            in = d;
        }
        int tp = 0, fp = 0; double off = 0; std::vector<bool> used (dips.size(), false);
        for (double k : key)
            for (size_t h = 0; h < dips.size(); ++h)
                if (! used[h] && std::abs (dips[h] - k) < 0.03) { used[h] = true; ++tp; off += dips[h] - k; break; }
        for (size_t h = 0; h < dips.size(); ++h)
        {
            if (used[h]) continue;
            bool inWin = false; for (auto& w : wins) if (dips[h] >= w.first && dips[h] < w.second) inWin = true;
            bool u = false; for (double x : uns) if (std::abs (dips[h] - x) < 0.05) u = true;
            if (inWin && ! u) ++fp;
        }
        std::cout << (mode ? "UPLOAD   " : "SIDECHAIN") << ": " << tp << "/" << key.size() << " kicks dipped, " << fp << " false dips, avg "
                  << (tp ? 1000 * off / tp : 0) << " ms from the kick\n";
        if (tp < (int) key.size() * 9 / 10) ++fails;
        if (mode == 1 && std::getenv ("DC_SNAP"))
        {
            // leave the playhead mid-song and grab the UI
            head.samplePos = (juce::int64) (sr * 26.3);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) buf.setSample (c, i, 0.5f);
            proc.processBlock (buf, midi);
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            ed->setVisible (true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds());
            juce::File out ("/home/claude/beat/ui.png"); out.deleteFile();
            juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
            std::cout << "snapshot written\n";
        }
        proc.setPlayHead (nullptr);
    }
    return fails;
}
