#pragma once
#include "../Source/PluginProcessor.h"
#include <iostream>
#include <functional>

// Mini framework de testes (sem dependências externas, roda igual em Mac/Windows/Linux).
namespace test
{
    inline int failures = 0, passes = 0;

    inline void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
        (ok ? passes : failures)++;
    }

    inline void section (const juce::String& name) { std::cout << "\n== " << name << " ==" << std::endl; }

    inline void setParam (GuitarAudioProcessor& p, const char* id, float realValue)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (realValue));
    }

    // Sinal de teste parecido com guitarra: duas cordas Karplus-Strong + ataque.
    inline juce::AudioBuffer<float> pluckedString (double sr, double seconds, float amp = 0.3f)
    {
        juce::AudioBuffer<float> buf (1, (int) (sr * seconds));
        buf.clear();
        juce::Random rng (42);
        for (float f : { 82.41f, 110.0f, 146.83f })
        {
            const int period = juce::jmax (2, (int) (sr / f));
            std::vector<float> line ((size_t) period);
            for (auto& s : line) s = rng.nextFloat() * 2.0f - 1.0f;
            for (int n = 0, i = 0; n < buf.getNumSamples(); ++n, i = (i + 1) % period)
            {
                const int j = (i + 1) % period;
                const float out = line[(size_t) i];
                line[(size_t) i] = 0.997f * 0.5f * (line[(size_t) i] + line[(size_t) j]);
                buf.addSample (0, n, amp * out / 3.0f);
            }
        }
        return buf;
    }

    inline juce::AudioBuffer<float> sine (double sr, double seconds, float freq, float amp, int channels = 1)
    {
        juce::AudioBuffer<float> buf (channels, (int) (sr * seconds));
        for (int n = 0; n < buf.getNumSamples(); ++n)
            for (int c = 0; c < channels; ++c)
                buf.setSample (c, n, amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * n / sr));
        return buf;
    }

    // Processa um buffer pelo plugin em blocos. 'perBlock' roda antes de cada bloco (automação).
    inline void run (GuitarAudioProcessor& p, juce::AudioBuffer<float>& audio, int blockSize,
                     std::function<void (int pos)> perBlock = {})
    {
        juce::MidiBuffer midi;
        const int ch = audio.getNumChannels();
        for (int pos = 0; pos < audio.getNumSamples(); pos += blockSize)
        {
            if (perBlock) perBlock (pos);
            const int n = juce::jmin (blockSize, audio.getNumSamples() - pos);
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), ch, pos, n);
            p.processBlock (view, midi);
        }
    }

    // cleanChain = true: desliga amp e gabinete (ligados por padrão) para testar só a engine.
    inline std::unique_ptr<GuitarAudioProcessor> makeProcessor (double sr, int block, int numIn, int numOut, bool cleanChain = true)
    {
        auto p = std::make_unique<GuitarAudioProcessor>();
        if (cleanChain)
        {
            setParam (*p, ParamIDs::ampOn, 0.0f);
            setParam (*p, ParamIDs::cabOn, 0.0f);
        }
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add  (numIn  == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        layout.outputBuses.add (numOut == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        p->setBusesLayout (layout);
        p->setRateAndBufferSizeDetails (sr, block);
        p->prepareToPlay (sr, block);
        return p;
    }

    inline bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int n = 0; n < b.getNumSamples(); ++n)
                if (! std::isfinite (b.getSample (c, n))) return false;
        return true;
    }

    // Maior "salto" (2ª diferença) do sinal: cliques aparecem como picos aqui.
    inline float maxSecondDiff (const juce::AudioBuffer<float>& b, int ch, int start = 2)
    {
        float m = 0.0f;
        const float* d = b.getReadPointer (ch);
        for (int n = juce::jmax (2, start); n < b.getNumSamples(); ++n)
            m = juce::jmax (m, std::abs (d[n] - 2.0f * d[n - 1] + d[n - 2]));
        return m;
    }
}
