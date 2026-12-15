#pragma once
#include "ModuleSlot.h"

// Ordem fixa da cadeia de sinal (especificação, seção 1).
enum class Stage
{
    Input, NoiseGate, Pedals, Amp, Cabinet,   // parte MONO (guitarra é mono: metade da CPU)
    Chorus, Delay, Reverb, EQ, Output,        // parte ESTÉREO (efeitos com espacialização)
    Count
};

class Engine
{
public:
    explicit Engine (juce::AudioProcessorValueTreeState& apvts);

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Processa um buffer com numIn canais de entrada e numOut de saída (1 ou 2).
    // Aceita qualquer tamanho de bloco: divide internamente se passar do máximo preparado.
    void process (juce::AudioBuffer<float>& io, int numIn, int numOut);

    int getLatencySamples() const;

    void setSlot (Stage s, std::unique_ptr<ModuleSlot> slot) { slots[(size_t) s] = std::move (slot); }
    ModuleSlot* getSlot (Stage s) { return slots[(size_t) s].get(); }

    // Medidores para a interface (a UI lê com exchange(0)).
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }, outputPeakL { 0.0f }, outputPeakR { 0.0f };
    // Contador de proteções acionadas (NaN/Inf detectado e cadeia reiniciada).
    std::atomic<int> safetyResets { 0 };
    // Andamento da DAW (BPM), atualizado pelo processador a cada bloco; usado pelo Delay em Sync.
    std::atomic<double> hostBpm { 120.0 };

    static constexpr int firstStereoStage = (int) Stage::Chorus;

private:
    void processChunk (float* const* io, int numIn, int numOut, int n);

    std::array<std::unique_ptr<ModuleSlot>, (size_t) Stage::Count> slots;
    juce::AudioBuffer<float> mono, stereo;
    int maxBlock = 0;
    bool needsReset = false;
};
