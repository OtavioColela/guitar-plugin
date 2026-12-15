#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// IDs de todos os parâmetros. Nunca renomeie um ID depois de lançado:
// isso quebra projetos salvos e automações nas DAWs.
namespace ParamIDs
{
    // 1. Input
    inline constexpr const char* inGain = "in_gain";

    // 2. Noise Gate
    inline constexpr const char* gateOn = "gate_on";
    inline constexpr const char* gateThreshold = "gate_threshold";
    inline constexpr const char* gateHysteresis = "gate_hysteresis";
    inline constexpr const char* gateAttack = "gate_attack";
    inline constexpr const char* gateHold = "gate_hold";
    inline constexpr const char* gateRelease = "gate_release";
    inline constexpr const char* gateRange = "gate_range";

    // 3. Pedais
    inline constexpr const char* pedalOrder = "pedal_order";
    inline constexpr const char* odOn = "od_on";
    inline constexpr const char* odDrive = "od_drive";
    inline constexpr const char* odTone = "od_tone";
    inline constexpr const char* odLevel = "od_level";
    inline constexpr const char* odClip = "od_clip";
    inline constexpr const char* distOn = "dist_on";
    inline constexpr const char* distGain = "dist_gain";
    inline constexpr const char* distTone = "dist_tone";
    inline constexpr const char* distLevel = "dist_level";
    inline constexpr const char* distBlend = "dist_blend";

    // 4. Amplificadores
    inline constexpr const char* ampOn = "amp_on";
    inline constexpr const char* ampModel = "amp_model";
    // High Gain (inspirado em amp retificado americano de alto ganho)
    inline constexpr const char* hgChannel = "hg_channel";
    inline constexpr const char* hgGain = "hg_gain";
    inline constexpr const char* hgBass = "hg_bass";
    inline constexpr const char* hgMid = "hg_mid";
    inline constexpr const char* hgTreble = "hg_treble";
    inline constexpr const char* hgPresence = "hg_presence";
    inline constexpr const char* hgMaster = "hg_master";
    inline constexpr const char* hgRectifier = "hg_rectifier";
    // Clean (inspirado em combo clean americano de alto headroom)
    inline constexpr const char* clVolume = "cl_volume";
    inline constexpr const char* clBass = "cl_bass";
    inline constexpr const char* clMid = "cl_mid";
    inline constexpr const char* clTreble = "cl_treble";
    inline constexpr const char* clBright = "cl_bright";
    inline constexpr const char* clMaster = "cl_master";
    // Crunch (inspirado em cabeçote britânico de canal único)
    inline constexpr const char* crInput = "cr_input";
    inline constexpr const char* crGain = "cr_gain";
    inline constexpr const char* crBass = "cr_bass";
    inline constexpr const char* crMid = "cr_mid";
    inline constexpr const char* crTreble = "cr_treble";
    inline constexpr const char* crPresence = "cr_presence";
    inline constexpr const char* crMaster = "cr_master";

    // 5. Gabinete e microfone
    inline constexpr const char* cabOn = "cab_on";
    inline constexpr const char* cabType = "cab_type";
    inline constexpr const char* cabSpeaker = "cab_speaker";
    inline constexpr const char* cabMic = "cab_mic";
    inline constexpr const char* cabPosition = "cab_position";
    inline constexpr const char* cabDistance = "cab_distance";
    inline constexpr const char* cabLevel = "cab_level";

    // 6. Chorus
    inline constexpr const char* chOn = "ch_on";
    inline constexpr const char* chRate = "ch_rate";
    inline constexpr const char* chDepth = "ch_depth";
    inline constexpr const char* chTone = "ch_tone";
    inline constexpr const char* chLevel = "ch_level";
    inline constexpr const char* chMix = "ch_mix";

    // 7. Delay
    inline constexpr const char* dlOn = "dl_on";
    inline constexpr const char* dlTime = "dl_time";
    inline constexpr const char* dlSync = "dl_sync";
    inline constexpr const char* dlDivision = "dl_division";
    inline constexpr const char* dlFeedback = "dl_feedback";
    inline constexpr const char* dlTone = "dl_tone";
    inline constexpr const char* dlLevel = "dl_level";
    inline constexpr const char* dlMix = "dl_mix";
    inline constexpr const char* dlPingPong = "dl_pingpong";
    inline constexpr const char* dlTap = "dl_tap";

    // 8. Reverb
    inline constexpr const char* rvOn = "rv_on";
    inline constexpr const char* rvType = "rv_type";
    inline constexpr const char* rvDecay = "rv_decay";
    inline constexpr const char* rvPreDelay = "rv_predelay";
    inline constexpr const char* rvSize = "rv_size";
    inline constexpr const char* rvDamping = "rv_damping";
    inline constexpr const char* rvDiffusion = "rv_diffusion";
    inline constexpr const char* rvModulation = "rv_modulation";
    inline constexpr const char* rvLowCut = "rv_lowcut";
    inline constexpr const char* rvHighCut = "rv_highcut";
    inline constexpr const char* rvWidth = "rv_width";
    inline constexpr const char* rvDry = "rv_dry";
    inline constexpr const char* rvWet = "rv_wet";
    inline constexpr const char* rvMix = "rv_mix";

    // 9. Equalizador (6 bandas): eq_b<N>_<campo>, N = 1..6
    inline constexpr const char* eqOn = "eq_on";
    inline constexpr int eqBands = 6;
    inline juce::String eq (int band, const char* field) { return "eq_b" + juce::String (band) + "_" + field; }

    // 10. Output
    inline constexpr const char* outGain = "out_gain";
    inline constexpr const char* globalBypass = "global_bypass";   // bypass do plugin inteiro (ligado ao botão da DAW)
    inline constexpr const char* outLimiter = "out_limiter";
    inline constexpr const char* outCeiling = "out_ceiling";
}

namespace ParamChoices
{
    inline const juce::StringArray pedalOrder { "Overdrive > Distortion", "Distortion > Overdrive" };
    inline const juce::StringArray odClip { "Symmetric", "Asymmetric" };
    inline const juce::StringArray ampModel { "High Gain", "Clean", "Crunch" };
    inline const juce::StringArray hgChannel { "Clean", "Vintage", "Modern" };
    inline const juce::StringArray hgRectifier { "Tube (spongy)", "Silicon (tight)" };
    inline const juce::StringArray crInput { "High", "Low" };
    inline const juce::StringArray cabType { "4x12 Closed", "2x12 Closed", "2x12 Open", "1x12 Open" };
    inline const juce::StringArray cabSpeaker { "British 25W", "British 75W", "Vintage 30W", "American Alnico", "American Ceramic" };
    inline const juce::StringArray cabMic { "Dynamic (cardioid)", "Large Dynamic", "Ribbon (figure-8)" };
    inline const juce::StringArray dlDivision { "1/1", "1/2", "1/2 dotted", "1/2 triplet", "1/4", "1/4 dotted", "1/4 triplet",
                                                "1/8", "1/8 dotted", "1/8 triplet", "1/16", "1/16 dotted", "1/16 triplet" };
    inline const juce::StringArray rvType { "Room", "Hall", "Plate", "Chamber", "Spring" };
    inline const juce::StringArray eqType { "Bell", "Low Shelf", "High Shelf", "High Pass", "Low Pass", "Notch" };
    inline const juce::StringArray eqSlope { "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" };
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
