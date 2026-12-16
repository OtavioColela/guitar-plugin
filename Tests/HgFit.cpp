// Renderizador do modelo High Gain para o ajuste por gravações.
// Uso: HgFit <di.wav> <oversampling log2> <seg1_inicio_s> <seg1_dur_s> [<seg2_inicio> <seg2_dur> ...]
// Lê da entrada padrão linhas "p0,p1,...,pN-1;k1,k2,k3,k4,k5,k6|k1..k6|..." (parâmetros e lista de ajustes de knob)
// e escreve, para cada ajuste e cada trecho, as amostras float32 renderizadas (sem o pre-roll).
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/DSP/HighGainModel.h"
#include "../Source/DSP/Oversampler.h"
#include <iostream>
#include <cstdio>

int main (int argc, char** argv)
{
    if (argc < 5) { std::cerr << "uso: HgFit di.wav osLog2 inicio dur [...]\n"; return 2; }
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (argv[1])));
    if (! r) { std::cerr << "nao abriu a DI\n"; return 1; }
    const double sr = r->sampleRate;
    juce::AudioBuffer<float> di (1, (int) r->lengthInSamples);
    r->read (&di, 0, (int) r->lengthInSamples, 0, true, false);
    const int osLog2 = std::atoi (argv[2]);
    struct Seg { int start, len; };
    std::vector<Seg> segs;
    for (int i = 3; i + 1 < argc; i += 2) segs.push_back ({ (int) (std::atof (argv[i]) * sr), (int) (std::atof (argv[i + 1]) * sr) });
    const int preroll = (int) (0.4 * sr);

    std::string line;
    std::vector<float> out;
    while (std::getline (std::cin, line))
    {
        const auto semi = line.find (';');
        std::array<float, gdsp::hg::NumParams> t {};
        {
            auto ps = juce::StringArray::fromTokens (juce::String (line.substr (0, semi)), ",", "");
            for (int i = 0; i < gdsp::hg::NumParams && i < ps.size(); ++i) t[(size_t) i] = ps[i].getFloatValue();
        }
        auto sets = juce::StringArray::fromTokens (juce::String (line.substr (semi + 1)), "|", "");
        out.clear();
        for (auto& set : sets)
        {
            auto ks = juce::StringArray::fromTokens (set, ",", "");
            gdsp::hg::Knobs k { ks[0].getFloatValue(), ks[1].getFloatValue(), ks[2].getFloatValue(), ks[3].getFloatValue(), ks[4].getFloatValue(), ks[5].getFloatValue() };
            for (auto& sg : segs)
            {
                const int s0 = juce::jmax (0, sg.start - preroll);
                const int n = sg.start + sg.len - s0;
                juce::AudioBuffer<float> buf (1, n);
                buf.copyFrom (0, 0, di, 0, s0, n);
                gdsp::Oversampler os; os.prepare (sr, n, 1, osLog2);
                gdsp::AmpCircuit amp;
                amp.prepare (os.getRate(), gdsp::hg::structure (t));
                amp.setControls (gdsp::hg::controls (t, k));
                auto block = juce::dsp::AudioBlock<float> (buf);
                os.process (block, [&] (juce::dsp::AudioBlock<float>& b)
                {
                    float* d = b.getChannelPointer (0);
                    for (size_t i = 0; i < b.getNumSamples(); ++i) d[i] = amp.process (d[i]);
                });
                const int lat = os.getLatencySamples();
                for (int i = 0; i < sg.len; ++i)
                {
                    const int idx = sg.start - s0 + i + lat;
                    out.push_back (idx < n ? buf.getSample (0, idx) : 0.0f);
                }
            }
        }
        std::fwrite (out.data(), sizeof (float), out.size(), stdout);
        std::fflush (stdout);
    }
    return 0;
}
