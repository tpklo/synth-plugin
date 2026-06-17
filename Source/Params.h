#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace ParamID
{
    // Oscillator 1
    constexpr auto osc1Wave  = "osc1_wave";
    constexpr auto osc1Oct   = "osc1_oct";
    constexpr auto osc1Semi  = "osc1_semi";
    constexpr auto osc1Fine  = "osc1_fine";
    constexpr auto osc1Level = "osc1_level";
    // Oscillator 2
    constexpr auto osc2Wave  = "osc2_wave";
    constexpr auto osc2Oct   = "osc2_oct";
    constexpr auto osc2Semi  = "osc2_semi";
    constexpr auto osc2Fine  = "osc2_fine";
    constexpr auto osc2Level = "osc2_level";
    // Unison
    constexpr auto uniVoices = "uni_voices";
    constexpr auto uniDetune = "uni_detune";
    constexpr auto uniWidth  = "uni_width";
    // Filter
    constexpr auto fltCutoff = "flt_cutoff";
    constexpr auto fltReso   = "flt_reso";
    constexpr auto fltDrive  = "flt_drive";
    constexpr auto fltEnvAmt = "flt_env_amt";
    // Filter envelope
    constexpr auto fEnvA = "fenv_a";
    constexpr auto fEnvD = "fenv_d";
    constexpr auto fEnvS = "fenv_s";
    constexpr auto fEnvR = "fenv_r";
    // Amp envelope
    constexpr auto aEnvA = "aenv_a";
    constexpr auto aEnvD = "aenv_d";
    constexpr auto aEnvS = "aenv_s";
    constexpr auto aEnvR = "aenv_r";
    // Master
    constexpr auto masterGain = "master_gain";
}

namespace Params
{
    inline juce::StringArray waveChoices() { return { "Saw", "Square", "Triangle", "Sine" }; }

    // ADSR time range: 1 ms .. 5 s, skewed toward short values.
    inline juce::NormalisableRange<float> timeRange()
    {
        return { 0.001f, 5.0f, 0.0f, 0.3f };
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        using FloatP  = juce::AudioParameterFloat;
        using IntP    = juce::AudioParameterInt;
        using ChoiceP = juce::AudioParameterChoice;
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

        auto pid = [] (const char* s) { return juce::ParameterID { s, 1 }; };

        // OSC1
        p.push_back (std::make_unique<ChoiceP>(pid(ParamID::osc1Wave),  "Osc1 Wave", Params::waveChoices(), 0));
        p.push_back (std::make_unique<IntP>   (pid(ParamID::osc1Oct),   "Osc1 Octave", -2, 2, 0));
        p.push_back (std::make_unique<IntP>   (pid(ParamID::osc1Semi),  "Osc1 Semi", -12, 12, 0));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::osc1Fine),  "Osc1 Fine", juce::NormalisableRange<float>(-100.f, 100.f, 1.f), 0.f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::osc1Level), "Osc1 Level", juce::NormalisableRange<float>(0.f, 1.f, 0.001f), 0.8f));
        // OSC2
        p.push_back (std::make_unique<ChoiceP>(pid(ParamID::osc2Wave),  "Osc2 Wave", Params::waveChoices(), 0));
        p.push_back (std::make_unique<IntP>   (pid(ParamID::osc2Oct),   "Osc2 Octave", -2, 2, 0));
        p.push_back (std::make_unique<IntP>   (pid(ParamID::osc2Semi),  "Osc2 Semi", -12, 12, 0));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::osc2Fine),  "Osc2 Fine", juce::NormalisableRange<float>(-100.f, 100.f, 1.f), 7.f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::osc2Level), "Osc2 Level", juce::NormalisableRange<float>(0.f, 1.f, 0.001f), 0.5f));
        // UNISON
        p.push_back (std::make_unique<IntP>   (pid(ParamID::uniVoices), "Unison Voices", 1, 7, 1));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::uniDetune), "Unison Detune", juce::NormalisableRange<float>(0.f, 100.f, 0.1f), 20.f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::uniWidth),  "Unison Width", juce::NormalisableRange<float>(0.f, 1.f, 0.001f), 0.5f));
        // FILTER
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fltCutoff), "Cutoff", juce::NormalisableRange<float>(20.f, 20000.f, 0.f, 0.25f), 1200.f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fltReso),   "Resonance", juce::NormalisableRange<float>(0.f, 1.f, 0.001f), 0.3f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fltDrive),  "Drive", juce::NormalisableRange<float>(1.f, 10.f, 0.01f), 1.f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fltEnvAmt), "Filter Env Amount", juce::NormalisableRange<float>(-4.f, 4.f, 0.01f), 2.f));
        // FILTER ENV
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fEnvA), "Filter Env Attack",  Params::timeRange(), 0.005f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fEnvD), "Filter Env Decay",   Params::timeRange(), 0.3f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fEnvS), "Filter Env Sustain", juce::NormalisableRange<float>(0.f, 1.f, 0.001f), 0.3f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::fEnvR), "Filter Env Release", Params::timeRange(), 0.3f));
        // AMP ENV
        p.push_back (std::make_unique<FloatP> (pid(ParamID::aEnvA), "Amp Env Attack",  Params::timeRange(), 0.005f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::aEnvD), "Amp Env Decay",   Params::timeRange(), 0.2f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::aEnvS), "Amp Env Sustain", juce::NormalisableRange<float>(0.f, 1.f, 0.001f), 0.8f));
        p.push_back (std::make_unique<FloatP> (pid(ParamID::aEnvR), "Amp Env Release", Params::timeRange(), 0.4f));
        // MASTER
        p.push_back (std::make_unique<FloatP> (pid(ParamID::masterGain), "Master", juce::NormalisableRange<float>(-60.f, 6.f, 0.1f), -6.f));

        return { p.begin(), p.end() };
    }
}
