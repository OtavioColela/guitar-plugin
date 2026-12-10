#include "Params.h"

using namespace juce;

namespace
{
    std::unique_ptr<AudioParameterFloat> dbParam (const char* id, const char* name, float lo, float hi, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                   NormalisableRange<float> (lo, hi, 0.1f), def, AudioParameterFloatAttributes().withLabel ("dB"));
    }
}

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioProcessorParameterGroup> ("input", "Input", "|",
        dbParam (ParamIDs::inGain, "Input Gain", -24.0f, 24.0f, 0.0f)));

    layout.add (std::make_unique<AudioProcessorParameterGroup> ("output", "Output", "|",
        dbParam (ParamIDs::outGain, "Output Level", -48.0f, 12.0f, 0.0f),
        std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::outLimiter, 1 }, "Output Limiter", true),
        dbParam (ParamIDs::outCeiling, "Limiter Ceiling", -12.0f, 0.0f, -0.3f)));

    return layout;
}
