#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"

// Output Level + limitador de pico com teto (ceiling).
// Ataque instantâneo, sem lookahead (latência zero): a amostra nunca passa do teto.
// Release de 80 ms para o ganho voltar sem "bombear".
class OutputModule : public Module
{
public:
    explicit OutputModule (juce::AudioProcessorValueTreeState& apvts)
        : gainDb (apvts.getRawParameterValue (ParamIDs::outGain)),
          limiterOn (apvts.getRawParameterValue (ParamIDs::outLimiter)),
          ceilingDb (apvts.getRawParameterValue (ParamIDs::outCeiling)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        gain.reset (spec.sampleRate, 0.02);
        releaseCoeff = (float) std::exp (-1.0 / (0.080 * spec.sampleRate));
        reset();
    }

    void reset() override
    {
        gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb->load()));
        env = 1.0f;
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        gain.setTargetValue (juce::Decibels::decibelsToGain (gainDb->load()));
        const bool on = limiterOn->load() > 0.5f;
        const float ceiling = juce::Decibels::decibelsToGain (ceilingDb->load());
        const auto ch = block.getNumChannels();
        float minEnv = 1.0f;

        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            const float g = gain.getNextValue();
            float peak = 0.0f;
            for (size_t c = 0; c < ch; ++c)
            {
                float& s = block.getChannelPointer (c)[i];
                s *= g;
                peak = juce::jmax (peak, std::abs (s));
            }

            const float target = (on && peak > ceiling) ? ceiling / peak : 1.0f;
            env = target < env ? target : target + releaseCoeff * (env - target);
            minEnv = juce::jmin (minEnv, env);

            for (size_t c = 0; c < ch; ++c)
                block.getChannelPointer (c)[i] *= env;
        }
        gainReductionDb.store (juce::Decibels::gainToDecibels (minEnv));
    }

    std::atomic<float> gainReductionDb { 0.0f };

private:
    std::atomic<float>* gainDb;
    std::atomic<float>* limiterOn;
    std::atomic<float>* ceilingDb;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gain;
    float releaseCoeff = 0.999f, env = 1.0f;
};
