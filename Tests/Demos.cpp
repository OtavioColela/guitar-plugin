// Gera arquivos de demonstração: um sinal de guitarra direta (DI) sintetizado por modelo de
// corda pinçada e o mesmo sinal processado por timbres prontos (Clean, Crunch, High Gain).
// Uso: Demos <pasta de saída>
#include "TestUtils.h"
#include "../Source/Modules/CabModule.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
    constexpr double sr = 48000.0;

    // Corda pinçada (Karplus-Strong estendido): ataque de palheta filtrado, perda por ciclo
    // e abafamento opcional (palm mute).
    void pluck (juce::AudioBuffer<float>& b, double t, double freq, double dur, float amp, float damp = 0.996f, float bright = 0.6f, int seed = 1)
    {
        const int start = (int) (t * sr), len = (int) (dur * sr);
        const int period = juce::jmax (2, (int) std::lround (sr / freq));
        std::vector<float> line ((size_t) period);
        juce::Random r (seed);
        float lp = 0.0f;
        for (auto& s : line) { const float n = r.nextFloat() * 2.0f - 1.0f; lp += bright * (n - lp); s = lp; }
        float prev = 0.0f;
        for (int n = 0, i = 0; n < len && start + n < b.getNumSamples(); ++n, i = (i + 1) % period)
        {
            const float cur = line[(size_t) i];
            const float nxt = line[(size_t) ((i + 1) % period)];
            line[(size_t) i] = damp * (0.5f * (cur + nxt));
            const float env = n > len - 960 ? (float) (len - n) / 960.0f : 1.0f;   // abafa no fim da nota
            const float y = amp * cur * env;
            b.addSample (0, start + n, y - 0.3f * prev);   // leve ênfase de agudos do captador
            prev = y;
        }
    }

    void chord (juce::AudioBuffer<float>& b, double t, std::initializer_list<double> freqs, double dur, float amp, float damp, double strum, int& seed)
    {
        int k = 0;
        for (double f : freqs) pluck (b, t + strum * k++, f, dur, amp, damp, 0.55f, seed++);
    }

    double midi (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

    juce::AudioBuffer<float> cleanDI()
    {
        juce::AudioBuffer<float> b (1, (int) (sr * 9.0)); b.clear(); int seed = 1;
        const int prog[4][6] = { { 40, 47, 52, 55, 59, 64 }, { 48, 52, 55, 60, 64, 0 }, { 43, 47, 50, 55, 59, 67 }, { 50, 57, 62, 66, 0, 0 } };
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 6; ++k)
                if (prog[c][k] > 0) pluck (b, c * 2.0 + k * 0.25, midi (prog[c][k]), 2.2 - k * 0.25, 0.18f, 0.9985f, 0.5f, seed++);
        return b;
    }

    juce::AudioBuffer<float> crunchDI()
    {
        juce::AudioBuffer<float> b (1, (int) (sr * 8.5)); b.clear(); int seed = 100;
        const int roots[4] = { 45, 43, 50, 45 };
        for (int bar = 0; bar < 4; ++bar)
        {
            const double t0 = bar * 2.0; const int r = roots[bar];
            chord (b, t0, { midi (r), midi (r + 7), midi (r + 12) }, 0.9, 0.25f, 0.997f, 0.012, seed);
            chord (b, t0 + 1.0, { midi (r), midi (r + 7), midi (r + 12) }, 0.35, 0.22f, 0.99f, 0.010, seed);
            chord (b, t0 + 1.5, { midi (r), midi (r + 7), midi (r + 12) }, 0.45, 0.24f, 0.997f, 0.010, seed);
        }
        return b;
    }

    juce::AudioBuffer<float> highGainDI()
    {
        juce::AudioBuffer<float> b (1, (int) (sr * 8.5)); b.clear(); int seed = 200;
        const double e = midi (40);
        for (int bar = 0; bar < 4; ++bar)
        {
            const double t0 = bar * 2.0;
            for (int k = 0; k < 6; ++k) pluck (b, t0 + k * 0.125, e, 0.11, 0.3f, 0.985f, 0.5f, seed++);   // palhetada abafada
            chord (b, t0 + 0.75, { midi (bar % 2 ? 43 : 46), midi (bar % 2 ? 50 : 53) }, 0.5, 0.3f, 0.997f, 0.006, seed);
            for (int k = 0; k < 4; ++k) pluck (b, t0 + 1.25 + k * 0.125, e, 0.11, 0.3f, 0.985f, 0.5f, seed++);
            chord (b, t0 + 1.75, { midi (40), midi (47) }, 0.25, 0.3f, 0.997f, 0.006, seed);
        }
        return b;
    }

    void write (const juce::AudioBuffer<float>& b, const juce::File& f)
    {
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
        juce::WavAudioFormat wav;
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        std::cout << "Gravado: " << f.getFileName() << std::endl;
    }

    juce::AudioBuffer<float> process (const juce::AudioBuffer<float>& di, std::function<void (GuitarAudioProcessor&)> preset)
    {
        GuitarAudioProcessor p;
        preset (p);
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (layout);
        p.prepareToPlay (sr, 256);
        if (auto* cab = dynamic_cast<CabModule*> (&p.engine.getSlot (Stage::Cabinet)->getModule()))
        {
            juce::AudioBuffer<float> warm (2, 256); juce::MidiBuffer mb;
            for (int k = 0; k < 40; ++k) { warm.clear(); p.processBlock (warm, mb); juce::Thread::sleep (2); }
            cab->waitUntilIRGenerated (2000);
            p.engine.reset();
        }
        juce::AudioBuffer<float> io (2, di.getNumSamples() + (int) (sr * 1.5));
        io.clear();
        io.copyFrom (0, 0, di, 0, 0, di.getNumSamples());
        test::run (p, io, 256);
        return io;
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    dir.createDirectory();
    using test::setParam;
    namespace I = ParamIDs;

    auto clean = cleanDI(), crunch = crunchDI(), hg = highGainDI();
    write (clean, dir.getChildFile ("01 Clean - DI.wav"));
    write (process (clean, [] (GuitarAudioProcessor& p)
    {
        setParam (p, I::ampModel, 1); setParam (p, I::clVolume, 4.5f); setParam (p, I::clBright, 1); setParam (p, I::clTreble, 6); setParam (p, I::clBass, 4.5f);
        setParam (p, I::cabType, 2); setParam (p, I::cabSpeaker, 3); setParam (p, I::cabMic, 1); setParam (p, I::cabPosition, 35);
        setParam (p, I::chOn, 1); setParam (p, I::chMix, 40); setParam (p, I::chRate, 0.7f);
        setParam (p, I::rvOn, 1); setParam (p, I::rvType, 1); setParam (p, I::rvMix, 30); setParam (p, I::rvDecay, 2.5f);
        setParam (p, I::outGain, 0);
    }), dir.getChildFile ("01 Clean - Clean + Chorus + Hall.wav"));

    write (crunch, dir.getChildFile ("02 Crunch - DI.wav"));
    write (process (crunch, [] (GuitarAudioProcessor& p)
    {
        setParam (p, I::ampModel, 2); setParam (p, I::crGain, 7); setParam (p, I::crMid, 7); setParam (p, I::crPresence, 5); setParam (p, I::crMaster, 6);
        setParam (p, I::odOn, 1); setParam (p, I::odDrive, 1.5f); setParam (p, I::odLevel, 6); setParam (p, I::odTone, 6);
        setParam (p, I::cabType, 0); setParam (p, I::cabSpeaker, 0); setParam (p, I::cabMic, 0); setParam (p, I::cabPosition, 25);
        setParam (p, I::rvOn, 1); setParam (p, I::rvType, 0); setParam (p, I::rvMix, 15); setParam (p, I::rvDecay, 0.8f);
        setParam (p, I::outGain, -8);
    }), dir.getChildFile ("02 Crunch - Crunch + Overdrive (boost).wav"));

    write (hg, dir.getChildFile ("03 High Gain - DI.wav"));
    write (process (hg, [] (GuitarAudioProcessor& p)
    {
        setParam (p, I::ampModel, 0); setParam (p, I::hgChannel, 2); setParam (p, I::hgGain, 7); setParam (p, I::hgMid, 4.5f); setParam (p, I::hgPresence, 5);
        setParam (p, I::gateOn, 1); setParam (p, I::gateThreshold, -50);
        setParam (p, I::odOn, 1); setParam (p, I::odDrive, 0); setParam (p, I::odLevel, 6); setParam (p, I::odTone, 6);
        setParam (p, I::cabType, 0); setParam (p, I::cabSpeaker, 2); setParam (p, I::cabMic, 0); setParam (p, I::cabPosition, 20);
        setParam (p, I::eqOn, 1); setParam (p, ParamIDs::eq (1, "on").toRawUTF8(), 1); setParam (p, ParamIDs::eq (1, "freq").toRawUTF8(), 80);
        setParam (p, I::rvOn, 1); setParam (p, I::rvType, 2); setParam (p, I::rvMix, 10); setParam (p, I::rvDecay, 1.2f);
    }), dir.getChildFile ("03 High Gain - Modern + Gate + Boost.wav"));
    return 0;
}
