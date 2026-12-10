#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

// Interface comum a todos os módulos da cadeia de sinal.
// Regras para a thread de áudio: process() e reset() não podem alocar memória,
// travar (locks) nem fazer I/O. Toda alocação acontece em prepare().
class Module
{
public:
    virtual ~Module() = default;

    virtual void prepare (const juce::dsp::ProcessSpec& spec) = 0;
    virtual void reset() = 0;

    // Processa o bloco no lugar (in-place). Lê os parâmetros uma vez por bloco
    // e suaviza internamente para evitar cliques.
    virtual void process (juce::dsp::AudioBlock<float>& block) = 0;

    // Latência fixa introduzida pelo módulo (ex.: filtros de oversampling).
    // Precisa ser constante após prepare() para a DAW compensar corretamente.
    virtual int getLatencySamples() const { return 0; }
};
