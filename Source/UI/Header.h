#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"

namespace ui
{
enum class Page { Rig, Pedals, Amp, Cab, Effects, Reverb, Eq };

// Cabeçalho: logo, presets (anterior/próximo/lista/salvar), A/B, afinador, bypass, configurações,
// e a cadeia de sinal clicável com o estado real de cada módulo.
class Header : public juce::Component
{
public:
    Header (GuitarAudioProcessor& p) : proc (p), apvts (p.apvts), bypass ("BYPASS")
    {
        for (auto* b : { &prev, &next }) { addAndMakeVisible (*b); b->fill = col::field; }
        prev.setTitle ("Preset anterior"); next.setTitle (juce::String::fromUTF8 ("Próximo preset"));
        prev.onClick = [this] { proc.presets.previous(); };
        next.onClick = [this] { proc.presets.next(); };
        addAndMakeVisible (presetName);
        presetName.onClick = [this] { showPresetMenu(); };
        presetName.setTitle ("Escolher preset");
        addAndMakeVisible (save);
        save.onClick = [this] { askSave(); };
        for (int i = 0; i < 2; ++i)
        {
            auto& b = ab[(size_t) i];
            addAndMakeVisible (b);
            b.setClickingTogglesState (false);
            b.onClick = [this, i] { proc.presets.selectSlot (i); refresh(); };
        }
        addAndMakeVisible (tuner);
        tuner.setClickingTogglesState (true);
        tuner.onClick = [this] { if (onTuner) onTuner (tuner.getToggleState()); };
        addAndMakeVisible (bypass);
        bypass.setClickingTogglesState (true);
        bypassAttachment = std::make_unique<APVTS::ButtonAttachment> (apvts, ParamIDs::globalBypass, bypass);
        addAndMakeVisible (settings);
        settings.setTitle (juce::String::fromUTF8 ("Configurações"));
        settings.onClick = [this] { if (onSettings) onSettings (settings); };
        refresh();
    }

    std::function<void (Page)> onNavigate;
    std::function<void (bool)> onTuner;
    std::function<void (juce::Component&)> onSettings;

    void setActive (Page p) { active = p; repaint(); }
    void setTunerShown (bool on) { tuner.setToggleState (on, juce::dontSendNotification); }

    // Chamado pelo timer da interface (15 Hz)
    void refresh()
    {
        const auto name = proc.presets.getCurrentName() + (proc.presets.isModified() ? " *" : "");
        if (name != presetName.getButtonText()) { presetName.setButtonText (name); presetName.repaint(); }
        for (int i = 0; i < 2; ++i) ab[(size_t) i].setToggleState (proc.presets.getActiveSlot() == i, juce::dontSendNotification);
        updateBlocks();
        repaint (0, 56, getWidth(), 88);
    }

    void resized() override
    {
        auto top = getLocalBounds().removeFromTop (56).reduced (20, 10);
        top.removeFromLeft (230);
        auto right = top.removeFromRight (330);
        settings.setBounds (right.removeFromRight (36));
        right.removeFromRight (8);
        bypass.setBounds (right.removeFromRight (80));
        right.removeFromRight (8);
        tuner.setBounds (right.removeFromRight (110));
        auto mid = top.withSizeKeepingCentre (560, 36);
        prev.setBounds (mid.removeFromLeft (40));
        presetName.setBounds (mid.removeFromLeft (300));
        next.setBounds (mid.removeFromLeft (40));
        mid.removeFromLeft (8);
        save.setBounds (mid.removeFromLeft (80));
        mid.removeFromLeft (8);
        ab[0].setBounds (mid.removeFromLeft (40));
        ab[1].setBounds (mid.removeFromLeft (40));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::bar); g.fillRect (0, 0, getWidth(), 56);
        g.setColour (col::divider); g.fillRect (0, 55, getWidth(), 1);

        // Logo
        g.setColour (col::accent); g.fillRoundedRectangle (20.0f, 15.0f, 26.0f, 26.0f, 6.0f);
        juce::Path wave; wave.startNewSubPath (26, 31); wave.lineTo (30, 23); wave.lineTo (34, 29); wave.lineTo (38, 21);
        g.setColour (col::ink); g.strokePath (wave, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col::text); g.setFont (Fonts::label (21.0f, true, 0.08f));
        g.drawText ("GUITAR PLUGIN", 56, 14, 180, 28, juce::Justification::centredLeft);

        // Cadeia
        g.setColour (col::line); g.fillRect (40, 99, getWidth() - 80, 2);
        for (size_t i = 0; i < blocks.size(); ++i)
        {
            const auto& b = blocks[i];
            const auto r = blockBounds ((int) i).toFloat();
            const bool sel = b.page == active;
            g.setColour (sel ? col::accentBg : (hover == (int) i ? col::raised : col::panel)); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (sel ? col::accent : col::line); g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
            g.setFont (Fonts::label (15.0f, true, 0.06f));
            const float tw = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), b.name);
            const float x0 = r.getCentreX() - (tw + 13.0f) * 0.5f;
            drawLed (g, { x0 + 3.5f, r.getY() + 21.0f }, 3.5f, b.on);
            g.setColour (b.on ? col::text : col::dim);
            g.drawText (b.name, juce::Rectangle<float> (x0 + 13.0f, r.getY() + 12.0f, tw + 4.0f, 18.0f), juce::Justification::centredLeft);
            g.setColour (sel ? col::accentTx : col::faint); g.setFont (Fonts::body (10.5f));
            g.drawText (b.detail, r.withTrimmedTop (31.0f).withHeight (16.0f), juce::Justification::centred);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = blockAt (e.position); if (h != hover) { hover = h; repaint(); setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = blockAt (e.position);
        if (i >= 0 && onNavigate) onNavigate (blocks[(size_t) i].page);
    }

private:
    struct Block { juce::String name, detail; bool on = true; Page page; };

    juce::Rectangle<int> blockBounds (int i) const { return { 24 + i * 104, 71, 92, 58 }; }
    int blockAt (juce::Point<float> p) const { for (int i = 0; i < (int) blocks.size(); ++i) if (blockBounds (i).toFloat().contains (p)) return i; return -1; }

    void updateBlocks()
    {
        namespace I = ParamIDs;
        auto txt = [this] (const char* id) { auto* p = apvts.getParameter (id); return formatValue (*p, p->convertFrom0to1 (p->getValue())); };
        const int model = juce::roundToInt (pv (apvts, I::ampModel));
        const juce::StringArray models { "High Gain", "Clean", "Crunch" };
        const juce::StringArray cabs { "4x12", "2x12 F", "2x12 A", "1x12", "Captura HG" };
        const juce::StringArray spk { "Br25", "Br75", "V30", "Alnico", "Ceramic" };
        const juce::StringArray rv { "Room", "Hall", "Plate", "Chamber", "Spring" };
        auto off = [] (bool on, const juce::String& s) { return on ? s : juce::String ("desligado"); };
        blocks = {
            { "INPUT", txt (I::inGain), true, Page::Rig },
            { "GATE", off (pon (apvts, I::gateOn), txt (I::gateThreshold)), pon (apvts, I::gateOn), Page::Rig },
            { "OD", off (pon (apvts, I::odOn), "Drive " + juce::String (pv (apvts, I::odDrive), 1)), pon (apvts, I::odOn), Page::Pedals },
            { "DIST", off (pon (apvts, I::distOn), "Gain " + juce::String (pv (apvts, I::distGain), 1)), pon (apvts, I::distOn), Page::Pedals },
            { "AMP", off (pon (apvts, I::ampOn), models[model]), pon (apvts, I::ampOn), Page::Amp },
            { "CAB", off (pon (apvts, I::cabOn), juce::roundToInt (pv (apvts, I::cabType)) == 4 ? cabs[4] : cabs[juce::roundToInt (pv (apvts, I::cabType))] + juce::String::fromUTF8 (" · ") + spk[juce::roundToInt (pv (apvts, I::cabSpeaker))]), pon (apvts, I::cabOn), Page::Cab },
            { "CHORUS", off (pon (apvts, I::chOn), txt (I::chRate)), pon (apvts, I::chOn), Page::Effects },
            { "DELAY", off (pon (apvts, I::dlOn), pon (apvts, I::dlSync) ? apvts.getParameter (I::dlDivision)->getCurrentValueAsText() : txt (I::dlTime)), pon (apvts, I::dlOn), Page::Effects },
            { "REVERB", off (pon (apvts, I::rvOn), rv[juce::roundToInt (pv (apvts, I::rvType))] + " " + txt (I::rvDecay)), pon (apvts, I::rvOn), Page::Reverb },
            { "EQ", off (pon (apvts, I::eqOn), "6 bandas"), pon (apvts, I::eqOn), Page::Eq },
            { "OUTPUT", txt (I::outGain), true, Page::Rig },
        };
    }

    void showPresetMenu()
    {
        proc.presets.refresh();
        juce::PopupMenu m, fac, usr;
        const auto& list = proc.presets.getList();
        for (int i = 0; i < (int) list.size(); ++i)
            (list[(size_t) i].factory ? fac : usr).addItem (i + 1, list[(size_t) i].name, true, i == proc.presets.getCurrentIndex());
        m.addSectionHeader (juce::String::fromUTF8 ("Presets de fábrica"));
        for (juce::PopupMenu::MenuItemIterator it (fac); it.next();) m.addItem (it.getItem());
        m.addSectionHeader ("Meus presets");
        if (usr.getNumItems() == 0) m.addItem (-1, "(nenhum ainda: use Salvar)", false);
        for (juce::PopupMenu::MenuItemIterator it (usr); it.next();) m.addItem (it.getItem());
        m.addSeparator();
        m.addItem (10000, "Abrir a pasta de presets");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presetName).withMinimumWidth (300),
            [this] (int r)
            {
                if (r == 10000) { auto d = PresetManager::defaultUserDir(); d.createDirectory(); d.startAsProcess(); }
                else if (r > 0) proc.presets.load (r - 1);
                refresh();
            });
    }

    void askSave()
    {
        auto* w = new juce::AlertWindow ("Salvar preset", "Nome do preset:", juce::MessageBoxIconType::NoIcon, this);
        w->setLookAndFeel (&getLookAndFeel());
        w->addTextEditor ("name", proc.presets.getCurrentName().upToLastOccurrenceOf (" *", false, false));
        w->addButton ("Salvar", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
        {
            if (r == 1) proc.presets.saveUserPreset (w->getTextEditorContents ("name"));
            refresh();
        }), true);
    }

    struct NameButton : juce::Button
    {
        NameButton() : juce::Button ("preset") {}
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (over ? col::raised : col::field); g.fillRect (r);
            g.setColour (col::line2); g.drawRect (r.reduced (0.0f, 0.0f), 1.0f);
            g.setColour (col::faint); g.setFont (Fonts::body (10.5f, Fonts::SemiBold).withExtraKerningFactor (0.06f));
            const auto txt = getButtonText();
            const auto f2 = Fonts::body (14.0f, Fonts::SemiBold);
            const float w1 = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), "PRESET  ");
            const float w2 = juce::jmin (r.getWidth() - 40.0f, (float) juce::GlyphArrangement::getStringWidthInt (f2, txt));
            const float x = r.getCentreX() - (w1 + w2) * 0.5f;
            g.drawText ("PRESET", juce::Rectangle<float> (x, 0, w1, r.getHeight()), juce::Justification::centredLeft);
            g.setColour (col::text); g.setFont (f2);
            g.drawText (txt, juce::Rectangle<float> (x + w1, 0, w2 + 2, r.getHeight()), juce::Justification::centredLeft, true);
        }
    };

    struct ArrowButton : FlatButton
    {
        explicit ArrowButton (bool left) : FlatButton (left ? "<" : ">"), isLeft (left) {}
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (over ? col::raised : col::field);
            g.fillRoundedRectangle (r, 8.0f);
            g.setColour (col::line2); g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
            juce::Path p; const auto c = r.getCentre();
            if (isLeft) { p.startNewSubPath (c.x + 2.5f, c.y - 5); p.lineTo (c.x - 2.5f, c.y); p.lineTo (c.x + 2.5f, c.y + 5); }
            else        { p.startNewSubPath (c.x - 2.5f, c.y - 5); p.lineTo (c.x + 2.5f, c.y); p.lineTo (c.x - 2.5f, c.y + 5); }
            g.setColour (col::soft); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        bool isLeft;
    };

    struct GearButton : juce::Button
    {
        GearButton() : juce::Button ("settings") {}
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (over ? col::raised : col::field); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (col::line2); g.drawRoundedRectangle (r, 8.0f, 1.0f);
            const auto c = r.getCentre();
            g.setColour (col::soft);
            g.drawEllipse (c.x - 3.0f, c.y - 3.0f, 6.0f, 6.0f, 1.6f);
            for (int i = 0; i < 8; ++i)
            {
                const float a = i * juce::MathConstants<float>::pi / 4.0f;
                g.drawLine ({ c.getPointOnCircumference (5.0f, a), c.getPointOnCircumference (7.5f, a) }, 1.6f);
            }
        }
    };

    GuitarAudioProcessor& proc;
    APVTS& apvts;
    ArrowButton prev { true }, next { false };
    NameButton presetName;
    FlatButton save { "SALVAR" }, tuner { "AFINADOR" }, bypass;
    std::array<FlatButton, 2> ab { FlatButton ("A"), FlatButton ("B") };
    GearButton settings;
    std::unique_ptr<APVTS::ButtonAttachment> bypassAttachment;
    std::vector<Block> blocks;
    Page active = Page::Rig;
    int hover = -1;
};
}
