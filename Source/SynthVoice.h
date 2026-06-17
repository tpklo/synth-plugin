#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include "Params.h"
#include "SynthSound.h"

// --- one band-limited-ish phase accumulator oscillator -------------------
struct Osc
{
    double phase = 0.0, inc = 0.0;
    int wave = 0; // 0 saw, 1 square, 2 triangle, 3 sine

    void setFrequency (double freqHz, double sampleRate)
    {
        inc = (sampleRate > 0.0) ? freqHz / sampleRate : 0.0;
    }
    void reset (double startPhase = 0.0) { phase = startPhase; }

    inline float next()
    {
        float v;
        switch (wave)
        {
            case 1:  v = (phase < 0.5) ? 1.0f : -1.0f; break;                 // square
            case 2:  v = 4.0f * std::abs ((float) phase - 0.5f) - 1.0f; break;// triangle
            case 3:  v = std::sin ((float) phase * juce::MathConstants<float>::twoPi); break; // sine
            default: v = 2.0f * (float) phase - 1.0f; break;                  // saw
        }
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;
        return v;
    }
};

// --- unison cluster of up to 7 detuned Osc, rendered to stereo -----------
struct UnisonOsc
{
    static constexpr int kMax = 7;
    Osc sub[kMax];
    float panL[kMax] {}, panR[kMax] {};
    int active = 1;
    float norm = 1.0f;

    void setWave (int w) { for (auto& o : sub) o.wave = w; }

    // baseFreq in Hz; detuneCents max spread; width 0..1 stereo
    void setConfig (double baseFreq, int numVoices, float detuneCents, float width, double sr)
    {
        active = juce::jlimit (1, kMax, numVoices);
        norm = 1.0f / std::sqrt ((float) active);
        for (int i = 0; i < active; ++i)
        {
            // spread -0.5..+0.5 across the cluster (0 for a single voice)
            float t = (active > 1) ? ((float) i / (float) (active - 1) - 0.5f) : 0.0f;
            float cents = detuneCents * t;
            double f = baseFreq * std::pow (2.0, cents / 1200.0);
            sub[i].setFrequency (f, sr);
            float pan = width * t * 2.0f;          // -width..+width
            panL[i] = std::sqrt (juce::jlimit (0.0f, 1.0f, 0.5f - 0.5f * pan));
            panR[i] = std::sqrt (juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * pan));
        }
    }

    void resetPhases()
    {
        for (int i = 0; i < kMax; ++i)
            sub[i].reset ((kMax > 1) ? (double) i / (double) kMax : 0.0); // spread start phases
    }

    inline void render (float& outL, float& outR)
    {
        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < active; ++i)
        {
            float s = sub[i].next();
            l += s * panL[i];
            r += s * panR[i];
        }
        outL += l * norm;
        outR += r * norm;
    }
};

// --- the voice -----------------------------------------------------------
class SynthVoice : public juce::SynthesiserVoice
{
public:
    void link (juce::AudioProcessorValueTreeState& s)
    {
        apvts = &s;
        get = [s = apvts] (const char* id) { return s->getRawParameterValue (id); };
    }

    void prepare (double sr, int blockSize, int numChannels)
    {
        sampleRate = sr;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) blockSize, (juce::uint32) juce::jmax (1, numChannels) };
        filter.prepare (spec);
        filter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        ampEnv.setSampleRate (sr);
        filterEnv.setSampleRate (sr);
    }

    bool canPlaySound (juce::SynthesiserSound* s) override
    {
        return dynamic_cast<SynthSound*> (s) != nullptr;
    }

    void startNote (int midiNote, float velocity, juce::SynthesiserSound*, int) override
    {
        noteHz = juce::MidiMessage::getMidiNoteInHertz (midiNote);
        level = juce::jmax (0.05f, velocity);
        osc1.resetPhases();
        osc2.resetPhases();
        updateEnvParams();
        ampEnv.noteOn();
        filterEnv.noteOn();
    }

    void stopNote (float, bool allowTailOff) override
    {
        if (allowTailOff)
        {
            ampEnv.noteOff();
            filterEnv.noteOff();
        }
        else
        {
            ampEnv.reset();
            filterEnv.reset();
            clearCurrentNote();
        }
    }

    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}

    void renderNextBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) override
    {
        if (! ampEnv.isActive() || apvts == nullptr)
            return;

        // --- read params once per block ---
        const int   o1wave  = (int) get (ParamID::osc1Wave)->load();
        const int   o2wave  = (int) get (ParamID::osc2Wave)->load();
        const float o1level = get (ParamID::osc1Level)->load();
        const float o2level = get (ParamID::osc2Level)->load();
        const int   uniN    = (int) get (ParamID::uniVoices)->load();
        const float uniDet  = get (ParamID::uniDetune)->load();
        const float uniWid  = get (ParamID::uniWidth)->load();
        const float cutoff0 = get (ParamID::fltCutoff)->load();
        const float reso    = get (ParamID::fltReso)->load();
        const float drive   = get (ParamID::fltDrive)->load();
        const float envAmt  = get (ParamID::fltEnvAmt)->load();

        updateEnvParams();

        osc1.setWave (o1wave);
        osc2.setWave (o2wave);
        osc1.setConfig (freqFor (1), uniN, uniDet, uniWid, sampleRate);
        osc2.setConfig (freqFor (2), uniN, uniDet, uniWid, sampleRate);

        // SVF resonance: map 0..1 -> 0.707..10
        filter.setResonance (juce::jmap (juce::jlimit (0.0f, 1.0f, reso), 0.707f, 10.0f));

        auto* outL = buffer.getWritePointer (0, startSample);
        auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, startSample) : outL;

        for (int n = 0; n < numSamples; ++n)
        {
            float fenv = filterEnv.getNextSample();
            float cutoff = cutoff0 * std::pow (2.0f, envAmt * fenv);
            cutoff = juce::jlimit (20.0f, 20000.0f, cutoff);
            filter.setCutoffFrequency (cutoff);

            float l = 0.0f, r = 0.0f;
            float t1 = 0.0f, t2 = 0.0f, u1 = 0.0f, u2 = 0.0f;
            osc1.render (t1, t2);   // osc1 -> (t1,t2)
            osc2.render (u1, u2);   // osc2 -> (u1,u2)
            l = t1 * o1level + u1 * o2level;
            r = t2 * o1level + u2 * o2level;

            // drive: tanh pre-gain
            l = std::tanh (l * drive);
            r = std::tanh (r * drive);

            l = filter.processSample (0, l);
            r = filter.processSample (1, r);

            float aenv = ampEnv.getNextSample();
            outL[n] += l * aenv * level;
            outR[n] += r * aenv * level;
        }

        if (! ampEnv.isActive())
            clearCurrentNote();
    }

private:
    double freqFor (int oscIndex) const
    {
        const char* octId  = oscIndex == 1 ? ParamID::osc1Oct  : ParamID::osc2Oct;
        const char* semiId = oscIndex == 1 ? ParamID::osc1Semi : ParamID::osc2Semi;
        const char* fineId = oscIndex == 1 ? ParamID::osc1Fine : ParamID::osc2Fine;
        float semis = 12.0f * get (octId)->load()
                    + get (semiId)->load()
                    + get (fineId)->load() / 100.0f;
        return noteHz * std::pow (2.0, semis / 12.0);
    }

    void updateEnvParams()
    {
        juce::ADSR::Parameters a {
            get (ParamID::aEnvA)->load(), get (ParamID::aEnvD)->load(),
            get (ParamID::aEnvS)->load(), get (ParamID::aEnvR)->load() };
        ampEnv.setParameters (a);
        juce::ADSR::Parameters f {
            get (ParamID::fEnvA)->load(), get (ParamID::fEnvD)->load(),
            get (ParamID::fEnvS)->load(), get (ParamID::fEnvR)->load() };
        filterEnv.setParameters (f);
    }

    juce::AudioProcessorValueTreeState* apvts = nullptr;
    std::function<std::atomic<float>* (const char*)> get;

    double sampleRate = 44100.0;
    double noteHz = 440.0;
    float level = 1.0f;

    UnisonOsc osc1, osc2;
    juce::dsp::StateVariableTPTFilter<float> filter;
    juce::ADSR ampEnv, filterEnv;
};
