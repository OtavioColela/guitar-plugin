#pragma once
#include "Header.h"
#include "../Modules/NoiseGateModule.h"
#include "../Modules/OutputModule.h"

namespace ui
{
namespace I = ParamIDs;
using KnobList = std::vector<std::unique_ptr<Knob>>;

inline std::unique_ptr<Knob> mk (APVTS& s, const char* id, const char* label, int size, bool light = false, juce::Colour accent = col::accent)
{
    return std::make_unique<Knob> (s, id, label, size, light, accent);
}

// Base das telas: guarda o processador e recebe a atualização periódica (medidores, textos).
class PageBase : public juce::Component
{
public:
    explicit PageBase (GuitarAudioProcessor& p) : proc (p), apvts (p.apvts) {}
    virtual void refresh() {}
    std::function<void (Page)> onNavigate;
protected:
    template <typename T> T& add (std::unique_ptr<T>& c) { addAndMakeVisible (*c); return *c; }
    void addAll (KnobList& l) { for (auto& k : l) addAndMakeVisible (*k); }
    void title (juce::Graphics& g, const juce::String& t, const juce::String& sub = {})
    {
        g.setColour (col::text); g.setFont (Fonts::label (27.0f, true, 0.08f));
        g.drawText (t, 24, 16, 600, 32, juce::Justification::centredLeft);
        if (sub.isNotEmpty()) { g.setColour (col::muted); g.setFont (Fonts::body (13.0f)); g.drawText (sub, 24, 46, 760, 18, juce::Justification::centredLeft); }
    }
    GuitarAudioProcessor& proc;
    APVTS& apvts;
};

// Botão "liga/desliga" do cabeçalho de cada tela (ex.: AMP LIGADO)
class OnButton : public FlatButton
{
public:
    OnButton (APVTS& s, const char* id, const juce::String& name) : FlatButton (name, false), label (name)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this);
    }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (over ? col::raised : col::panel); g.fillRoundedRectangle (r, 10.0f);
        g.setColour (col::line2); g.drawRoundedRectangle (r, 10.0f, 1.0f);
        drawLed (g, { r.getX() + 18.0f, r.getCentreY() }, 4.0f, getToggleState());
        g.setColour (getToggleState() ? col::text : col::dim); g.setFont (Fonts::body (12.0f, Fonts::SemiBold));
        g.drawText (label + (getToggleState() ? " LIGADO" : " DESLIGADO"), r.withTrimmedLeft (30.0f), juce::Justification::centredLeft);
    }
private:
    juce::String label;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// =============================================================================================
// RIG: visão geral (entrada, gate, amp atual, efeitos, saída)
// =============================================================================================
class RigPage : public PageBase
{
public:
    explicit RigPage (GuitarAudioProcessor& p) : PageBase (p)
    {
        add (inGain = mk (apvts, I::inGain, "Gain", 72));
        add (gateSwitch = std::make_unique<Switch> (apvts, I::gateOn, "Noise gate"));
        gate.push_back (mk (apvts, I::gateThreshold, "Thresh.", 48));
        gate.push_back (mk (apvts, I::gateHysteresis, "Hyst.", 48));
        gate.push_back (mk (apvts, I::gateAttack, "Attack", 48));
        gate.push_back (mk (apvts, I::gateHold, "Hold", 48));
        gate.push_back (mk (apvts, I::gateRelease, "Release", 48));
        gate.push_back (mk (apvts, I::gateRange, "Range", 48));
        addAll (gate);

        const char* hg[] = { I::hgGain, I::hgBass, I::hgMid, I::hgTreble, I::hgPresence, I::hgMaster };
        const char* cl[] = { I::clVolume, I::clBass, I::clMid, I::clTreble, I::clMaster };
        const char* cr[] = { I::crGain, I::crBass, I::crMid, I::crTreble, I::crPresence, I::crMaster };
        const char* hgL[] = { "Gain", "Bass", "Mid", "Treble", "Presence", "Master" };
        const char* clL[] = { "Volume", "Bass", "Mid", "Treble", "Master" };
        for (int i = 0; i < 6; ++i) ampKnobs[0].push_back (mk (apvts, hg[i], hgL[i], 50, true, col::ink));
        for (int i = 0; i < 5; ++i) ampKnobs[1].push_back (mk (apvts, cl[i], clL[i], 50, true, col::ink));
        for (int i = 0; i < 6; ++i) ampKnobs[2].push_back (mk (apvts, cr[i], hgL[i], 50, true, col::ink));
        for (auto& l : ampKnobs) addAll (l);
        add (models = std::make_unique<Segmented> (apvts, I::ampModel, juce::StringArray { "High Gain", "Clean", "Crunch" }, Segmented::Style::Pills));
        addAndMakeVisible (openAmp);
        openAmp.fill = col::panel; openAmp.border = col::panel; openAmp.textColour = col::accentTx;
        openAmp.onClick = [this] { if (onNavigate) onNavigate (Page::Amp); };

        struct C { const char* name; const char* on; Page page; };
        const C cards[] = { { "OVERDRIVE", I::odOn, Page::Pedals }, { "DISTORTION", I::distOn, Page::Pedals }, { "GABINETE", I::cabOn, Page::Cab },
                            { "CHORUS", I::chOn, Page::Effects }, { "DELAY", I::dlOn, Page::Effects }, { "REVERB", I::rvOn, Page::Reverb },
                            { "EQ", I::eqOn, Page::Eq }, { "NOISE GATE", I::gateOn, Page::Rig } };
        for (auto& c : cards)
        {
            auto card = std::make_unique<FxCard> (apvts, c.name, c.on, c.page);
            card->onOpen = [this] (Page pg) { if (onNavigate) onNavigate (pg); };
            addAndMakeVisible (*card);
            fx.push_back (std::move (card));
        }

        add (outGain = mk (apvts, I::outGain, "Level", 64));
        add (ceiling = mk (apvts, I::outCeiling, "Ceiling", 48));
        add (limiter = std::make_unique<Switch> (apvts, I::outLimiter, "Limitador"));
        refresh();
    }

    void refresh() override
    {
        auto& e = proc.engine;
        inMeter.push (e.inputPeak.exchange (0.0f));
        outL.push (e.outputPeakL.exchange (0.0f));
        outR.push (e.outputPeakR.exchange (0.0f));
        if (auto* o = dynamic_cast<OutputModule*> (&e.getSlot (Stage::Output)->getModule())) gr = o->gainReductionDb.load();
        if (auto* gm = dynamic_cast<NoiseGateModule*> (&e.getSlot (Stage::NoiseGate)->getModule())) { gateOpen = gm->isOpen.load(); gateGain = gm->currentGainDb.load(); }

        const int m = juce::roundToInt (pv (apvts, I::ampModel));
        for (int i = 0; i < 3; ++i) for (auto& k : ampKnobs[i]) k->setVisible (i == m);
        if (m != lastModel) { lastModel = m; resized(); }
        for (auto& c : fx) c->update();
        repaint();
    }

    void resized() override
    {
        inGain->setBounds (40, 50, inGain->preferredWidth(), inGain->preferredHeight());
        gateSwitch->setBounds (24 + 268 - 16 - 48, 200 + 12, 48, 28);
        for (int i = 0; i < 6; ++i)
        {
            auto& k = *gate[(size_t) i];
            k.setBounds (40 + (i % 3) * 78, 290 + (i / 3) * 96, 78, k.preferredHeight());
        }
        const int m = juce::jlimit (0, 2, juce::roundToInt (pv (apvts, I::ampModel)));
        layoutRow (ampKnobs[m], { 340, 112, 568, 100 });
        models->setBounds (370, 226, 330, 32);
        openAmp.setBounds (308 + 632 - 130, 22, 116, 24);
        for (int i = 0; i < 8; ++i) fx[(size_t) i]->setBounds (308 + (i % 4) * 161, 290 + (i / 4) * 116, 149, 104);
        outGain->setBounds (968, 52, 80, outGain->preferredHeight());
        ceiling->setBounds (968, 160, 80, ceiling->preferredHeight());
        limiter->setBounds (956 + 220 - 16 - 48, 312, 48, 28);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        drawPanel (g, { 24, 16, 268, 168 }, "INPUT");
        inMeter.draw (g, { 24 + 268 - 52, 34, 10, 134 });
        g.setColour (col::faint); g.setFont (Fonts::body (10.0f));
        for (auto [db, t] : { std::pair { 0.0f, "0" }, { -12.0f, "-12" }, { -24.0f, "-24" }, { -48.0f, "-48" } })
            g.drawText (t, 24 + 268 - 38, (int) (168 - 134 * Meter::toPos (db)) + 28, 30, 12, juce::Justification::left);

        drawPanel (g, { 24, 200, 268, 408 }, "NOISE GATE");
        const bool gOn = pon (apvts, I::gateOn);
        drawLed (g, { 44, 254 }, 4.0f, gOn && gateOpen);
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
        g.drawText (! gOn ? "Desligado" : (gateOpen ? "Aberto" : "Fechado") + juce::String (juce::String::fromUTF8 (" · redução ")) + juce::String (juce::jmin (0.0f, gateGain), 0) + " dB",
                    54, 246, 220, 16, juce::Justification::centredLeft);

        drawPanel (g, { 308, 16, 632, 258 }, "AMPLIFICADOR");
        const int m = juce::jlimit (0, 2, juce::roundToInt (pv (apvts, I::ampModel)));
        const juce::Colour face[] = { juce::Colour (0xffB9BDC4), juce::Colour (0xffD3D7DC), juce::Colour (0xffC8A24A) };
        const char* names[] = { "HIGH GAIN", "CLEAN", "CRUNCH" };
        auto plate = juce::Rectangle<float> (324, 56, 600, 160);
        g.setColour (m == 0 ? juce::Colour (0xff1A1B1E) : face[m]); g.fillRoundedRectangle (plate, 10.0f);
        auto grille = plate.reduced (4.0f).removeFromTop (26.0f);
        g.setColour (juce::Colour (0xff1E1B14)); g.fillRoundedRectangle (grille, 6.0f);
        g.setColour (m == 2 ? juce::Colour (0xffE8D9A8) : col::soft); g.setFont (Fonts::label (15.0f, true, 0.3f));
        g.drawText (names[m], grille.reduced (12.0f, 0.0f), juce::Justification::centredLeft);
        if (m == 0) { g.setColour (juce::Colour (0xff2E3034)); g.drawRoundedRectangle (plate, 10.0f, 1.0f); }
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f)); g.drawText ("Modelo", 324, 226, 44, 32, juce::Justification::centredLeft);

        drawPanel (g, { 956, 16, 220, 592 }, "OUTPUT");
        const juce::Rectangle<float> mr (1068, 54, 12, 230);
        outL.draw (g, mr);
        outR.draw (g, mr.translated (20, 0));
        Meter grm; grm.levelDb = -60.0f - gr * 5.0f;   // 12 dB de redução = barra cheia
        grm.draw (g, mr.translated (40, 0), col::blue, true);
        g.setColour (col::faint); g.setFont (Fonts::body (10.0f));
        g.drawText ("L", (int) mr.getX(), 288, 12, 12, juce::Justification::centred);
        g.drawText ("R", (int) mr.getX() + 20, 288, 12, 12, juce::Justification::centred);
        g.drawText ("GR", (int) mr.getX() + 36, 288, 20, 12, juce::Justification::centred);
        g.setColour (col::raised); g.fillRoundedRectangle (972, 306, 188, 40, 8.0f);
        g.setColour (col::text); g.setFont (Fonts::body (13.0f, Fonts::SemiBold)); g.drawText ("Limitador", 984, 306, 100, 40, juce::Justification::centredLeft);
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
        g.drawText ("Pico " + juce::String (juce::jmax (outL.peakDb, outR.peakDb), 1) + " dBFS", 972, 360, 180, 16, juce::Justification::centredLeft);
        g.drawText (juce::String::fromUTF8 ("Redução ") + juce::String (gr, 1) + " dB", 972, 378, 180, 16, juce::Justification::centredLeft);
    }

private:
    // Cartão de efeito: liga/desliga, resumo do ajuste e atalho para a tela do módulo
    class FxCard : public juce::Component
    {
    public:
        FxCard (APVTS& s, const char* n, const char* onId, Page p) : apvts (s), name (n), id (onId), page (p), sw (s, onId, n, true)
        {
            addAndMakeVisible (sw);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTitle (juce::String (n) + ": abrir");
        }
        std::function<void (Page)> onOpen;
        void resized() override { sw.setBounds (getWidth() - 44, 8, 36, 24); }
        void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onOpen) onOpen (page); }
        void update()
        {
            auto t = [this] (const char* pid) { auto* p = apvts.getParameter (pid); return formatValue (*p, p->convertFrom0to1 (p->getValue())); };
            const juce::StringArray rv { "Room", "Hall", "Plate", "Chamber", "Spring" }, cabs { "4x12 fechada", "2x12 fechada", "2x12 aberta", "1x12 aberta" };
            const juce::String n (name);
            if (n == "OVERDRIVE") { detail = "Drive " + juce::String (pv (apvts, I::odDrive), 1) + juce::String::fromUTF8 (" · Tone ") + juce::String (pv (apvts, I::odTone), 1); amount = pv (apvts, I::odDrive) / 10.0f; }
            else if (n == "DISTORTION") { detail = "Gain " + juce::String (pv (apvts, I::distGain), 1) + juce::String::fromUTF8 (" · Blend ") + t (I::distBlend); amount = pv (apvts, I::distGain) / 10.0f; }
            else if (n == "GABINETE") { const juce::StringArray mics { juce::String::fromUTF8 ("dinâmico"), juce::String::fromUTF8 ("dinâmico grande"), "ribbon" };
                detail = cabs[juce::roundToInt (pv (apvts, I::cabType))] + juce::String::fromUTF8 (" · mic ") + mics[juce::roundToInt (pv (apvts, I::cabMic))]; amount = 1.0f; }
            else if (n == "CHORUS") { detail = "Rate " + t (I::chRate) + juce::String::fromUTF8 (" · Mix ") + t (I::chMix); amount = pv (apvts, I::chMix) / 100.0f; }
            else if (n == "DELAY") { detail = (pon (apvts, I::dlSync) ? apvts.getParameter (I::dlDivision)->getCurrentValueAsText() : t (I::dlTime)) + juce::String::fromUTF8 (" · FB ") + t (I::dlFeedback); amount = pv (apvts, I::dlMix) / 100.0f; }
            else if (n == "REVERB") { detail = rv[juce::roundToInt (pv (apvts, I::rvType))] + juce::String::fromUTF8 (" · ") + t (I::rvDecay) + juce::String::fromUTF8 (" · Mix ") + t (I::rvMix); amount = pv (apvts, I::rvMix) / 100.0f; }
            else if (n == "EQ") { int on = 0; for (int b = 1; b <= 6; ++b) on += pon (apvts, ParamIDs::eq (b, "on").toRawUTF8()) ? 1 : 0; detail = juce::String (on) + " bandas ativas"; amount = on / 6.0f; }
            else { detail = "Threshold " + t (I::gateThreshold); amount = (pv (apvts, I::gateThreshold) + 96.0f) / 96.0f; }
            on = pon (apvts, id);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (isMouseOver (true) ? col::raised : col::panel); g.fillRoundedRectangle (r, 12.0f);
            g.setColour (on ? juce::Colour (0xff3A3424) : col::line); g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
            g.setColour (on ? col::text : col::dim); g.setFont (Fonts::label (15.0f, true, 0.04f));
            g.drawText (name, 14, 10, getWidth() - 60, 20, juce::Justification::centredLeft);
            g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
            g.drawFittedText (detail, 14, 38, getWidth() - 28, 32, juce::Justification::topLeft, 2);
            g.setColour (col::line); g.fillRoundedRectangle (14.0f, r.getBottom() - 16.0f, r.getWidth() - 28.0f, 4.0f, 2.0f);
            g.setColour (on ? col::accent : juce::Colour (0xff4A4F57));
            g.fillRoundedRectangle (14.0f, r.getBottom() - 16.0f, (r.getWidth() - 28.0f) * juce::jlimit (0.0f, 1.0f, amount), 4.0f, 2.0f);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
    private:
        APVTS& apvts;
        const char* name; const char* id; Page page;
        Switch sw;
        juce::String detail; float amount = 0.0f; bool on = false;
    };

    std::unique_ptr<Knob> inGain, outGain, ceiling;
    std::unique_ptr<Switch> gateSwitch, limiter;
    KnobList gate, ampKnobs[3];
    std::unique_ptr<Segmented> models;
    FlatButton openAmp { juce::String::fromUTF8 ("Abrir o amp ›"), false };
    std::vector<std::unique_ptr<FxCard>> fx;
    Meter inMeter, outL, outR;
    float gr = 0.0f, gateGain = 0.0f;
    bool gateOpen = false;
    int lastModel = -1;
};

// =============================================================================================
// PEDAIS: Overdrive e Distortion, ordem trocável
// =============================================================================================
class PedalsPage : public PageBase
{
public:
    explicit PedalsPage (GuitarAudioProcessor& p) : PageBase (p)
    {
        add (order = std::make_unique<Segmented> (apvts, I::pedalOrder, juce::StringArray { juce::String::fromUTF8 ("Overdrive › Distortion"), juce::String::fromUTF8 ("Distortion › Overdrive") }));
        od.push_back (mk (apvts, I::odDrive, "Drive", 64, false, juce::Colour (0xffF2F3F5)));
        od.push_back (mk (apvts, I::odTone, "Tone", 64, false, juce::Colour (0xffF2F3F5)));
        od.push_back (mk (apvts, I::odLevel, "Level", 64, false, juce::Colour (0xffF2F3F5)));
        addAll (od);
        add (clip = std::make_unique<Segmented> (apvts, I::odClip, juce::StringArray { juce::String::fromUTF8 ("SIMÉTRICO"), juce::String::fromUTF8 ("ASSIMÉTRICO") }));
        add (odSwitch = std::make_unique<Footswitch> (apvts, I::odOn, "Footswitch do Overdrive"));
        dist.push_back (mk (apvts, I::distGain, "Gain", 54));
        dist.push_back (mk (apvts, I::distTone, "Tone", 54));
        dist.push_back (mk (apvts, I::distLevel, "Level", 54));
        dist.push_back (mk (apvts, I::distBlend, "Blend", 54));
        addAll (dist);
        add (distSwitch = std::make_unique<Footswitch> (apvts, I::distOn, "Footswitch do Distortion"));
        addAndMakeVisible (swap);
        swap.setTitle ("Trocar a ordem dos pedais");
        swap.onClick = [this] { setParam (apvts, I::pedalOrder, pon (apvts, I::pedalOrder) ? 0.0f : 1.0f); };
    }

    void refresh() override
    {
        const bool o = pon (apvts, I::pedalOrder);
        if (o != lastOrder) { lastOrder = o; resized(); }
        repaint();
    }

    void resized() override
    {
        order->setBounds (1176 - 380, 20, 380, 46);
        const bool distFirst = pon (apvts, I::pedalOrder);
        const int xFirst = 280, xSecond = 640;
        odX = distFirst ? xSecond + 10 : xFirst;
        distX = distFirst ? xFirst - 10 : xSecond;
        layoutRow (od, { odX + 18, 110, 264, 110 });
        clip->setBounds (odX + 40, 234, 220, 34);
        odSwitch->setBounds (odX + 115, 470, 70, 76);
        layoutRow (dist, { distX + 10, 110, 300, 100 });
        distSwitch->setBounds (distX + 125, 470, 70, 76);
        swap.setBounds (590 - 2, 300, 44, 44);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        title (g, juce::String::fromUTF8 ("PEDAIS PRÉ-AMP"), juce::String::fromUTF8 ("Os dois podem funcionar juntos. Clique no footswitch para ligar ou desligar cada um."));
        auto stage = juce::Rectangle<float> (24, 80, 1152, 512);
        g.setColour (col::stage); g.fillRoundedRectangle (stage, 14.0f);
        g.setColour (col::divider); g.drawRoundedRectangle (stage.reduced (0.5f), 14.0f, 1.0f);

        // Cabos: GATE -> pedal 1 -> pedal 2 -> AMP
        g.setColour (col::faint); g.setFont (Fonts::body (11.0f, Fonts::SemiBold).withExtraKerningFactor (0.08f));
        g.setColour (juce::Colour (0xff4A4F57)); g.drawEllipse (164, 312, 18, 18, 3.0f); g.drawEllipse (1018, 312, 18, 18, 3.0f);
        g.setColour (col::faint); g.drawText ("GATE", 148, 334, 50, 14, juce::Justification::centred); g.drawText ("AMP", 1002, 334, 50, 14, juce::Justification::centred);
        const bool odOn = pon (apvts, I::odOn), distOn = pon (apvts, I::distOn);
        g.setColour (col::accent); g.fillRect (196.0f, 320.0f, 70.0f, 3.0f);
        g.setColour ((pon (apvts, I::pedalOrder) ? distOn : odOn) ? col::accent : juce::Colour (0xff4A4F57)); g.fillRect (595.0f, 280.0f, 32.0f, 3.0f);
        g.setColour ((pon (apvts, I::pedalOrder) ? odOn : distOn) ? col::accent : juce::Colour (0xff4A4F57)); g.fillRect (975.0f, 320.0f, 30.0f, 3.0f);

        // Overdrive (verde)
        auto odR = juce::Rectangle<float> ((float) odX, 96, 300, 470);
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (odR.translated (0, 10), 20.0f);
        g.setColour (juce::Colour (0xff3B7A4E)); g.fillRoundedRectangle (odR, 20.0f);
        g.setColour (juce::Colours::white.withAlpha (0.18f)); g.drawLine (odR.getX() + 20, odR.getY() + 1, odR.getRight() - 20, odR.getY() + 1, 2.0f);
        g.setColour (juce::Colours::white); g.setFont (Fonts::label (38.0f, true, 0.14f));
        g.drawText ("OVERDRIVE", odR.withY (290).withHeight (44), juce::Justification::centred);
        g.setColour (juce::Colour (0xffDCEBE0)); g.setFont (Fonts::body (11.0f).withExtraKerningFactor (0.2f));
        g.drawText (juce::String::fromUTF8 ("SOFT CLIP · MID BOOST"), odR.withY (334).withHeight (16), juce::Justification::centred);
        drawLed (g, { odR.getCentreX(), 450 }, 6.0f, odOn, col::red, juce::Colour (0xff1F3A28));

        // Distortion (preto)
        auto dR = juce::Rectangle<float> ((float) distX, 96, 320, 470);
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (dR.translated (0, 10), 20.0f);
        g.setColour (juce::Colour (0xff222428)); g.fillRoundedRectangle (dR, 20.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.drawLine (dR.getX() + 20, dR.getY() + 1, dR.getRight() - 20, dR.getY() + 1, 2.0f);
        g.setColour (col::accent); g.setFont (Fonts::label (38.0f, true, 0.14f));
        g.drawText ("DISTORTION", dR.withY (290).withHeight (44), juce::Justification::centred);
        g.setColour (juce::Colour (0xffB7BCC4)); g.setFont (Fonts::body (11.0f).withExtraKerningFactor (0.2f));
        g.drawText (juce::String::fromUTF8 ("HARD CLIP · BLEND"), dR.withY (334).withHeight (16), juce::Justification::centred);
        drawLed (g, { dR.getCentreX(), 450 }, 6.0f, distOn, col::red, juce::Colour (0xff4A2523));
    }

private:
    struct SwapButton : juce::Button
    {
        SwapButton() : juce::Button ("swap") {}
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (over ? col::line2 : col::raised); g.fillEllipse (r);
            g.setColour (juce::Colour (0xff3A3E45)); g.drawEllipse (r, 1.0f);
            const auto c = r.getCentre();
            juce::Path p;
            p.startNewSubPath (c.x - 7, c.y - 3); p.lineTo (c.x + 6, c.y - 3); p.lineTo (c.x + 3, c.y - 6);
            p.startNewSubPath (c.x + 7, c.y + 3); p.lineTo (c.x - 6, c.y + 3); p.lineTo (c.x - 3, c.y + 6);
            g.setColour (col::accent); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };

    std::unique_ptr<Segmented> order, clip;
    KnobList od, dist;
    std::unique_ptr<Footswitch> odSwitch, distSwitch;
    SwapButton swap;
    int odX = 280, distX = 640;
    bool lastOrder = false;
};

// =============================================================================================
// AMPLIFICADORES: um cabeçote por modelo; as abas trocam o amp em uso
// =============================================================================================
class AmpPage : public PageBase
{
public:
    explicit AmpPage (GuitarAudioProcessor& p) : PageBase (p), ampOn (apvts, I::ampOn, "AMP")
    {
        add (tabs = std::make_unique<Segmented> (apvts, I::ampModel, juce::StringArray { "High Gain", "Clean", "Crunch" }));
        addAndMakeVisible (ampOn);
        // High Gain
        add (hgChannel = std::make_unique<Segmented> (apvts, I::hgChannel, juce::StringArray { "CLEAN", "VINTAGE", "MODERN" }, Segmented::Style::Column));
        add (hgRect = std::make_unique<Segmented> (apvts, I::hgRectifier, juce::StringArray { juce::String::fromUTF8 ("VÁLVULA"), juce::String::fromUTF8 ("SILÍCIO") }, Segmented::Style::Column));
        for (auto [id, l] : { std::pair { I::hgGain, "Gain" }, { I::hgBass, "Bass" }, { I::hgMid, "Mid" }, { I::hgTreble, "Treble" }, { I::hgPresence, "Presence" }, { I::hgMaster, "Master" } })
            knobs[0].push_back (mk (apvts, id, l, 70));
        // Clean
        add (bright = std::make_unique<BatSwitch> (apvts, I::clBright));
        for (auto [id, l] : { std::pair { I::clVolume, "Volume" }, { I::clTreble, "Treble" }, { I::clMid, "Middle" }, { I::clBass, "Bass" }, { I::clMaster, "Master" } })
            knobs[1].push_back (mk (apvts, id, l, 70, true, col::ink));
        // Crunch
        add (crInput = std::make_unique<Segmented> (apvts, I::crInput, juce::StringArray { "HIGH", "LOW" }, Segmented::Style::LightColumn));
        for (auto [id, l] : { std::pair { I::crPresence, "Presence" }, { I::crBass, "Bass" }, { I::crMid, "Middle" }, { I::crTreble, "Treble" }, { I::crMaster, "Master" }, { I::crGain, "Preamp" } })
            knobs[2].push_back (mk (apvts, id, l, 70, true, col::ink));
        for (auto& l : knobs) addAll (l);
        refresh();
    }

    void refresh() override
    {
        const int m = model();
        const int ch = juce::roundToInt (pv (apvts, I::hgChannel));
        if (m != lastModel || ch != lastChannel)
        {
            lastModel = m; lastChannel = ch;
            for (int i = 0; i < 3; ++i) for (auto& k : knobs[i]) k->setVisible (i == m);
            hgChannel->setVisible (m == 0); hgRect->setVisible (m == 0);
            bright->setVisible (m == 1); crInput->setVisible (m == 2);
            resized();
            repaint();
        }
    }

    void resized() override
    {
        tabs->setBounds (430, 18, 300, 46);
        ampOn.setBounds (1176 - 150, 23, 150, 36);
        const int m = model();
        const int y = 82 + 10 + 112 + 10;   // painel de controles
        auto controls = juce::Rectangle<int> (24 + 10 + 22, y, 1152 - 20 - 44, 198);
        auto left = controls.removeFromLeft (m == 0 ? 120 : 104);
        hgChannel->setBounds (left.withSizeKeepingCentre (118, 102).translated (0, 12));
        bright->setBounds (left.withSizeKeepingCentre (40, 64).translated (0, -6));
        crInput->setBounds (left.withSizeKeepingCentre (96, 66).translated (0, 12));
        auto right = m == 0 ? controls.removeFromRight (130) : juce::Rectangle<int>();
        hgRect->setBounds (right.withSizeKeepingCentre (104, 66).translated (0, 2));
        controls.reduce (30, 0);
        layoutRow (knobs[m], controls.withTrimmedTop (44));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        title (g, "AMPLIFICADOR");
        const int m = model();
        const int ch = juce::roundToInt (pv (apvts, I::hgChannel));
        auto head = juce::Rectangle<float> (24, 82, 1152, 340);
        const juce::Colour outer[] = { juce::Colour (0xff1A1B1E), juce::Colour (0xffAEB4BB), juce::Colour (0xff1D1C1A) };
        const juce::Colour panelC[] = { juce::Colour (0xff121315), juce::Colour (0xffD3D7DC), juce::Colour (0xffC8A24A) };
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (head.translated (0, 12), 14.0f);
        g.setColour (outer[m]); g.fillRoundedRectangle (head, 14.0f);
        auto inner = head.reduced (10.0f);
        auto grille = inner.removeFromTop (112.0f);
        inner.removeFromTop (10.0f);
        drawGrille (g, grille, m);
        // Emblema
        const char* names[] = { "HIGH GAIN", "CLEAN", "CRUNCH" };
        g.setFont (Fonts::label (36.0f, true, 0.3f));
        const float bw = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), names[m]) + 56.0f;
        auto badge = juce::Rectangle<float> (bw, 52.0f).withCentre (grille.getCentre());
        const juce::Colour badgeBg[] = { juce::Colour (0xff0F1012), juce::Colour (0xffE7E9EC), juce::Colour (0xffC8A24A) };
        const juce::Colour badgeInk[] = { juce::Colour (0xffD9DCE1), juce::Colour (0xff22252A), col::ink };
        g.setColour (badgeBg[m]); g.fillRoundedRectangle (badge, 6.0f);
        if (m == 0) { g.setColour (juce::Colour (0xff4A4D53)); g.drawRoundedRectangle (badge, 6.0f, 1.0f); }
        g.setColour (badgeInk[m]); g.drawText (names[m], badge, juce::Justification::centred);

        g.setColour (panelC[m]); g.fillRoundedRectangle (inner, 8.0f);
        const auto ink = m == 0 ? juce::Colour (0xffB9BDC4) : col::ink;
        g.setColour (ink.withAlpha (m == 0 ? 1.0f : 0.3f));
        const float lx = inner.getX() + 22.0f + (m == 0 ? 120.0f : 104.0f) + 11.0f;
        g.fillRect (lx, inner.getY() + 26.0f, 1.0f, inner.getHeight() - 52.0f);
        if (m == 0) g.fillRect (inner.getRight() - 22.0f - 130.0f - 11.0f, inner.getY() + 26.0f, 1.0f, inner.getHeight() - 52.0f);
        g.setColour (m == 0 ? juce::Colour (0xffB9BDC4) : juce::Colour (0xff1A1B1E)); g.setFont (Fonts::label (13.0f, true, 0.14f));
        const float colX = inner.getX() + 22.0f;
        if (m == 0)
        {
            g.drawText ("CANAL", juce::Rectangle<float> (colX, inner.getY() + 30, 120, 16), juce::Justification::centredLeft);
            g.drawText ("RETIFICADOR", juce::Rectangle<float> (inner.getRight() - 22 - 130, inner.getY() + 50, 130, 16), juce::Justification::centred);
            g.setColour (col::muted); g.setFont (Fonts::body (11.0f));
            g.drawText (pon (apvts, I::hgRectifier) ? "Mais firme e agressivo" : juce::String::fromUTF8 ("Mais sag e compressão"),
                        juce::Rectangle<float> (inner.getRight() - 22 - 130, inner.getY() + 140, 130, 16), juce::Justification::centred);
        }
        else if (m == 1)
        {
            g.drawText ("BRIGHT", juce::Rectangle<float> (colX, inner.getY() + 36, 104, 16), juce::Justification::centred);
            g.setColour (juce::Colour (0xff22252A)); g.setFont (Fonts::body (11.0f));
            g.drawFittedText (juce::String::fromUTF8 ("Realça agudos com volume baixo"), juce::Rectangle<int> ((int) colX, (int) inner.getY() + 136, 104, 30), juce::Justification::centredTop, 2);
        }
        else g.drawText ("INPUT", juce::Rectangle<float> (colX, inner.getY() + 46, 104, 16), juce::Justification::centred);

        // Circuito modelado
        auto card = juce::Rectangle<float> (24, 438, 1152, 170);
        drawPanel (g, card);
        g.setColour (col::text); g.setFont (Fonts::label (16.0f, true, 0.1f));
        const juce::StringArray chName { "CLEAN", "VINTAGE", "MODERN" };
        const juce::String ttl = m == 0 ? juce::String::fromUTF8 ("CIRCUITO MODELADO · CANAL ") + chName[ch] : (m == 1 ? juce::String (juce::String::fromUTF8 ("CIRCUITO MODELADO · CLEAN AMERICANO")) : juce::String::fromUTF8 ("CIRCUITO MODELADO · CRUNCH BRITÂNICO"));
        g.drawText (ttl, 42, 452, 700, 20, juce::Justification::centredLeft);
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
        g.drawText (juce::String::fromUTF8 ("Oversampling 8x · tone stack do circuito"), 760, 452, 400, 20, juce::Justification::centredRight);
        const auto nodes = circuit (m, ch);
        const float nw = 114.0f, gap = 22.0f;
        float x = 42.0f;
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            const bool hi = nodes[i].first == "TONE STACK" || nodes[i].first == "POWER";
            auto r = juce::Rectangle<float> (x, 486, nw, 46);
            g.setColour (hi ? col::accentBg : col::raised); g.fillRoundedRectangle (r, 8.0f);
            g.setColour (hi ? juce::Colour (0xff6B5428) : col::line2); g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
            g.setColour (col::text); g.setFont (Fonts::label (14.0f, true, 0.06f));
            g.drawText (nodes[i].first, r.withHeight (26).translated (0, 4), juce::Justification::centred);
            g.setColour (col::muted); g.setFont (Fonts::body (10.0f));
            g.drawText (nodes[i].second, r.withTrimmedTop (26).withHeight (14), juce::Justification::centred);
            if (i + 1 < nodes.size()) { g.setColour (col::ledOff); g.fillRect (x + nw, 508.0f, gap, 2.0f); }
            x += nw + gap;
        }
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
        g.drawFittedText (description (m, ch), 42, 546, 1116, 40, juce::Justification::topLeft, 2);
    }

private:
    int model() const { return juce::jlimit (0, 2, juce::roundToInt (pv (apvts, I::ampModel))); }

    static void drawGrille (juce::Graphics& g, juce::Rectangle<float> r, int m)
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (r.toNearestInt());
        const juce::Colour a[] = { juce::Colour (0xff232427), juce::Colour (0xff5E6B78), juce::Colour (0xff2B2820) };
        const juce::Colour b[] = { juce::Colour (0xff1B1C1F), juce::Colour (0xff4A5560), juce::Colour (0xff1E1C17) };
        g.setColour (b[m]); g.fillRoundedRectangle (r, 8.0f);
        g.setColour (a[m]);
        if (m == 0) for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 12.0f) g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 6.0f);
        else for (float x = r.getX(); x < r.getRight(); x += (m == 1 ? 4.0f : 6.0f)) g.fillRect (x, r.getY(), m == 1 ? 2.0f : 3.0f, r.getHeight());
    }

    static std::vector<std::pair<juce::String, juce::String>> circuit (int m, int ch)
    {
        auto s = [] (const juce::String& t) { return t; };
        if (m == 0 && ch == 0) return { { "V1A", s (juce::String::fromUTF8 ("pré")) }, { "GAIN", "pot" }, { "V1B", "ganho" }, { "TONE STACK", s (juce::String::fromUTF8 ("grave/méd/agudo")) }, { "POWER", "push-pull + sag" }, { "TRAFO", s (juce::String::fromUTF8 ("saída")) } };
        if (m == 0) return { { "V1A", s (juce::String::fromUTF8 ("pré")) }, { "GAIN", "pot" }, { "V1B", "frio, apertado" }, { "V2A", s (juce::String::fromUTF8 ("saturação")) }, { "V2B", "driver" }, { "TONE STACK", s (juce::String::fromUTF8 ("grave/méd/agudo")) }, { "POWER", "push-pull + sag" }, { "TRAFO", s (juce::String::fromUTF8 ("saída")) } };
        if (m == 1) return { { "V1A", s (juce::String::fromUTF8 ("pré")) }, { "TONE STACK", "americano" }, { "VOLUME", "+ bright" }, { "V2A", "ganho" }, { "INVERSOR", "de fase" }, { "POWER", s (juce::String::fromUTF8 ("4 válvulas")) }, { "RETIF.", s (juce::String::fromUTF8 ("estado sólido")) }, { "TRAFO", s (juce::String::fromUTF8 ("saída")) } };
        return { { "INPUT", "high / low" }, { "V1A", "catodo parcial" }, { "GAIN", "+ bright" }, { "V1B", "ganho" }, { "V2A", "frio" }, { "TONE STACK", s (juce::String::fromUTF8 ("britânico")) }, { "POWER", "presence" }, { "TRAFO", s (juce::String::fromUTF8 ("saída")) } };
    }

    static juce::String description (int m, int ch)
    {
        if (m == 0 && ch == 0) return juce::String::fromUTF8 ("Canal limpo com dois estágios e tone stack aberto: headroom para limpos encorpados ou um leve crunch com o Gain alto.");
        if (m == 0) return (ch == 2 ? juce::String::fromUTF8 ("Quatro estágios de válvula em cascata com interestágios apertados (graves firmes em ganho alto). Médios escavados e presença realçada no canal Modern. O retificador valvulado faz a fonte ceder nos ataques fortes.")
                                                           : juce::String::fromUTF8 ("Quatro estágios em cascata com um pouco menos de ganho e médios mais presentes que no Modern: rock pesado com mais definição de notas. O retificador valvulado faz a fonte ceder nos ataques fortes."));
        if (m == 1) return juce::String::fromUTF8 ("Tone stack logo depois do primeiro estágio, com o grave e o agudo bem abertos. Volume com capacitor de brilho e power amp com muito headroom: fica limpo até o volume alto e só então começa a quebrar.");
        return juce::String::fromUTF8 ("Primeiro estágio com catodo parcialmente desacoplado (grave enxuto), capacitor de brilho no Preamp Gain e um estágio polarizado frio que gera o crunch. O tone stack britânico, depois do pré, empurra os médios para frente.");
    }

    // Chave de alavanca (Bright)
    class BatSwitch : public juce::ToggleButton
    {
    public:
        BatSwitch (APVTS& s, const char* id) { setTitle ("Bright"); attachment = std::make_unique<APVTS::ButtonAttachment> (s, id, *this); }
        void paintButton (juce::Graphics& g, bool, bool) override
        {
            auto r = getLocalBounds().toFloat().withSizeKeepingCentre (34.0f, 58.0f);
            g.setColour (juce::Colour (0xff2B2E34)); g.fillRoundedRectangle (r, 17.0f);
            g.setColour (col::ink); g.drawRoundedRectangle (r, 17.0f, 2.0f);
            const bool on = getToggleState();
            auto knob = juce::Rectangle<float> (20.0f, 20.0f).withCentre ({ r.getCentreX(), on ? r.getY() + 15.0f : r.getBottom() - 15.0f });
            g.setColour (on ? col::accent : juce::Colour (0xff8E959F)); g.fillEllipse (knob);
        }
    private:
        std::unique_ptr<APVTS::ButtonAttachment> attachment;
    };

    std::unique_ptr<Segmented> tabs, hgChannel, hgRect, crInput;
    OnButton ampOn;
    std::unique_ptr<BatSwitch> bright;
    KnobList knobs[3];
    int lastModel = -1, lastChannel = -1;
};
}
