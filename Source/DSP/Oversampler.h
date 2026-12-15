#pragma once
#include <juce_dsp/juce_dsp.h>

namespace gdsp
{
// Oversampling com fator adaptado à taxa do projeto: o processamento não linear sempre
// roda a ~192 kHz ou mais (ou 384 kHz para os amps), sem gastar CPU à toa em 96/192 kHz.
// Latência inteira (compensada), para alinhar perfeitamente o sinal seco nos crossfades.
class Oversampler
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels, int log2FactorAt48k)
    {
        int f = log2FactorAt48k;
        if (sampleRate > 60000.0)  --f;
        if (sampleRate > 120000.0) --f;
        factorLog2 = juce::jmax (0, f);
        osRate = sampleRate * (double) (1 << factorLog2);

        if (factorLog2 > 0)
        {
            os = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) numChannels, (size_t) factorLog2,
                     juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
            os->initProcessing ((size_t) maxBlock);
        }
        else
            os.reset();
    }

    template <typename Fn>
    void process (juce::dsp::AudioBlock<float>& block, Fn&& fn)
    {
        if (os == nullptr) { fn (block); return; }
        auto up = os->processSamplesUp (block);
        fn (up);
        os->processSamplesDown (block);
    }

    void reset() { if (os) os->reset(); }
    int getLatencySamples() const { return os ? (int) std::lround (os->getLatencyInSamples()) : 0; }
    double getRate() const { return osRate; }
    int getFactor() const { return 1 << factorLog2; }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    int factorLog2 = 0;
    double osRate = 48000.0;
};
}
