#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"
#include "../DSP/Filters.h"
#include "../DSP/DelayLine.h"

// Reverb algorítmico:
//  - Room / Hall / Plate / Chamber: rede de atraso com realimentação (FDN) de 8 linhas e matriz
//    de Householder, difusores de entrada (allpass), reflexões iniciais (Room/Chamber),
//    modulação lenta das linhas (cauda sem som metálico) e absorção por linha calculada para que
//    o tempo de decaimento (RT60) seja exatamente o do knob Decay; Damping encurta só os agudos.
//  - Spring: duas molas simuladas com cadeia dispersiva de allpass dentro do laço de realimentação
//    (o "chirp"/"boing" característico), banda limitada como a mola real.
class ReverbModule : public Module
{
public:
    enum Type { Room = 0, Hall, Plate, Chamber, Spring };

    explicit ReverbModule (juce::AudioProcessorValueTreeState& s)
        : type (s.getRawParameterValue (ParamIDs::rvType)), decay (s.getRawParameterValue (ParamIDs::rvDecay)),
          preDelay (s.getRawParameterValue (ParamIDs::rvPreDelay)), size (s.getRawParameterValue (ParamIDs::rvSize)),
          damping (s.getRawParameterValue (ParamIDs::rvDamping)), diffusion (s.getRawParameterValue (ParamIDs::rvDiffusion)),
          modulation (s.getRawParameterValue (ParamIDs::rvModulation)), lowCut (s.getRawParameterValue (ParamIDs::rvLowCut)),
          highCut (s.getRawParameterValue (ParamIDs::rvHighCut)), width (s.getRawParameterValue (ParamIDs::rvWidth)),
          dry (s.getRawParameterValue (ParamIDs::rvDry)), wet (s.getRawParameterValue (ParamIDs::rvWet)),
          mix (s.getRawParameterValue (ParamIDs::rvMix)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        fs = spec.sampleRate;
        pre.prepare ((int) (0.36 * fs));
        for (auto& l : lines) l.prepare ((int) (0.16 * fs));
        for (auto& a : diffusers) a.prepare ((int) (0.03 * fs));
        for (auto& sp : springs) { sp.loop.prepare ((int) (0.08 * fs)); }
        dryS.reset (fs, 0.03); wetS.reset (fs, 0.03); mixS.reset (fs, 0.03); widthS.reset (fs, 0.03);
        preS.reset (fs, 0.08);
        reset();
    }

    void reset() override
    {
        pre.reset();
        for (auto& l : lines) l.reset();
        for (auto& a : diffusers) a.reset();
        for (auto& f : absorb) f = 0.0f;
        for (auto& sp : springs) sp.reset();
        for (auto& f : springOutLp) f.reset();
        for (auto& f : outHp) f.reset();
        for (auto& f : outLp) f.reset();
        for (int i = 0; i < 8; ++i) lfoPhase[(size_t) i] = i / 8.0;
        currentType = -1;
        dryS.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (dry->load(), -60.0f));
        wetS.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (wet->load(), -60.0f));
        mixS.setCurrentAndTargetValue (mix->load() * 0.01f);
        widthS.setCurrentAndTargetValue (width->load() * 0.01f);
        preS.setCurrentAndTargetValue (preDelaySamples());
        updateParams (true);
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        updateParams (false);
        dryS.setTargetValue (juce::Decibels::decibelsToGain (dry->load(), -60.0f));
        wetS.setTargetValue (juce::Decibels::decibelsToGain (wet->load(), -60.0f));
        mixS.setTargetValue (mix->load() * 0.01f);
        widthS.setTargetValue (width->load() * 0.01f);
        preS.setTargetValue (preDelaySamples());

        const bool stereo = block.getNumChannels() >= 2;
        float* L = block.getChannelPointer (0);
        float* R = stereo ? block.getChannelPointer (1) : L;
        static constexpr float sL[8] = { 1, 1, 1, 1, -1, -1, -1, -1 };
        static constexpr float sR[8] = { 1, -1, 1, -1, 1, -1, 1, -1 };
        static constexpr float sIn[8] = { 1, -1, 1, -1, -1, 1, -1, 1 };

        for (size_t n = 0; n < block.getNumSamples(); ++n)
        {
            const float inL = L[n], inR = R[n];
            pre.push (0.5f * (inL + inR));
            const float pd = preS.getNextValue();
            const float x = pre.read (pd);
            float wl = 0.0f, wr = 0.0f;

            if (currentType == Spring)
            {
                wl = springOutLp[0].process (springs[0].process (x));
                wr = springOutLp[1].process (springs[1].process (x));
            }
            else
            {
                // Difusão de entrada (4 allpass em série)
                float d = x;
                for (int k = 0; k < 4; ++k) d = diffusers[(size_t) k].process (d, diffGain, diffLen[(size_t) k]);

                // FDN 8x8
                std::array<float, 8> o;
                float sum = 0.0f;
                for (int i = 0; i < 8; ++i)
                {
                    lfoPhase[(size_t) i] += lfoInc[(size_t) i];
                    if (lfoPhase[(size_t) i] >= 1.0) lfoPhase[(size_t) i] -= 1.0;
                    const float m = modDepth * (float) std::sin (2.0 * gdsp::pi * lfoPhase[(size_t) i]);
                    const float raw = lines[(size_t) i].read (lineLen[(size_t) i] + m);
                    absorb[(size_t) i] = gDc[(size_t) i] * (1.0f - bAbs[(size_t) i]) * raw + bAbs[(size_t) i] * absorb[(size_t) i];
                    o[(size_t) i] = absorb[(size_t) i];
                    sum += o[(size_t) i];
                }
                const float hh = sum * 0.25f;   // Householder: I - (2/N) * 11ᵀ
                for (int i = 0; i < 8; ++i)
                {
                    lines[(size_t) i].push (o[(size_t) i] - hh + sIn[i] * d * 0.5f);
                    wl += sL[i] * o[(size_t) i];
                    wr += sR[i] * o[(size_t) i];
                }
                wl *= 0.35f; wr *= 0.35f;

                // Reflexões iniciais
                if (erLevel > 0.0f)
                    for (int k = 0; k < 6; ++k)
                    {
                        wl += erLevel * erGain[(size_t) k] * pre.read (pd + erL[(size_t) k]);
                        wr += erLevel * erGain[(size_t) k] * pre.read (pd + erR[(size_t) k]);
                    }
            }

            wl = outLp[0].process (outHp[0].process (wl));
            wr = outLp[1].process (outHp[1].process (wr));

            // Largura estéreo (M/S)
            const float w = widthS.getNextValue();
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * w;
            wl = mid + side; wr = mid - side;

            float mDry, mWet;
            gdsp::mixGains (mixS.getNextValue(), mDry, mWet);
            const float dg = dryS.getNextValue() * mDry, wg = wetS.getNextValue() * mWet;
            L[n] = inL * dg + wl * wg;
            if (stereo) R[n] = inR * dg + wr * wg;
        }
    }

    // Para testes: RT60 configurado internamente.
    float getConfiguredDecaySeconds() const { return lastDecay; }

private:
    struct Allpass
    {
        void prepare (int maxLen) { d.prepare (maxLen); }
        void reset() { d.reset(); }
        inline float process (float x, float g, float len) noexcept
        {
            const float z = d.read (len);
            const float v = x + g * z;
            d.push (v);
            return z - g * v;
        }
        gdsp::FracDelay d;
    };

    // Mola: laço de realimentação com cadeia dispersiva de allpass de 1ª ordem (chirp).
    struct SpringTank
    {
        void reset() { loop.reset(); for (auto& s : apX) s = 0; for (auto& s : apY) s = 0; lp.reset(); hp.reset(); fbState = 0; }
        void setup (double fs, float lenSamples, float decaySec, float dampHz)
        {
            len = lenSamples;
            g = (float) std::pow (10.0, -3.0 * lenSamples / (fs * juce::jmax (0.1f, decaySec)));
            lp.setup (fs, dampHz);
            hp.setup (fs, 120.0);
        }
        inline float process (float x) noexcept
        {
            float y = loop.read (len);
            for (int k = 0; k < 16; ++k)   // allpass de 1ª ordem em cascata: dispersão
            {
                const float out = a * y + apX[(size_t) k] - a * apY[(size_t) k];
                apX[(size_t) k] = y; apY[(size_t) k] = out; y = out;
            }
            y = hp.hp (lp.lp (y));
            fbState = y;
            loop.push (x + g * y);
            return y;
        }
        gdsp::FracDelay loop;
        std::array<float, 16> apX {}, apY {};
        gdsp::OnePole lp, hp;
        float len = 1000.0f, g = 0.5f, a = 0.6f, fbState = 0.0f;
    };

    float preDelaySamples() const { return (float) juce::jmax (1.0, preDelay->load() * 0.001 * fs); }

    void updateParams (bool force)
    {
        const int t = juce::jlimit (0, 4, (int) std::lround (type->load()));
        const float dec = decay->load(), sz = size->load() * 0.01f, dmp = damping->load() * 0.01f;
        const float dif = diffusion->load() * 0.01f, mod = modulation->load() * 0.01f;
        const float lc = lowCut->load(), hc = highCut->load();
        if (! force && t == currentType && dec == lastDecay && sz == lastSize && dmp == lastDamp
            && dif == lastDiff && mod == lastMod && lc == lastLc && hc == lastHc)
            return;

        if (t != currentType && currentType >= 0)
        {
            // Trocar de algoritmo limpa a cauda anterior (evita ressonâncias estranhas na transição).
            for (auto& l : lines) l.reset();
            for (auto& sp : springs) sp.reset();
            for (auto& f : absorb) f = 0.0f;
        }
        currentType = t; lastDecay = dec; lastSize = sz; lastDamp = dmp; lastDiff = dif; lastMod = mod; lastLc = lc; lastHc = hc;

        static constexpr float lens[4][8] = {
            { 7.3f, 9.1f, 11.7f, 13.3f, 15.9f, 17.6f, 19.7f, 22.3f },     // Room
            { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.9f, 71.9f, 79.1f },   // Hall
            { 9.8f, 12.3f, 14.9f, 17.1f, 19.9f, 23.6f, 27.2f, 31.0f },    // Plate
            { 12.1f, 15.3f, 18.7f, 21.4f, 25.2f, 28.6f, 31.9f, 35.3f } }; // Chamber
        static constexpr float modMs[4] = { 0.15f, 0.9f, 0.5f, 0.3f };
        static constexpr float erLv[4] = { 0.55f, 0.15f, 0.0f, 0.35f };

        const float scale = 0.4f + 1.2f * sz;
        const float hfRatio = 1.0f - 0.9f * dmp;                          // RT60 em 5 kHz / RT60 no grave
        for (auto& f : outHp) f.setup (gdsp::Svf::Type::HighPass, fs, lc, 0.707);
        for (auto& f : outLp) f.setup (gdsp::Svf::Type::LowPass, fs, hc, 0.707);

        if (t == Spring)
        {
            for (auto& f : springOutLp) f.setup (gdsp::Svf::Type::LowPass, fs, 4500.0 * (1.0 - 0.4 * dmp), 0.6);   // transdutores da mola
            springs[0].setup (fs, (float) (0.031 * fs * scale), dec, 4200.0f * (1.0f - 0.5f * dmp));
            springs[1].setup (fs, (float) (0.037 * fs * scale), dec, 4000.0f * (1.0f - 0.5f * dmp));
            return;
        }

        for (int i = 0; i < 8; ++i)
        {
            const float L = lens[t][i] * 0.001f * (float) fs * scale;
            lineLen[(size_t) i] = L;
            // Absorção de 1 polo por linha: ganho g no grave (RT60 = Decay) e ganho gh em 5 kHz
            // (RT60 = Decay x razão do Damping). Resolve |H(5 kHz)| = gh para o polo b.
            const double g = std::pow (10.0, -3.0 * L / (fs * dec));
            const double gh = std::pow (10.0, -3.0 * L / (fs * dec * hfRatio));
            const double c = std::cos (2.0 * gdsp::pi * juce::jmin (5000.0, 0.4 * fs) / fs);
            const double Aq = g * g - gh * gh, Bq = g * g - gh * gh * c;
            gDc[(size_t) i] = (float) g;
            bAbs[(size_t) i] = Aq <= 1e-12 ? 0.0f : (float) ((Bq - std::sqrt (juce::jmax (0.0, Bq * Bq - Aq * Aq))) / Aq);
            lfoInc[(size_t) i] = (0.25 + 0.13 * i) / fs;
        }
        modDepth = mod * modMs[t] * 0.001f * (float) fs;

        const float diffBase = t == Plate ? 0.78f : 0.7f;
        diffGain = diffBase * dif;
        static constexpr float dl[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
        for (int k = 0; k < 4; ++k) diffLen[(size_t) k] = dl[k] * 0.001f * (float) fs * (t == Plate ? 0.6f : 1.0f);

        erLevel = erLv[t] * (0.5f + 0.5f * dif);
        static constexpr float eL[6] = { 4.3f, 8.9f, 13.1f, 17.7f, 23.3f, 29.1f };
        static constexpr float eR[6] = { 5.1f, 10.3f, 14.7f, 19.9f, 25.1f, 31.7f };
        for (int k = 0; k < 6; ++k)
        {
            erL[(size_t) k] = eL[k] * 0.001f * (float) fs * scale;
            erR[(size_t) k] = eR[k] * 0.001f * (float) fs * scale;
            erGain[(size_t) k] = 0.6f * std::pow (0.75f, (float) k);
        }
    }

    std::atomic<float> *type, *decay, *preDelay, *size, *damping, *diffusion, *modulation, *lowCut, *highCut, *width, *dry, *wet, *mix;
    double fs = 48000.0;
    gdsp::FracDelay pre;
    std::array<gdsp::FracDelay, 8> lines;
    std::array<Allpass, 4> diffusers;
    std::array<SpringTank, 2> springs;
    std::array<float, 8> lineLen {}, gDc {}, bAbs {}, absorb {};
    std::array<double, 8> lfoPhase {}, lfoInc {};
    std::array<float, 4> diffLen {};
    std::array<float, 6> erL {}, erR {}, erGain {};
    std::array<gdsp::Svf, 2> outHp, outLp, springOutLp;
    float diffGain = 0.5f, modDepth = 0.0f, erLevel = 0.0f;
    int currentType = -1;
    float lastDecay = -1, lastSize = -1, lastDamp = -1, lastDiff = -1, lastMod = -1, lastLc = -1, lastHc = -1;
    juce::SmoothedValue<float> mixS, widthS, preS, dryS, wetS;   // lineares: aceitam 0 (−60 dB = mudo)
};
