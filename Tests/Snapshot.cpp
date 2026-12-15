// Renderiza cada tela do plugin em PNG (sem precisar de DAW).
// Uso: Snapshot <pasta de saída> [escala]
#include "../Source/PluginProcessor.h"
#include "../Source/UI/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshots");
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 2.0f;
    dir.createDirectory();

    GuitarAudioProcessor proc;
    proc.setRateAndBufferSizeDetails (48000.0, 128);
    proc.prepareToPlay (48000.0, 128);
    // Um pouco de áudio para os medidores mostrarem nível
    juce::AudioBuffer<float> buf (2, 128); juce::MidiBuffer midi;
    for (int b = 0; b < 200; ++b)
    {
        for (int i = 0; i < 128; ++i) { const float v = 0.3f * std::sin (0.05f * (b * 128 + i)); buf.setSample (0, i, v); buf.setSample (1, i, v); }
        proc.processBlock (buf, midi);
    }

    std::unique_ptr<GuitarEditor> editor (dynamic_cast<GuitarEditor*> (proc.createEditor()));
    const char* names[] = { "01 Rig", "02 Pedais", "03 Amp", "04 Gabinete", "05 Chorus e Delay", "06 Reverb", "07 Equalizador" };
    for (int p = 0; p < 7; ++p)
    {
        editor->getContent().showPage ((ui::Page) p);
        auto img = editor->getContent().createComponentSnapshot ({ 0, 0, 1200, 800 }, true, scale);
        auto f = dir.getChildFile (juce::String (names[p]) + ".png");
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (img, out);
        std::cout << "Gravado: " << f.getFullPathName() << std::endl;
    }
    // Variações: os outros dois amps
    for (int m : { 0, 1, 2 })
    {
        proc.apvts.getParameter (ParamIDs::ampModel)->setValueNotifyingHost (proc.apvts.getParameter (ParamIDs::ampModel)->convertTo0to1 ((float) m));
        editor->getContent().showPage (ui::Page::Amp);
        auto img = editor->getContent().createComponentSnapshot ({ 0, 0, 1200, 800 }, true, scale);
        auto f = dir.getChildFile (juce::String ("03 Amp ") + (m == 0 ? "High Gain" : (m == 1 ? "Clean" : "Crunch")) + ".png");
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (img, out);
        std::cout << "Gravado: " << f.getFullPathName() << std::endl;
    }
    editor.reset();
    return 0;
}
