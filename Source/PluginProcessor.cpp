#include "PluginProcessor.h"

#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "0.0.0-dev"
#endif

GuitarAudioProcessor::GuitarAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout()),
      engine (apvts)
{
}

// Layouts aceitos: mono->mono, mono->estéreo (típico para guitarra) e estéreo->estéreo.
bool GuitarAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();

    if (out != mono && out != stereo) return false;
    if (in  != mono && in  != stereo) return false;
    return ! (in == stereo && out == mono);
}

void GuitarAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.getLatencySamples());
}

void GuitarAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                engine.hostBpm.store (*bpm);
    engine.process (buffer, getTotalNumInputChannels(), getTotalNumOutputChannels());
}

void GuitarAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("version", JucePlugin_VersionString, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void GuitarAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

// Interface provisória: editor genérico com TODOS os parâmetros reais da engine.
// A interface definitiva será feita depois que o áudio estiver pronto.
juce::AudioProcessorEditor* GuitarAudioProcessor::createEditor()
{
   #if GUITAR_HEADLESS
    return nullptr;
   #else
    return new juce::GenericAudioProcessorEditor (*this);
   #endif
}

#if ! GUITAR_HEADLESS && ! GUITAR_NO_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GuitarAudioProcessor(); }
#endif
