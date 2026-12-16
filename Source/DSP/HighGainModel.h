#pragma once
#include "AmpCircuit.h"
#include <array>

// Modelo do amp High Gain ajustado a partir de gravações reais (DI + amp em 23 ajustes de knob).
// Todos os valores internos ficam num vetor de parâmetros; a ferramenta Tests/HgFit.cpp usa
// exatamente esta mesma função para o ajuste, e o resultado fica em HighGainFit.h.
namespace gdsp::hg
{
enum Param
{
    Drive1, Drive2, Drive3, Drive4, Bias2, Bias3, Couple2Hz, Couple3Hz, Miller2Hz, Miller3Hz,
    GainMinDb, GainCurve, BassHz, BassCutDb, BassBoostDb, MidHz, MidQ, MidRangeDb,
    TrebleHz, TrebleRangeDb, PresenceHz, PresenceRangeDb, MasterRangeDb, PowerDrive, Sag, TightHz, MakeupDb,
    NumParams
};

struct Bound { const char* name; float lo, hi; bool log; };

inline const std::array<Bound, NumParams>& bounds()
{
    static const std::array<Bound, NumParams> b { {
        { "drive1", 1.0f, 10.0f, true },   { "drive2", 1.5f, 25.0f, true },  { "drive3", 1.0f, 20.0f, true },  { "drive4", 0.5f, 8.0f, true },
        { "bias2", -0.7f, 0.3f, false },   { "bias3", -0.7f, 0.3f, false },  { "couple2Hz", 30.0f, 500.0f, true }, { "couple3Hz", 20.0f, 400.0f, true },
        { "miller2Hz", 2500.0f, 18000.0f, true }, { "miller3Hz", 2500.0f, 18000.0f, true },
        { "gainMinDb", -55.0f, -8.0f, false }, { "gainCurve", 0.4f, 3.0f, true },
        { "bassHz", 50.0f, 300.0f, true }, { "bassCutDb", 0.0f, 16.0f, false }, { "bassBoostDb", 0.0f, 12.0f, false },
        { "midHz", 250.0f, 2000.0f, true }, { "midQ", 0.3f, 2.5f, true }, { "midRangeDb", 0.0f, 12.0f, false },
        { "trebleHz", 800.0f, 6000.0f, true }, { "trebleRangeDb", 0.0f, 12.0f, false },
        { "presenceHz", 1200.0f, 7000.0f, true }, { "presenceRangeDb", 0.0f, 12.0f, false },
        { "masterRangeDb", 0.0f, 30.0f, false }, { "powerDrive", 0.15f, 5.0f, true }, { "sag", 0.0f, 1.5f, false },
        { "tightHz", 20.0f, 400.0f, true }, { "makeupDb", -30.0f, 30.0f, false },
    } };
    return b;
}

// Knobs na ordem do painel, em 0..1: Gain, Bass, Mid, Treble, Presence, Master
struct Knobs { float gain = 0.5f, bass = 0.5f, mid = 0.5f, treble = 0.5f, presence = 0.5f, master = 0.5f; };

inline AmpCircuit::Structure structure (const std::array<float, NumParams>& t)
{
    using Cfg = TriodeStage::Config;
    AmpCircuit::Structure s;
    s.numStages = 4; s.gainPotBefore = 1; s.toneStackBefore = 4;
    s.parametricEq = true;
    s.inputHpHz = t[TightHz];
    s.stages[0] = Cfg { t[Drive1], 0.15f, 0.10f, 25.0, 16000.0 };
    s.stages[1] = Cfg { t[Drive2], t[Bias2], 0.40f, t[Couple2Hz], t[Miller2Hz] };
    s.stages[2] = Cfg { t[Drive3], t[Bias3], 0.30f, t[Couple3Hz], t[Miller3Hz] };
    s.stages[3] = Cfg { t[Drive4], 0.00f, 0.20f, 35.0, 14000.0 };
    s.toneStackMakeupDb = 0.0f;
    s.powerDrive = t[PowerDrive];
    s.outputHpHz = 30.0; s.outputLpHz = 20000.0;   // a caixa (IR) define o corte de graves/agudos
    s.makeupDb = t[MakeupDb];
    return s;
}

inline AmpCircuit::Controls controls (const std::array<float, NumParams>& t, const Knobs& k)
{
    AmpCircuit::Controls c;
    c.gainPot = juce::Decibels::decibelsToGain (t[GainMinDb] * std::pow (1.0f - juce::jlimit (0.0f, 1.0f, k.gain), t[GainCurve]));
    c.bassHz = t[BassHz];
    c.bassDb = k.bass < 0.5f ? -t[BassCutDb] * (0.5f - k.bass) * 2.0f : t[BassBoostDb] * (k.bass - 0.5f) * 2.0f;
    c.midHz = t[MidHz]; c.midQ = t[MidQ];
    c.midDb = t[MidRangeDb] * (k.mid - 0.5f) * 2.0f;
    c.trebleHz = t[TrebleHz];
    c.trebleDb = t[TrebleRangeDb] * (k.treble - 0.5f) * 2.0f;
    c.presenceHz = t[PresenceHz];
    c.presenceDb = t[PresenceRangeDb] * (k.presence - 0.5f) * 2.0f;
    c.master = juce::Decibels::decibelsToGain (t[MasterRangeDb] * (k.master - 0.5f));
    c.sag = t[Sag];
    return c;
}
}
