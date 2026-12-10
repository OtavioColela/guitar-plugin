#pragma once
#include "Module.h"

// Envolve um módulo com:
//  - liga/desliga por crossfade (sem cliques);
//  - compensação de latência: o caminho "dry" é atrasado pela mesma latência do
//    módulo, então a latência total do plugin não muda ao ligar/desligar;
//  - economia de CPU: módulo totalmente desligado não é processado.
class ModuleSlot
{
public:
    ModuleSlot (std::unique_ptr<Module> m, std::atomic<float>* enabledParam = nullptr, float fadeMs = 15.0f)
        : module (std::move (m)), enabled (enabledParam), fadeSeconds (fadeMs / 1000.0f) {}

    void prepare (double sampleRate, int maxBlockSize, int numChannels)
    {
        const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlockSize, (juce::uint32) numChannels };
        module->prepare (spec);
        latency = module->getLatencySamples();

        dry.setSize (numChannels, maxBlockSize, false, true, false);
        if (latency > 0)
        {
            dryDelay.setMaximumDelayInSamples (latency + 1);
            dryDelay.prepare (spec);
            dryDelay.setDelay ((float) latency);
        }

        mix.reset (sampleRate, fadeSeconds);
        const bool on = isEnabled();
        mix.setCurrentAndTargetValue (on ? 1.0f : 0.0f);
        fullyOff = ! on;
        preroll = 0;
        reset();
    }

    void reset()
    {
        module->reset();
        dryDelay.reset();
    }

    void process (juce::dsp::AudioBlock<float>& block)
    {
        mix.setTargetValue (isEnabled() ? 1.0f : 0.0f);
        const auto n  = block.getNumSamples();
        const auto ch = block.getNumChannels();

        // Totalmente desligado: só atrasa o sinal para manter a latência constante.
        if (! mix.isSmoothing() && mix.getTargetValue() < 0.5f)
        {
            delayInPlace (block);
            fullyOff = true;
            return;
        }

        // Religando depois de desligado: limpa o estado antigo (buffers de delay, filtros) e
        // espera o módulo "aquecer" (preencher sua latência) antes de começar o fade-in.
        // Sem isso, um módulo com latência entraria com alguns ms de silêncio = clique.
        if (fullyOff)
        {
            module->reset();
            fullyOff = false;
            preroll = latency;
        }

        auto dryBlock = juce::dsp::AudioBlock<float> (dry).getSubBlock (0, n).getSubsetChannelBlock (0, ch);
        dryBlock.copyFrom (block);
        delayInPlace (dryBlock);

        module->process (block);

        if (mix.isSmoothing() || preroll > 0)
        {
            for (size_t i = 0; i < n; ++i)
            {
                float m = 0.0f;
                if (preroll > 0) --preroll;
                else
                {
                    m = mix.getNextValue();
                    m = m * m * (3.0f - 2.0f * m);   // curva em S: começa e termina sem quina
                }
                for (size_t c = 0; c < ch; ++c)
                {
                    const float d = dryBlock.getSample ((int) c, (int) i);
                    const float w = block.getSample ((int) c, (int) i);
                    block.setSample ((int) c, (int) i, d + m * (w - d));
                }
            }
        }
    }

    bool isEnabled() const { return enabled == nullptr || enabled->load() > 0.5f; }
    int getLatencySamples() const { return latency; }
    Module& getModule() { return *module; }

private:
    void delayInPlace (juce::dsp::AudioBlock<float>& b)
    {
        if (latency > 0)
            dryDelay.process (juce::dsp::ProcessContextReplacing<float> (b));
    }

    std::unique_ptr<Module> module;
    std::atomic<float>* enabled = nullptr;
    float fadeSeconds;
    int latency = 0, preroll = 0;
    bool fullyOff = false;
    juce::AudioBuffer<float> dry;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay;
    juce::LinearSmoothedValue<float> mix;
};
