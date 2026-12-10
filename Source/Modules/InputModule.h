#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"

// Input Gain com suavização + bloqueador de DC (passa-altas de 1ª ordem em 2 Hz,
// inaudível, mas remove offset de interfaces que prejudicaria a saturação).
class InputModule : public Module
{
public:
    explicit InputModule (juce::AudioProcessorValueTreeState& apvts)
        : gainDb (apvts.getRawParameterValue (ParamIDs::inGain)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        gain.reset (spec.sampleRate, 0.02);
        gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb->load()));
        dcCoeff = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 2.0 / spec.sampleRate);
        x1.assign (spec.numChannels, 0.0f);
        y1.assign (spec.numChannels, 0.0f);
    }

    void reset() override
    {
        std::fill (x1.begin(), x1.end(), 0.0f);
        std::fill (y1.begin(), y1.end(), 0.0f);
        gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb->load()));
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        gain.setTargetValue (juce::Decibels::decibelsToGain (gainDb->load()));
        const auto ch = block.getNumChannels();
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            const float g = gain.getNextValue();
            for (size_t c = 0; c < ch; ++c)
            {
                float* d = block.getChannelPointer (c);
                const float x = d[i];
                const float y = x - x1[c] + dcCoeff * y1[c];
                x1[c] = x;
                y1[c] = y;
                d[i] = y * g;
            }
        }
    }

private:
    std::atomic<float>* gainDb;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gain;
    float dcCoeff = 0.9999f;
    std::vector<float> x1, y1;
};
