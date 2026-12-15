#include "PresetManager.h"

namespace
{
    namespace I = ParamIDs;
    using Values = std::vector<std::pair<juce::String, float>>;
    struct Factory { const char* name; Values values; };

    // Presets de fábrica: só o que muda em relação ao padrão.
    const std::vector<Factory>& factory()
    {
        static const std::vector<Factory> f {
            { "Crunch Britânico", { { I::ampModel, 2 }, { I::crGain, 6.5f }, { I::crMid, 6.5f }, { I::gateOn, 1 }, { I::gateThreshold, -65 },
                                    { I::cabSpeaker, 0 }, { I::rvOn, 1 }, { I::rvType, 0 }, { I::rvMix, 15 }, { I::rvDecay, 0.9f } } },
            { "Clean Cristalino", { { I::ampModel, 1 }, { I::clVolume, 4.5f }, { I::clBright, 1 }, { I::cabType, 2 }, { I::cabSpeaker, 3 },
                                    { I::cabMic, 1 }, { I::cabPosition, 35 }, { I::chOn, 1 }, { I::chMix, 35 }, { I::chRate, 0.7f },
                                    { I::rvOn, 1 }, { I::rvType, 1 }, { I::rvMix, 25 }, { I::rvDecay, 2.5f } } },
            { "High Gain Moderno", { { I::ampModel, 0 }, { I::hgChannel, 2 }, { I::hgGain, 7 }, { I::hgMid, 4.5f }, { I::gateOn, 1 },
                                     { I::gateThreshold, -50 }, { I::odOn, 1 }, { I::odDrive, 0 }, { I::odLevel, 6 }, { I::odTone, 6 },
                                     { I::cabSpeaker, 2 }, { I::cabPosition, 20 }, { I::eqOn, 1 }, { "eq_b1_on", 1 }, { "eq_b1_freq", 80 },
                                     { I::rvOn, 1 }, { I::rvType, 2 }, { I::rvMix, 10 }, { I::rvDecay, 1.2f } } },
            { "Vintage Rock", { { I::ampModel, 0 }, { I::hgChannel, 1 }, { I::hgGain, 5 }, { I::hgMid, 6 }, { I::hgPresence, 4 },
                                { I::cabSpeaker, 1 }, { I::rvOn, 1 }, { I::rvType, 0 }, { I::rvMix, 15 } } },
            { "Blues com Overdrive", { { I::ampModel, 1 }, { I::clVolume, 6 }, { I::odOn, 1 }, { I::odDrive, 5 }, { I::odTone, 6 },
                                       { I::odLevel, 3 }, { I::cabType, 3 }, { I::cabSpeaker, 3 }, { I::rvOn, 1 }, { I::rvType, 4 },
                                       { I::rvMix, 20 } } },
            { "Ambiente Clean", { { I::ampModel, 1 }, { I::clVolume, 4 }, { I::cabType, 2 }, { I::cabSpeaker, 4 }, { I::cabMic, 2 },
                                  { I::chOn, 1 }, { I::chMix, 40 }, { I::dlOn, 1 }, { I::dlSync, 1 }, { I::dlDivision, 5 },
                                  { I::dlFeedback, 45 }, { I::dlMix, 35 }, { I::dlPingPong, 1 }, { I::rvOn, 1 }, { I::rvType, 1 },
                                  { I::rvDecay, 4.5f }, { I::rvMix, 35 } } },
            { "Metal Apertado", { { I::ampModel, 0 }, { I::hgChannel, 2 }, { I::hgGain, 6 }, { I::hgRectifier, 1 }, { I::gateOn, 1 },
                                  { I::gateThreshold, -45 }, { I::gateRelease, 60 }, { I::odOn, 1 }, { I::odDrive, 0 }, { I::odLevel, 8 },
                                  { I::odTone, 7 }, { I::cabSpeaker, 2 }, { I::cabPosition, 15 }, { I::eqOn, 1 }, { "eq_b1_on", 1 },
                                  { "eq_b1_freq", 90 }, { "eq_b3_gain", -3 } } },
            { "Surf Spring", { { I::ampModel, 1 }, { I::clVolume, 5 }, { I::clBright, 1 }, { I::cabType, 2 }, { I::cabSpeaker, 4 },
                               { I::rvOn, 1 }, { I::rvType, 4 }, { I::rvDecay, 3 }, { I::rvMix, 40 } } },
            { "Distortion Clássica", { { I::ampModel, 2 }, { I::crGain, 3 }, { I::distOn, 1 }, { I::distGain, 6 }, { I::distTone, 5 },
                                       { I::cabSpeaker, 0 }, { I::rvOn, 1 }, { I::rvType, 0 }, { I::rvMix, 12 } } },
            { "Inicial (padrão)", {} },
        };
        return f;
    }
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& state, juce::File dir)
    : apvts (state), userDir (dir)
{
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            apvts.addParameterListener (rp->paramID, this);
    refresh();
    currentIndex = (int) factory().size() - 1;   // começa no "Inicial (padrão)"
    currentName = list[(size_t) currentIndex].name;
}

PresetManager::~PresetManager()
{
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            apvts.removeParameterListener (rp->paramID, this);
}

juce::File PresetManager::defaultUserDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("GuitarPlugin").getChildFile ("Presets");
}

bool PresetManager::isExcluded (const juce::String& id)
{
    return id == ParamIDs::globalBypass || id == ParamIDs::dlTap;   // não fazem parte do timbre
}

void PresetManager::refresh()
{
    list.clear();
    for (int i = 0; i < (int) factory().size(); ++i)
        list.push_back ({ juce::String::fromUTF8 (factory()[(size_t) i].name), true, i, {} });

    if (userDir.isDirectory())
    {
        auto files = userDir.findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension);
        files.sort();
        for (auto& f : files)
            list.push_back ({ f.getFileNameWithoutExtension(), false, -1, f });
    }
    // Mantém o índice do preset atual depois de recarregar a lista
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].name == currentName) currentIndex = i;
}

juce::ValueTree PresetManager::captureValues() const
{
    juce::ValueTree v ("VALUES");
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! isExcluded (rp->paramID))
                v.setProperty (rp->paramID, rp->convertFrom0to1 (rp->getValue()), nullptr);
    return v;
}

void PresetManager::applyValues (const juce::ValueTree& values)
{
    applying.store (true);
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            if (isExcluded (rp->paramID)) continue;
            const float norm = values.hasProperty (rp->paramID)
                                   ? rp->convertTo0to1 ((float) values.getProperty (rp->paramID))
                                   : rp->getDefaultValue();
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (norm);
            rp->endChangeGesture();
        }
    applying.store (false);
}

void PresetManager::applyFactory (int index)
{
    juce::ValueTree v ("VALUES");
    for (auto& [id, value] : factory()[(size_t) index].values)
        v.setProperty (id, value, nullptr);
    applyValues (v);
}

bool PresetManager::load (int index)
{
    if (index < 0 || index >= (int) list.size()) return false;
    const auto& e = list[(size_t) index];
    if (e.factory) applyFactory (e.factoryIndex);
    else
    {
        auto xml = juce::XmlDocument::parse (e.file);
        if (xml == nullptr) return false;
        auto tree = juce::ValueTree::fromXml (*xml);
        if (! tree.hasType ("VALUES")) return false;
        applyValues (tree);
    }
    currentIndex = index;
    currentName = e.name;
    modified.store (false);
    notify();
    return true;
}

void PresetManager::next()     { if (! list.empty()) load ((currentIndex + 1) % (int) list.size()); }
void PresetManager::previous() { if (! list.empty()) load ((currentIndex - 1 + (int) list.size()) % (int) list.size()); }

bool PresetManager::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    if (! userDir.isDirectory() && ! userDir.createDirectory()) return false;
    auto file = userDir.getChildFile (name + extension);
    auto xml = captureValues().createXml();
    if (xml == nullptr || ! xml->writeTo (file)) return false;
    currentName = name;
    refresh();
    modified.store (false);
    notify();
    return true;
}

void PresetManager::selectSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeSlot) return;
    slots[activeSlot] = captureValues();
    activeSlot = slot;
    if (slots[slot].isValid()) applyValues (slots[slot]);
    else slots[slot] = captureValues();   // primeira vez: B começa igual a A
    notify();
}

juce::ValueTree PresetManager::toState() const
{
    juce::ValueTree t ("PRESETS");
    t.setProperty ("name", currentName, nullptr);
    t.setProperty ("modified", modified.load(), nullptr);
    t.setProperty ("slot", activeSlot, nullptr);
    for (int s = 0; s < 2; ++s)
    {
        auto v = s == activeSlot ? captureValues() : slots[s];
        if (v.isValid()) { juce::ValueTree c ("SLOT"); c.setProperty ("index", s, nullptr); c.appendChild (v.createCopy(), nullptr); t.appendChild (c, nullptr); }
    }
    return t;
}

void PresetManager::fromState (const juce::ValueTree& t)
{
    if (! t.hasType ("PRESETS")) return;
    currentName = t.getProperty ("name", currentName);
    activeSlot = juce::jlimit (0, 1, (int) t.getProperty ("slot", 0));
    slots[0] = slots[1] = {};
    for (auto c : t)
        if (c.hasType ("SLOT") && c.getNumChildren() > 0)
            slots[juce::jlimit (0, 1, (int) c.getProperty ("index", 0))] = c.getChild (0).createCopy();
    refresh();
    modified.store ((bool) t.getProperty ("modified", false));
    notify();
}
