#include "Engine.h"
#include "../Modules/InputModule.h"
#include "../Modules/OutputModule.h"
#include "../Modules/NoiseGateModule.h"
#include "../Modules/PedalsModule.h"
#include "../Modules/AmpModule.h"
#include "../Modules/CabModule.h"
#include "../Modules/ChorusModule.h"
#include "../Modules/DelayModule.h"
#include "../Modules/ReverbModule.h"
#include "../Modules/EqModule.h"

Engine::Engine (juce::AudioProcessorValueTreeState& apvts)
{
    auto on = [&] (const char* id) { return apvts.getRawParameterValue (id); };
    using std::make_unique;
    namespace I = ParamIDs;

    // Input e Output estão sempre ativos; os pedais têm On/Off individual dentro do módulo.
    setSlot (Stage::Input,     make_unique<ModuleSlot> (make_unique<InputModule> (apvts)));
    setSlot (Stage::NoiseGate, make_unique<ModuleSlot> (make_unique<NoiseGateModule> (apvts), on (I::gateOn)));
    setSlot (Stage::Pedals,    make_unique<ModuleSlot> (make_unique<PedalsModule> (apvts)));
    setSlot (Stage::Amp,       make_unique<ModuleSlot> (make_unique<AmpModule> (apvts), on (I::ampOn), 25.0f));
    setSlot (Stage::Cabinet,   make_unique<ModuleSlot> (make_unique<CabModule> (apvts), on (I::cabOn), 25.0f));
    setSlot (Stage::Chorus,    make_unique<ModuleSlot> (make_unique<ChorusModule> (apvts), on (I::chOn)));
    setSlot (Stage::Delay,     make_unique<ModuleSlot> (make_unique<DelayModule> (apvts, hostBpm), on (I::dlOn)));
    setSlot (Stage::Reverb,    make_unique<ModuleSlot> (make_unique<ReverbModule> (apvts), on (I::rvOn)));
    setSlot (Stage::EQ,        make_unique<ModuleSlot> (make_unique<EqModule> (apvts), on (I::eqOn)));
    setSlot (Stage::Output,    make_unique<ModuleSlot> (make_unique<OutputModule> (apvts)));
}

void Engine::prepare (double sampleRate, int maxBlockSize)
{
    maxBlock = juce::jmax (1, maxBlockSize);
    mono.setSize (1, maxBlock, false, true, false);
    stereo.setSize (2, maxBlock, false, true, false);

    for (int s = 0; s < (int) Stage::Count; ++s)
        if (auto& slot = slots[(size_t) s])
            slot->prepare (sampleRate, maxBlock, s < firstStereoStage ? 1 : 2);

    needsReset = false;
}

void Engine::reset()
{
    for (auto& slot : slots)
        if (slot) slot->reset();
}

int Engine::getLatencySamples() const
{
    int total = 0;
    for (auto& slot : slots)
        if (slot) total += slot->getLatencySamples();
    return total;
}

void Engine::process (juce::AudioBuffer<float>& io, int numIn, int numOut)
{
    const int total = io.getNumSamples();
    float* ptrs[2] = {};
    const int nCh = juce::jmin (io.getNumChannels(), 2);

    for (int pos = 0; pos < total; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - pos);
        for (int c = 0; c < nCh; ++c)
            ptrs[c] = io.getWritePointer (c, pos);
        processChunk (ptrs, juce::jmin (numIn, nCh), juce::jmin (numOut, nCh), n);
    }

    for (int c = 2; c < io.getNumChannels(); ++c)
        io.clear (c, 0, total);
}

void Engine::processChunk (float* const* io, int numIn, int numOut, int n)
{
    if (needsReset)
    {
        reset();
        needsReset = false;
    }

    // 1) Entrada -> mono
    float* m = mono.getWritePointer (0);
    if (numIn <= 0)       juce::FloatVectorOperations::clear (m, n);
    else if (numIn == 1)  juce::FloatVectorOperations::copy (m, io[0], n);
    else
    {
        juce::FloatVectorOperations::copyWithMultiply (m, io[0], 0.5f, n);
        juce::FloatVectorOperations::addWithMultiply (m, io[1], 0.5f, n);
    }

    // 2) Estágios mono
    auto monoBlock = juce::dsp::AudioBlock<float> (mono).getSubBlock (0, (size_t) n);
    for (int s = 0; s < firstStereoStage; ++s)
    {
        if (auto& slot = slots[(size_t) s])
            slot->process (monoBlock);

        if (s == (int) Stage::Input)
        {
            const float pk = juce::FloatVectorOperations::findMaximum (m, n);
            const float mn = juce::FloatVectorOperations::findMinimum (m, n);
            const float peak = juce::jmax (pk, -mn);
            if (peak > inputPeak.load()) inputPeak.store (peak);
        }
    }

    // 3) Mono -> estéreo e estágios estéreo
    stereo.copyFrom (0, 0, m, n);
    stereo.copyFrom (1, 0, m, n);
    auto stereoBlock = juce::dsp::AudioBlock<float> (stereo).getSubBlock (0, (size_t) n);
    for (int s = firstStereoStage; s < (int) Stage::Count; ++s)
        if (auto& slot = slots[(size_t) s])
            slot->process (stereoBlock);

    // 4) Proteção: se algum módulo gerar NaN/Inf, silencia o bloco e reinicia a cadeia.
    float* L = stereo.getWritePointer (0);
    float* R = stereo.getWritePointer (1);
    bool finite = true;
    for (int i = 0; i < n && finite; ++i)
        finite = std::isfinite (L[i]) && std::isfinite (R[i]);
    if (! finite)
    {
        stereo.clear (0, n);
        needsReset = true;
        safetyResets.fetch_add (1);
    }

    // 5) Saída
    if (numOut == 1)
    {
        juce::FloatVectorOperations::copyWithMultiply (io[0], L, 0.5f, n);
        juce::FloatVectorOperations::addWithMultiply (io[0], R, 0.5f, n);
    }
    else if (numOut >= 2)
    {
        juce::FloatVectorOperations::copy (io[0], L, n);
        juce::FloatVectorOperations::copy (io[1], R, n);
    }

    const float pl = stereo.getMagnitude (0, 0, n), pr = stereo.getMagnitude (1, 0, n);
    if (juce::jmax (pl, pr) > outputPeak.load()) outputPeak.store (juce::jmax (pl, pr));
    if (pl > outputPeakL.load()) outputPeakL.store (pl);
    if (pr > outputPeakR.load()) outputPeakR.store (pr);
}
