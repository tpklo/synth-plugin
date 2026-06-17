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

        // Resolve every parameter the voice reads ONCE, into raw atomic pointers.
        pOsc1Wave  = s.getRawParameterValue (ParamID::osc1Wave);
        pOsc1Oct   = s.getRawParameterValue (ParamID::osc1Oct);
        pOsc1Semi  = s.getRawParameterValue (ParamID::osc1Semi);
        pOsc1Fine  = s.getRawParameterValue (ParamID::osc1Fine);
        pOsc1Level = s.getRawParameterValue (ParamID::osc1Level);

        pOsc2Wave  = s.getRawParameterValue (ParamID::osc2Wave);
        pOsc2Oct   = s.getRawParameterValue (ParamID::osc2Oct);
        pOsc2Semi  = s.getRawParameterValue (ParamID::osc2Semi);
        pOsc2Fine  = s.getRawParameterValue (ParamID::osc2Fine);
        pOsc2Level = s.getRawParameterValue (ParamID::osc2Level);

        pUniVoices = s.getRawParameterValue (ParamID::uniVoices);
        pUniDetune = s.getRawParameterValue (ParamID::uniDetune);
        pUniWidth  = s.getRawParameterValue (ParamID::uniWidth);

        pFltCutoff = s.getRawParameterValue (ParamID::fltCutoff);
        pFltReso   = s.getRawParameterValue (ParamID::fltReso);
        pFltDrive  = s.getRawParameterValue (ParamID::fltDrive);
        pFltEnvAmt = s.getRawParameterValue (ParamID::fltEnvAmt);

        pFEnvA = s.getRawParameterValue (ParamID::fEnvA);
        pFEnvD = s.getRawParameterValue (ParamID::fEnvD);
        pFEnvS = s.getRawParameterValue (ParamID::fEnvS);
        pFEnvR = s.getRawParameterValue (ParamID::fEnvR);

        pAEnvA = s.getRawParameterValue (ParamID::aEnvA);
        pAEnvD = s.getRawParameterValue (ParamID::aEnvD);
        pAEnvS = s.getRawParameterValue (ParamID::aEnvS);
        pAEnvR = s.getRawParameterValue (ParamID::aEnvR);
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
        filter.reset();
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
        juce::ScopedNoDenormals noDenormals;

        if (! ampEnv.isActive() || apvts == nullptr)
            return;

        // --- read params once per block ---
        const int   o1wave  = (int) pOsc1Wave->load();
        const int   o2wave  = (int) pOsc2Wave->load();
        const float o1level = pOsc1Level->load();
        const float o2level = pOsc2Level->load();
        const int   uniN    = (int) pUniVoices->load();
        const float uniDet  = pUniDetune->load();
        const float uniWid  = pUniWidth->load();
        const float cutoff0 = pFltCutoff->load();
        const float reso    = pFltReso->load();
        const float drive   = pFltDrive->load();
        const float envAmt  = pFltEnvAmt->load();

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
        std::atomic<float>* octP  = (oscIndex == 1) ? pOsc1Oct  : pOsc2Oct;
        std::atomic<float>* semiP = (oscIndex == 1) ? pOsc1Semi : pOsc2Semi;
        std::atomic<float>* fineP = (oscIndex == 1) ? pOsc1Fine : pOsc2Fine;
        float semis = 12.0f * octP->load()
                    + semiP->load()
                    + fineP->load() / 100.0f;
        return noteHz * std::pow (2.0, semis / 12.0);
    }

    void updateEnvParams()
    {
        juce::ADSR::Parameters a {
            pAEnvA->load(), pAEnvD->load(),
            pAEnvS->load(), pAEnvR->load() };
        ampEnv.setParameters (a);
        juce::ADSR::Parameters f {
            pFEnvA->load(), pFEnvD->load(),
            pFEnvS->load(), pFEnvR->load() };
        filterEnv.setParameters (f);
    }

    juce::AudioProcessorValueTreeState* apvts = nullptr;

    // Cached APVTS atomic pointers (resolved once in link()).
    std::atomic<float>* pOsc1Wave  = nullptr;
    std::atomic<float>* pOsc1Oct   = nullptr;
    std::atomic<float>* pOsc1Semi  = nullptr;
    std::atomic<float>* pOsc1Fine  = nullptr;
    std::atomic<float>* pOsc1Level = nullptr;

    std::atomic<float>* pOsc2Wave  = nullptr;
    std::atomic<float>* pOsc2Oct   = nullptr;
    std::atomic<float>* pOsc2Semi  = nullptr;
    std::atomic<float>* pOsc2Fine  = nullptr;
    std::atomic<float>* pOsc2Level = nullptr;

    std::atomic<float>* pUniVoices = nullptr;
    std::atomic<float>* pUniDetune = nullptr;
    std::atomic<float>* pUniWidth  = nullptr;

    std::atomic<float>* pFltCutoff = nullptr;
    std::atomic<float>* pFltReso   = nullptr;
    std::atomic<float>* pFltDrive  = nullptr;
    std::atomic<float>* pFltEnvAmt = nullptr;

    std::atomic<float>* pFEnvA = nullptr;
    std::atomic<float>* pFEnvD = nullptr;
    std::atomic<float>* pFEnvS = nullptr;
    std::atomic<float>* pFEnvR = nullptr;

    std::atomic<float>* pAEnvA = nullptr;
    std::atomic<float>* pAEnvD = nullptr;
    std::atomic<float>* pAEnvS = nullptr;
    std::atomic<float>* pAEnvR = nullptr;

    double sampleRate = 44100.0;
    double noteHz = 440.0;
    float level = 1.0f;

    UnisonOsc osc1, osc2;
    juce::dsp::StateVariableTPTFilter<float> filter;
    juce::ADSR ampEnv, filterEnv;
};
