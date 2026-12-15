#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"
#include "../DSP/CabIRGenerator.h"

// Gabinete + falante + microfone por convolução (latência zero, partições não uniformes).
// Quando um parâmetro muda, uma thread de fundo gera a nova IR e a convolução faz crossfade
// para ela: a thread de áudio nunca calcula FFT de IR nem aloca memória.
class CabModule : public Module
{
public:
    explicit CabModule (juce::AudioProcessorValueTreeState& s)
        : cabP (s.getRawParameterValue (ParamIDs::cabType)), spkP (s.getRawParameterValue (ParamIDs::cabSpeaker)),
          micP (s.getRawParameterValue (ParamIDs::cabMic)), posP (s.getRawParameterValue (ParamIDs::cabPosition)),
          distP (s.getRawParameterValue (ParamIDs::cabDistance)), levelP (s.getRawParameterValue (ParamIDs::cabLevel)),
          worker (*this) {}

    ~CabModule() override { worker.stopThread (2000); }

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        worker.stopThread (2000);
        sampleRate = spec.sampleRate;
        conv.prepare (spec);
        level.reset (spec.sampleRate, 0.03);
        level.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (levelP->load()));

        const auto s = readSettings();
        requested.store (s);
        loadIR (s);                       // IR inicial gerada já no prepare (fora da thread de áudio)
        requestVersion = doneVersion = 1;
        lastSent = s;
        worker.startThread (juce::Thread::Priority::low);
    }

    void reset() override { conv.reset(); }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        const auto s = readSettings();
        if (! (s == lastSent))
        {
            lastSent = s;
            requested.store (s);
            requestVersion.fetch_add (1);
        }

        conv.process (juce::dsp::ProcessContextReplacing<float> (block));

        level.setTargetValue (juce::Decibels::decibelsToGain (levelP->load()));
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            const float g = level.getNextValue();
            for (size_t c = 0; c < block.getNumChannels(); ++c)
                block.getChannelPointer (c)[i] *= g;
        }
    }

    // Para testes / render offline: espera a thread terminar de gerar a IR pedida.
    bool waitUntilIRGenerated (int timeoutMs) const
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (doneVersion.load() != requestVersion.load())
        {
            if (juce::Time::getMillisecondCounter() > end) return false;
            juce::Thread::sleep (2);
        }
        return true;
    }

private:
    // Settings em um atomic de 64 bits seria apertado; usamos um spin simples com sequência.
    struct AtomicSettings
    {
        void store (const gdsp::CabSettings& s) { seq.fetch_add (1); value = s; seq.fetch_add (1); }
        gdsp::CabSettings load() const
        {
            gdsp::CabSettings s;
            for (;;)
            {
                const int a = seq.load();
                if (a & 1) continue;
                s = value;
                if (seq.load() == a) return s;
            }
        }
        std::atomic<int> seq { 0 };
        gdsp::CabSettings value;
    };

    gdsp::CabSettings readSettings() const
    {
        gdsp::CabSettings s;
        s.cab = (int) std::lround (cabP->load());
        s.speaker = (int) std::lround (spkP->load());
        s.mic = (int) std::lround (micP->load());
        s.position = std::round (posP->load()) * 0.01f;            // resolução de 1%
        s.distanceCm = std::round (distP->load() * 4.0f) * 0.25f;  // resolução de 2,5 mm
        return s;
    }

    void loadIR (const gdsp::CabSettings& s)
    {
        auto ir = gdsp::CabIRGenerator::generate (sampleRate, s);
        juce::AudioBuffer<float> buf (1, (int) ir.size());
        buf.copyFrom (0, 0, ir.data(), (int) ir.size());
        conv.loadImpulseResponse (std::move (buf), sampleRate, juce::dsp::Convolution::Stereo::no,
                                  juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    }

    struct Worker : juce::Thread
    {
        explicit Worker (CabModule& m) : juce::Thread ("Cab IR generator"), owner (m) {}
        void run() override
        {
            while (! threadShouldExit())
            {
                const int v = owner.requestVersion.load();
                if (v != owner.doneVersion.load())
                {
                    owner.loadIR (owner.requested.load());
                    owner.doneVersion.store (v);
                }
                else
                    wait (10);
            }
        }
        CabModule& owner;
    };

    std::atomic<float> *cabP, *spkP, *micP, *posP, *distP, *levelP;
    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 128 } };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> level { 1.0f };
    double sampleRate = 48000.0;
    AtomicSettings requested;
    gdsp::CabSettings lastSent;
    std::atomic<int> requestVersion { 0 }, doneVersion { 0 };
    Worker worker;
};
