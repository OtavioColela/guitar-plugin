#pragma once
#include "Filters.h"
#include "ToneStack.h"

namespace gdsp
{
// Estágio de pré-amplificador a válvula (triodo), modelo "grey-box":
//  - capacitor de acoplamento (passa-altas) e capacitor de catodo (shelf de graves);
//  - curva de transferência assimétrica: lado da condução de grade satura mais duro,
//    lado do corte satura mais macio e mais alto (gera harmônicos pares como a válvula);
//  - deslocamento dinâmico de polarização: quando a grade conduz, o capacitor de acoplamento
//    carrega e o ponto de operação se move (compressão e "bloom" que respondem à palheta);
//  - capacitância Miller (passa-baixas) e inversão de fase, como em cada estágio real.
struct TriodeStage
{
    struct Config
    {
        float drive = 1.0f, bias = 0.0f, blocking = 0.0f;
        double couplingHz = 20.0, millerHz = 20000.0, cathodeHz = 100.0, cathodeDb = 0.0;
    };

    void prepare (double sampleRate, const Config& c)
    {
        fs = sampleRate;
        cfg = c;
        coupling.setup (fs, c.couplingHz);
        miller.setup (fs, c.millerHz);
        cathode.setup (Svf::Type::LowShelf, fs, c.cathodeHz, 0.707, c.cathodeDb);
        useCathode = std::abs (c.cathodeDb) > 0.01;
        att = (float) (1.0 - std::exp (-1.0 / (0.003 * fs)));
        rel = (float) (1.0 - std::exp (-1.0 / (0.120 * fs)));
        restDc = tube (c.bias);
        reset();
    }

    void reset() { coupling.reset(); miller.reset(); cathode.reset(); shift = 0.0f; }

    static inline float tube (float v) noexcept
    {
        return v >= 0.0f ? tanhFast (v) : 1.6f * softClip2 (v / 1.6f);
    }

    inline float process (float x) noexcept
    {
        x = coupling.hp (x);
        if (useCathode) x = cathode.process (x);
        const float v = x * cfg.drive + cfg.bias - shift;
        const float target = v > 0.0f ? v * cfg.blocking : 0.0f;
        shift += (target - shift) * (target > shift ? att : rel);
        return -miller.lp (tube (v) - restDc);
    }

    Config cfg;
    double fs = 192000.0;
    OnePole coupling, miller;
    Svf cathode;
    bool useCathode = false;
    float shift = 0.0f, att = 0.01f, rel = 0.001f, restDc = 0.0f;
};

// Circuito completo de um amplificador: pré (N estágios), potenciômetro de ganho com
// capacitor de brilho, tone stack em sua posição real no circuito, power amp push-pull com
// presence/resonance, queda da fonte (sag, depende do retificador) e transformador de saída.
struct AmpCircuit
{
    static constexpr int maxStages = 5;

    struct Structure
    {
        int numStages = 3;
        int toneStackBefore = 3;   // índice do estágio antes do qual fica o tone stack (= numStages: no fim)
        int gainPotBefore = 1;     // índice do estágio antes do qual fica o pot de ganho/volume
        std::array<TriodeStage::Config, maxStages> stages {};
        ToneStackValues toneStack = ToneStackPresets::american;
        float toneStackMakeupDb = 14.0f;
        float powerDrive = 1.0f;
        double outputHpHz = 50.0, outputLpHz = 11000.0;
        float makeupDb = 0.0f;
        // EQ paramétrico no lugar do tone stack passivo (usado pelo modelo ajustado por gravações)
        bool parametricEq = false;
        double inputHpHz = 0.0;   // passa-altas antes do 1º estágio ("tight"); 0 = desligado
        // EQ fixo de saída (timbre medido do amp real, depois do transformador)
        struct PostBand { Svf::Type type = Svf::Type::Bell; double hz = 1000.0, q = 0.7; float db = 0.0f; };
        std::array<PostBand, 12> post {};
        int numPost = 0;
    };

    // Valores contínuos, atualizados com suavização (knobs).
    struct Controls
    {
        float inputGain = 1.0f, inputShelfDb = 0.0f;
        float gainPot = 1.0f, brightDb = 0.0f, brightHz = 2000.0f;
        float treble = 0.5f, mid = 0.5f, bass = 0.5f;
        float voicingHz = 700.0f, voicingDb = 0.0f, voicingQ = 0.8f;
        float tiltDb = 0.0f;
        float master = 1.0f, presenceDb = 0.0f, presenceHz = 4000.0f, resonanceDb = 0.0f;
        float sag = 0.2f;
        float bassDb = 0.0f, bassHz = 120.0f, midDb = 0.0f, midHz = 700.0f, midQ = 0.8f, trebleDb = 0.0f, trebleHz = 2500.0f;
    };

    void prepare (double sampleRate, const Structure& s)
    {
        fs = sampleRate;
        st = s;
        for (int i = 0; i < st.numStages; ++i)
            stages[(size_t) i].prepare (fs, st.stages[(size_t) i]);
        toneStack.setValues (st.toneStack);
        toneStack.prepare (fs);
        toneStackMakeup = juce::Decibels::decibelsToGain (st.toneStackMakeupDb);
        otHp.setup (Svf::Type::HighPass, fs, st.outputHpHz, 0.75);
        otLp.setup (Svf::Type::LowPass, fs, st.outputLpHz, 0.75);
        makeup = juce::Decibels::decibelsToGain (st.makeupDb);
        for (int i = 0; i < st.numPost; ++i)
            postEq[(size_t) i].setup (st.post[(size_t) i].type, fs, juce::jmin (st.post[(size_t) i].hz, fs * 0.45), st.post[(size_t) i].q, st.post[(size_t) i].db);
        if (st.inputHpHz > 0.0) inputHp.setup (Svf::Type::HighPass, fs, st.inputHpHz, 0.707);
        envAtt = (float) (1.0 - std::exp (-1.0 / (0.015 * fs)));
        envRel = (float) (1.0 - std::exp (-1.0 / (0.250 * fs)));
        reset();
    }

    void reset()
    {
        for (auto& s : stages) s.reset();
        toneStack.reset(); inputShelf.reset(); inputHp.reset(); eqBass.reset(); eqMid.reset(); eqTreble.reset(); bright.reset(); voicing.reset(); tilt.reset();
        presence.reset(); resonance.reset(); otHp.reset(); otLp.reset(); for (auto& f : postEq) f.reset();
        env = 0.0f;
    }

    void setControls (const Controls& c)
    {
        ctl = c;
        inputShelf.setup (Svf::Type::HighShelf, fs, 4000.0, 0.7, c.inputShelfDb);
        bright.setup (Svf::Type::HighShelf, fs, c.brightHz, 0.6, c.brightDb);
        if (st.parametricEq)
        {
            eqBass.setup (Svf::Type::LowShelf, fs, c.bassHz, 0.7, c.bassDb);
            eqMid.setup (Svf::Type::Bell, fs, c.midHz, c.midQ, c.midDb);
            eqTreble.setup (Svf::Type::HighShelf, fs, c.trebleHz, 0.7, c.trebleDb);
        }
        else
            toneStack.setControls (c.treble, c.mid, c.bass);
        voicing.setup (Svf::Type::Bell, fs, c.voicingHz, c.voicingQ, c.voicingDb);
        tilt.setup (Svf::Type::HighShelf, fs, 2500.0, 0.6, c.tiltDb);
        presence.setup (Svf::Type::HighShelf, fs, c.presenceHz, 0.7, c.presenceDb);
        resonance.setup (Svf::Type::LowShelf, fs, 90.0, 0.8, c.resonanceDb);
    }

    static inline float pushPull (float x) noexcept { return 0.75f * tanhFast (x) + 0.25f * softClip2 (x); }

    inline float process (float x) noexcept
    {
        x = inputShelf.process (x) * ctl.inputGain;
        if (st.inputHpHz > 0.0) x = inputHp.process (x);
        for (int i = 0; i < st.numStages; ++i)
        {
            if (i == st.toneStackBefore) x = tone (x);
            if (i == st.gainPotBefore)   x = bright.process (x * ctl.gainPot);
            x = stages[(size_t) i].process (x);
        }
        if (st.toneStackBefore >= st.numStages) x = tone (x);

        x = tilt.process (voicing.process (x));
        x = resonance.process (presence.process (x * ctl.master * st.powerDrive));

        // Sag: com o consumo alto, a tensão da fonte cai e o power amp satura mais cedo.
        const float headroom = 1.0f / (1.0f + ctl.sag * env);
        float y = headroom * pushPull (x / headroom);
        const float a = std::abs (y);
        env += (a - env) * (a > env ? envAtt : envRel);

        y = otLp.process (otHp.process (y));
        for (int i = 0; i < st.numPost; ++i) y = postEq[(size_t) i].process (y);
        return y * makeup;
    }

    inline float tone (float x) noexcept
    {
        if (st.parametricEq) return eqTreble.process (eqMid.process (eqBass.process (x))) * toneStackMakeup;
        return toneStack.process (x) * toneStackMakeup;
    }

    double fs = 192000.0;
    Structure st;
    Controls ctl;
    std::array<TriodeStage, maxStages> stages;
    ToneStack toneStack;
    float toneStackMakeup = 1.0f, makeup = 1.0f;
    Svf inputShelf, bright, voicing, tilt, presence, resonance, otHp, otLp, inputHp, eqBass, eqMid, eqTreble;
    std::array<Svf, 12> postEq;
    float env = 0.0f, envAtt = 0.001f, envRel = 0.0001f;
};
}
