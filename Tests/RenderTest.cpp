#include "../Source/PluginProcessor.h"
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

    std::cout << (failures == 0 ? "ALL PASS\n" : "FAILURES\n");
    return failures;
}
