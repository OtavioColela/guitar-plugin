#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"
#include "../DSP/Filters.h"

// Equalizador paramétrico de 6 bandas (estilo channel EQ):
//  - cada banda: On, Tipo (Bell, Low/High Shelf, High/Low Pass, Notch), Frequência, Ganho, Q;
//  - High/Low Pass com inclinação de 12, 24, 36 ou 48 dB/oitava (cascata Butterworth;
//    o Q ajusta a ressonância da última seção);
//  - filtros de estado variável (TPT): frequência, ganho e Q suavizados amostra a amostra;
//  - trocar o tipo, a inclinação ou ligar/desligar a banda faz crossfade de 10 ms (sem clique).
class EqModule : public Module
{
public:
    static constexpr int numBands = ParamIDs::eqBands;

    explicit EqModule (juce::AudioProcessorValueTreeState& s)
    {
        for (int b = 0; b < numBands; ++b)
        {
            auto& p = bands[(size_t) b].p;
            p.on    = s.getRawParameterValue (ParamIDs::eq (b + 1, "on"));
            p.type  = s.getRawParameterValue (ParamIDs::eq (b + 1, "type"));
            p.freq  = s.getRawParameterValue (ParamIDs::eq (b + 1, "freq"));
            p.gain  = s.getRawParameterValue (ParamIDs::eq (b + 1, "gain"));
            p.q     = s.getRawParameterValue (ParamIDs::eq (b + 1, "q"));
            p.slope = s.getRawParameterValue (ParamIDs::eq (b + 1, "slope"));
        }
    }

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        fs = spec.sampleRate;
        xfStep = (float) (1.0 / (0.010 * fs));
        for (auto& b : bands)
        {
            b.freq.reset (fs, 0.03); b.gain.reset (fs, 0.03); b.q.reset (fs, 0.03);
        }
        reset();
    }

    void reset() override
    {
        for (auto& b : bands)
        {
            b.freq.setCurrentAndTargetValue (b.p.freq->load());
            b.gain.setCurrentAndTargetValue (b.p.gain->load());
            b.q.setCurrentAndTargetValue (b.p.q->load());
            b.active = 0; b.xf = 1.0f;
            b.chains[0].configure (b.discrete());
            b.chains[0].update (fs, b.freq.getCurrentValue(), b.q.getCurrentValue(), b.gain.getCurrentValue());
            b.chains[0].reset();
        }
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        const auto ch = juce::jmin ((size_t) 2, block.getNumChannels());
        const auto n = block.getNumSamples();

        for (auto& band : bands)
        {
            band.freq.setTargetValue (band.p.freq->load());
            band.gain.setTargetValue (band.p.gain->load());
            band.q.setTargetValue (band.p.q->load());

            const auto d = band.discrete();
            if (! (d == band.chains[(size_t) band.active].cfg) && band.xf >= 1.0f)
            {
                const int next = 1 - band.active;
                band.chains[(size_t) next].configure (d);
                band.chains[(size_t) next].update (fs, band.freq.getCurrentValue(), band.q.getCurrentValue(), band.gain.getCurrentValue());
                band.chains[(size_t) next].reset();
                band.active = next;
                band.xf = 0.0f;
            }

            const bool smoothing = band.freq.isSmoothing() || band.gain.isSmoothing() || band.q.isSmoothing();
            auto& cur = band.chains[(size_t) band.active];
            auto& old = band.chains[(size_t) (1 - band.active)];

            for (size_t i = 0; i < n; ++i)
            {
                if (smoothing)
                {
                    const float f = band.freq.getNextValue(), g = band.gain.getNextValue(), q = band.q.getNextValue();
                    if ((i & 15) == 0) { cur.update (fs, f, q, g); if (band.xf < 1.0f) old.update (fs, f, q, g); }
                }
                float m = 1.0f;
                if (band.xf < 1.0f) { m = band.xf * band.xf * (3.0f - 2.0f * band.xf); band.xf = juce::jmin (1.0f, band.xf + xfStep); }

                for (size_t c = 0; c < ch; ++c)
                {
                    float& s = block.getChannelPointer (c)[i];
                    const float y = cur.process ((int) c, s);
                    s = m >= 1.0f ? y : old.process ((int) c, s) * (1.0f - m) + y * m;
                }
            }
        }
    }

private:
    struct Discrete
    {
        bool on = false; int type = 0, slope = 1;
        bool operator== (const Discrete& o) const { return on == o.on && type == o.type && (slope == o.slope || type < 3 || type > 4); }
    };

    struct Chain
    {
        void configure (const Discrete& d)
        {
            cfg = d;
            if (! d.on) n = 0;
            else if (d.type == 3 || d.type == 4) n = d.slope + 1;   // HP/LP: 1 a 4 seções de 2ª ordem
            else n = 1;
        }

        void update (double fs, float freq, float q, float gainDb)
        {
            using T = gdsp::Svf::Type;
            for (int k = 0; k < n; ++k)
            {
                T t = T::Bell; double qq = q; double g = gainDb;
                switch (cfg.type)
                {
                    case 0: t = T::Bell; break;
                    case 1: t = T::LowShelf; qq = juce::jmin (q, 2.0f); break;
                    case 2: t = T::HighShelf; qq = juce::jmin (q, 2.0f); break;
                    case 3: case 4:
                    {
                        t = cfg.type == 3 ? T::HighPass : T::LowPass;
                        // Q de cada seção para uma resposta Butterworth de ordem 2n
                        qq = 1.0 / (2.0 * std::cos ((2.0 * (k + 1) - 1.0) * gdsp::pi / (4.0 * n)));
                        if (k == n - 1) qq *= q / 0.7071;   // ressonância ajustável na última seção
                        g = 0.0;
                        break;
                    }
                    case 5: t = T::Notch; break;
                    default: break;
                }
                for (auto& chf : f) chf[(size_t) k].setup (t, fs, freq, qq, g);
            }
        }

        inline float process (int ch, float x) noexcept
        {
            for (int k = 0; k < n; ++k) x = f[(size_t) ch][(size_t) k].process (x);
            return x;
        }

        void reset() { for (auto& c : f) for (auto& s : c) s.reset(); }

        Discrete cfg;
        int n = 0;
        std::array<std::array<gdsp::Svf, 4>, 2> f;
    };

    struct Band
    {
        struct { std::atomic<float> *on, *type, *freq, *gain, *q, *slope; } p {};
        Discrete discrete() const
        {
            return { p.on->load() > 0.5f, juce::jlimit (0, 5, (int) std::lround (p.type->load())),
                     juce::jlimit (0, 3, (int) std::lround (p.slope->load())) };
        }
        std::array<Chain, 2> chains;
        int active = 0;
        float xf = 1.0f;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> freq { 1000.0f }, q { 0.7f };
        juce::SmoothedValue<float> gain;
    };

    std::array<Band, numBands> bands;
    double fs = 48000.0;
    float xfStep = 0.002f;
};
