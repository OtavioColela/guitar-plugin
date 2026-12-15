#include "Params.h"

using namespace juce;
namespace ID = ParamIDs;
namespace CH = ParamChoices;

namespace
{
    using Ptr = std::unique_ptr<RangedAudioParameter>;

    Ptr flt (const String& id, const String& name, float lo, float hi, float def, const String& label = {}, float step = 0.01f)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def,
                                                      AudioParameterFloatAttributes().withLabel (label));
    }

    // Faixas de frequência/tempo com resposta logarítmica (mais resolução nos valores baixos).
    Ptr logf (const String& id, const String& name, float lo, float hi, float def, const String& label)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel (label));
    }

    Ptr knob (const String& id, const String& name, float def) { return flt (id, name, 0.0f, 10.0f, def, {}, 0.01f); }
    Ptr db (const String& id, const String& name, float lo, float hi, float def) { return flt (id, name, lo, hi, def, "dB", 0.1f); }
    Ptr pct (const String& id, const String& name, float def) { return flt (id, name, 0.0f, 100.0f, def, "%", 0.1f); }
    Ptr toggle (const String& id, const String& name, bool def) { return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def); }
    Ptr choice (const String& id, const String& name, const StringArray& c, int def) { return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def); }

    template <typename... P>
    std::unique_ptr<AudioProcessorParameterGroup> group (const String& id, const String& name, P... params)
    {
        auto g = std::make_unique<AudioProcessorParameterGroup> (id, name, "|");
        (g->addChild (std::move (params)), ...);
        return g;
    }
}

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (group ("input", "Input",
        db (ID::inGain, "Input Gain", -24.0f, 24.0f, 0.0f)));

    layout.add (group ("gate", "Noise Gate",
        toggle (ID::gateOn, "Gate On", false),
        db (ID::gateThreshold, "Gate Threshold", -96.0f, 0.0f, -60.0f),
        db (ID::gateHysteresis, "Gate Hysteresis", 0.0f, 20.0f, 6.0f),
        logf (ID::gateAttack, "Gate Attack", 0.05f, 50.0f, 0.5f, "ms"),
        logf (ID::gateHold, "Gate Hold", 1.0f, 1000.0f, 40.0f, "ms"),
        logf (ID::gateRelease, "Gate Release", 5.0f, 2000.0f, 120.0f, "ms"),
        db (ID::gateRange, "Gate Range", -90.0f, 0.0f, -80.0f)));

    layout.add (group ("pedals", "Pedals",
        choice (ID::pedalOrder, "Pedal Order", CH::pedalOrder, 0),
        toggle (ID::odOn, "Overdrive On", false),
        knob (ID::odDrive, "Overdrive Drive", 4.0f),
        knob (ID::odTone, "Overdrive Tone", 5.0f),
        db (ID::odLevel, "Overdrive Level", -24.0f, 12.0f, 0.0f),
        choice (ID::odClip, "Overdrive Clipping", CH::odClip, 0),
        toggle (ID::distOn, "Distortion On", false),
        knob (ID::distGain, "Distortion Gain", 5.0f),
        knob (ID::distTone, "Distortion Tone", 5.0f),
        db (ID::distLevel, "Distortion Level", -24.0f, 12.0f, 0.0f),
        pct (ID::distBlend, "Distortion Blend", 100.0f)));

    layout.add (group ("amp", "Amplifier",
        toggle (ID::ampOn, "Amp On", true),
        choice (ID::ampModel, "Amp Model", CH::ampModel, 2),
        choice (ID::hgChannel, "HG Channel", CH::hgChannel, 2),
        knob (ID::hgGain, "HG Gain", 6.0f),
        knob (ID::hgBass, "HG Bass", 5.5f),
        knob (ID::hgMid, "HG Mid", 4.5f),
        knob (ID::hgTreble, "HG Treble", 6.0f),
        knob (ID::hgPresence, "HG Presence", 5.0f),
        knob (ID::hgMaster, "HG Master", 5.0f),
        choice (ID::hgRectifier, "HG Rectifier", CH::hgRectifier, 0),
        knob (ID::clVolume, "Clean Volume", 4.0f),
        knob (ID::clBass, "Clean Bass", 5.0f),
        knob (ID::clMid, "Clean Mid", 5.0f),
        knob (ID::clTreble, "Clean Treble", 6.0f),
        toggle (ID::clBright, "Clean Bright", true),
        knob (ID::clMaster, "Clean Master", 10.0f),
        choice (ID::crInput, "Crunch Input", CH::crInput, 0),
        knob (ID::crGain, "Crunch Preamp Gain", 6.0f),
        knob (ID::crBass, "Crunch Bass", 5.0f),
        knob (ID::crMid, "Crunch Mid", 6.0f),
        knob (ID::crTreble, "Crunch Treble", 6.0f),
        knob (ID::crPresence, "Crunch Presence", 5.0f),
        knob (ID::crMaster, "Crunch Master", 5.0f)));

    layout.add (group ("cab", "Cabinet & Mic",
        toggle (ID::cabOn, "Cab On", true),
        choice (ID::cabType, "Cabinet", CH::cabType, 0),
        choice (ID::cabSpeaker, "Speaker", CH::cabSpeaker, 2),
        choice (ID::cabMic, "Microphone", CH::cabMic, 0),
        pct (ID::cabPosition, "Mic Position (center > edge)", 30.0f),
        logf (ID::cabDistance, "Mic Distance", 1.0f, 60.0f, 3.0f, "cm"),
        db (ID::cabLevel, "Mic Level", -24.0f, 12.0f, 0.0f)));

    layout.add (group ("chorus", "Chorus",
        toggle (ID::chOn, "Chorus On", false),
        logf (ID::chRate, "Chorus Rate", 0.05f, 10.0f, 0.8f, "Hz"),
        pct (ID::chDepth, "Chorus Depth", 50.0f),
        knob (ID::chTone, "Chorus Tone", 6.0f),
        db (ID::chLevel, "Chorus Effect Level", -24.0f, 6.0f, 0.0f),
        pct (ID::chMix, "Chorus Mix", 50.0f)));

    layout.add (group ("delay", "Delay",
        toggle (ID::dlOn, "Delay On", false),
        logf (ID::dlTime, "Delay Time", 1.0f, 2000.0f, 380.0f, "ms"),
        toggle (ID::dlSync, "Delay Sync", false),
        choice (ID::dlDivision, "Delay Division", CH::dlDivision, 7),
        pct (ID::dlFeedback, "Delay Feedback", 35.0f),
        knob (ID::dlTone, "Delay Tone", 6.0f),
        db (ID::dlLevel, "Delay Effect Level", -24.0f, 6.0f, 0.0f),
        pct (ID::dlMix, "Delay Mix", 30.0f),
        toggle (ID::dlPingPong, "Delay Ping-Pong", false),
        toggle (ID::dlTap, "Delay Tap (each click = tap)", false)));

    layout.add (group ("reverb", "Reverb",
        toggle (ID::rvOn, "Reverb On", false),
        choice (ID::rvType, "Reverb Type", CH::rvType, 1),
        logf (ID::rvDecay, "Reverb Decay", 0.1f, 20.0f, 2.2f, "s"),
        flt (ID::rvPreDelay, "Reverb Pre-Delay", 0.0f, 250.0f, 15.0f, "ms", 0.1f),
        pct (ID::rvSize, "Reverb Size", 60.0f),
        pct (ID::rvDamping, "Reverb Damping", 45.0f),
        pct (ID::rvDiffusion, "Reverb Diffusion", 75.0f),
        pct (ID::rvModulation, "Reverb Modulation", 30.0f),
        logf (ID::rvLowCut, "Reverb Low Cut", 20.0f, 1000.0f, 120.0f, "Hz"),
        logf (ID::rvHighCut, "Reverb High Cut", 1000.0f, 20000.0f, 9000.0f, "Hz"),
        pct (ID::rvWidth, "Reverb Width", 100.0f),
        db (ID::rvDry, "Reverb Dry", -60.0f, 6.0f, 0.0f),
        db (ID::rvWet, "Reverb Wet", -60.0f, 6.0f, 0.0f),
        pct (ID::rvMix, "Reverb Mix", 25.0f)));

    {
        auto eq = std::make_unique<AudioProcessorParameterGroup> ("eq", "Equalizer", "|");
        eq->addChild (toggle (ID::eqOn, "EQ On", false));
        // Padrões no estilo de um channel EQ: HP, shelf grave, 2 bells, shelf agudo, LP.
        const int   types[6] = { 3, 1, 0, 0, 2, 4 };
        const float freqs[6] = { 40.0f, 120.0f, 500.0f, 2000.0f, 5000.0f, 14000.0f };
        const bool  ons[6]   = { false, true, true, true, true, false };
        for (int b = 1; b <= ID::eqBands; ++b)
        {
            const String n = "EQ " + String (b) + " ";
            eq->addChild (toggle (ID::eq (b, "on"), n + "On", ons[b - 1]),
                          choice (ID::eq (b, "type"), n + "Type", CH::eqType, types[b - 1]),
                          logf (ID::eq (b, "freq"), n + "Frequency", 20.0f, 20000.0f, freqs[b - 1], "Hz"),
                          db (ID::eq (b, "gain"), n + "Gain", -24.0f, 24.0f, 0.0f),
                          logf (ID::eq (b, "q"), n + "Q", 0.1f, 18.0f, 0.71f, ""),
                          choice (ID::eq (b, "slope"), n + "Slope (HP/LP)", CH::eqSlope, 1));
        }
        layout.add (std::move (eq));
    }

    layout.add (group ("output", "Output",
        db (ID::outGain, "Output Level", -48.0f, 12.0f, 0.0f),
        toggle (ID::outLimiter, "Output Limiter", true),
        db (ID::outCeiling, "Limiter Ceiling", -12.0f, 0.0f, -0.3f),
        toggle (ID::globalBypass, "Bypass", false)));

    return layout;
}
