#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine/Engine.h"
#include "Engine/Params.h"
#include "Presets/PresetManager.h"

class GuitarAudioProcessor : public juce::AudioProcessor
{
public:
    GuitarAudioProcessor();
    ~GuitarAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Guitar Plugin"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }   // cauda máxima do reverb/delay

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // O botão de bypass da DAW passa a controlar o nosso parâmetro (crossfade sem clique).
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter (ParamIDs::globalBypass); }

    juce::AudioProcessorValueTreeState apvts;
    Engine engine;
    PresetManager presets;

    // Afinador: a interface liga, o processador copia a entrada para esta fila (sem travas).
    std::atomic<bool> tunerActive { false }, tunerMutesOutput { true };
    int readTunerSamples (float* dest, int maxSamples);

    // Informações para o rodapé da interface
    std::atomic<float> cpuLoad { 0.0f };     // fração do tempo disponível do bloco
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<int> currentBlockSize { 0 };

private:
    void processChunk (juce::AudioBuffer<float>& buffer, int numIn, int numOut);

    static constexpr int maxChunk = 2048;
    juce::AudioBuffer<float> dry;
    std::vector<std::vector<float>> dryDelay;
    int dryDelayPos = 0, latency = 0;
    juce::SmoothedValue<float> bypassMix, muteGain;

    juce::AbstractFifo tunerFifo { 1 << 15 };
    std::vector<float> tunerBuffer = std::vector<float> (1 << 15);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarAudioProcessor)
};
