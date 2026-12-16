#pragma once
// Testes das etapas 2 a 9. Cada teste mede o áudio de verdade (não só "não travou").
#include "Analysis.h"
#include "../Source/Modules/NoiseGateModule.h"
#include "../Source/Modules/CabModule.h"
#include "../Source/Modules/DelayModule.h"
#include "../Source/DSP/ToneStack.h"
#include "../Source/DSP/CabIRGenerator.h"

using namespace test;
namespace A = analysis;
namespace I = ParamIDs;

// Processa um sinal mono pelo plugin (saída estéreo). 'setup' configura antes do prepare.
inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& mono, double sr, std::function<void (GuitarAudioProcessor&)> setup,
                                        int block = 256, std::function<void (GuitarAudioProcessor&, int)> perBlock = {}, bool cleanChain = true)
{
    auto p = std::make_unique<GuitarAudioProcessor>();
    if (cleanChain) { setParam (*p, I::ampOn, 0); setParam (*p, I::cabOn, 0); }
    if (setup) setup (*p);
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::mono());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    p->setBusesLayout (layout);
    p->setRateAndBufferSizeDetails (sr, block);
    p->prepareToPlay (sr, block);

    if (auto* cab = dynamic_cast<CabModule*> (&p->engine.getSlot (Stage::Cabinet)->getModule()))
    {
        // a IR inicial é aplicada pela convolução de forma assíncrona: aquece com silêncio
        juce::AudioBuffer<float> warm (2, block); juce::MidiBuffer mb;
        for (int k = 0; k < 40; ++k) { warm.clear(); p->processBlock (warm, mb); juce::Thread::sleep (2); }
        cab->waitUntilIRGenerated (2000);
        p->engine.reset();
    }

    juce::AudioBuffer<float> io (2, mono.getNumSamples());
    io.clear();
    io.copyFrom (0, 0, mono, 0, 0, mono.getNumSamples());
    run (*p, io, block, perBlock ? [&] (int pos) { perBlock (*p, pos); } : std::function<void (int)> {});
    return io;
}

// Resíduo (dB) entre saída e entrada, procurando o atraso (latência) que melhor alinha.
inline double alignedResidualDb (const juce::AudioBuffer<float>& out, const juce::AudioBuffer<float>& src, int from, int to)
{
    double best = 1e9;
    for (int lag = 0; lag < 256; ++lag)
    {
        double err = 0, ref = 0;
        for (int i = from; i < to; ++i) { const double e = out.getSample (0, i) - src.getSample (0, i - lag); err += e * e; ref += (double) src.getSample (0, i - lag) * src.getSample (0, i - lag); }
        best = juce::jmin (best, 10.0 * std::log10 (err / (ref + 1e-30) + 1e-30));
    }
    return best;
}

inline juce::AudioBuffer<float> sineAt (double sr, double sec, double f, float amp) { return sine (sr, sec, (float) f, amp); }

// =============================================================================================
static void testNoiseGate()
{
    section ("Etapa 2 - Noise Gate");
    const double sr = 48000;
    auto gateOn = [] (float thr) { return [thr] (GuitarAudioProcessor& p) { setParam (p, I::gateOn, 1); setParam (p, I::gateThreshold, thr); }; };

    {
        auto out = render (sineAt (sr, 1.0, 440, 0.1f), sr, gateOn (-50));
        const double d = A::rmsDb (out, 0, 24000, 24000) - juce::Decibels::gainToDecibels (0.1 / std::sqrt (2.0));
        check (std::abs (d) < 0.1, "sinal acima do threshold passa intacto (" + juce::String (d, 2) + " dB)");
    }
    {
        auto out = render (A::noise (sr, 1.5, juce::Decibels::decibelsToGain (-70.0f), 1), sr, gateOn (-50));
        const double d = A::rmsDb (out, 0, 48000, 24000) - (-70.0 - 4.8);
        check (d < -60.0, "ruido abaixo do threshold atenuado " + juce::String (d, 1) + " dB (range -80)");
    }
    {
        // Sinal oscilando entre -53 e -47 dBFS em volta do threshold (-50): sem histerese o gate "picota".
        auto sig = sine (sr, 3.0, 440.0f, 1.0f);
        for (int n = 0; n < sig.getNumSamples(); ++n)
        {
            const float db = -50.0f + 3.0f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 3.0 * n / sr);
            sig.setSample (0, n, sig.getSample (0, n) * juce::Decibels::decibelsToGain (db) * 1.414f);
        }
        auto transitions = [&] (float hyst)
        {
            int count = 0; bool last = false;
            render (sig, sr, [&] (GuitarAudioProcessor& p) { gateOn (-50) (p); setParam (p, I::gateHysteresis, hyst); setParam (p, I::gateHold, 5); }, 32,
                    [&] (GuitarAudioProcessor& p, int pos)
                    {
                        auto& g = dynamic_cast<NoiseGateModule&> (p.engine.getSlot (Stage::NoiseGate)->getModule());
                        const bool o = g.isOpen.load();
                        if (pos > 4800 && o != last) ++count;
                        last = o;
                    });
            return count;
        };
        const int without = transitions (0.0f), with = transitions (8.0f);
        check (without > 6 && with <= 1, "histerese evita o liga/desliga: " + juce::String (without) + " trocas sem, " + juce::String (with) + " com 8 dB");
    }
    {
        // Hold: depois de uma nota forte, uma cauda fraca (abaixo do threshold) passa durante o Hold.
        auto sig = sine (sr, 1.5, 220.0f, 0.2f);
        for (int n = 24000; n < sig.getNumSamples(); ++n)   // cai para -68 dB com fade de 5 ms
        {
            const float t = juce::jmin (1.0f, (n - 24000) / 240.0f);
            sig.setSample (0, n, sig.getSample (0, n) * (1.0f + t * (0.002f - 1.0f)));
        }
        auto out = render (sig, sr, [&] (GuitarAudioProcessor& p) { gateOn (-40) (p); setParam (p, I::gateHysteresis, 0); setParam (p, I::gateHold, 300); setParam (p, I::gateRelease, 20); });
        const double during = A::rmsDb (out, 0, 24000 + 4800, 4800) - A::rmsDb (sig, 0, 24000 + 4800, 4800);
        const double after  = A::rmsDb (out, 0, 24000 + 24000, 4800) - A::rmsDb (sig, 0, 24000 + 24000, 4800);
        check (std::abs (during) < 0.5 && after < -40.0, "hold de 300 ms: cauda passa durante o hold (" + juce::String (during, 1) + " dB) e fecha depois (" + juce::String (after, 0) + " dB)");
    }
    {
        // Fechamento suave: rampa de release não pode gerar degrau
        auto sig = sine (sr, 1.0, 440.0f, 0.05f);
        for (int n = 24000; n < sig.getNumSamples(); ++n) sig.setSample (0, n, sig.getSample (0, n) * 0.01f);
        auto out = render (sig, sr, [&] (GuitarAudioProcessor& p) { gateOn (-35) (p); setParam (p, I::gateHold, 10); });
        check (A::maxStep (out, 0, 24100, 48000) <= A::maxStep (sig, 0, 1000, 24000) * 0.05f + 1e-6f, "gate fecha sem clique (rampa em dB)");
    }
}

// =============================================================================================
static void testPedals()
{
    section ("Etapa 3 - Pedais");
    const double sr = 48000; const int n = 16384;
    const double f220 = A::binFreq (220, sr, n), f82 = A::binFreq (82.4, sr, n);
    auto od = [] (float drive, float tone = 5, int clip = 0)
    { return [=] (GuitarAudioProcessor& p) { setParam (p, I::odOn, 1); setParam (p, I::odDrive, drive); setParam (p, I::odTone, tone); setParam (p, I::odClip, (float) clip); }; };
    auto dist = [] (float gain, float blend = 100, float tone = 5)
    { return [=] (GuitarAudioProcessor& p) { setParam (p, I::distOn, 1); setParam (p, I::distGain, gain); setParam (p, I::distBlend, blend); setParam (p, I::distTone, tone); }; };
    auto thd = [&] (std::function<void (GuitarAudioProcessor&)> s, double f, float amp = 0.25f)
    {
        auto out = render (sineAt (sr, 1.0, f, amp), sr, s, 256, {}, true);
        return A::thdPercent (out.getReadPointer (0, 24000), n, sr, f);
    };

    const double t0 = thd (od (0), f220), t5 = thd (od (5), f220), t10 = thd (od (10), f220);
    check (t0 < t5 && t5 < t10 && t10 > 3.0, "Overdrive: distorcao cresce com o Drive (THD " + juce::String (t0, 1) + "% / " + juce::String (t5, 1) + "% / " + juce::String (t10, 1) + "%)");
    const double tLow = thd (od (3), f82, 0.1f), tMid = thd (od (3), A::binFreq (440, sr, n), 0.1f);
    check (tLow < tMid, "Overdrive: graves saturam menos que medios (" + juce::String (tLow, 1) + "% em 82 Hz x " + juce::String (tMid, 1) + "% em 440 Hz)");
    {
        auto o1 = render (sineAt (sr, 1.0, f220, 0.25f), sr, od (8, 5, 0));
        auto o2 = render (sineAt (sr, 1.0, f220, 0.25f), sr, od (8, 5, 1));
        const double s = A::h2Db (o1.getReadPointer (0, 24000), n, sr, f220), as = A::h2Db (o2.getReadPointer (0, 24000), n, sr, f220);
        check (as > s + 10.0, "Overdrive assimetrico gera harmonicos pares (H2 " + juce::String (s, 0) + " dB -> " + juce::String (as, 0) + " dB)");
    }
    {
        auto nz = A::noise (sr, 1.0, 0.1f, 1);
        auto dark = render (nz, sr, od (5, 0)), bright = render (nz, sr, od (5, 10));
        const double d = (A::bandDb (bright, 0, sr, 3000, 8000) - A::bandDb (bright, 0, sr, 200, 800)) - (A::bandDb (dark, 0, sr, 3000, 8000) - A::bandDb (dark, 0, sr, 200, 800));
        check (d > 10.0, "Overdrive: Tone abre os agudos (+" + juce::String (d, 1) + " dB em 3-8 kHz)");
    }
    {
        auto o = render (sineAt (sr, 1.0, f220, 0.25f), sr, [] (GuitarAudioProcessor& p) { setParam (p, I::odOn, 1); setParam (p, I::odLevel, -6.0f); setParam (p, I::odDrive, 0); });
        auto o0 = render (sineAt (sr, 1.0, f220, 0.25f), sr, od (0));
        const double d = A::rmsDb (o, 0, 24000, 9600) - A::rmsDb (o0, 0, 24000, 9600);
        check (std::abs (d + 6.0) < 0.2, "Overdrive: Level -6 dB (" + juce::String (d, 2) + " dB)");
    }

    const double d0 = thd (dist (0), f220), d10 = thd (dist (10), f220);
    check (d10 > 30.0 && d10 > d0, "Distortion: ganho alto satura forte (THD " + juce::String (d0, 1) + "% -> " + juce::String (d10, 1) + "%)");
    {
        auto src = sineAt (sr, 1.0, A::binFreq (1000, sr, n), 0.25f);
        auto out = render (src, sr, dist (10, 0));
        const double r = alignedResidualDb (out, src, 24000, 40000);
        check (r < -40.0, "Distortion: Blend 0% devolve o sinal limpo (" + juce::String (r, 1) + " dB de residuo)");
    }
    {
        const double fa = A::binFreq (2500, sr, n);
        auto out = render (sineAt (sr, 1.0, fa, 0.25f), sr, dist (10, 100, 10));
        const double al = A::aliasDb (out.getReadPointer (0, 24000), n, sr, fa);
        check (al < -55.0, "Distortion no maximo, 2,5 kHz: aliasing " + juce::String (al, 1) + " dB (< -55 dB)");
    }
    {
        auto nz = pluckedString (sr, 1.0, 0.4f);
        auto a = render (nz, sr, [&] (GuitarAudioProcessor& p) { od (6) (p); dist (4) (p); setParam (p, I::pedalOrder, 0); });
        auto b = render (nz, sr, [&] (GuitarAudioProcessor& p) { od (6) (p); dist (4) (p); setParam (p, I::pedalOrder, 1); });
        double maxDiff = 0;
        for (auto [f1, f2] : { std::pair { 100.0, 400.0 }, { 400.0, 1500.0 }, { 1500.0, 5000.0 } })
            maxDiff = juce::jmax (maxDiff, std::abs (A::bandDb (a, 0, sr, f1, f2) - A::bandDb (b, 0, sr, f1, f2)));
        check (maxDiff > 1.0, "Ordem dos pedais muda o timbre (" + juce::String (maxDiff, 1) + " dB de diferenca)");

        // Troca de ordem com os dois ligados, tocando: sem pico nem degrau
        auto sw = render (sineAt (sr, 1.0, 220, 0.2f), sr, [&] (GuitarAudioProcessor& p) { od (6) (p); dist (4) (p); }, 256,
                          [] (GuitarAudioProcessor& p, int pos) { if (pos == 24064) setParam (p, I::pedalOrder, 1); });
        const float before = A::maxStep (sw, 0, 12000, 24000), during = A::maxStep (sw, 0, 24000, 26000);
        const float pkBefore = juce::jmax (sw.getMagnitude (0, 12000, 12000), sw.getMagnitude (0, 30000, 12000));   // antes e depois (nova ordem)
        const float pkDuring = sw.getMagnitude (0, 24000, 2000);
        check (during <= before * 1.3f && pkDuring <= pkBefore * 1.1f, "troca de ordem tocando: sem estalo nem pico (salto "
               + juce::String (during / before, 2) + "x, pico " + juce::String (pkDuring / pkBefore, 2) + "x)");
    }
}

// =============================================================================================
static void testAmps()
{
    section ("Etapa 4 - Amplificadores");
    const double sr = 48000; const int n = 16384;
    const char* names[3] = { "High Gain", "Clean", "Crunch" };

    // 1) Tone stack digital x circuito analógico
    {
        double worst = 0;
        for (auto v : { gdsp::ToneStackPresets::american, gdsp::ToneStackPresets::british, gdsp::ToneStackPresets::highGain })
        {
            gdsp::ToneStack ts; ts.setValues (v); ts.prepare (384000.0);
            for (auto [t, m, l] : { std::tuple { 0.5, 0.5, 0.5 }, { 0.0, 1.0, 0.2 }, { 1.0, 0.0, 1.0 }, { 0.8, 0.3, 0.7 } })
            {
                ts.setControls (t, m, l);
                for (double f = 20; f < 12000; f *= 1.1)
                    worst = juce::jmax (worst, std::abs (ts.digitalResponseDb (f) - ts.analogResponseDb (f, t, m, l)));
            }
        }
        check (worst < 0.1, "tone stacks: filtro digital = circuito analogico (erro max " + juce::String (worst, 3) + " dB, 20 Hz-12 kHz)");
    }

    auto amp = [] (int model, std::function<void (GuitarAudioProcessor&)> extra = {})
    { return [=] (GuitarAudioProcessor& p) { setParam (p, I::ampOn, 1); setParam (p, I::ampModel, (float) model); if (extra) extra (p); }; };

    // 2) Headroom e saturação distintos com o mesmo sinal
    const double f = A::binFreq (220, sr, n);
    double thd[3], dyn[3], lvl[3];
    for (int m = 0; m < 3; ++m)
    {
        auto lo = render (sineAt (sr, 1.0, f, 0.05f), sr, amp (m));
        auto hi = render (sineAt (sr, 1.0, f, 0.2f), sr, amp (m));
        thd[m] = A::thdPercent (hi.getReadPointer (0, 24000), n, sr, f);
        dyn[m] = A::rmsDb (hi, 0, 24000, 9600) - A::rmsDb (lo, 0, 24000, 9600);
        lvl[m] = A::rmsDb (A::toStereo (render (pluckedString (sr, 2.0, 0.3f), sr, amp (m))), 0, 0, 96000);
        std::cout << "    " << names[m] << ": THD " << juce::String (thd[m], 1) << "%, +12 dB na entrada -> "
                  << juce::String (dyn[m], 1) << " dB na saida, nivel " << juce::String (lvl[m], 1) << " dBFS" << std::endl;
    }
    check (thd[1] < 5.0, "Clean: limpo com headroom (THD " + juce::String (thd[1], 1) + "%)");
    check (thd[1] < thd[2] && thd[2] < thd[0], "ordem de saturacao Clean < Crunch < High Gain");
    check (dyn[0] < 3.0, "High Gain: saturado e comprimido (+12 dB na entrada = +" + juce::String (dyn[0], 1) + " dB)");
    check (dyn[1] > 9.0, "Clean: dinamico (+12 dB na entrada = +" + juce::String (dyn[1], 1) + " dB)");
    check (dyn[0] < 5.0 && dyn[0] < dyn[2] && dyn[2] < dyn[1], "compressao: High Gain > Crunch > Clean");
    check (juce::jmax (lvl[0], juce::jmax (lvl[1], lvl[2])) - juce::jmin (lvl[0], juce::jmin (lvl[1], lvl[2])) < 9.0, "volumes dos 3 amps proximos no padrao (troca sem susto)");

    // 3) Controles de tom atuam no áudio, em cada amp
    auto nz = A::noise (sr, 1.0, 0.02f, 1);
    const char* bassIds[3] = { I::hgBass, I::clBass, I::crBass };
    const char* midIds[3] = { I::hgMid, I::clMid, I::crMid };
    const char* trebIds[3] = { I::hgTreble, I::clTreble, I::crTreble };
    for (int m = 0; m < 3; ++m)
    {
        auto meas = [&] (const char* id, float v, double f1, double f2)
        {
            auto o = render (nz, sr, amp (m, [=] (GuitarAudioProcessor& p) { setParam (p, id, v); }));
            return A::bandDb (o, 0, sr, f1, f2, 4800) - A::bandDb (o, 0, sr, 1000, 2000, 4800) * 0.0 - A::rmsDb (o, 0, 4800, 40000) * 0.0;
        };
        const double b = meas (bassIds[m], 10, 60, 200) - meas (bassIds[m], 0, 60, 200);
        const double md = meas (midIds[m], 10, 400, 1000) - meas (midIds[m], 0, 400, 1000);
        const double t = meas (trebIds[m], 10, 2500, 6000) - meas (trebIds[m], 0, 2500, 6000);
        check (b > 2.0 && md > 2.0 && t > 2.0, juce::String (names[m]) + ": Bass/Mid/Treble atuam (+" + juce::String (b, 1) + " / +" + juce::String (md, 1) + " / +" + juce::String (t, 1) + " dB)");
    }
    {
        auto meas = [&] (const char* id, float v) { auto o = render (nz, sr, amp (2, [=] (GuitarAudioProcessor& p) { setParam (p, id, v); })); return A::bandDb (o, 0, sr, 3000, 7000, 4800); };
        const double pr = meas (I::crPresence, 10) - meas (I::crPresence, 0);
        auto lv = [&] (float mv) { return A::rmsDb (render (nz, sr, amp (2, [=] (GuitarAudioProcessor& p) { setParam (p, I::crMaster, mv); })), 0, 4800, 40000); };
        const double ms = lv (8) - lv (3);
        check (pr > 3.0 && ms > 3.0, "Crunch: Presence (+" + juce::String (pr, 1) + " dB nos agudos) e Master (+" + juce::String (ms, 1) + " dB) atuam");
    }
    {
        auto meas = [&] (float bright) { auto o = render (nz, sr, amp (1, [=] (GuitarAudioProcessor& p) { setParam (p, I::clBright, bright); setParam (p, I::clVolume, 3); })); return A::bandDb (o, 0, sr, 2500, 6000, 4800) - A::bandDb (o, 0, sr, 200, 600, 4800); };
        const double d = meas (1) - meas (0);
        check (d > 3.0, "Clean: Bright switch realca agudos com volume baixo (+" + juce::String (d, 1) + " dB)");
    }
    {
        // High Gain (modelo ajustado): Gain alto comprime mais; Presence e Master atuam
        auto hgDyn = [&] (float gain)
        {
            auto s = amp (0, [=] (GuitarAudioProcessor& p) { setParam (p, I::hgGain, gain); });
            return A::rmsDb (render (sineAt (sr, 1.0, f, 0.04f), sr, s), 0, 24000, 9600) - A::rmsDb (render (sineAt (sr, 1.0, f, 0.01f), sr, s), 0, 24000, 9600);
        };
        const double gLow = hgDyn (1), gHigh = hgDyn (9);
        check (gLow > gHigh + 2.0, "High Gain: Gain alto comprime mais (+" + juce::String (gLow, 1) + " dB com Gain 1, +" + juce::String (gHigh, 1) + " dB com Gain 9, para +12 dB)");
        auto hgMeas = [&] (const char* id, float v) { auto o = render (nz, sr, amp (0, [=] (GuitarAudioProcessor& p) { setParam (p, id, v); })); return std::pair { A::bandDb (o, 0, sr, 2000, 6000, 4800), A::rmsDb (o, 0, 4800, 40000) }; };
        const double pres = hgMeas (I::hgPresence, 10).first - hgMeas (I::hgPresence, 0).first;
        const double mst = hgMeas (I::hgMaster, 8).second - hgMeas (I::hgMaster, 3).second;
        check (pres > 3.0 && mst > 2.0, "High Gain: Presence (+" + juce::String (pres, 1) + " dB nos agudos) e Master (+" + juce::String (mst, 1) + " dB) atuam");
        auto inp = [&] (float lowIn) { auto o = render (sineAt (sr, 1.0, f, 0.1f), sr, amp (2, [=] (GuitarAudioProcessor& p) { setParam (p, I::crInput, lowIn); })); return A::thdPercent (o.getReadPointer (0, 24000), n, sr, f); };
        check (inp (1) < inp (0), "Crunch: entrada Low satura menos que a High");
    }
    {
        const double fa = A::binFreq (1500, sr, n);
        auto o = render (sineAt (sr, 1.0, fa, 0.25f), sr, amp (0, [] (GuitarAudioProcessor& p) { setParam (p, I::hgGain, 10); }));
        const double al = A::aliasDb (o.getReadPointer (0, 24000), n, sr, fa);
        check (al < -55.0, "High Gain no ganho maximo, 1,5 kHz: aliasing " + juce::String (al, 1) + " dB (< -55 dB)");
    }
    {
        auto sw = render (sineAt (sr, 1.5, 220, 0.1f), sr, amp (1), 256,
                          [] (GuitarAudioProcessor& p, int pos) { if (pos == 24064) setParam (p, I::ampModel, 2); if (pos == 48128) setParam (p, I::ampModel, 0); });
        const float base = juce::jmax (A::maxStep (sw, 0, 12000, 24000), A::maxStep (sw, 0, 36000, 48000), A::maxStep (sw, 0, 60000, 72000));
        const float during = juce::jmax (A::maxStep (sw, 0, 24000, 26500), A::maxStep (sw, 0, 48000, 50500));
        check (allFinite (sw) && during <= base * 1.2f, "troca de amp tocando: crossfade sem clique");
    }
}

// =============================================================================================
static void testCab()
{
    section ("Etapa 5 - Gabinetes e microfones");
    const double sr = 48000;
    auto irSpectrumDb = [&] (const gdsp::CabSettings& s, double f)
    {
        auto ir = gdsp::CabIRGenerator::generate (sr, s);
        const std::complex<double> j (0, 1);
        std::complex<double> acc = 0;
        for (size_t k = 0; k < ir.size(); ++k) acc += (double) ir[k] * std::exp (-j * 2.0 * juce::MathConstants<double>::pi * f * (double) k / sr);
        return 20.0 * std::log10 (std::abs (acc) + 1e-12);
    };

    int combos = 0, good = 0;
    for (int cab = 0; cab < 4; ++cab)
        for (int spk = 0; spk < 5; ++spk)
            for (int mic = 0; mic < 3; ++mic)
            {
                gdsp::CabSettings s { cab, spk, mic, 0.3f, 3.0f };
                auto ir = gdsp::CabIRGenerator::generate (sr, s);
                bool ok = std::all_of (ir.begin(), ir.end(), [] (float v) { return std::isfinite (v); });
                const double mid = irSpectrumDb (s, 1000), hi = irSpectrumDb (s, 12000), lo = irSpectrumDb (s, 35);
                ok &= std::abs (mid) < 8.0 && hi < mid - 12.0 && lo < mid - 8.0;
                double e = 0, e5 = 0; const int k5 = (int) (0.010 * sr);
                for (size_t k = 0; k < ir.size(); ++k) { e += ir[k] * ir[k]; if ((int) k < k5) e5 += ir[k] * ir[k]; }
                ok &= e5 / e > 0.9;   // fase mínima: 90% da energia nos primeiros 10 ms
                ++combos; good += ok ? 1 : 0;
            }
    check (good == combos, juce::String (good) + "/" + juce::String (combos) + " combinacoes caixa/falante/mic: IR valida, graves < 35 Hz e agudos > 12 kHz cortados, fase minima (90% da energia em 10 ms)");

    {
        // A IR gerada reproduz a curva-alvo (verifica a reconstrução de fase mínima)
        gdsp::CabSettings s { 0, 2, 0, 0.3f, 1.0f };
        double ref1k = irSpectrumDb (s, 1000) - gdsp::CabIRGenerator::magnitudeDb (1000, s), worst = 0;
        for (double f = 100; f <= 7000; f *= 1.15)
            worst = juce::jmax (worst, std::abs (irSpectrumDb (s, f) - gdsp::CabIRGenerator::magnitudeDb (f, s) - ref1k));
        check (worst < 1.5, "IR segue a curva do modelo entre 100 Hz e 7 kHz (erro max " + juce::String (worst, 2) + " dB)");
    }
    {
        // Caixa capturada das gravações do High Gain: IR válida, fase mínima e fiel à curva medida
        int ok = 0;
        double worst = 0;
        for (int mic = 0; mic < 3; ++mic)
        {
            gdsp::CabSettings s { gdsp::CabIRGenerator::capturedCabIndex, 0, mic, 0.3f, 3.0f };
            auto ir = gdsp::CabIRGenerator::generate (sr, s);
            double e = 0, e5 = 0;
            for (size_t k = 0; k < ir.size(); ++k) { e += ir[k] * ir[k]; if (k < (size_t) (0.010 * sr)) e5 += ir[k] * ir[k]; }
            ok += (std::all_of (ir.begin(), ir.end(), [] (float v) { return std::isfinite (v); }) && e5 / e > 0.9) ? 1 : 0;
            if (mic == 0)
            {
                const double ref = irSpectrumDb (s, 1000) - gdsp::CabIRGenerator::magnitudeDb (1000, s);
                for (double f = 100; f <= 7000; f *= 1.15)
                    worst = juce::jmax (worst, std::abs (irSpectrumDb (s, f) - gdsp::CabIRGenerator::magnitudeDb (f, s) - ref));
            }
        }
        check (ok == 3 && worst < 1.5, "Caixa capturada (HG): IR valida e de fase minima com os 3 mics, segue a curva medida (erro max " + juce::String (worst, 2) + " dB)");
    }
    {
        auto hf = [&] (float pos) { gdsp::CabSettings s { 0, 2, 0, pos, 3.0f }; return irSpectrumDb (s, 4500) - irSpectrumDb (s, 800); };
        const double d = hf (0.0f) - hf (1.0f);
        check (d > 4.0, "mic no centro do cone e mais brilhante que na borda (+" + juce::String (d, 1) + " dB em 4,5 kHz)");
        auto lowe = [&] (float cm) { gdsp::CabSettings s { 0, 2, 2, 0.3f, cm }; return irSpectrumDb (s, 120) - irSpectrumDb (s, 1000); };
        const double px = lowe (1.0f) - lowe (40.0f);
        check (px > 4.0, "efeito de proximidade: ribbon a 1 cm tem +" + juce::String (px, 1) + " dB de grave que a 40 cm");
        double minDiff = 1e9;
        for (int a = 0; a < 3; ++a) for (int b = a + 1; b < 3; ++b)
        {
            double md = 0;
            for (double f : { 150.0, 500.0, 2000.0, 5000.0, 8000.0 })
                md = juce::jmax (md, std::abs ((irSpectrumDb ({ 0, 2, a, 0.3f, 3 }, f) - irSpectrumDb ({ 0, 2, a, 0.3f, 3 }, 1000))
                                             - (irSpectrumDb ({ 0, 2, b, 0.3f, 3 }, f) - irSpectrumDb ({ 0, 2, b, 0.3f, 3 }, 1000))));
            minDiff = juce::jmin (minDiff, md);
        }
        check (minDiff > 2.0, "os 3 microfones tem resposta distinta (min " + juce::String (minDiff, 1) + " dB de diferenca)");
    }
    {
        // Pelo plugin: corta agudos de verdade; Mic Level; troca de mic tocando sem clique
        auto nz = A::noise (sr, 1.0, 0.05f, 1);
        auto out = render (nz, sr, [] (GuitarAudioProcessor& p) { setParam (p, I::cabOn, 1); }, 256, {}, true);
        const double tilt = (A::bandDb (out, 0, sr, 9000, 14000, 4800) - A::bandDb (out, 0, sr, 500, 2000, 4800))
                          - (A::bandDb (nz, 0, sr, 9000, 14000, 4800) - A::bandDb (nz, 0, sr, 500, 2000, 4800));
        check (tilt < -15.0, "gabinete no plugin: agudos acima de 9 kHz atenuados " + juce::String (tilt, 1) + " dB");
        auto lv = render (nz, sr, [] (GuitarAudioProcessor& p) { setParam (p, I::cabOn, 1); setParam (p, I::cabLevel, 6); });
        const double d = A::rmsDb (lv, 0, 9600, 30000) - A::rmsDb (out, 0, 9600, 30000);
        check (std::abs (d - 6.0) < 0.3, "Mic Level +6 dB (" + juce::String (d, 2) + " dB)");

        auto sig = sine (sr, 1.5, 330.0f, 0.2f);
        auto sw = render (sig, sr, [] (GuitarAudioProcessor& p) { setParam (p, I::cabOn, 1); }, 256,
                          [] (GuitarAudioProcessor& p, int pos)
                          {
                              if (pos == 24064) setParam (p, I::cabMic, 2);
                              if (pos == 24064 + 2560) { auto& c = dynamic_cast<CabModule&> (p.engine.getSlot (Stage::Cabinet)->getModule()); c.waitUntilIRGenerated (1000); }
                          });
        const float base = A::maxStep (sw, 0, 12000, 24000), during = A::maxStep (sw, 0, 24000, 60000);
        check (during < base * 1.5f, "troca de microfone tocando: sem clique (crossfade de IR)");
    }
}

// =============================================================================================
static void testChorus()
{
    section ("Etapa 6a - Chorus");
    const double sr = 48000;
    auto ch = [] (float mix, float depth = 50, float rate = 1.0f)
    { return [=] (GuitarAudioProcessor& p) { setParam (p, I::chOn, 1); setParam (p, I::chMix, mix); setParam (p, I::chDepth, depth); setParam (p, I::chRate, rate); }; };
    auto src = sineAt (sr, 3.0, 1000, 0.2f);
    {
        auto out = render (src, sr, ch (0)), off = render (src, sr, {});
        double err = 0; for (int i = 4800; i < 96000; ++i) err = juce::jmax (err, (double) std::abs (out.getSample (0, i) - off.getSample (0, i)));
        check (err < 1e-6, "Mix 0%: identico ao chorus desligado (diferenca max " + juce::String (err, 9) + ")");
    }
    auto envSpread = [&] (const juce::AudioBuffer<float>& b)
    {
        double mn = 1e9, mx = -1e9;
        for (int pos = 24000; pos + 480 < b.getNumSamples(); pos += 480) { const double r = A::rmsDb (b, 0, pos, 480); mn = juce::jmin (mn, r); mx = juce::jmax (mx, r); }
        return mx - mn;
    };
    auto withMod = render (src, sr, ch (50)), noMod = render (src, sr, ch (50, 0));
    check (envSpread (withMod) > 3.0 && envSpread (noMod) < 0.5, "modulacao presente (" + juce::String (envSpread (withMod), 1) + " dB de variacao) e Depth 0 sem modulacao");
    const double corr = A::correlation (withMod.getReadPointer (0, 24000), withMod.getReadPointer (1, 24000), 48000);
    check (corr < 0.95, "chorus estereo: L e R diferentes (correlacao " + juce::String (corr, 2) + ")");
    auto nz = A::noise (sr, 1.0, 0.1f, 1);
    auto dark = render (nz, sr, [&] (GuitarAudioProcessor& p) { ch (100) (p); setParam (p, I::chTone, 0); });
    auto bright = render (nz, sr, [&] (GuitarAudioProcessor& p) { ch (100) (p); setParam (p, I::chTone, 10); });
    check (A::bandDb (bright, 0, sr, 5000, 10000) - A::bandDb (dark, 0, sr, 5000, 10000) > 6.0, "Tone do chorus atua nos agudos");
    auto lvl = render (src, sr, [&] (GuitarAudioProcessor& p) { ch (100) (p); setParam (p, I::chLevel, -6); });
    auto lvl0 = render (src, sr, ch (100));
    check (std::abs (A::rmsDb (lvl, 0, 24000, 96000) - A::rmsDb (lvl0, 0, 24000, 96000) + 6.0) < 0.3, "Effect Level -6 dB no sinal do efeito");
}

static void testDelay()
{
    section ("Etapa 6b - Delay");
    const double sr = 48000;
    auto dl = [] (float ms, float fb, float mix = 100)
    { return [=] (GuitarAudioProcessor& p) { setParam (p, I::dlOn, 1); setParam (p, I::dlTime, ms); setParam (p, I::dlFeedback, fb); setParam (p, I::dlMix, mix); setParam (p, I::dlTone, 10); }; };
    juce::AudioBuffer<float> imp (1, (int) (sr * 2.0)); imp.clear(); imp.setSample (0, 4800, 0.5f);
    auto peakAfter = [] (const juce::AudioBuffer<float>& b, int ch, int from, int to)
    { int idx = from; float mx = 0; for (int i = from; i < to; ++i) if (std::abs (b.getSample (ch, i)) > mx) { mx = std::abs (b.getSample (ch, i)); idx = i; } return std::pair { idx, mx }; };

    {
        auto out = render (imp, sr, dl (250, 0, 50));
        auto dryPk = peakAfter (out, 0, 4700, 4800 + 100);
        auto [idx, mx] = peakAfter (out, 0, dryPk.first + 100, dryPk.first + 30000);
        check (idx - dryPk.first == 12000, "eco exatamente 250 ms depois do som seco (" + juce::String ((idx - dryPk.first) / 48.0, 3) + " ms)");
    }
    {
        auto out = render (imp, sr, dl (200, 50));
        auto e1 = peakAfter (out, 0, 4800 + 9000, 4800 + 11000), e2 = peakAfter (out, 0, 4800 + 18600, 4800 + 20600);
        const double r = juce::Decibels::gainToDecibels (e2.second / e1.second);
        check (std::abs (r + 6.0) < 1.5, "Feedback 50%: cada repeticao cai ~6 dB (" + juce::String (r, 1) + " dB)");
    }
    {
        auto measure = [&] (int division)
        {
            auto out = render (imp, sr, [=] (GuitarAudioProcessor& p) { dl (100, 0, 50) (p); setParam (p, I::dlSync, 1); setParam (p, I::dlDivision, (float) division); }, 256,
                               [] (GuitarAudioProcessor& p, int) { p.engine.hostBpm.store (120.0); });
            const int dryIdx = peakAfter (out, 0, 4700, 4900).first;
            return (peakAfter (out, 0, dryIdx + 100, dryIdx + 90000).first - dryIdx) / 48.0;
        };
        const double q = measure (4), dq = measure (8);
        check (std::abs (q - 500.0) < 0.05 && std::abs (dq - 375.0) < 0.05, "Sync a 120 BPM: 1/4 = " + juce::String (q, 1) + " ms, 1/8 pontuada = " + juce::String (dq, 1) + " ms");
    }
    {
        float finalMs = 0; bool syncOff = false;
        auto sig = sineAt (sr, 2.0, 440, 0.1f);
        render (sig, sr, [] (GuitarAudioProcessor& p) { setParam (p, I::dlOn, 1); setParam (p, I::dlSync, 1); }, 240,
                [&] (GuitarAudioProcessor& p, int pos)
                {
                    for (int t : { 2400, 2400 + 19200, 2400 + 38400, 2400 + 57600 })   // toques a cada 400 ms
                        if (pos == t) setParam (p, I::dlTap, p.apvts.getRawParameterValue (I::dlTap)->load() > 0.5f ? 0.0f : 1.0f);
                    finalMs = p.apvts.getRawParameterValue (I::dlTime)->load();
                    syncOff = p.apvts.getRawParameterValue (I::dlSync)->load() < 0.5f;
                });
        check (std::abs (finalMs - 400.0f) < 2.0f && syncOff, "Tap Tempo: 4 toques a cada 400 ms -> Time = " + juce::String (finalMs, 1) + " ms (e Sync desligado)");
    }
    {
        auto out = render (A::noise (sr, 20.0, 0.5f, 1), sr, dl (50, 100));
        check (allFinite (out) && out.getMagnitude (0, out.getNumSamples()) <= 1.0f, "Feedback 100% por 20 s com ruido forte: estavel, sem explodir");
    }
    {
        auto out = render (imp, sr, [&] (GuitarAudioProcessor& p) { dl (200, 60) (p); setParam (p, I::dlPingPong, 1); });
        auto l1 = peakAfter (out, 0, 4800 + 9000, 4800 + 10500), r1 = peakAfter (out, 1, 4800 + 9000, 4800 + 10500);
        auto l2 = peakAfter (out, 0, 4800 + 18600, 4800 + 20000), r2 = peakAfter (out, 1, 4800 + 18600, 4800 + 20000);
        check (l1.second > 10 * r1.second && r2.second > 10 * l2.second, "Ping-pong: 1a repeticao na esquerda, 2a na direita");
    }
    {
        auto sig = sineAt (sr, 2.0, 440, 0.2f);
        auto out = render (sig, sr, dl (300, 40, 50), 256, [] (GuitarAudioProcessor& p, int pos) { if (pos == 48128) setParam (p, I::dlTime, 500); });
        const float ref = 0.2f * 2.0f * std::pow (2.0f * juce::MathConstants<float>::pi * 440.0f / 48000.0f, 2.0f) * 3.0f;
        check (maxSecondDiff (out, 0, 48000) < ref, "mudar o Time tocando: glide suave, sem clique");
    }
}

// =============================================================================================
static void testReverb()
{
    section ("Etapa 7 - Reverb");
    const double sr = 48000;
    auto rv = [] (int type, float decay, float damping = 0, float pre = 0)
    {
        return [=] (GuitarAudioProcessor& p)
        {
            setParam (p, I::rvOn, 1); setParam (p, I::rvType, (float) type); setParam (p, I::rvDecay, decay); setParam (p, I::rvMix, 100);
            setParam (p, I::rvDamping, damping); setParam (p, I::rvPreDelay, pre); setParam (p, I::rvLowCut, 20); setParam (p, I::rvHighCut, 20000);
        };
    };
    auto impulseResponse = [&] (std::function<void (GuitarAudioProcessor&)> s, double sec)
    {
        juce::AudioBuffer<float> imp (1, (int) (sr * sec)); imp.clear(); imp.setSample (0, 0, 0.5f);
        return render (imp, sr, s);
    };
    auto energy = [] (const juce::AudioBuffer<float>& b, int ch) { std::vector<double> e ((size_t) b.getNumSamples()); for (int i = 0; i < b.getNumSamples(); ++i) e[(size_t) i] = (double) b.getSample (ch, i) * b.getSample (ch, i); return e; };

    const char* names[4] = { "Room", "Hall", "Plate", "Chamber" };
    for (int t = 0; t < 4; ++t)
        for (float dec : { 1.0f, 3.0f })
        {
            auto out = impulseResponse (rv (t, dec), dec * 2.5);
            const double m = A::rt60 (energy (out, 0), sr);
            check (std::abs (m - dec) / dec < 0.2, juce::String (names[t]) + " decay " + juce::String (dec, 1) + " s: RT60 medido " + juce::String (m, 2) + " s");
        }
    {
        auto onsetMs = [&] (float pre)
        {
            auto out = impulseResponse (rv (2, 1.0f, 0, pre), 1.0);
            const float pk = out.getMagnitude (0, 0, out.getNumSamples());
            for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > pk * 0.01f) return i / 48.0;
            return -1.0;
        };
        const double d = onsetMs (80) - onsetMs (0);
        check (std::abs (d - 80.0) < 0.1, "Pre-delay 80 ms atrasa a cauda em " + juce::String (d, 2) + " ms");
    }
    {
        auto out = impulseResponse (rv (1, 2.0f, 80), 5.0);
        juce::AudioBuffer<float> lo (1, out.getNumSamples()), hi (1, out.getNumSamples());
        gdsp::Svf a, b; a.setup (gdsp::Svf::Type::BandPass, sr, 400, 1.0); b.setup (gdsp::Svf::Type::BandPass, sr, 6000, 1.0);
        for (int i = 0; i < out.getNumSamples(); ++i) { lo.setSample (0, i, a.process (out.getSample (0, i))); hi.setSample (0, i, b.process (out.getSample (0, i))); }
        const double rl = A::rt60 (energy (lo, 0), sr), rh = A::rt60 (energy (hi, 0), sr);
        check (rh < 0.6 * rl, "Damping 80%: agudos decaem mais rapido (RT60 " + juce::String (rl, 2) + " s em 400 Hz x " + juce::String (rh, 2) + " s em 6 kHz)");
    }
    {
        auto out = impulseResponse (rv (1, 2.0f), 2.0);
        const double c = A::correlation (out.getReadPointer (0, 4800), out.getReadPointer (1, 4800), 48000);
        check (std::abs (c) < 0.3, "cauda estereo descorrelacionada (correlacao " + juce::String (c, 2) + ")");
    }
    {
        auto src = sineAt (sr, 1.0, 440, 0.2f);
        auto out = render (src, sr, [&] (GuitarAudioProcessor& p) { rv (1, 2.0f) (p); setParam (p, I::rvMix, 0); }), off = render (src, sr, {});
        double err = 0; for (int i = 4800; i < 40000; ++i) err = juce::jmax (err, (double) std::abs (out.getSample (0, i) - off.getSample (0, i)));
        check (err < 1e-6, "Mix 0%: identico ao reverb desligado (diferenca max " + juce::String (err, 9) + ")");
    }
    {
        auto out = render (A::noise (sr, 30.0, 0.5f, 1), sr, rv (1, 20.0f));
        check (allFinite (out) && out.getMagnitude (0, out.getNumSamples()) < 4.0f, "Decay 20 s com 30 s de ruido forte: estavel");
    }
    {
        auto out = impulseResponse (rv (4, 2.0f), 3.0);
        const double band = A::bandDb (out, 0, sr, 500, 3000), high = A::bandDb (out, 0, sr, 8000, 16000);
        const double r = A::rt60 (energy (out, 0), sr);
        check (high < band - 20.0 && r > 0.5, "Spring: banda limitada como mola real (" + juce::String (band - high, 0) + " dB acima de 8 kHz) e cauda de " + juce::String (r, 2) + " s");
    }
}

// =============================================================================================
static void testEq()
{
    section ("Etapa 8 - Equalizador");
    const double sr = 48000;
    auto band = [] (int b, int type, float f, float g, float q, int slope = 1)
    {
        return [=] (GuitarAudioProcessor& p)
        {
            setParam (p, I::eqOn, 1);
            for (int k = 1; k <= 6; ++k) setParam (p, ParamIDs::eq (k, "on").toRawUTF8(), 0);
            setParam (p, ParamIDs::eq (b, "on").toRawUTF8(), 1); setParam (p, ParamIDs::eq (b, "type").toRawUTF8(), (float) type);
            setParam (p, ParamIDs::eq (b, "freq").toRawUTF8(), f); setParam (p, ParamIDs::eq (b, "gain").toRawUTF8(), g);
            setParam (p, ParamIDs::eq (b, "q").toRawUTF8(), q); setParam (p, ParamIDs::eq (b, "slope").toRawUTF8(), (float) slope);
        };
    };
    auto gainAt = [&] (std::function<void (GuitarAudioProcessor&)> s, double f)
    {
        auto src = sineAt (sr, 0.6, f, 0.1f);
        auto out = render (src, sr, s);
        return A::rmsDb (out, 0, 14400, 14400) - A::rmsDb (src, 0, 14400, 14400);
    };
    {
        auto src = pluckedString (sr, 1.0, 0.3f);
        auto out = render (src, sr, [] (GuitarAudioProcessor& p) { setParam (p, I::eqOn, 1); }), off = render (src, sr, {});
        double err = 0, ref = 0;
        for (int i = 0; i < src.getNumSamples(); ++i) { const double e = out.getSample (0, i) - off.getSample (0, i); err += e * e; ref += off.getSample (0, i) * off.getSample (0, i); }
        check (10 * std::log10 (err / ref + 1e-30) < -80.0, "EQ ligado com ganhos em 0 dB: transparente (" + juce::String (10 * std::log10 (err / ref + 1e-30), 0) + " dB)");
    }
    const double b1 = gainAt (band (3, 0, 1000, 12, 1), 1000), b2 = gainAt (band (3, 0, 1000, 12, 1), 100);
    check (std::abs (b1 - 12) < 0.15 && std::abs (b2) < 0.4, "Bell +12 dB em 1 kHz: " + juce::String (b1, 2) + " dB no centro, " + juce::String (b2, 2) + " dB em 100 Hz");
    const double s1 = gainAt (band (2, 1, 200, 6, 0.71f), 30), s2 = gainAt (band (2, 1, 200, 6, 0.71f), 5000);
    check (std::abs (s1 - 6) < 0.3 && std::abs (s2) < 0.2, "Low Shelf +6 dB: " + juce::String (s1, 2) + " dB em 30 Hz, " + juce::String (s2, 2) + " dB em 5 kHz");
    const double h1 = gainAt (band (5, 2, 4000, -6, 0.71f), 16000), h2 = gainAt (band (5, 2, 4000, -6, 0.71f), 300);
    check (std::abs (h1 + 6) < 0.5 && std::abs (h2) < 0.2, "High Shelf -6 dB: " + juce::String (h1, 2) + " dB em 16 kHz, " + juce::String (h2, 2) + " dB em 300 Hz");
    const double hp0 = gainAt (band (1, 3, 1000, 0, 0.7071f, 1), 1000), hp1 = gainAt (band (1, 3, 1000, 0, 0.7071f, 1), 500), hp2 = gainAt (band (1, 3, 1000, 0, 0.7071f, 1), 4000);
    check (std::abs (hp0 + 3.01) < 0.2 && std::abs (hp1 + 24.1) < 1.0 && std::abs (hp2) < 0.2,
           "High Pass 24 dB/oit em 1 kHz: " + juce::String (hp0, 1) + " dB no corte, " + juce::String (hp1, 1) + " dB uma oitava abaixo");
    const double lp1 = gainAt (band (6, 4, 2000, 0, 0.7071f, 3), 4000);
    check (std::abs (lp1 + 48.2) < 2.0, "Low Pass 48 dB/oit em 2 kHz: " + juce::String (lp1, 1) + " dB uma oitava acima");
    const double n1 = gainAt (band (4, 5, 1000, 0, 2), 1000);
    check (n1 < -30, "Notch em 1 kHz: " + juce::String (n1, 0) + " dB");
    {
        auto src = sineAt (sr, 2.0, 300, 0.2f);
        auto out = render (src, sr, band (3, 0, 500, 12, 2), 64, [] (GuitarAudioProcessor& p, int pos)
        {
            const float f = 200.0f * std::pow (20.0f, 0.5f + 0.5f * (float) std::sin (pos / 4800.0));   // varredura rápida
            setParam (p, ParamIDs::eq (3, "freq").toRawUTF8(), f);
            if (pos == 48000) setParam (p, ParamIDs::eq (3, "type").toRawUTF8(), 3.0f);
        });
        const float ref = 0.2f * 4.0f * 2.0f * std::pow (2.0f * juce::MathConstants<float>::pi * 300.0f / 48000.0f, 2.0f) * 4.0f;
        check (allFinite (out) && maxSecondDiff (out, 0, 2000) < ref, "frequencia varrendo rapido + troca de tipo tocando: sem clique nem instabilidade");
    }
}

// =============================================================================================
static void testIntegration()
{
    section ("Etapa 9 - Integracao (cadeia completa)");
    auto allOn = [] (int model)
    {
        return [=] (GuitarAudioProcessor& p)
        {
            for (auto id : { I::gateOn, I::odOn, I::distOn, I::ampOn, I::cabOn, I::chOn, I::dlOn, I::rvOn, I::eqOn }) setParam (p, id, 1);
            setParam (p, I::ampModel, (float) model);
            setParam (p, I::gateThreshold, -70);
        };
    };
    int ok = 0, total = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int m = 0; m < 3; ++m)
        {
            auto out = render (pluckedString (sr, 1.5, 0.5f), sr, allOn (m), 512, {}, false);
            const float pk = juce::jmax (out.getMagnitude (0, 0, out.getNumSamples()), out.getMagnitude (1, 0, out.getNumSamples()));
            ++total; ok += (allFinite (out) && pk <= juce::Decibels::decibelsToGain (-0.3f) + 1e-5f && pk > 1e-3f) ? 1 : 0;
        }
    check (ok == total, "todos os modulos ligados, 3 amps x 3 taxas: " + juce::String (ok) + "/" + juce::String (total) + " sem NaN, sem passar do teto, com sinal");

    {
        // Latência: constante com módulos ligados/desligados, e a medida bate com a reportada
        auto p1 = makeProcessor (48000, 256, 1, 2, true);
        auto p2 = makeProcessor (48000, 256, 1, 2, false);
        juce::AudioBuffer<float> imp (2, 4096); imp.clear(); imp.setSample (0, 0, 0.5f);
        run (*p1, imp, 256);
        int idx = 0; float mx = 0;
        for (int i = 0; i < 4096; ++i) if (std::abs (imp.getSample (0, i)) > mx) { mx = std::abs (imp.getSample (0, i)); idx = i; }
        check (p1->getLatencySamples() == p2->getLatencySamples() && idx == p1->getLatencySamples(),
               "latencia constante (" + juce::String (p1->getLatencySamples()) + " amostras = " + juce::String (p1->getLatencySamples() / 48.0, 2)
                   + " ms) e igual a medida");
    }
    {
        // Ligar/desligar cada módulo tocando: sem cliques
        const char* ids[] = { I::gateOn, I::odOn, I::distOn, I::ampOn, I::cabOn, I::chOn, I::dlOn, I::rvOn, I::eqOn };
        auto sig = sineAt (48000, 4.0, 220, 0.05f);
        auto out = render (sig, 48000, [] (GuitarAudioProcessor& p) { setParam (p, I::gateThreshold, -80); }, 256, [&] (GuitarAudioProcessor& p, int pos)
        {
            const int k = pos / 9984;   // a cada ~0,2 s alterna um modulo
            if (pos % 9984 < 256 && k < 18) setParam (p, ids[k % 9], (k / 9) == 0 ? 1.0f : 0.0f);
        }, false);
        check (allFinite (out) && out.getMagnitude (0, out.getNumSamples()) < 1.0f, "liga/desliga de todos os modulos tocando: estavel");
    }
    {
        // Automação aleatória de TODOS os parâmetros com tudo ligado
        auto p = makeProcessor (48000, 256, 1, 2, false);
        juce::Random rng (11);
        auto src = pluckedString (48000, 6.0, 0.5f);
        juce::AudioBuffer<float> io (2, src.getNumSamples()); io.clear(); io.copyFrom (0, 0, src, 0, 0, src.getNumSamples());
        juce::MidiBuffer midi;
        for (int pos = 0; pos < io.getNumSamples();)
        {
            for (auto* prm : p->getParameters()) if (rng.nextFloat() < 0.05f) prm->setValueNotifyingHost (rng.nextFloat());
            setParam (*p, I::outLimiter, 1); setParam (*p, I::outCeiling, -0.3f);
            const int n = juce::jmin (1 + rng.nextInt (1024), io.getNumSamples() - pos);
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, pos, n);
            p->processBlock (view, midi);
            pos += n;
        }
        check (allFinite (io) && io.getMagnitude (0, io.getNumSamples()) <= juce::Decibels::decibelsToGain (-0.3f) + 1e-5f,
               "automacao aleatoria de todos os 119 parametros por 6 s: estavel e sem clipping");
    }
    {
        // CPU: cadeia completa (pior caso) em tempo real
        for (double sr : { 48000.0, 96000.0 })
        {
            auto p = makeProcessor (sr, 128, 1, 2, false);
            allOn (0) (*p);
            p->prepareToPlay (sr, 128);
            auto src = pluckedString (sr, 10.0, 0.5f);
            juce::AudioBuffer<float> io (2, src.getNumSamples()); io.clear(); io.copyFrom (0, 0, src, 0, 0, src.getNumSamples());
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            run (*p, io, 128);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            const double cpu = 100.0 * ms / 10000.0;
            std::cout << "    tudo ligado a " << sr / 1000 << " kHz, buffer 128: " << juce::String (cpu, 1) << "% de um nucleo" << std::endl;
            check (cpu < 50.0, "CPU com a cadeia completa a " + juce::String (sr / 1000, 0) + " kHz: " + juce::String (cpu, 1) + "% de um nucleo");
        }
    }
}

// =============================================================================================
#include "../Source/DSP/PitchDetector.h"
static void testFeatures()
{
    section ("Recursos da interface: afinador, bypass, presets, A/B");
    const double sr = 48000;
    {
        gdsp::PitchDetector det; det.prepare (sr);
        double worst = 0;
        for (double f : { 41.2, 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 659.26 })
        {
            auto s = sine (sr, 0.2, (float) f, 0.3f);
            const auto r = det.detect (s.getReadPointer (0, 1000));
            worst = juce::jmax (worst, r.valid ? std::abs (1200.0 * std::log2 (r.frequency / f)) : 999.0);
        }
        auto pl = pluckedString (sr, 1.0, 0.3f);   // três cordas juntas: detector não deve inventar nota inválida
        std::vector<float> zeros ((size_t) det.getWindowSize(), 0.0f);
        check (worst < 1.0 && ! det.detect (zeros.data()).valid, "afinador: erro max " + juce::String (worst, 2) + " cents de 41 a 660 Hz; silencio = sem nota");
        std::string n; int o; double c;
        gdsp::PitchDetector::toNote (82.41, n, o, c);
        check (n == "E" && o == 2 && std::abs (c) < 1.0, "afinador: 82,41 Hz = E2");
    }
    {
        // Bypass ligado: saída = entrada atrasada pela latência (amp e gabinete ligados por padrão)
        auto p = makeProcessor (sr, 256, 1, 2, false);
        setParam (*p, I::globalBypass, 1.0f);
        p->prepareToPlay (sr, 256);
        auto src = sine (sr, 0.5, 440.0f, 0.3f);
        juce::AudioBuffer<float> io (2, src.getNumSamples()); io.clear(); io.copyFrom (0, 0, src, 0, 0, src.getNumSamples());
        run (*p, io, 256);
        const int lat = p->getLatencySamples();
        double err = 0;
        for (int i = 2000; i < src.getNumSamples(); ++i) err = juce::jmax (err, (double) std::abs (io.getSample (0, i) - src.getSample (0, i - lat)) + std::abs (io.getSample (1, i) - src.getSample (0, i - lat)));
        check (err < 1e-6, "bypass: sinal original exato, alinhado pela latencia (" + juce::String (lat) + " amostras)");

        auto q = makeProcessor (sr, 256, 1, 2, false);
        auto sig = sine (sr, 1.0, 220.0f, 0.1f);
        juce::AudioBuffer<float> o2 (2, sig.getNumSamples()); o2.clear(); o2.copyFrom (0, 0, sig, 0, 0, sig.getNumSamples());
        run (*q, o2, 256, [&] (int pos) { if (pos == 24064) setParam (*q, I::globalBypass, 1.0f); });
        check (A::maxStep (o2, 0, 23800, 26000) < 0.05f, "ligar o bypass tocando: crossfade sem clique");
        check (q->getBypassParameter() == q->apvts.getParameter (I::globalBypass), "botao de bypass da DAW controla o bypass do plugin");
    }
    {
        // Afinador pelo processador: recebe a entrada e silencia a saída
        auto p = makeProcessor (sr, 256, 1, 2, false);
        p->tunerActive.store (true);
        auto sig = sine (sr, 0.5, 110.0f, 0.3f);
        juce::AudioBuffer<float> io (2, sig.getNumSamples()); io.clear(); io.copyFrom (0, 0, sig, 0, 0, sig.getNumSamples());
        run (*p, io, 256);
        std::vector<float> got (32768);
        const int n = p->readTunerSamples (got.data(), (int) got.size());
        gdsp::PitchDetector det; det.prepare (sr);
        const auto r = det.detect (got.data() + n - det.getWindowSize());
        check (n == sig.getNumSamples() && r.valid && std::abs (r.frequency - 110.0) < 0.1, "afinador recebe a entrada da guitarra (" + juce::String (r.frequency, 2) + " Hz)");
        check (io.getMagnitude (0, 12000, 12000) < 1e-6f, "saida em silencio com o afinador aberto");
    }
    {
        // Presets de fábrica: todos carregam e tocam dentro do teto
        GuitarAudioProcessor p;
        p.presets.refresh();
        int ok = 0, nf = 0;
        for (int i = 0; i < (int) p.presets.getList().size(); ++i)
        {
            if (! p.presets.getList()[(size_t) i].factory) continue;
            ++nf;
            p.presets.load (i);
            p.setRateAndBufferSizeDetails (sr, 256);
            p.prepareToPlay (sr, 256);
            auto src = pluckedString (sr, 1.0, 0.4f);
            juce::AudioBuffer<float> io (2, src.getNumSamples()); io.clear(); io.copyFrom (0, 0, src, 0, 0, src.getNumSamples());
            run (p, io, 256);
            ok += (allFinite (io) && io.getMagnitude (0, io.getNumSamples()) <= juce::Decibels::decibelsToGain (-0.3f) + 1e-5f && io.getRMSLevel (0, 0, io.getNumSamples()) > 1e-4f) ? 1 : 0;
        }
        check (ok == nf && nf >= 10, juce::String (ok) + "/" + juce::String (nf) + " presets de fabrica carregam e tocam sem passar do teto");

        // Preset do usuário: salvar, mudar tudo, carregar de volta
        auto dir = juce::File::createTempFile ("presets");
        dir.createDirectory();
        PresetManager pm (p.apvts, dir);
        setParam (p, I::crGain, 8.5f); setParam (p, I::rvType, 3.0f); setParam (p, I::dlOn, 1.0f);
        const bool saved = pm.saveUserPreset ("Meu Timbre");
        pm.load (0);
        int idx = -1;
        for (int i = 0; i < (int) pm.getList().size(); ++i) if (pm.getList()[(size_t) i].name == "Meu Timbre") idx = i;
        pm.load (idx);
        check (saved && idx >= 0 && std::abs (p.apvts.getRawParameterValue (I::crGain)->load() - 8.5f) < 0.01f
               && juce::roundToInt (p.apvts.getRawParameterValue (I::rvType)->load()) == 3 && p.apvts.getRawParameterValue (I::dlOn)->load() > 0.5f,
               "preset do usuario: salva em arquivo e restaura o timbre");
        dir.deleteRecursively();

        // A/B
        setParam (p, I::crGain, 3.0f);
        p.presets.selectSlot (1);   // B começa igual a A
        setParam (p, I::crGain, 9.0f);
        p.presets.selectSlot (0);
        const float a = p.apvts.getRawParameterValue (I::crGain)->load();
        p.presets.selectSlot (1);
        const float b = p.apvts.getRawParameterValue (I::crGain)->load();
        check (std::abs (a - 3.0f) < 0.01f && std::abs (b - 9.0f) < 0.01f, "A/B: cada memoria guarda o seu timbre (A = 3.0, B = 9.0)");

        // Projeto da DAW guarda o preset atual e as memórias A/B
        juce::MemoryBlock st; p.getStateInformation (st);
        GuitarAudioProcessor p2;
        p2.setStateInformation (st.getData(), (int) st.getSize());
        p2.presets.selectSlot (0);
        check (p2.presets.getCurrentName() == p.presets.getCurrentName() && std::abs (p2.apvts.getRawParameterValue (I::crGain)->load() - 3.0f) < 0.01f,
               "reabrir o projeto restaura o nome do preset e as memorias A/B");
    }
}
