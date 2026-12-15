#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Engine/Params.h"

// Presets (de fábrica + do usuário) e comparação A/B.
//  - Presets de fábrica ficam no código; os do usuário são arquivos .gpreset (XML) na pasta
//    de presets do usuário, e aparecem junto na lista.
//  - A/B: duas memórias de timbre; trocar de A para B guarda o timbre atual em A e carrega B.
//  - O nome do preset atual, a marca de "modificado" e as memórias A/B são salvos no projeto.
// Todas as funções públicas rodam na thread de mensagens (interface), nunca na de áudio.
class PresetManager : private juce::AudioProcessorValueTreeState::Listener
{
public:
    struct Entry { juce::String name; bool factory = true; int factoryIndex = -1; juce::File file; };

    PresetManager (juce::AudioProcessorValueTreeState& state, juce::File userPresetDir = defaultUserDir());
    ~PresetManager() override;

    static juce::File defaultUserDir();
    static constexpr const char* extension = ".gpreset";

    // Lista e navegação
    void refresh();
    const std::vector<Entry>& getList() const { return list; }
    int getCurrentIndex() const { return currentIndex; }
    juce::String getCurrentName() const { return currentName; }
    bool isModified() const { return modified.load(); }
    bool load (int index);
    void next();
    void previous();

    // Salva o timbre atual como preset do usuário (sobrescreve se o nome existir).
    bool saveUserPreset (const juce::String& name);

    // A/B
    int getActiveSlot() const { return activeSlot; }
    void selectSlot (int slot);

    // Persistência no projeto da DAW
    juce::ValueTree toState() const;
    void fromState (const juce::ValueTree& t);

    // Para testes
    juce::ValueTree captureValues() const;
    void applyValues (const juce::ValueTree& values);

    std::function<void()> onChange;   // a interface se atualiza por aqui

private:
    void parameterChanged (const juce::String&, float) override { if (! applying.load()) modified.store (true); }
    static bool isExcluded (const juce::String& id);
    void applyFactory (int index);
    void notify()
    {
        if (juce::MessageManager::existsAndIsCurrentThread()) { if (onChange) onChange(); }
        else juce::MessageManager::callAsync ([w = juce::WeakReference<PresetManager> (this)] { if (w != nullptr && w->onChange) w->onChange(); });
    }
    JUCE_DECLARE_WEAK_REFERENCEABLE (PresetManager)

    juce::AudioProcessorValueTreeState& apvts;
    juce::File userDir;
    std::vector<Entry> list;
    int currentIndex = 0;
    juce::String currentName;
    std::atomic<bool> modified { false }, applying { false };
    juce::ValueTree slots[2];
    int activeSlot = 0;
};
