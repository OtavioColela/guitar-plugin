// Processa um WAV pelo plugin (configuração padrão) para ouvir o resultado.
// Uso: Render entrada.wav saida.wav [param=valor ...]   ex.: Render di.wav out.wav in_gain=6
#include "TestUtils.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/Modules/CabModule.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::cerr << "Uso: Render entrada.wav saida.wav [param=valor ...]\n"; return 2; }

    juce::AudioFormatManager fm; fm.registerBasicFormats();
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (cwd.getChildFile (argv[1])));
    if (! r) { std::cerr << "Nao consegui abrir " << argv[1] << "\n"; return 1; }

    const double sr = r->sampleRate;
    const int inCh = juce::jmin (2, (int) r->numChannels);
    juce::AudioBuffer<float> io (2, (int) r->lengthInSamples);
    io.clear();
    r->read (&io, 0, (int) r->lengthInSamples, 0, true, inCh > 1);

    auto p = test::makeProcessor (sr, 512, inCh, 2, false);
    for (int i = 3; i < argc; ++i)
    {
        auto kv = juce::StringArray::fromTokens (argv[i], "=", "");
        if (kv.size() == 2 && p->apvts.getParameter (kv[0]) != nullptr)
            test::setParam (*p, kv[0].toRawUTF8(), kv[1].getFloatValue());
        else
            std::cerr << "Parametro ignorado: " << argv[i] << "\n";
    }
    p->prepareToPlay (sr, 512);
    if (auto* cab = dynamic_cast<CabModule*> (&p->engine.getSlot (Stage::Cabinet)->getModule()))
    {
        // a IR do gabinete é carregada de forma assíncrona: espera antes de processar
        juce::AudioBuffer<float> warm (2, 512); juce::MidiBuffer mb;
        for (int k = 0; k < 40; ++k) { warm.clear(); p->processBlock (warm, mb); juce::Thread::sleep (2); }
        cab->waitUntilIRGenerated (2000);
        p->engine.reset();
    }
    test::run (*p, io, 512);

    auto f = cwd.getChildFile (argv[2]);
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
    if (! w || ! w->writeFromAudioSampleBuffer (io, 0, io.getNumSamples())) { std::cerr << "Falha ao gravar\n"; return 1; }
    std::cout << "Gravado: " << f.getFullPathName() << "\n";
    return 0;
}
