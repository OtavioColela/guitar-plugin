#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"
#include "../DSP/AmpCircuit.h"
#include "../DSP/Oversampler.h"

// Seção de amplificador: três modelos com circuitos próprios. Só um toca por vez; a troca de
// modelo (ou de canal do High Gain) faz crossfade de 40 ms entre os dois circuitos, sem clique.
// O amp inteiro roda em oversampling (8x a 44,1/48 kHz) para evitar aliasing em ganho alto.
class AmpModule : public Module
{
public:
    enum Model { HighGain = 0, Clean = 1, Crunch = 2 };

    explicit AmpModule (juce::AudioProcessorValueTreeState& s)
    {
        namespace I = ParamIDs;
        model = s.getRawParameterValue (I::ampModel);
        hgChannel = s.getRawParameterValue (I::hgChannel);
        const char* ids[numKnobs] = { I::hgGain, I::hgBass, I::hgMid, I::hgTreble, I::hgPresence, I::hgMaster, I::hgRectifier,
                                      I::clVolume, I::clBass, I::clMid, I::clTreble, I::clBright, I::clMaster,
                                      I::crInput, I::crGain, I::crBass, I::crMid, I::crTreble, I::crPresence, I::crMaster };
        for (int i = 0; i < numKnobs; ++i) knobParams[(size_t) i] = s.getRawParameterValue (ids[i]);
    }

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        os.prepare (spec.sampleRate, (int) spec.maximumBlockSize, (int) spec.numChannels, 3);
        fs = os.getRate();
        tickAlpha = (float) (1.0 - std::exp (-(double) tickLen / (0.025 * fs)));
        xfadeStep = (float) (1.0 / (0.040 * fs));
        reset();
    }

    void reset() override
    {
        os.reset();
        for (int i = 0; i < numKnobs; ++i) knobs[(size_t) i] = knobParams[(size_t) i]->load();
        active = 0;
        key[0] = wantedKey();
        configure (circuit[0], key[0]);
        xfade = 1.0f;
        tick = 0;
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        const int wanted = wantedKey();
        if (wanted != key[active] && xfade >= 1.0f)
        {
            const int next = 1 - active;
            key[next] = wanted;
            configure (circuit[next], wanted);
            active = next;
            xfade = 0.0f;
        }

        os.process (block, [&] (juce::dsp::AudioBlock<float>& b)
        {
            float* d = b.getChannelPointer (0);
            for (size_t i = 0; i < b.getNumSamples(); ++i)
            {
                if (tick++ % tickLen == 0) updateControls();

                float y = circuit[active].process (d[i]);
                if (xfade < 1.0f)
                {
                    const float old = circuit[1 - active].process (d[i]);
                    const float m = xfade * xfade * (3.0f - 2.0f * xfade);
                    y = old + m * (y - old);
                    xfade = juce::jmin (1.0f, xfade + xfadeStep);
                }
                d[i] = y;
            }
        });
    }

    int getLatencySamples() const override { return os.getLatencySamples(); }

    // Para testes: acesso direto ao circuito ativo.
    const gdsp::AmpCircuit& getActiveCircuit() const { return circuit[active]; }

private:
    static constexpr int numKnobs = 20, tickLen = 32;
    // Índices em knobs[]
    enum { HG_GAIN, HG_BASS, HG_MID, HG_TREBLE, HG_PRES, HG_MASTER, HG_RECT,
           CL_VOL, CL_BASS, CL_MID, CL_TREBLE, CL_BRIGHT, CL_MASTER,
           CR_INPUT, CR_GAIN, CR_BASS, CR_MID, CR_TREBLE, CR_PRES, CR_MASTER };

    int wantedKey() const
    {
        const int m = juce::jlimit (0, 2, (int) std::lround (model->load()));
        return m == HighGain ? m * 10 + juce::jlimit (0, 2, (int) std::lround (hgChannel->load())) : m * 10;
    }

    static float master (float knob) { return gdsp::audioTaper (knob, -48.0f) * 2.0f; }

    // Estrutura fixa de cada modelo/canal (estágios, posição do tone stack, componentes).
    void configure (gdsp::AmpCircuit& c, int k)
    {
        using Cfg = gdsp::TriodeStage::Config;
        gdsp::AmpCircuit::Structure s;
        const int m = k / 10, ch = k % 10;

        if (m == HighGain)
        {
            s.toneStack = gdsp::ToneStackPresets::highGain;
            s.toneStackMakeupDb = 16.0f;
            s.outputHpHz = 55.0; s.outputLpHz = 10500.0;
            s.powerDrive = 1.1f;
            if (ch == 0)   // canal limpo
            {
                s.numStages = 2; s.gainPotBefore = 1; s.toneStackBefore = 2;
                s.stages[0] = Cfg { 1.8f, 0.10f, 0.05f, 20.0, 18000.0 };
                s.stages[1] = Cfg { 2.5f, 0.05f, 0.10f, 25.0, 16000.0 };
                s.toneStack = gdsp::ToneStackPresets::american;
                s.makeupDb = 2.0f;
            }
            else           // Vintage (1) e Modern (2): quatro estágios em cascata, interestágios "apertados"
            {
                const bool modern = ch == 2;
                s.numStages = 4; s.gainPotBefore = 1; s.toneStackBefore = 4;
                s.stages[0] = Cfg { 3.0f, 0.15f, 0.10f, 25.0, 16000.0, 120.0, -3.0 };
                s.stages[1] = Cfg { modern ? 9.0f : 6.5f, -0.30f, 0.40f, modern ? 140.0 : 110.0, 9500.0 };
                s.stages[2] = Cfg { modern ? 7.0f : 5.0f, -0.20f, 0.30f, 60.0, 8500.0 };
                s.stages[3] = Cfg { modern ? 3.0f : 2.2f, 0.00f, 0.20f, 35.0, 12000.0 };
                s.makeupDb = modern ? -7.0f : -6.0f;
            }
        }
        else if (m == Clean)   // três estágios: pré, tone stack, volume, segundo estágio, inversor de fase
        {
            s.numStages = 3; s.toneStackBefore = 1; s.gainPotBefore = 1;
            s.stages[0] = Cfg { 1.6f, 0.05f, 0.05f, 15.0, 20000.0 };
            s.stages[1] = Cfg { 3.0f, 0.05f, 0.20f, 20.0, 18000.0 };
            s.stages[2] = Cfg { 1.2f, 0.00f, 0.10f, 15.0, 20000.0 };
            s.toneStack = gdsp::ToneStackPresets::american;
            s.toneStackMakeupDb = 16.0f;
            s.powerDrive = 0.45f;
            s.outputHpHz = 45.0; s.outputLpHz = 13000.0;
            s.makeupDb = 11.0f;
        }
        else                   // Crunch: V1a (catodo parcialmente desacoplado), pot de ganho com brilho, V1b, V2a polarizado frio
        {
            s.numStages = 3; s.gainPotBefore = 1; s.toneStackBefore = 3;
            s.stages[0] = Cfg { 2.5f, 0.10f, 0.10f, 20.0, 18000.0, 100.0, -6.0 };
            s.stages[1] = Cfg { 4.5f, -0.10f, 0.30f, 30.0, 12000.0, 150.0, -4.0 };
            s.stages[2] = Cfg { 2.5f, -0.45f, 0.50f, 40.0, 10000.0 };
            s.toneStack = gdsp::ToneStackPresets::british;
            s.toneStackMakeupDb = 10.0f;
            s.powerDrive = 1.2f;
            s.outputHpHz = 60.0; s.outputLpHz = 9500.0;
            s.makeupDb = 8.0f;
        }

        c.prepare (fs, s);
        c.setControls (controlsFor (k));
    }

    // Converte os knobs (suavizados) nos valores contínuos do circuito.
    gdsp::AmpCircuit::Controls controlsFor (int k) const
    {
        gdsp::AmpCircuit::Controls c;
        const int m = k / 10, ch = k % 10;
        auto kn = [&] (int i) { return knobs[(size_t) i]; };

        if (m == HighGain)
        {
            c.gainPot = gdsp::audioTaper (kn (HG_GAIN), ch == 0 ? -30.0f : -42.0f);
            c.treble = kn (HG_TREBLE) / 10.0f; c.mid = kn (HG_MID) / 10.0f; c.bass = kn (HG_BASS) / 10.0f;
            c.presenceDb = kn (HG_PRES); c.presenceHz = 3800.0f;
            c.resonanceDb = ch == 0 ? 0.0f : 2.5f;
            c.master = master (kn (HG_MASTER));
            c.sag = 0.25f + 0.55f * (1.0f - kn (HG_RECT));        // válvula = mais sag
            c.voicingHz = ch == 2 ? 650.0f : 800.0f;
            c.voicingDb = ch == 2 ? -2.5f : (ch == 1 ? 2.5f : 0.0f);
            c.tiltDb = ch == 2 ? 2.5f : 0.0f;
        }
        else if (m == Clean)
        {
            const float vol = kn (CL_VOL);
            c.gainPot = gdsp::audioTaper (vol, -40.0f);
            c.brightDb = kn (CL_BRIGHT) * 9.0f * (1.0f - vol / 10.0f); c.brightHz = 2500.0f;   // cap de brilho no volume
            c.treble = kn (CL_TREBLE) / 10.0f; c.mid = kn (CL_MID) / 10.0f; c.bass = kn (CL_BASS) / 10.0f;
            c.presenceDb = 1.0f;
            c.master = master (kn (CL_MASTER));
            c.sag = 0.15f;                                          // retificador de estado sólido
        }
        else
        {
            const float g = kn (CR_GAIN);
            const float low = kn (CR_INPUT);                       // entrada Low: -6 dB e mais escura
            c.inputGain = juce::Decibels::decibelsToGain (-6.0f * low);
            c.inputShelfDb = -3.0f * low;
            c.gainPot = gdsp::audioTaper (g, -40.0f);
            c.brightDb = 9.0f * std::pow (1.0f - g / 10.0f, 1.5f); c.brightHz = 1800.0f;  // 470 pF no pot de ganho
            c.treble = kn (CR_TREBLE) / 10.0f; c.mid = kn (CR_MID) / 10.0f; c.bass = kn (CR_BASS) / 10.0f;
            c.presenceDb = kn (CR_PRES); c.presenceHz = 4500.0f;
            c.master = master (kn (CR_MASTER));
            c.sag = 0.4f;
        }
        return c;
    }

    void updateControls()
    {
        bool moving = false;
        for (int i = 0; i < numKnobs; ++i)
        {
            const float t = knobParams[(size_t) i]->load();
            float& v = knobs[(size_t) i];
            if (std::abs (t - v) > 1e-4f) { v += (t - v) * tickAlpha; moving = true; }
            else v = t;
        }
        if (moving || needsControlUpdate)
        {
            circuit[active].setControls (controlsFor (key[active]));
            needsControlUpdate = moving;
        }
    }

    std::atomic<float>* model = nullptr;
    std::atomic<float>* hgChannel = nullptr;
    std::array<std::atomic<float>*, numKnobs> knobParams {};
    std::array<float, numKnobs> knobs {};

    gdsp::Oversampler os;
    double fs = 384000.0;
    std::array<gdsp::AmpCircuit, 2> circuit;
    int active = 0, key[2] { -1, -1 };
    float xfade = 1.0f, xfadeStep = 0.001f, tickAlpha = 0.01f;
    unsigned tick = 0;
    bool needsControlUpdate = true;
};
