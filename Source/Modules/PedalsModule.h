#pragma once
#include "../Engine/ModuleSlot.h"
#include "../Engine/Params.h"
#include "../DSP/Filters.h"
#include "../DSP/Oversampler.h"

// ---------------------------------------------------------------------------------------------
// OVERDRIVE — modelado no circuito clássico de overdrive com diodos na realimentação do op-amp:
//  - o ramo de clipagem passa por um passa-altas de ~720 Hz (o grave não satura, fica firme);
//  - saída = sinal limpo + parte clipada (por isso o "mid hump" e a preservação da dinâmica);
//  - ganho do op-amp 1 + (51k + Drive)/4.7k (≈ 21 a 41 dB), com limitação de banda do op-amp;
//  - Tone: filtro passa-baixas ativo; Clipping: diodos simétricos ou assimétricos (harmônicos pares).
// ---------------------------------------------------------------------------------------------
class OverdrivePedal : public Module
{
public:
    explicit OverdrivePedal (juce::AudioProcessorValueTreeState& s)
        : drive (s.getRawParameterValue (ParamIDs::odDrive)), tone (s.getRawParameterValue (ParamIDs::odTone)),
          level (s.getRawParameterValue (ParamIDs::odLevel)), clip (s.getRawParameterValue (ParamIDs::odClip)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        os.prepare (spec.sampleRate, (int) spec.maximumBlockSize, (int) spec.numChannels, 2);
        fs = os.getRate();
        inHp.setup (fs, 20.0);
        clipHp.setup (fs, 720.0);
        opampLp.setup (fs, 9000.0);
        dc.setup (fs, 8.0);
        gain.reset (fs, 0.03);
        outLevel.reset (fs, 0.03);
        toneFreq.reset (fs, 0.03);
        reset();
    }

    void reset() override
    {
        os.reset(); inHp.reset(); clipHp.reset(); opampLp.reset(); toneLp.reset(); dc.reset();
        gain.setCurrentAndTargetValue (targetGain());
        outLevel.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (level->load()));
        toneFreq.setCurrentAndTargetValue (targetTone());
        toneLp.setup (fs, toneFreq.getCurrentValue());
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        gain.setTargetValue (targetGain());
        outLevel.setTargetValue (juce::Decibels::decibelsToGain (level->load()));
        toneFreq.setTargetValue (targetTone());
        const bool asym = clip->load() > 0.5f;
        const float kneePos = 0.35f, kneeNeg = asym ? 0.6f : 0.35f;

        os.process (block, [&] (juce::dsp::AudioBlock<float>& b)
        {
            float* d = b.getChannelPointer (0);
            for (size_t i = 0; i < b.getNumSamples(); ++i)
            {
                if ((i & 31) == 0) toneLp.setup (fs, toneFreq.getNextValue());
                else toneFreq.getNextValue();

                const float x = inHp.hp (d[i]);
                const float v = opampLp.lp (gain.getNextValue() * clipHp.hp (x));
                const float c = v >= 0.0f ? kneePos * gdsp::tanhFast (v / kneePos) : kneeNeg * gdsp::tanhFast (v / kneeNeg);
                float y = toneLp.lp (x + c);
                d[i] = dc.process (y) * outLevel.getNextValue();
            }
        });
    }

    int getLatencySamples() const override { return os.getLatencySamples(); }

private:
    float targetGain() const
    {
        const float d = juce::jlimit (0.0f, 1.0f, drive->load() / 10.0f);
        return 1.0f + (51e3f + 500e3f * d * d) / 4.7e3f;   // potenciômetro log de 500k
    }
    float targetTone() const { return 700.0f * std::pow (14000.0f / 700.0f, tone->load() / 10.0f); }

    std::atomic<float> *drive, *tone, *level, *clip;
    gdsp::Oversampler os;
    double fs = 192000.0;
    gdsp::OnePole inHp, clipHp, opampLp, toneLp;
    gdsp::DcBlocker dc;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gain { 12.0f }, outLevel { 1.0f }, toneFreq { 3000.0f };
};

// ---------------------------------------------------------------------------------------------
// DISTORTION — modelado no circuito clássico de distorção com op-amp de ganho muito alto e
// diodos de clipagem para o terra (clipagem dura):
//  - ganho de 6 a 66 dB, com a banda do op-amp caindo conforme o ganho sobe (como no circuito);
//  - Tone: filtro passa-baixas variável na saída (475 Hz a 20 kHz);
//  - Blend: mistura o sinal limpo com o distorcido (útil para manter o ataque e o grave).
// ---------------------------------------------------------------------------------------------
class DistortionPedal : public Module
{
public:
    explicit DistortionPedal (juce::AudioProcessorValueTreeState& s)
        : drive (s.getRawParameterValue (ParamIDs::distGain)), tone (s.getRawParameterValue (ParamIDs::distTone)),
          level (s.getRawParameterValue (ParamIDs::distLevel)), blend (s.getRawParameterValue (ParamIDs::distBlend)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        os.prepare (spec.sampleRate, (int) spec.maximumBlockSize, (int) spec.numChannels, 3);
        fs = os.getRate();
        inHp.setup (fs, 70.0);
        postLp.setup (fs, 12000.0);
        dc.setup (fs, 8.0);
        gain.reset (fs, 0.03);
        outLevel.reset (fs, 0.03);
        toneFreq.reset (fs, 0.03);
        mix.reset (fs, 0.03);
        reset();
    }

    void reset() override
    {
        os.reset(); inHp.reset(); gbwLp.reset(); toneLp.reset(); postLp.reset(); dc.reset(); clipper.reset();
        gain.setCurrentAndTargetValue (targetGain());
        outLevel.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (level->load()));
        toneFreq.setCurrentAndTargetValue (targetTone());
        mix.setCurrentAndTargetValue (blend->load() * 0.01f);
        updateFilters (gain.getCurrentValue(), toneFreq.getCurrentValue());
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        gain.setTargetValue (targetGain());
        outLevel.setTargetValue (juce::Decibels::decibelsToGain (level->load()));
        toneFreq.setTargetValue (targetTone());
        mix.setTargetValue (blend->load() * 0.01f);

        os.process (block, [&] (juce::dsp::AudioBlock<float>& b)
        {
            float* d = b.getChannelPointer (0);
            for (size_t i = 0; i < b.getNumSamples(); ++i)
            {
                const float g = gain.getNextValue();
                const float tf = toneFreq.getNextValue();
                if ((i & 31) == 0) updateFilters (g, tf);

                const float dry = d[i];
                const float v = gbwLp.lp (g * inHp.hp (dry));
                float wet = 0.5f * clipper.process (v * 2.0f);   // diodos para o terra
                wet = postLp.lp (toneLp.lp (wet));
                const float m = mix.getNextValue();
                d[i] = dc.process (dry + m * (wet * 0.9f - dry)) * outLevel.getNextValue();
            }
        });
    }

    int getLatencySamples() const override { return os.getLatencySamples(); }

private:
    void updateFilters (float g, float tf)
    {
        // Produto ganho-banda do op-amp: quanto mais ganho, menos banda antes da clipagem.
        gbwLp.setup (fs, juce::jlimit (1500.0, 20000.0, 1.2e6 / (double) g));
        toneLp.setup (fs, tf);
    }
    float targetGain() const { return juce::Decibels::decibelsToGain (6.0f + 6.0f * drive->load()); }
    float targetTone() const { return 475.0f * std::pow (20000.0f / 475.0f, tone->load() / 10.0f); }

    std::atomic<float> *drive, *tone, *level, *blend;
    gdsp::Oversampler os;
    double fs = 192000.0;
    gdsp::OnePole inHp, gbwLp, toneLp, postLp;
    gdsp::DcBlocker dc;
    gdsp::TanhADAA clipper;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gain { 2.0f }, outLevel { 1.0f }, toneFreq { 3000.0f };
    juce::SmoothedValue<float> mix;
};

// ---------------------------------------------------------------------------------------------
// Seção de pedais: os dois funcionam juntos, cada um com On/Off próprio (crossfade sem clique),
// em qualquer ordem. A troca de ordem faz um fade rápido (8 ms) para não estalar.
// ---------------------------------------------------------------------------------------------
class PedalsModule : public Module
{
public:
    explicit PedalsModule (juce::AudioProcessorValueTreeState& s)
        : od (std::make_unique<OverdrivePedal> (s), s.getRawParameterValue (ParamIDs::odOn)),
          dist (std::make_unique<DistortionPedal> (s), s.getRawParameterValue (ParamIDs::distOn)),
          order (s.getRawParameterValue (ParamIDs::pedalOrder)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        od.prepare (spec.sampleRate, (int) spec.maximumBlockSize, (int) spec.numChannels);
        dist.prepare (spec.sampleRate, (int) spec.maximumBlockSize, (int) spec.numChannels);
        fadeStep = (float) (1.0 / (0.008 * spec.sampleRate));
        reset();
    }

    void reset() override
    {
        od.reset(); dist.reset();
        currentOrder = order->load() > 0.5f ? 1 : 0;
        fade = 1.0f; fadingOut = false;
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        const int wanted = order->load() > 0.5f ? 1 : 0;
        if (wanted != currentOrder && ! fadingOut)
        {
            if (! od.isEnabled() && ! dist.isEnabled()) currentOrder = wanted;   // nada tocando: troca direto
            else fadingOut = true;
        }

        if (currentOrder == 0) { od.process (block); dist.process (block); }
        else                   { dist.process (block); od.process (block); }

        if (fadingOut || fade < 1.0f)
        {
            for (size_t i = 0; i < block.getNumSamples(); ++i)
            {
                fade = fadingOut ? juce::jmax (0.0f, fade - fadeStep) : juce::jmin (1.0f, fade + fadeStep);
                for (size_t c = 0; c < block.getNumChannels(); ++c)
                    block.getChannelPointer (c)[i] *= fade;
            }
            if (fadingOut && fade <= 0.0f)
            {
                currentOrder = wanted;   // troca com o sinal em silêncio; o próximo bloco faz o fade-in
                fadingOut = false;
            }
        }
    }

    int getLatencySamples() const override { return od.getLatencySamples() + dist.getLatencySamples(); }

private:
    ModuleSlot od, dist;
    std::atomic<float>* order;
    int currentOrder = 0;
    float fade = 1.0f, fadeStep = 0.001f;
    bool fadingOut = false;
};
