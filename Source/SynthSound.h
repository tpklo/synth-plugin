#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

struct SynthSound : juce::SynthesiserSound
{
    bool appliesToNote (int) override    { return true; }
    bool appliesToChannel (int) override { return true; }
};
