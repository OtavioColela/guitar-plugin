#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"
#include "../DSP/Filters.h"
#include "../DSP/DelayLine.h"

// Chorus inspirado nos pedais analógicos de chorus com BBD (bucket brigade):
//  - atraso base de 7 ms modulado por LFO senoidal (até ±4 ms de profundidade);
//  - LFO em fase oposta no canal direito: chorus estéreo amplo;
//  - Tone: passa-baixas no sinal molhado (o BBD tem banda limitada), leve saturação do BBD;
//  - Effect Level: volume do efeito; Mix: equilíbrio seco/molhado.
class ChorusModule : public Module
{
public:
    explicit ChorusModule (juce::AudioProcessorValueTreeState& s)
        : rate (s.getRawParameterValue (ParamIDs::chRate)), depth (s.getRawParameterValue (ParamIDs::chDepth)),
          tone (s.getRawParameterValue (ParamIDs::chTone)), level (s.getRawParameterValue (ParamIDs::chLevel)),
          mix (s.getRawParameterValue (ParamIDs::chMix)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        fs = spec.sampleRate;
        for (auto& d : lines) d.prepare ((int) (0.03 * fs));
        rateS.reset (fs, 0.05); depthS.reset (fs, 0.05); levelS.reset (fs, 0.03); mixS.reset (fs, 0.03); toneS.reset (fs, 0.05);
        reset();
    }

    void reset() override
    {
        for (auto& d : lines) d.reset();
        for (auto& f : toneLp) f.reset();
        for (auto& f : bbdLp) f.reset();
        phase = 0.0;
        rateS.setCurrentAndTargetValue (rate->load());
        depthS.setCurrentAndTargetValue (depth->load() * 0.01f);
        levelS.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (level->load()));
        mixS.setCurrentAndTargetValue (mix->load() * 0.01f);
        toneS.setCurrentAndTargetValue (toneHz());
        setTone (toneS.getCurrentValue());
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        rateS.setTargetValue (rate->load());
        depthS.setTargetValue (depth->load() * 0.01f);
        levelS.setTargetValue (juce::Decibels::decibelsToGain (level->load()));
        mixS.setTargetValue (mix->load() * 0.01f);
        toneS.setTargetValue (toneHz());
        const auto ch = juce::jmin ((size_t) 2, block.getNumChannels());
        const float base = (float) (0.007 * fs), maxDepth = (float) (0.004 * fs);

        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            if ((i & 31) == 0) setTone (toneS.getNextValue()); else toneS.getNextValue();
            phase += rateS.getNextValue() / fs;
            if (phase >= 1.0) phase -= 1.0;
            const float lfo = (float) std::sin (2.0 * gdsp::pi * phase);
            const float dpt = depthS.getNextValue() * maxDepth;
            const float lvl = levelS.getNextValue();
            float dryG, wetG;
            gdsp::mixGains (mixS.getNextValue(), dryG, wetG);

            for (size_t c = 0; c < ch; ++c)
            {
                float* d = block.getChannelPointer (c);
                const float x = d[i];
                lines[c].push (x);
                const float mod = c == 0 ? lfo : -lfo;
                float w = lines[c].read (base + dpt * mod);
                w = toneLp[c].lp (bbdLp[c].lp (gdsp::softClip2 (w * 1.2f) / 1.2f));
                d[i] = x * dryG + w * wetG * lvl;
            }
        }
    }

private:
    float toneHz() const { return 2000.0f * std::pow (6.0f, tone->load() / 10.0f); }   // 2 kHz a 12 kHz
    void setTone (float hz) { for (auto& f : toneLp) f.setup (fs, hz); for (auto& f : bbdLp) f.setup (fs, 9000.0); }

    std::atomic<float> *rate, *depth, *tone, *level, *mix;
    double fs = 48000.0, phase = 0.0;
    std::array<gdsp::FracDelay, 2> lines;
    std::array<gdsp::OnePole, 2> toneLp, bbdLp;
    juce::SmoothedValue<float> rateS, depthS, mixS;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelS { 1.0f }, toneS { 6000.0f };
};
