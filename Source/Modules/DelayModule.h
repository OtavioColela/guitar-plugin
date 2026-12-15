#pragma once
#include "../Engine/Module.h"
#include "../Engine/Params.h"
#include "../DSP/Filters.h"
#include "../DSP/DelayLine.h"

// Delay inspirado nos pedais digitais de delay compactos, com recursos extras:
//  - Time livre (1 ms a 2 s) ou sincronizado ao BPM da DAW por divisão (1/4, 1/8 pontuado...);
//  - Tap Tempo: cada clique no botão Tap marca um tempo; a média dos últimos toques define o Time;
//  - Feedback com saturação suave (repetições nunca explodem, mesmo em 100%);
//  - Tone: filtro passa-baixas nas repetições (cada repetição fica mais escura, como no analógico);
//  - mudança de tempo por crossfade de 50 ms entre duas cabeças de leitura (sem clique e sem
//    variação de pitch), ping-pong estéreo opcional.
class DelayModule : public Module
{
public:
    DelayModule (juce::AudioProcessorValueTreeState& s, std::atomic<double>& hostBpm)
        : bpm (hostBpm),
          timeParam (s.getParameter (ParamIDs::dlTime)), syncParam (s.getParameter (ParamIDs::dlSync)),
          time (s.getRawParameterValue (ParamIDs::dlTime)), sync (s.getRawParameterValue (ParamIDs::dlSync)),
          division (s.getRawParameterValue (ParamIDs::dlDivision)), feedback (s.getRawParameterValue (ParamIDs::dlFeedback)),
          tone (s.getRawParameterValue (ParamIDs::dlTone)), level (s.getRawParameterValue (ParamIDs::dlLevel)),
          mix (s.getRawParameterValue (ParamIDs::dlMix)), pingPong (s.getRawParameterValue (ParamIDs::dlPingPong)),
          tap (s.getRawParameterValue (ParamIDs::dlTap)) {}

    void prepare (const juce::dsp::ProcessSpec& spec) override
    {
        fs = spec.sampleRate;
        for (auto& d : lines) d.prepare ((int) (2.1 * fs));
        headStep = (float) (1.0 / (0.05 * fs));
        fbS.reset (fs, 0.05); levelS.reset (fs, 0.03); mixS.reset (fs, 0.03); ppS.reset (fs, 0.05);
        for (auto& f : fbHp) f.setup (fs, 80.0);
        reset();
    }

    void reset() override
    {
        for (auto& d : lines) d.reset();
        for (auto& f : fbLp) f.reset();
        for (auto& f : fbHp) f.reset();
        delaySamples = nextDelay = targetDelaySamples();
        headXf = 1.0f;
        fbS.setCurrentAndTargetValue (feedback->load() * 0.01f);
        levelS.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (level->load()));
        mixS.setCurrentAndTargetValue (mix->load() * 0.01f);
        ppS.setCurrentAndTargetValue (pingPong->load());
        lastTapState = tap->load() > 0.5f;
        lastTapSample = -1; numIntervals = 0; sampleCounter = 0;
        setTone();
    }

    void process (juce::dsp::AudioBlock<float>& block) override
    {
        handleTap();
        const float target = targetDelaySamples();
        fbS.setTargetValue (juce::jmin (1.0f, feedback->load() * 0.01f));
        levelS.setTargetValue (juce::Decibels::decibelsToGain (level->load()));
        mixS.setTargetValue (mix->load() * 0.01f);
        ppS.setTargetValue (pingPong->load());
        setTone();
        const bool stereo = block.getNumChannels() >= 2;
        float* L = block.getChannelPointer (0);
        float* R = stereo ? block.getChannelPointer (1) : nullptr;

        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            if (headXf >= 1.0f && std::abs (target - delaySamples) > 0.5f) { nextDelay = target; headXf = 0.0f; }
            float rl = lines[0].read (delaySamples), rr = lines[1].read (delaySamples);
            if (headXf < 1.0f)
            {
                const float m = headXf * headXf * (3.0f - 2.0f * headXf);
                rl += m * (lines[0].read (nextDelay) - rl);
                rr += m * (lines[1].read (nextDelay) - rr);
                headXf += headStep;
                if (headXf >= 1.0f) { headXf = 1.0f; delaySamples = nextDelay; }
            }
            const float fb = fbS.getNextValue(), lvl = levelS.getNextValue(), pp = ppS.getNextValue();
            float dryG, wetG;
            gdsp::mixGains (mixS.getNextValue(), dryG, wetG);

            const float inL = L[i], inR = stereo ? R[i] : inL;
            const float wl = fbHp[0].hp (fbLp[0].lp (rl));
            const float wr = fbHp[1].hp (fbLp[1].lp (rr));

            // Realimentação: normal (L->L, R->R) ou ping-pong (L->R, R->L, entrada só pela esquerda)
            const float fbL = (1.0f - pp) * wl + pp * wr, fbR = (1.0f - pp) * wr + pp * wl;
            const float inMono = 0.5f * (inL + inR);
            lines[0].push (((1.0f - pp) * inL + pp * inMono) + sat (fb * fbL));
            lines[1].push (((1.0f - pp) * inR) + sat (fb * fbR));

            L[i] = inL * dryG + wl * wetG * lvl;
            if (stereo) R[i] = inR * dryG + wr * wetG * lvl;
            ++sampleCounter;
        }
    }

    float getCurrentDelayMs() const { return (float) (nextDelay / fs * 1000.0); }

private:
    static inline float sat (float x) noexcept { return gdsp::tanhFast (x * 0.8f) / 0.8f; }

    float targetDelaySamples() const
    {
        static constexpr float beats[] = { 4.0f, 2.0f, 3.0f, 4.0f / 3.0f, 1.0f, 1.5f, 2.0f / 3.0f,
                                           0.5f, 0.75f, 1.0f / 3.0f, 0.25f, 0.375f, 1.0f / 6.0f };
        float ms = time->load();
        if (sync->load() > 0.5f)
        {
            const int div = juce::jlimit (0, 12, (int) std::lround (division->load()));
            ms = (float) (60000.0 / juce::jlimit (20.0, 400.0, bpm.load()) * beats[div]);
        }
        return (float) juce::jlimit (1.0, 2.0 * fs, ms * 0.001 * fs);
    }

    void setTone()
    {
        const float hz = 1000.0f * std::pow (16.0f, tone->load() / 10.0f);   // 1 kHz a 16 kHz
        for (auto& f : fbLp) f.setup (fs, hz);
    }

    // Cada mudança do botão Tap é um toque. Intervalos entre 60 ms e 2 s valem;
    // usa a média dos últimos 3 intervalos e desliga o Sync (o tempo passa a ser manual).
    void handleTap()
    {
        const bool st = tap->load() > 0.5f;
        if (st == lastTapState) return;
        lastTapState = st;
        if (lastTapSample >= 0)
        {
            const double ms = (double) (sampleCounter - lastTapSample) / fs * 1000.0;
            if (ms >= 60.0 && ms <= 2000.0)
            {
                intervals[(size_t) (numIntervals % 3)] = ms;
                ++numIntervals;
                double sum = 0; const int n = juce::jmin (3, numIntervals);
                for (int k = 0; k < n; ++k) sum += intervals[(size_t) k];
                const float avg = (float) (sum / n);
                if (syncParam->getValue() > 0.5f) syncParam->setValueNotifyingHost (0.0f);
                timeParam->setValueNotifyingHost (timeParam->convertTo0to1 (avg));
            }
            else numIntervals = 0;
        }
        lastTapSample = sampleCounter;
    }

    std::atomic<double>& bpm;
    juce::RangedAudioParameter *timeParam, *syncParam;
    std::atomic<float> *time, *sync, *division, *feedback, *tone, *level, *mix, *pingPong, *tap;
    double fs = 48000.0;
    std::array<gdsp::FracDelay, 2> lines;
    std::array<gdsp::OnePole, 2> fbLp, fbHp;
    float delaySamples = 1000.0f, nextDelay = 1000.0f, headXf = 1.0f, headStep = 0.001f;
    juce::SmoothedValue<float> fbS, mixS, ppS;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> levelS { 1.0f };
    bool lastTapState = false;
    juce::int64 lastTapSample = -1, sampleCounter = 0;
    std::array<double, 3> intervals {};
    int numIntervals = 0;
};
