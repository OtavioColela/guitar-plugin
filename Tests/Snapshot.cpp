// Renderiza a interface atual do plugin em um PNG (sem precisar de DAW).
// Uso: Snapshot [saida.png] [escala]
#include "../Source/PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String outPath = argc > 1 ? argv[1] : "plugin_ui.png";
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 2.0f;

    GuitarAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);

    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (outPath);
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat png;
    const bool ok = out.openedOk() && png.writeImageToStream (img, out);
    std::cout << (ok ? "Gravado: " : "Falhou: ") << f.getFullPathName() << "\n";
    editor.reset();
    return ok ? 0 : 1;
}
