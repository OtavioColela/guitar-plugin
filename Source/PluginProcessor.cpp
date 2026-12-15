#include "PluginProcessor.h"
#if ! GUITAR_HEADLESS
 #include "UI/PluginEditor.h"
#endif

#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "0.0.0-dev"
#endif

GuitarAudioProcessor::GuitarAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout()),
      engine (apvts),
      presets (apvts)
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
    engine.prepare (sampleRate, juce::jmin (samplesPerBlock, maxChunk));
    latency = engine.getLatencySamples();
    setLatencySamples (latency);

    dry.setSize (2, maxChunk, false, true, false);
    dryDelay.assign (2, std::vector<float> ((size_t) latency + maxChunk + 1, 0.0f));
    dryDelayPos = 0;
    bypassMix.reset (sampleRate, 0.02);
    bypassMix.setCurrentAndTargetValue (apvts.getRawParameterValue (ParamIDs::globalBypass)->load() > 0.5f ? 1.0f : 0.0f);
    muteGain.reset (sampleRate, 0.02);
    muteGain.setCurrentAndTargetValue (1.0f);
    currentSampleRate.store (sampleRate);
    currentBlockSize.store (samplesPerBlock);
}

void GuitarAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto t0 = juce::Time::getHighResolutionTicks();

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                engine.hostBpm.store (*bpm);

    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int total = buffer.getNumSamples();
    for (int pos = 0; pos < total; pos += maxChunk)
    {
        const int n = juce::jmin (maxChunk, total - pos);
        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, n);
        processChunk (view, numIn, numOut);
    }

    // Carga de CPU: tempo gasto / duração do bloco (média suave para o rodapé)
    const double secs = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    const double avail = total / juce::jmax (1.0, currentSampleRate.load());
    if (avail > 0.0)
        cpuLoad.store (0.9f * cpuLoad.load() + 0.1f * (float) (secs / avail));
}

void GuitarAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer, int numIn, int numOut)
{
    const int n = buffer.getNumSamples();
    const int outCh = juce::jmin (2, numOut);

    // Afinador: copia a entrada (mono) para a fila, se estiver aberto
    if (tunerActive.load() && numIn > 0)
    {
        int s1, n1, s2, n2;
        tunerFifo.prepareToWrite (n, s1, n1, s2, n2);
        auto copyIn = [&] (int dst, int count, int srcOff)
        {
            for (int i = 0; i < count; ++i)
            {
                float v = buffer.getSample (0, srcOff + i);
                if (numIn > 1) v = 0.5f * (v + buffer.getSample (1, srcOff + i));
                tunerBuffer[(size_t) (dst + i)] = v;
            }
        };
        copyIn (s1, n1, 0);
        copyIn (s2, n2, n1);
        tunerFifo.finishedWrite (n1 + n2);
    }

    // Guarda o sinal seco (para o bypass), mono duplicado se a entrada for mono
    for (int c = 0; c < outCh; ++c)
        dry.copyFrom (c, 0, buffer, juce::jmin (c, juce::jmax (0, numIn - 1)), 0, n);

    engine.process (buffer, numIn, numOut);

    bypassMix.setTargetValue (apvts.getRawParameterValue (ParamIDs::globalBypass)->load() > 0.5f ? 1.0f : 0.0f);
    muteGain.setTargetValue (tunerActive.load() && tunerMutesOutput.load() ? 0.0f : 1.0f);
    const bool mixing = bypassMix.isSmoothing() || bypassMix.getCurrentValue() > 0.0f;
    const bool muting = muteGain.isSmoothing() || muteGain.getCurrentValue() < 1.0f;
    const int size = (int) dryDelay[0].size();

    for (int i = 0; i < n; ++i)
    {
        // Linha de atraso do sinal seco = latência do plugin: o bypass fica alinhado e sem "pulo"
        const int readPos = (dryDelayPos - latency + size) % size;
        const float m = mixing ? bypassMix.getNextValue() : 0.0f;
        const float g = muting ? muteGain.getNextValue() : 1.0f;
        for (int c = 0; c < outCh; ++c)
        {
            auto& line = dryDelay[(size_t) c];
            line[(size_t) dryDelayPos] = dry.getSample (c, i);
            const float d = line[(size_t) readPos];
            float* o = buffer.getWritePointer (c);
            o[i] = (o[i] + m * (d - o[i])) * g;
        }
        dryDelayPos = (dryDelayPos + 1) % size;
    }
}

int GuitarAudioProcessor::readTunerSamples (float* dest, int maxSamples)
{
    int s1, n1, s2, n2;
    tunerFifo.prepareToRead (juce::jmin (maxSamples, tunerFifo.getNumReady()), s1, n1, s2, n2);
    std::copy_n (tunerBuffer.data() + s1, n1, dest);
    std::copy_n (tunerBuffer.data() + s2, n2, dest + n1);
    tunerFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void GuitarAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("version", JucePlugin_VersionString, nullptr);
    state.removeChild (state.getChildWithName ("PRESETS"), nullptr);
    state.appendChild (presets.toState(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void GuitarAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            auto presetState = tree.getChildWithName ("PRESETS").createCopy();
            tree.removeChild (tree.getChildWithName ("PRESETS"), nullptr);
            apvts.replaceState (tree);
            presets.fromState (presetState);
        }
}

juce::AudioProcessorEditor* GuitarAudioProcessor::createEditor()
{
   #if GUITAR_HEADLESS
    return nullptr;
   #else
    return new GuitarEditor (*this);
   #endif
}

#if ! GUITAR_HEADLESS && ! GUITAR_NO_ENTRY
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GuitarAudioProcessor(); }
#endif
