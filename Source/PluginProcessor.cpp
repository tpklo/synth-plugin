#include "PluginProcessor.h"
#if DUOSYNTH_HAS_EDITOR
 #include "PluginEditor.h"
#endif

DuoSynthAudioProcessor::DuoSynthAudioProcessor()
    : AudioProcessor (BusesProperties()
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    synth.addSound (new SynthSound());
    for (int i = 0; i < kNumVoices; ++i)
    {
        auto* v = new SynthVoice();
        v->link (apvts);
        synth.addVoice (v);
    }
}

void DuoSynthAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* v = dynamic_cast<SynthVoice*> (synth.getVoice (i)))
            v->prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());
}

bool DuoSynthAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DuoSynthAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    synth.renderNextBlock (buffer, midi, 0, buffer.getNumSamples());

    const float gainDb = apvts.getRawParameterValue (ParamID::masterGain)->load();
    buffer.applyGain (juce::Decibels::decibelsToGain (gainDb, -60.0f));
}

juce::AudioProcessorEditor* DuoSynthAudioProcessor::createEditor()
{
#if DUOSYNTH_HAS_EDITOR
    return new DuoSynthAudioProcessorEditor (*this);
#else
    return new juce::GenericAudioProcessorEditor (*this);
#endif
}

void DuoSynthAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void DuoSynthAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DuoSynthAudioProcessor();
}
