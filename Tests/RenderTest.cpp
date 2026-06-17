#include "../Source/PluginProcessor.h"
#include <algorithm>
#include <cmath>
#include <iostream>

// Helpers ------------------------------------------------------------
static void setParam (DuoSynthAudioProcessor& p, const juce::String& id, float real)
{
    auto* param = p.apvts.getParameter (id);
    auto range = p.apvts.getParameterRange (id);
    param->setValueNotifyingHost (range.convertTo0to1 (real));
}

static float rms (const juce::AudioBuffer<float>& b)
{
    double sum = 0.0; int n = 0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
        { auto s = b.getSample (ch, i); sum += (double) s * s; ++n; }
    return n > 0 ? (float) std::sqrt (sum / n) : 0.0f;
}

// Render `numBlocks` of `blockSize` with an optional note held the whole time.
// Returns the concatenated mono (channel 0) signal.
static std::vector<float> render (DuoSynthAudioProcessor& p, int note, int blockSize,
                                  int numBlocks, double sr = 44100.0)
{
    p.prepareToPlay (sr, blockSize);
    juce::AudioBuffer<float> buf (2, blockSize);
    std::vector<float> out;
    for (int blk = 0; blk < numBlocks; ++blk)
    {
        buf.clear();
        juce::MidiBuffer midi;
        if (blk == 0 && note >= 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
        p.processBlock (buf, midi);
        for (int i = 0; i < blockSize; ++i) out.push_back (buf.getSample (0, i));
    }
    return out;
}

// Mean absolute first-difference — a cheap "brightness" proxy (more HF => larger).
static float brightness (const std::vector<float>& x, int start, int len)
{
    double sum = 0.0; int n = 0;
    for (int i = start + 1; i < start + len && i < (int) x.size(); ++i)
    { sum += std::abs (x[i] - x[i - 1]); ++n; }
    return n > 0 ? (float) (sum / n) : 0.0f;
}

// Hold a note for holdBlocks, send note-off, then render releaseBlocks more.
static std::vector<float> renderWithRelease (DuoSynthAudioProcessor& p, int note,
                                             int blockSize, int holdBlocks, int releaseBlocks,
                                             double sr = 44100.0)
{
    p.prepareToPlay (sr, blockSize);
    juce::AudioBuffer<float> buf (2, blockSize);
    std::vector<float> out;
    int total = holdBlocks + releaseBlocks;
    for (int blk = 0; blk < total; ++blk)
    {
        buf.clear();
        juce::MidiBuffer midi;
        if (blk == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
        if (blk == holdBlocks) midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        p.processBlock (buf, midi);
        for (int i = 0; i < blockSize; ++i) out.push_back (buf.getSample (0, i));
    }
    return out;
}

// Render returning separate L and R.
static void renderStereo (DuoSynthAudioProcessor& p, int note, int blockSize, int numBlocks,
                          std::vector<float>& L, std::vector<float>& R, double sr = 44100.0)
{
    p.prepareToPlay (sr, blockSize);
    juce::AudioBuffer<float> buf (2, blockSize);
    for (int blk = 0; blk < numBlocks; ++blk)
    {
        buf.clear();
        juce::MidiBuffer midi;
        if (blk == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
        p.processBlock (buf, midi);
        for (int i = 0; i < blockSize; ++i) { L.push_back (buf.getSample (0, i)); R.push_back (buf.getSample (1, i)); }
    }
}

#define CHECK(cond, msg) do { if (!(cond)) { \
    std::cerr << "FAIL: " << (msg) << "  [" #cond "]\n"; ++failures; } \
    else std::cout << "ok: " << (msg) << "\n"; } while (0)

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit; // message manager for components
    int failures = 0;

    // Test 1: no notes => silence
    {
        DuoSynthAudioProcessor p;
        auto sig = render (p, -1, 256, 8);
        juce::AudioBuffer<float> b (1, (int) sig.size());
        for (int i = 0; i < (int) sig.size(); ++i) b.setSample (0, i, sig[i]);
        CHECK (rms (b) == 0.0f, "no notes renders silence");
    }

    // Test 2: a held note produces sound
    {
        DuoSynthAudioProcessor p;
        auto sig = render (p, 69 /*A4*/, 256, 16); // ~93 ms
        juce::AudioBuffer<float> b (1, (int) sig.size());
        for (int i = 0; i < (int) sig.size(); ++i) b.setSample (0, i, sig[i]);
        CHECK (rms (b) > 0.01f, "held note produces audible signal");
    }

    // Test 3: after note-off + release, output decays to ~silence
    {
        DuoSynthAudioProcessor p;
        setParam (p, ParamID::aEnvR, 0.05f); // 50 ms release
        // hold 0.2s, then ~0.5s after release (well past 50ms)
        auto sig = renderWithRelease (p, 60, 256, 34, 90);
        int tail = 256 * 20; // last ~115 ms
        juce::AudioBuffer<float> b (1, tail);
        int off = (int) sig.size() - tail;
        for (int i = 0; i < tail; ++i) b.setSample (0, i, sig[off + i]);
        CHECK (rms (b) < 1.0e-4f, "voice silent after release completes");
    }

    // Test 4: cutoff envelope makes onset brighter than the sustain tail
    {
        DuoSynthAudioProcessor p;
        setParam (p, ParamID::osc1Wave, 0);      // saw (HF rich)
        setParam (p, ParamID::osc2Level, 0.0f);  // single osc, simpler
        setParam (p, ParamID::fltCutoff, 300.0f);// low base cutoff (dark)
        setParam (p, ParamID::fltEnvAmt, 4.0f);  // +4 oct on attack
        setParam (p, ParamID::fEnvA, 0.001f);    // instant attack
        setParam (p, ParamID::fEnvD, 0.05f);     // fast decay
        setParam (p, ParamID::fEnvS, 0.0f);      // collapse to base cutoff
        setParam (p, ParamID::aEnvA, 0.001f);
        setParam (p, ParamID::aEnvS, 1.0f);      // amp stays up so brightness change is the filter, not the VCA

        auto sig = render (p, 57 /*A3*/, 256, 60); // ~0.35 s held
        float onset = brightness (sig, 64, 1024);          // just after attack
        float tail  = brightness (sig, (int) sig.size() - 2048, 1500); // long after decay
        std::cout << "  onset=" << onset << " tail=" << tail << "\n";
        CHECK (onset > tail * 1.3f, "cutoff envelope brightens onset vs tail");
    }

    // Test 5: unison with width produces a stereo-different signal
    {
        DuoSynthAudioProcessor p;
        setParam (p, ParamID::uniVoices, 7.0f);
        setParam (p, ParamID::uniDetune, 30.0f);
        setParam (p, ParamID::uniWidth, 1.0f);
        std::vector<float> L, R;
        renderStereo (p, 60, 256, 24, L, R);
        double diff = 0.0; for (size_t i = 0; i < L.size(); ++i) diff += std::abs (L[i] - R[i]);
        diff /= (double) std::max<size_t> (1, L.size());
        std::cout << "  L/R mean abs diff=" << diff << "\n";
        CHECK (diff > 1.0e-3f, "unison width creates stereo spread (L != R)");
    }

    // Test 6: master gain attenuates output
    {
        DuoSynthAudioProcessor loud, quiet;
        setParam (loud,  ParamID::masterGain, 0.0f);   // 0 dB
        setParam (quiet, ParamID::masterGain, -40.0f); // -40 dB
        auto sl = render (loud, 60, 256, 12);
        auto sq = render (quiet, 60, 256, 12);
        juce::AudioBuffer<float> bl (1, (int) sl.size()), bq (1, (int) sq.size());
        for (int i = 0; i < (int) sl.size(); ++i) bl.setSample (0, i, sl[i]);
        for (int i = 0; i < (int) sq.size(); ++i) bq.setSample (0, i, sq[i]);
        CHECK (rms (bq) < rms (bl) * 0.2f, "master gain attenuates output");
    }

    // Test 7: state save/load round-trips a changed param
    {
        DuoSynthAudioProcessor a;
        setParam (a, ParamID::fltCutoff, 5000.0f);
        juce::MemoryBlock mb; a.getStateInformation (mb);

        DuoSynthAudioProcessor b;
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        float restored = b.apvts.getRawParameterValue (ParamID::fltCutoff)->load();
        CHECK (std::abs (restored - 5000.0f) < 1.0f, "state save/load restores cutoff");
    }

    std::cout << (failures == 0 ? "ALL PASS\n" : "FAILURES\n");
    return failures;
}
