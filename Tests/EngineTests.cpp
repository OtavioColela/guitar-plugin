// Suíte de testes da engine (etapa 1). Retorna código 0 se tudo passar.
// Cada etapa nova acrescenta seus testes aqui; os anteriores sempre rodam de novo.
#include "TestUtils.h"
#include "../Source/Modules/InputModule.h"
#include "ModuleTests.h"

using namespace test;

// Módulo de teste: atrasa 32 amostras e aplica -6 dB. Serve para validar o ModuleSlot.
struct DelayGainTestModule : Module
{
    static constexpr int lat = 32;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> d { 64 };
    void prepare (const juce::dsp::ProcessSpec& s) override { d.prepare (s); d.setDelay ((float) lat); }
    void reset() override { d.reset(); }
    void process (juce::dsp::AudioBlock<float>& b) override
    {
        d.process (juce::dsp::ProcessContextReplacing<float> (b));
        b.multiplyBy (0.5f);
    }
    int getLatencySamples() const override { return lat; }
};

static void testModuleSlot()
{
    section ("ModuleSlot: bypass sem cliques e latencia constante");
    const double sr = 48000.0;
    std::atomic<float> enabled { 1.0f };
    ModuleSlot slot (std::make_unique<DelayGainTestModule>(), &enabled);
    slot.prepare (sr, 256, 1);

    check (slot.getLatencySamples() == 32, "latencia do slot = latencia do modulo (32)");

    // Liga/desliga a cada 0,1 s durante um seno de 220 Hz.
    auto sig = sine (sr, 2.0, 220.0f, 0.8f);
    const float ref = 0.8f * std::pow (2.0f * juce::MathConstants<float>::pi * 220.0f / (float) sr, 2.0f);
    for (int pos = 0, k = 0; pos < sig.getNumSamples(); pos += 256, ++k)
    {
        if (pos % 4800 < 256) enabled = (k / 19) % 2 == 0 ? 1.0f : 0.0f;
        auto block = juce::dsp::AudioBlock<float> (sig).getSubBlock ((size_t) pos, (size_t) juce::jmin (256, sig.getNumSamples() - pos));
        slot.process (block);
    }
    const float jump = maxSecondDiff (sig, 0, 64);
    check (jump < ref * 1.5f, "sem cliques ao ligar/desligar (salto max " + juce::String (jump / ref, 2) + "x do seno puro)");

    // Latência igual ligado e desligado: impulso deve sair na mesma posição.
    auto impulsePos = [&] (float on)
    {
        ModuleSlot s (std::make_unique<DelayGainTestModule>(), &enabled);
        enabled = on;
        s.prepare (sr, 128, 1);
        juce::AudioBuffer<float> b (1, 128); b.clear(); b.setSample (0, 0, 1.0f);
        auto blk = juce::dsp::AudioBlock<float> (b);
        s.process (blk);
        int idx = -1; float mx = 0;
        for (int n = 0; n < 128; ++n) if (std::abs (b.getSample (0, n)) > mx) { mx = std::abs (b.getSample (0, n)); idx = n; }
        return idx;
    };
    check (impulsePos (1.0f) == 32 && impulsePos (0.0f) == 32, "latencia constante ligado/desligado (impulso em 32)");
}

static void testFormatsAndRates()
{
    section ("Taxas de amostragem, layouts e tamanhos de buffer");
    const double rates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };
    const int blocks[] = { 1, 7, 64, 333, 1024 };
    const int layouts[][2] = { { 1, 1 }, { 1, 2 }, { 2, 2 } };
    int combos = 0, ok = 0;

    for (double sr : rates)
        for (auto& l : layouts)
            for (int bs : blocks)
            {
                auto p = makeProcessor (sr, 512, l[0], l[1]);
                auto src = pluckedString (sr, 0.25);
                juce::AudioBuffer<float> io (juce::jmax (l[0], l[1]), src.getNumSamples());
                io.clear();
                for (int c = 0; c < l[0]; ++c) io.copyFrom (c, 0, src, 0, 0, src.getNumSamples());
                run (*p, io, bs);   // bs pode ser maior que o preparado (512 vs 1024): engine divide
                bool good = allFinite (io) && io.getMagnitude (0, 0, io.getNumSamples()) > 1e-3f;
                if (l[1] == 2) good &= io.getMagnitude (1, 0, io.getNumSamples()) > 1e-3f;
                ++combos; ok += good ? 1 : 0;
            }
    check (ok == combos, juce::String (ok) + "/" + juce::String (combos) + " combinacoes (6 taxas x 3 layouts x 5 buffers) sem NaN e com sinal");
}

static void testTransparency()
{
    section ("Transparencia com parametros padrao (null test)");
    {
        // Graves: o bloqueador de DC (2 Hz) gera um desvio de fase minimo, então aqui conferimos o nivel.
        auto p = makeProcessor (48000, 256, 1, 1);
        auto io = sine (48000, 2.0, 41.2f, 0.5f);   // Mi grave de um baixo / guitarra afinada em drop
        auto dry = io;
        run (*p, io, 256);
        const float db = juce::Decibels::gainToDecibels (io.getRMSLevel (0, 48000, 48000) / dry.getRMSLevel (0, 48000, 48000));
        check (std::abs (db) < 0.05f, "41 Hz passa sem perda (" + juce::String (db, 3) + " dB)");
    }
    for (float f : { 1000.0f, 8000.0f })
    {
        auto p = makeProcessor (48000, 256, 1, 2);
        auto src = sine (48000, 1.0, f, 0.5f);
        juce::AudioBuffer<float> io (2, src.getNumSamples());
        io.clear(); io.copyFrom (0, 0, src, 0, 0, src.getNumSamples());
        run (*p, io, 256);
        const int lat = p->getLatencySamples(), start = 24000;
        double err = 0, ref = 0;
        for (int n = start; n < src.getNumSamples(); ++n)
        {
            const double e = io.getSample (0, n) - src.getSample (0, n - lat);
            err += e * e; ref += (double) src.getSample (0, n) * src.getSample (0, n);
        }
        const double db = 10.0 * std::log10 (err / ref + 1e-30);
        check (db < -40.0, juce::String (f, 0) + " Hz: residuo " + juce::String (db, 1) + " dB (< -40 dB)");
        check (io.getRMSLevel (0, start, 1000) == io.getRMSLevel (1, start, 1000), juce::String (f, 0) + " Hz: mono->estereo com L = R");
    }
}

static void testInputGain()
{
    section ("Input Gain");
    auto p = makeProcessor (48000, 128, 1, 1);
    setParam (*p, ParamIDs::outLimiter, 0.0f);
    auto io = sine (48000, 1.0, 440.0f, 0.1f);
    const float ref = 0.4f * std::pow (2.0f * juce::MathConstants<float>::pi * 440.0f / 48000.0f, 2.0f);
    run (*p, io, 128, [&] (int pos) { if (pos == 24064) setParam (*p, ParamIDs::inGain, 12.0f); });
    const float before = io.getRMSLevel (0, 12000, 4800), after = io.getRMSLevel (0, 40000, 4800);
    check (std::abs (juce::Decibels::gainToDecibels (after / before) - 12.0f) < 0.1f,
           "+12 dB aplicado com precisao (" + juce::String (juce::Decibels::gainToDecibels (after / before), 2) + " dB)");
    check (maxSecondDiff (io, 0, 1000) < ref * 1.5f, "mudanca de ganho suave, sem clique");
}

static void testOutputAndLimiter()
{
    section ("Output Level e limitador");
    {
        auto p = makeProcessor (48000, 256, 1, 2);
        setParam (*p, ParamIDs::outGain, -6.0f);
        auto io = sine (48000, 1.0, 440.0f, 0.3f, 2);
        auto dry = io;
        run (*p, io, 256);
        const float db = juce::Decibels::gainToDecibels (io.getRMSLevel (0, 24000, 9600) / dry.getRMSLevel (0, 24000, 9600));
        check (std::abs (db + 6.0f) < 0.05f, "Output -6 dB aplicado (" + juce::String (db, 2) + " dB)");
    }
    for (float ceilingDb : { -0.3f, -6.0f })
    {
        auto p = makeProcessor (48000, 256, 1, 2);
        setParam (*p, ParamIDs::inGain, 24.0f);
        setParam (*p, ParamIDs::outCeiling, ceilingDb);
        auto io = pluckedString (48000, 1.0, 0.9f);
        juce::AudioBuffer<float> st (2, io.getNumSamples()); st.clear(); st.copyFrom (0, 0, io, 0, 0, io.getNumSamples());
        run (*p, st, 256);
        const float pk = juce::Decibels::gainToDecibels (juce::jmax (st.getMagnitude (0, 0, st.getNumSamples()), st.getMagnitude (1, 0, st.getNumSamples())));
        check (pk <= ceilingDb + 0.001f, "limitador segura +24 dB no teto " + juce::String (ceilingDb, 1) + " dBFS (pico " + juce::String (pk, 2) + ")");
    }
    {
        auto p = makeProcessor (48000, 256, 1, 1);
        setParam (*p, ParamIDs::inGain, 24.0f);
        setParam (*p, ParamIDs::outLimiter, 0.0f);
        auto io = sine (48000, 0.5, 440.0f, 0.5f);
        run (*p, io, 256);
        check (io.getMagnitude (0, 0, io.getNumSamples()) > 1.0f, "limitador desligado realmente deixa de atuar");
    }
}

static void testStateAndSafety()
{
    section ("Estado, automacao e seguranca");
    {
        auto p = makeProcessor (48000, 256, 1, 2);
        juce::Random rng (7);
        // Compara o valor efetivo: texto igual (botões/escolhas) ou diferença < 1e-5 (contínuos,
        // o XML arredonda a 7ª casa decimal).
        juce::StringArray saved; std::vector<float> savedNorm;
        for (auto* prm : p->getParameters())
        {
            prm->setValueNotifyingHost (rng.nextFloat());
            saved.add (prm->getCurrentValueAsText()); savedNorm.push_back (prm->getValue());
        }
        juce::MemoryBlock state; p->getStateInformation (state);
        for (auto* prm : p->getParameters()) prm->setValueNotifyingHost (prm->getDefaultValue());

        auto p2 = makeProcessor (48000, 256, 1, 2);   // nova instancia, como reabrir o projeto
        p2->setStateInformation (state.getData(), (int) state.getSize());
        bool same = true; int i = 0;
        for (auto* prm : p2->getParameters())
        {
            const bool ok = prm->getCurrentValueAsText() == saved[i] || std::abs (prm->getValue() - savedNorm[(size_t) i]) < 1e-5f;
            if (! ok) std::cout << "    difere: " << prm->getName (64) << " salvo=" << saved[i] << " restaurado=" << prm->getCurrentValueAsText() << std::endl;
            same &= ok; ++i;
        }
        check (same, "salvar e reabrir restaura todos os " + juce::String (saved.size()) + " parametros");
        check (p->getParameters().size() > 0 && p->getLatencySamples() == p2->getLatencySamples(), "latencia reportada consistente");
    }
    {
        auto p = makeProcessor (48000, 256, 1, 2);
        juce::Random rng (3);
        auto src = pluckedString (48000, 3.0, 0.8f);
        juce::AudioBuffer<float> io (2, src.getNumSamples()); io.clear(); io.copyFrom (0, 0, src, 0, 0, src.getNumSamples());
        juce::MidiBuffer midi;
        for (int pos = 0; pos < io.getNumSamples();)
        {
            for (auto* prm : p->getParameters()) if (rng.nextFloat() < 0.3f) prm->setValueNotifyingHost (rng.nextFloat());
            setParam (*p, ParamIDs::outLimiter, 1.0f);
            const int n = juce::jmin (1 + rng.nextInt (700), io.getNumSamples() - pos);
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, pos, n);
            p->processBlock (view, midi);
            pos += n;
        }
        const float ceil = juce::Decibels::decibelsToGain (0.0f);
        check (allFinite (io) && io.getMagnitude (0, io.getNumSamples()) <= ceil, "automacao aleatoria + blocos aleatorios: estavel e sem clipping");
    }
    {
        auto p = makeProcessor (48000, 256, 1, 2);
        juce::AudioBuffer<float> io (2, 48000); io.clear();
        run (*p, io, 256);
        check (io.getMagnitude (0, 0, 48000) == 0.0f && io.getMagnitude (1, 0, 48000) == 0.0f, "silencio entra, silencio sai (sem ruido digital)");
    }
    {
        auto p = makeProcessor (48000, 256, 1, 2);
        auto io = sine (48000, 0.5, 440.0f, 0.3f, 2);
        io.setSample (0, 1000, std::numeric_limits<float>::quiet_NaN());
        run (*p, io, 256);
        bool laterFinite = true;
        for (int n = 1280; n < io.getNumSamples(); ++n) laterFinite &= std::isfinite (io.getSample (0, n)) && std::isfinite (io.getSample (1, n));
        check (laterFinite && p->engine.safetyResets.load() >= 1, "NaN na entrada: bloco silenciado e cadeia se recupera");
    }
}

static void testPerformance()
{
    section ("Desempenho (informativo)");
    auto p = makeProcessor (48000, 128, 1, 2);
    auto src = pluckedString (48000, 30.0);
    juce::AudioBuffer<float> io (2, src.getNumSamples()); io.clear(); io.copyFrom (0, 0, src, 0, 0, src.getNumSamples());
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    run (*p, io, 128);
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    std::cout << "  30 s de audio a 48 kHz, buffer 128: " << ms << " ms (" << (30000.0 / ms) << "x mais rapido que tempo real)" << std::endl;
    check (ms < 30000.0, "processa mais rapido que tempo real");
}

int main (int argc, char** argv)
{
    juce::ignoreUnused (argc);
    const juce::String only = argc > 1 ? juce::String (argv[1]) : juce::String();
    juce::ScopedJuceInitialiser_GUI init;
    if (only.isEmpty() || only == "engine")
    {
        testModuleSlot();
        testFormatsAndRates();
        testTransparency();
        testInputGain();
        testOutputAndLimiter();
        testStateAndSafety();
        testPerformance();
    }

    // Filtro opcional: EngineTests <nome> roda só um grupo (ex.: EngineTests amps)
    auto want = [&] (const char* n) { return only.isEmpty() || only == n; };
    if (want ("gate"))   testNoiseGate();
    if (want ("pedals")) testPedals();
    if (want ("amps"))   testAmps();
    if (want ("cab"))    testCab();
    if (want ("chorus")) testChorus();
    if (want ("delay"))  testDelay();
    if (want ("reverb")) testReverb();
    if (want ("eq"))     testEq();
    if (want ("integration")) testIntegration();
    if (want ("features")) testFeatures();
    std::cout << "\nResultado: " << passes << " OK, " << failures << " falhas" << std::endl;
    return failures == 0 ? 0 : 1;
}
