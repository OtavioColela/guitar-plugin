#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"
#include "../DSP/Filters.h"

// Noise gate com histerese e hold, para cortar ruído sem picotar notas:
//  - abre quando o envelope passa do Threshold;
//  - só fecha quando cai abaixo de (Threshold - Hysteresis) E o Hold expirou;
//  - ataque e release em rampas lineares em dB (transição natural, sem clique);
//  - Range define quanto o sinal é atenuado com o gate fechado.
// O detector usa pico com release curto (5 ms), filtrado em 40 Hz para ignorar DC/ronco subsônico.
class NoiseGateModule : public Module
{
public:
    explicit NoiseGateModule (juce::AudioProcessorValueTreeState& s)
        : threshold (s.getRawParameterValue (ParamIDs::gateThreshold)),
          hysteresis (s.getRawParameterValue (ParamIDs::gateHysteresis)),
          attack (s.getRawParameterValue (ParamIDs::gateAttack)),
          hold (s.getRawParameterValue (ParamIDs::gateHold)),
          release (s.getRawParameterValue (ParamIDs::gateRelease)),
          range (s.getRawParameterValue (ParamIDs::gateRange)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        sr = spec.sampleRate;
        detRelease = (float) std::exp (-1.0 / (0.005 * sr));
        sidechainHp.setup (sr, 40.0);
        reset();
    }

    void reset() override
    {
        env = 0.0f;
        open = false;
        holdLeft = 0;
        gainDb = range->load();
        sidechainHp.reset();
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        const float openDb   = threshold->load();
        const float closeDb  = openDb - hysteresis->load();
        const float openLin  = juce::Decibels::decibelsToGain (openDb, -200.0f);
        const float closeLin = juce::Decibels::decibelsToGain (closeDb, -200.0f);
        const float floorDb  = range->load();
        const int holdSamples = (int) (hold->load() * 0.001 * sr);
        // Velocidade das rampas em dB por amostra.
        const float span = juce::jmax (1.0f, -floorDb);
        const float attStep = span / (float) juce::jmax (1.0, attack->load() * 0.001 * sr);
        const float relStep = span / (float) juce::jmax (1.0, release->load() * 0.001 * sr);
        const auto ch = block.getNumChannels();

        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            float sc = 0.0f;
            for (size_t c = 0; c < ch; ++c)
                sc += block.getChannelPointer (c)[i];
            const float det = std::abs (sidechainHp.hp (sc / (float) ch));
            env = det > env ? det : env * detRelease;

            if (env >= openLin)       { open = true; holdLeft = holdSamples; }
            else if (env < closeLin)  { if (holdLeft > 0) --holdLeft; else open = false; }
            else if (open)            holdLeft = holdSamples;   // entre os limiares: mantém aberto

            const float target = open ? 0.0f : floorDb;
            if (gainDb < target)      gainDb = juce::jmin (target, gainDb + attStep);
            else if (gainDb > target) gainDb = juce::jmax (target, gainDb - relStep);

            const float g = gainDb <= -89.9f ? 0.0f : juce::Decibels::decibelsToGain (gainDb, -200.0f);
            for (size_t c = 0; c < ch; ++c)
                block.getChannelPointer (c)[i] *= g;
        }
        currentGainDb.store (gainDb);
        isOpen.store (open);
    }

    std::atomic<float> currentGainDb { 0.0f };   // para medidores da interface
    std::atomic<bool> isOpen { false };

private:
    std::atomic<float> *threshold, *hysteresis, *attack, *hold, *release, *range;
    double sr = 48000.0;
    float env = 0.0f, detRelease = 0.99f, gainDb = -80.0f;
    bool open = false;
    int holdLeft = 0;
    gdsp::OnePole sidechainHp;
};
