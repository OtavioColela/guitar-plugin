#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// IDs de todos os parâmetros. Cada etapa do projeto acrescenta o seu grupo aqui.
// Nunca renomeie um ID depois de lançado: isso quebra projetos salvos e automações.
namespace ParamIDs
{
    // Input
    inline constexpr const char* inGain      = "in_gain";
    // Output
    inline constexpr const char* outGain     = "out_gain";
    inline constexpr const char* outLimiter  = "out_limiter";
    inline constexpr const char* outCeiling  = "out_ceiling";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
