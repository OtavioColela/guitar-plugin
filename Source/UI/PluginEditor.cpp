#include "PluginEditor.h"

#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "dev"
#endif

namespace
{
    std::unique_ptr<juce::PropertiesFile> openSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "GuitarPlugin";
        o.filenameSuffix = ".settings";
        o.folderName = "GuitarPlugin";
        o.osxLibrarySubFolder = "Application Support";
        return std::make_unique<juce::PropertiesFile> (o);
    }
}

GuitarEditor::GuitarEditor (GuitarAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), content (p), settings (openSettings())
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.setSettingsCallback ([this] (juce::Component& c) { showSettings (c); });
    proc.tunerMutesOutput.store (settings->getBoolValue ("tunerMutes", true));
    tooltips = std::make_unique<juce::TooltipWindow> (this, 600);
    setResizable (false, false);
    setUiScale ((float) settings->getDoubleValue ("uiScale", 1.0));
}

GuitarEditor::~GuitarEditor()
{
    setLookAndFeel (nullptr);
}

void GuitarEditor::setUiScale (float s)
{
    scale = juce::jlimit (0.5f, 2.0f, s);
    content.setTransform (juce::AffineTransform::scale (scale));
    setSize (juce::roundToInt (1200 * scale), juce::roundToInt (800 * scale));
}

void GuitarEditor::resized()
{
    content.setBounds (0, 0, 1200, 800);
}

void GuitarEditor::showSettings (juce::Component& anchor)
{
    juce::PopupMenu m, size;
    for (int pct : { 75, 90, 100, 125, 150 })
        size.addItem (pct, juce::String (pct) + "%", true, std::abs (scale * 100.0f - pct) < 1.0f);
    m.addSectionHeader (juce::String::fromUTF8 ("Configurações"));
    m.addSubMenu ("Tamanho da janela", size);
    m.addItem (1000, juce::String::fromUTF8 ("Afinador silencia a saída"), true, proc.tunerMutesOutput.load());
    m.addSeparator();
    m.addItem (2000, "Abrir a pasta de presets");
    m.addItem (-1, juce::String ("Guitar Plugin ") + JucePlugin_VersionString, false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor),
        [this] (int r)
        {
            if (r >= 75 && r <= 150) { setUiScale (r / 100.0f); settings->setValue ("uiScale", r / 100.0); }
            else if (r == 1000) { const bool v = ! proc.tunerMutesOutput.load(); proc.tunerMutesOutput.store (v); settings->setValue ("tunerMutes", v); }
            else if (r == 2000) { auto d = PresetManager::defaultUserDir(); d.createDirectory(); d.startAsProcess(); }
            settings->saveIfNeeded();
        });
}
