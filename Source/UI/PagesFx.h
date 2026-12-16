#pragma once
#include "PagesMain.h"
#include "../DSP/CabIRGenerator.h"
#include "../DSP/Filters.h"

namespace ui
{
// =============================================================================================
// GABINETE E MICROFONE
// =============================================================================================
class CabPage : public PageBase
{
public:
    explicit CabPage (GuitarAudioProcessor& p) : PageBase (p)
    {
        add (cabSel = std::make_unique<Segmented> (apvts, I::cabType, juce::StringArray { "4x12 fechada", "2x12 fechada", "2x12 aberta", "1x12 aberta", "Captura HG" }, Segmented::Style::Cards));
        add (spkSel = std::make_unique<Segmented> (apvts, I::cabSpeaker, juce::StringArray { "British 25W", "British 75W", "Vintage 30W", "American Alnico", "American Ceramic" }, Segmented::Style::Column,
                                                    juce::StringArray { juce::String::fromUTF8 ("médios quentes, macio"), juce::String::fromUTF8 ("médio escavado, mais agudo"), juce::String::fromUTF8 ("médio-agudo agressivo"),
                                                                        juce::String::fromUTF8 ("brilho e definição"), "limpo e estendido" }));
        add (micSel = std::make_unique<Segmented> (apvts, I::cabMic, juce::StringArray { juce::String::fromUTF8 ("Dinâmico"), juce::String::fromUTF8 ("Dinâmico grande"), "Ribbon" }, Segmented::Style::Cards,
                                                    juce::StringArray { juce::String::fromUTF8 ("cardioide · presença"), "grave cheio", juce::String::fromUTF8 ("figura-8 · escuro") }));
        add (level = mk (apvts, I::cabLevel, "Mic Level", 56));
        add (cabOn = std::make_unique<Switch> (apvts, I::cabOn, "Gabinete ligado"));
        for (auto* s : { &position, &distance })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            addAndMakeVisible (*s);
        }
        position.setTitle (juce::String::fromUTF8 ("Posição do microfone"));
        distance.setTitle (juce::String::fromUTF8 ("Distância do microfone"));
        posAtt = std::make_unique<APVTS::SliderAttachment> (apvts, I::cabPosition, position);
        distAtt = std::make_unique<APVTS::SliderAttachment> (apvts, I::cabDistance, distance);
        position.onValueChange = distance.onValueChange = [this] { repaint(); };
        refresh();
    }

    void refresh() override
    {
        gdsp::CabSettings s { juce::roundToInt (pv (apvts, I::cabType)), juce::roundToInt (pv (apvts, I::cabSpeaker)), juce::roundToInt (pv (apvts, I::cabMic)),
                              pv (apvts, I::cabPosition) * 0.01f, pv (apvts, I::cabDistance) };
        if (! (s == shown)) { shown = s; spkSel->setEnabled (s.cab != gdsp::CabIRGenerator::capturedCabIndex); spkSel->setAlpha (spkSel->isEnabled() ? 1.0f : 0.4f); computeCurve(); repaint(); }
    }

    void resized() override
    {
        cabOn->setBounds (520, 20, 48, 30);
        position.setBounds (24, 560, 268, 24);
        distance.setBounds (316, 560, 268, 24);
        cabSel->setBounds (612, 46, 564, 40);
        spkSel->setBounds (612, 124, 564, 186);
        micSel->setBounds (612, 350, 470, 74);
        level->setBounds (1176 - 80, 334, 80, level->preferredHeight());
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::text); g.setFont (Fonts::label (27.0f, true, 0.08f));
        g.drawText ("GABINETE E MICROFONE", 24, 16, 420, 32, juce::Justification::centredLeft);
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
        g.drawText ("Arraste o mic sobre o falante", 24, 46, 300, 16, juce::Justification::centredLeft);

        // Caixa com falantes
        speakerArea = { 24, 74, 560, 460 };
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (speakerArea.translated (0, 12), 14.0f);
        g.setColour (juce::Colour (0xff1A1B1E)); g.fillRoundedRectangle (speakerArea, 14.0f);
        auto cloth = speakerArea.reduced (14.0f);
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (cloth.toNearestInt());
            g.setColour (juce::Colour (0xff1F2124)); g.fillRect (cloth);
            g.setColour (juce::Colour (0xff26282C));
            for (float x = cloth.getX() - cloth.getHeight(); x < cloth.getRight(); x += 4.0f) g.drawLine (x, cloth.getBottom(), x + cloth.getHeight(), cloth.getY(), 2.0f);
        }
        const int n = (shown.cab == 0 || shown.cab == 4) ? 4 : (shown.cab == 3 ? 1 : 2);
        const float sr = n == 1 ? 150.0f : (n == 2 ? 118.0f : 96.0f);
        std::vector<juce::Point<float>> centres;
        if (n == 4) for (int i = 0; i < 4; ++i) centres.push_back ({ cloth.getX() + cloth.getWidth() * (i % 2 ? 0.73f : 0.27f), cloth.getY() + cloth.getHeight() * (i / 2 ? 0.74f : 0.26f) });
        else if (n == 2) for (int i = 0; i < 2; ++i) centres.push_back ({ cloth.getX() + cloth.getWidth() * (i ? 0.74f : 0.26f), cloth.getCentreY() });
        else centres.push_back (cloth.getCentre());
        for (auto c : centres)
        {
            g.setColour (juce::Colour (0xff121315)); g.fillEllipse (juce::Rectangle<float> (sr * 2, sr * 2).withCentre (c));
            g.setColour (juce::Colour (0xff3A3D43)); g.drawEllipse (juce::Rectangle<float> (sr * 2, sr * 2).withCentre (c), 2.0f);
            g.setColour (juce::Colour (0xff1B1C1F)); g.fillEllipse (juce::Rectangle<float> (sr * 1.72f, sr * 1.72f).withCentre (c));
            g.setColour (juce::Colour (0xff2A2C30));
            g.drawEllipse (juce::Rectangle<float> (sr * 1.28f, sr * 1.28f).withCentre (c), 1.5f);
            g.drawEllipse (juce::Rectangle<float> (sr * 0.84f, sr * 0.84f).withCentre (c), 1.5f);
            g.setColour (juce::Colour (0xff26282C)); g.fillEllipse (juce::Rectangle<float> (sr * 0.56f, sr * 0.56f).withCentre (c));
        }
        // Microfone no primeiro falante: posição = distância do centro em direção à borda (cone útil = 86% do raio)
        coneCentre = centres[0]; coneRadius = sr * 0.86f;
        const auto mic = coneCentre + juce::Point<float> (coneRadius * (float) position.getValue() * 0.01f, 0.0f);
        g.setColour (col::accent.withAlpha (0.5f)); g.drawLine ({ coneCentre, mic }, 2.0f);
        g.setColour (col::accent.withAlpha (0.3f)); g.fillEllipse (juce::Rectangle<float> (34, 34).withCentre (mic));
        g.setColour (col::accent); g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (mic));
        auto tag = juce::Rectangle<float> (92, 22).withPosition (mic.x + 16, mic.y - 40);
        g.setColour (col::ink); g.fillRoundedRectangle (tag, 5.0f);
        g.setColour (col::accent); g.drawRoundedRectangle (tag, 5.0f, 1.0f);
        g.setColour (col::accentTx); g.setFont (Fonts::body (10.5f, Fonts::SemiBold));
        g.drawText (juce::String::fromUTF8 ("MIC · ") + formatValue (*apvts.getParameter (I::cabDistance), (float) distance.getValue()), tag, juce::Justification::centred);

        // Rótulos dos sliders
        g.setFont (Fonts::body (12.0f));
        for (auto [x, t, s] : { std::tuple { 24, juce::String::fromUTF8 ("Posição: centro › borda"), &position }, { 316, juce::String::fromUTF8 ("Distância do falante"), &distance } })
        {
            g.setColour (col::soft); g.drawText (t, x, 540, 200, 16, juce::Justification::centredLeft);
            g.setColour (col::accentTx);
            const auto* prm = s == &position ? apvts.getParameter (I::cabPosition) : apvts.getParameter (I::cabDistance);
            g.drawText (formatValue (*prm, (float) s->getValue()), x + 168, 540, 100, 16, juce::Justification::centredRight);
        }

        g.setColour (col::muted); g.setFont (Fonts::label (14.0f, true, 0.12f));
        g.drawText ("CAIXA", 612, 22, 200, 18, juce::Justification::centredLeft);
        g.drawText ("FALANTE", 612, 100, 200, 18, juce::Justification::centredLeft);
        g.drawText ("MICROFONE", 612, 326, 200, 18, juce::Justification::centredLeft);

        // Resposta do conjunto
        auto gr = juce::Rectangle<float> (612, 440, 564, 152);
        drawPanel (g, gr);
        g.setColour (col::soft); g.setFont (Fonts::body (11.0f, Fonts::SemiBold));
        g.drawText ("RESPOSTA DO CONJUNTO", (int) gr.getX() + 14, (int) gr.getY() + 10, 300, 14, juce::Justification::centredLeft);
        g.setColour (col::muted); g.setFont (Fonts::body (11.0f));
        g.drawText ("60 Hz - 12 kHz", (int) gr.getRight() - 214, (int) gr.getY() + 10, 200, 14, juce::Justification::centredRight);
        auto plot = gr.reduced (14.0f).withTrimmedTop (22.0f);
        g.setColour (col::line);
        for (float db : { 6.0f, -6.0f, -18.0f }) g.fillRect (plot.getX(), plot.getY() + plot.getHeight() * (12.0f - db) / 42.0f, plot.getWidth(), 1.0f);
        juce::Path pth;
        for (size_t i = 0; i < curve.size(); ++i)
        {
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) (curve.size() - 1);
            const float y = plot.getY() + plot.getHeight() * (12.0f - juce::jlimit (-30.0f, 12.0f, curve[i])) / 42.0f;
            if (i == 0) pth.startNewSubPath (x, y); else pth.lineTo (x, y);
        }
        g.setColour (pon (apvts, I::cabOn) ? col::accent : col::dim);
        g.strokePath (pth, juce::PathStrokeType (2.0f));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.position.getDistanceFrom (coneCentre) < coneRadius + 20.0f)
        {
            dragging = true;
            apvts.getParameter (I::cabPosition)->beginChangeGesture();
            mouseDrag (e);
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float pos = juce::jlimit (0.0f, 100.0f, 100.0f * e.position.getDistanceFrom (coneCentre) / coneRadius);
        auto* p = apvts.getParameter (I::cabPosition);
        p->setValueNotifyingHost (p->convertTo0to1 (pos));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging) apvts.getParameter (I::cabPosition)->endChangeGesture();
        dragging = false;
    }

private:
    void computeCurve()
    {
        curve.resize (96);
        const double ref = gdsp::CabIRGenerator::magnitudeDb (1000.0, shown);
        for (size_t i = 0; i < curve.size(); ++i)
            curve[i] = (float) (gdsp::CabIRGenerator::magnitudeDb (60.0 * std::pow (200.0, (double) i / (curve.size() - 1)), shown) - ref);
    }

    std::unique_ptr<Segmented> cabSel, spkSel, micSel;
    std::unique_ptr<Knob> level;
    std::unique_ptr<Switch> cabOn;
    juce::Slider position, distance;
    std::unique_ptr<APVTS::SliderAttachment> posAtt, distAtt;
    gdsp::CabSettings shown { -1, -1, -1, -1.0f, -1.0f };
    std::vector<float> curve;
    juce::Rectangle<float> speakerArea;
    juce::Point<float> coneCentre;
    float coneRadius = 80.0f;
    bool dragging = false;
};

// =============================================================================================
// CHORUS E DELAY
// =============================================================================================
class EffectsPage : public PageBase
{
public:
    explicit EffectsPage (GuitarAudioProcessor& p) : PageBase (p), sync ("SYNC"), pingPong ("PING-PONG"), tap ("TAP", false)
    {
        for (auto [id, l] : { std::pair { I::chRate, "Rate" }, { I::chDepth, "Depth" }, { I::chTone, "Tone" }, { I::chLevel, "Level" }, { I::chMix, "Mix" } })
            chorus.push_back (mk (apvts, id, l, 62, true, col::ink));
        addAll (chorus);
        add (chSwitch = std::make_unique<Footswitch> (apvts, I::chOn, "Footswitch do Chorus"));
        add (time = mk (apvts, I::dlTime, "Time", 92, true, col::ink));
        time->formatter = [this] (float) { return juce::String (juce::roundToInt (effectiveMs())) + " ms"; };
        for (auto [id, l] : { std::pair { I::dlFeedback, "Feedback" }, { I::dlTone, "Tone" }, { I::dlLevel, "Level" }, { I::dlMix, "Mix" } })
            delay.push_back (mk (apvts, id, l, 56, true, col::ink));
        addAll (delay);
        add (dlSwitch = std::make_unique<Footswitch> (apvts, I::dlOn, "Footswitch do Delay"));
        for (auto* b : { &sync, &pingPong })
        {
            b->setClickingTogglesState (true);
            b->fill = juce::Colour (0xffC9CCD0); b->border = juce::Colour (0xff8D9299); b->textColour = col::ink;
            addAndMakeVisible (*b);
        }
        syncAtt = std::make_unique<APVTS::ButtonAttachment> (apvts, I::dlSync, sync);
        ppAtt = std::make_unique<APVTS::ButtonAttachment> (apvts, I::dlPingPong, pingPong);
        division.addItemList (ParamChoices::dlDivision, 1);
        division.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xffC9CCD0));
        division.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff8D9299));
        division.setColour (juce::ComboBox::textColourId, col::ink);
        division.setColour (juce::ComboBox::arrowColourId, col::ink);
        division.setTitle (juce::String::fromUTF8 ("Divisão do tempo"));
        addAndMakeVisible (division);
        divAtt = std::make_unique<APVTS::ComboBoxAttachment> (apvts, I::dlDivision, division);
        tap.fill = col::ink; tap.border = col::ink; tap.textColour = juce::Colours::white; tap.fontSize = 15.0f;
        tap.setTitle ("Tap tempo");
        tap.onClick = [this] { setParam (apvts, I::dlTap, pon (apvts, I::dlTap) ? 0.0f : 1.0f); tapFlash = 6; };
        addAndMakeVisible (tap);
    }

    void refresh() override
    {
        phase += pv (apvts, I::chRate) / 15.0f;
        if (phase > 1.0f) phase -= 1.0f;
        if (tapFlash > 0) --tapFlash;
        time->repaint();
        repaint();
    }

    void resized() override
    {
        layoutRow (chorus, { 50, 150, 512, 110 });
        chSwitch->setBounds (271, 516, 70, 76);
        time->setBounds (636, 136, 108, time->preferredHeight());
        sync.setBounds (762, 210, 64, 34);
        division.setBounds (834, 210, 150, 34);
        pingPong.setBounds (992, 210, 96, 34);
        layoutRow (delay, { 626, 300, 512, 100 });
        tap.setBounds (626, 528, 140, 56);
        dlSwitch->setBounds (1076, 516, 70, 76);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        title (g, juce::String::fromUTF8 ("EFEITOS PÓS-GABINETE"));
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
        g.drawText (juce::String::fromUTF8 ("Chorus › Delay › Reverb › EQ"), 776, 24, 400, 16, juce::Justification::centredRight);

        auto chR = juce::Rectangle<float> (24, 64, 564, 540), dlR = juce::Rectangle<float> (612, 64, 564, 540);
        for (auto [r, c] : { std::pair { chR, juce::Colour (0xff8DBBD8) }, { dlR, juce::Colour (0xffD6D8DB) } })
        {
            g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r.translated (0, 10), 20.0f);
            g.setColour (c); g.fillRoundedRectangle (r, 20.0f);
            g.setColour (juce::Colours::white.withAlpha (0.4f)); g.drawLine (r.getX() + 20, r.getY() + 1, r.getRight() - 20, r.getY() + 1, 2.0f);
        }
        g.setColour (col::ink); g.setFont (Fonts::label (40.0f, true, 0.14f));
        g.drawText ("CHORUS", 50, 82, 300, 44, juce::Justification::centredLeft);
        g.drawText ("DELAY", 638, 82, 300, 44, juce::Justification::centredLeft);
        g.setFont (Fonts::body (11.0f).withExtraKerningFactor (0.2f));
        g.setColour (juce::Colour (0xff1F3646)); g.drawText (juce::String::fromUTF8 ("BBD · ESTÉREO"), 50, 124, 300, 14, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xff3A3D42)); g.drawText (juce::String::fromUTF8 ("DIGITAL · SYNC · TAP"), 638, 124, 300, 14, juce::Justification::centredLeft);
        drawLed (g, { 556, 98 }, 6.0f, pon (apvts, I::chOn), col::red, juce::Colour (0xff5A2A26));
        drawLed (g, { 1144, 98 }, 6.0f, pon (apvts, I::dlOn), col::red, juce::Colour (0xff5A2A26));

        // LFO do chorus (L e R em fases opostas)
        auto lfo = juce::Rectangle<float> (50, 290, 512, 120);
        g.setColour (juce::Colour (0xd90A141C)); g.fillRoundedRectangle (lfo, 10.0f);
        g.setColour (juce::Colour (0xffC6DCEA)); g.setFont (Fonts::body (11.0f, Fonts::SemiBold));
        g.drawText (juce::String::fromUTF8 ("LFO · ") + formatValue (*apvts.getParameter (I::chRate), pv (apvts, I::chRate)), lfo.reduced (14, 8).removeFromTop (14), juce::Justification::centredLeft);
        auto plot = lfo.reduced (14.0f, 10.0f).withTrimmedTop (20.0f);
        const float depth = pv (apvts, I::chDepth) / 100.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::Path pth;
            for (int i = 0; i <= 120; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * i / 120.0f;
                const float y = plot.getCentreY() - plot.getHeight() * 0.45f * depth
                                * std::sin (juce::MathConstants<float>::twoPi * (2.0f * i / 120.0f + phase) + (ch ? juce::MathConstants<float>::pi : 0.0f));
                if (i == 0) pth.startNewSubPath (x, y); else pth.lineTo (x, y);
            }
            g.setColour (ch ? juce::Colour (0xff8DBBD8) : col::accent);
            g.strokePath (pth, juce::PathStrokeType (2.0f));
        }

        // Visor do delay
        auto disp = juce::Rectangle<float> (762, 144, 386, 54);
        g.setColour (col::ink); g.fillRoundedRectangle (disp, 8.0f);
        g.setColour (col::accent); g.setFont (Fonts::label (32.0f, true, 0.0f));
        g.drawText (juce::String (juce::roundToInt (effectiveMs())) + " ms", disp.reduced (14, 0), juce::Justification::centredLeft);
        g.setColour (col::soft); g.setFont (Fonts::body (12.0f));
        const auto bpm = juce::String (juce::roundToInt (proc.engine.hostBpm.load())) + " BPM";
        g.drawText (pon (apvts, I::dlSync) ? apvts.getParameter (I::dlDivision)->getCurrentValueAsText() + juce::String::fromUTF8 (" · ") + bpm : juce::String (juce::String::fromUTF8 ("tempo livre · DAW ")) + bpm,
                    disp.reduced (14, 0), juce::Justification::centredRight);
        if (tapFlash > 0) { g.setColour (col::accent); g.fillEllipse (642, 550, 12, 12); }
    }

private:
    float effectiveMs() const
    {
        static constexpr float beats[] = { 4.0f, 2.0f, 3.0f, 4.0f / 3.0f, 1.0f, 1.5f, 2.0f / 3.0f, 0.5f, 0.75f, 1.0f / 3.0f, 0.25f, 0.375f, 1.0f / 6.0f };
        if (! pon (const_cast<APVTS&> (apvts), I::dlSync)) return pv (const_cast<APVTS&> (apvts), I::dlTime);
        const int d = juce::jlimit (0, 12, juce::roundToInt (pv (const_cast<APVTS&> (apvts), I::dlDivision)));
        return (float) (60000.0 / juce::jlimit (20.0, 400.0, proc.engine.hostBpm.load()) * beats[d]);
    }

    KnobList chorus, delay;
    std::unique_ptr<Knob> time;
    std::unique_ptr<Footswitch> chSwitch, dlSwitch;
    FlatButton sync, pingPong, tap;
    juce::ComboBox division;
    std::unique_ptr<APVTS::ButtonAttachment> syncAtt, ppAtt;
    std::unique_ptr<APVTS::ComboBoxAttachment> divAtt;
    float phase = 0.0f;
    int tapFlash = 0;
};

// =============================================================================================
// REVERB
// =============================================================================================
class ReverbPage : public PageBase
{
public:
    explicit ReverbPage (GuitarAudioProcessor& p) : PageBase (p), rvOn (apvts, I::rvOn, "REVERB")
    {
        add (types = std::make_unique<Segmented> (apvts, I::rvType, juce::StringArray { "Room", "Hall", "Plate", "Chamber", "Spring" }));
        addAndMakeVisible (rvOn);
        for (auto [id, l] : { std::pair { I::rvDecay, "Decay" }, { I::rvPreDelay, "Pre-Delay" }, { I::rvSize, "Size" }, { I::rvDiffusion, "Diffus." }, { I::rvModulation, "Mod." }, { I::rvWidth, "Width" } })
            space.push_back (mk (apvts, id, l, 60));
        for (auto [id, l] : { std::pair { I::rvDamping, "Damping" }, { I::rvLowCut, "Low Cut" }, { I::rvHighCut, "High Cut" } })
            tone.push_back (mk (apvts, id, l, 60));
        for (auto [id, l] : { std::pair { I::rvDry, "Dry" }, { I::rvWet, "Wet" }, { I::rvMix, "Mix" } })
            mix.push_back (mk (apvts, id, l, 60));
        addAll (space); addAll (tone); addAll (mix);
    }

    void refresh() override { repaint (24, 64, 1152, 270); }

    void resized() override
    {
        types->setBounds (430, 18, 420, 46);
        rvOn.setBounds (1176 - 170, 23, 170, 36);
        layoutRow (space, { 42, 400, 484, 110 });
        layoutRow (tone, { 578, 400, 264, 110 });
        layoutRow (mix, { 894, 400, 264, 110 });
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        title (g, "REVERB");
        auto graph = juce::Rectangle<float> (24, 76, 1152, 264);
        g.setColour (col::stage); g.fillRoundedRectangle (graph, 14.0f);
        g.setColour (col::divider); g.drawRoundedRectangle (graph.reduced (0.5f), 14.0f, 1.0f);
        const juce::StringArray tn { "ROOM", "HALL", "PLATE", "CHAMBER", "SPRING" };
        const float decay = pv (apvts, I::rvDecay), pre = pv (apvts, I::rvPreDelay), damp = pv (apvts, I::rvDamping) / 100.0f;
        g.setColour (col::soft); g.setFont (Fonts::body (12.0f, Fonts::SemiBold));
        g.drawText (tn[juce::roundToInt (pv (apvts, I::rvType))] + juce::String::fromUTF8 (" · DECAY ") + formatValue (*apvts.getParameter (I::rvDecay), decay) + juce::String::fromUTF8 (" · PRE-DELAY ")
                        + formatValue (*apvts.getParameter (I::rvPreDelay), pre), 42, 88, 700, 16, juce::Justification::centredLeft);
        g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
        g.drawText ("graves", 980, 88, 60, 16, juce::Justification::centredRight);
        g.drawText ("agudos", 1090, 88, 60, 16, juce::Justification::centredRight);
        g.setColour (col::accent); g.fillRect (1044.0f, 95.0f, 14.0f, 2.0f);
        g.setColour (col::blue); g.fillRect (1154.0f, 95.0f, 14.0f, 2.0f);

        auto plot = graph.reduced (18.0f).withTrimmedTop (34.0f);
        const float span = juce::jmax (1.0f, juce::jmin (12.0f, decay * 1.8f + pre * 0.001f));   // janela de tempo do gráfico
        g.setColour (col::line);
        for (int i = 1; i < 4; ++i) g.fillRect (plot.getX(), plot.getY() + plot.getHeight() * i / 4.0f, plot.getWidth(), 1.0f);
        g.setColour (col::faint); g.setFont (Fonts::body (10.0f));
        for (int i = 0; i <= 4; ++i)
            g.drawText (juce::String (span * i / 4.0f, 1) + " s", (int) (plot.getX() + plot.getWidth() * i / 4.0f) - 20, (int) plot.getBottom() - 14, 40, 12, juce::Justification::centred);
        auto curve = [&] (float t60, bool closed)
        {
            juce::Path pth;
            const float x0 = plot.getX() + plot.getWidth() * (pre * 0.001f) / span;
            pth.startNewSubPath (x0, plot.getBottom());
            pth.lineTo (x0, plot.getY());
            for (int i = 0; i <= 100; ++i)
            {
                const float t = span * i / 100.0f;
                const float x = x0 + (plot.getRight() - x0) * i / 100.0f;
                const float db = juce::jmin (60.0f, 60.0f * t / t60);
                pth.lineTo (x, plot.getY() + plot.getHeight() * db / 60.0f);
            }
            if (closed) { pth.lineTo (plot.getRight(), plot.getBottom()); pth.closeSubPath(); }
            return pth;
        };
        const bool on = pon (apvts, I::rvOn);
        g.setColour ((on ? col::accent : col::dim).withAlpha (0.14f)); g.fillPath (curve (decay, true));
        g.setColour (on ? col::accent : col::dim); g.strokePath (curve (decay, false), juce::PathStrokeType (2.0f));
        g.setColour (on ? col::blue : col::dim); g.strokePath (curve (decay * (1.0f - 0.9f * damp), false), juce::PathStrokeType (2.0f));

        for (auto [x, w, t] : { std::tuple { 24, 520, juce::String::fromUTF8 ("ESPAÇO") }, { 560, 300, juce::String ("TOM DA CAUDA") }, { 876, 300, juce::String ("MIXAGEM") } })
        {
            drawPanel (g, { (float) x, 356, (float) w, 236 });
            g.setColour (col::muted); g.setFont (Fonts::label (14.0f, true, 0.12f));
            g.drawText (t, x + 18, 370, 200, 18, juce::Justification::centredLeft);
        }
    }

private:
    std::unique_ptr<Segmented> types;
    OnButton rvOn;
    KnobList space, tone, mix;
};

// =============================================================================================
// EQUALIZADOR: curva com bandas arrastáveis + 6 faixas de controle
// =============================================================================================
class EqPage : public PageBase
{
public:
    explicit EqPage (GuitarAudioProcessor& p) : PageBase (p), eqOn (apvts, I::eqOn, "EQ")
    {
        addAndMakeVisible (eqOn);
        addAndMakeVisible (reset);
        reset.onClick = [this] { for (int b = 1; b <= 6; ++b) setParam (apvts, ParamIDs::eq (b, "gain"), 0.0f); };
        for (int b = 1; b <= 6; ++b)
        {
            auto s = std::make_unique<Strip> (apvts, b);
            s->onSelect = [this, b] { selected = b; for (auto& st : strips) st->selected = st->band == selected; repaint(); for (auto& st : strips) st->repaint(); };
            addAndMakeVisible (*s);
            strips.push_back (std::move (s));
        }
        strips[3]->selected = true;
    }

    void refresh() override { repaint (24, 76, 1152, 262); }

    void resized() override
    {
        eqOn.setBounds (1176 - 150, 23, 150, 36);
        reset.setBounds (1176 - 150 - 8 - 130, 23, 130, 36);
        for (int i = 0; i < 6; ++i) strips[(size_t) i]->setBounds (24 + i * 194, 352, 184, 240);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        title (g, juce::String::fromUTF8 ("EQUALIZADOR · 6 BANDAS"));
        auto box = juce::Rectangle<float> (24, 76, 1152, 262);
        g.setColour (col::stage); g.fillRoundedRectangle (box, 14.0f);
        g.setColour (col::divider); g.drawRoundedRectangle (box.reduced (0.5f), 14.0f, 1.0f);
        plot = box.reduced (12.0f).withTrimmedLeft (30.0f).withTrimmedBottom (20.0f);

        g.setFont (Fonts::body (11.0f));
        for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            const float x = fx (f);
            g.setColour (juce::Colour (0xff22252A)); g.fillRect (x, plot.getY(), 1.0f, plot.getHeight());
            g.setColour (col::faint);
            g.drawText (f >= 1000.0f ? juce::String (f / 1000.0f, 0) + "k" : juce::String ((int) f), (int) x + 4, (int) plot.getBottom() + 4, 40, 14, juce::Justification::left);
        }
        for (float db : { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f })
        {
            const float y = dy (db);
            g.setColour (db == 0.0f ? juce::Colour (0xff3A3E45) : juce::Colour (0xff22252A)); g.fillRect (plot.getX(), y, plot.getWidth(), 1.0f);
            g.setColour (col::faint); g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), (int) box.getX() + 8, (int) y - 7, 28, 14, juce::Justification::left);
        }

        // Curva real: soma das respostas das bandas ligadas (mesmos filtros do processamento)
        const bool on = pon (apvts, I::eqOn);
        juce::Path pth;
        for (int i = 0; i <= 240; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, i / 240.0f);
            float db = 0.0f;
            for (int b = 1; b <= 6; ++b) db += bandDb (b, f);
            const float x = fx (f), y = dy (juce::jlimit (-14.0f, 14.0f, db));
            if (i == 0) pth.startNewSubPath (x, y); else pth.lineTo (x, y);
        }
        auto fill = pth; fill.lineTo (plot.getRight(), dy (0)); fill.lineTo (plot.getX(), dy (0)); fill.closeSubPath();
        g.setColour ((on ? col::accent : col::dim).withAlpha (0.12f)); g.fillPath (fill);
        g.setColour (on ? col::accent : col::dim); g.strokePath (pth, juce::PathStrokeType (2.5f));

        for (int b = 1; b <= 6; ++b)
        {
            const auto c = nodePos (b);
            const bool bOn = pon (apvts, ParamIDs::eq (b, "on").toRawUTF8()), sel = b == selected;
            g.setColour (sel ? col::accent : (bOn ? col::line : col::panel)); g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (c));
            g.setColour (bOn ? col::accent : juce::Colour (0xff4A4F57)); g.drawEllipse (juce::Rectangle<float> (22, 22).withCentre (c), 2.0f);
            g.setColour (sel ? col::ink : (bOn ? col::text : col::dim)); g.setFont (Fonts::body (11.0f, Fonts::Bold));
            g.drawText (juce::String (b), juce::Rectangle<float> (22, 22).withCentre (c), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragBand = -1;
        for (int b = 6; b >= 1; --b)
            if (e.position.getDistanceFrom (nodePos (b)) < 16.0f) { dragBand = b; break; }
        if (dragBand < 0) return;
        strips[(size_t) dragBand - 1]->onSelect();
        for (auto f : { "freq", "gain", "q" }) apvts.getParameter (ParamIDs::eq (dragBand, f))->beginChangeGesture();
        if (! pon (apvts, ParamIDs::eq (dragBand, "on").toRawUTF8())) setParam (apvts, ParamIDs::eq (dragBand, "on"), 1.0f);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragBand < 0) return;
        const float f = 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (e.position.x - plot.getX()) / plot.getWidth()));
        auto* pf = apvts.getParameter (ParamIDs::eq (dragBand, "freq"));
        pf->setValueNotifyingHost (pf->convertTo0to1 (f));
        const int type = juce::roundToInt (pv (apvts, ParamIDs::eq (dragBand, "type").toRawUTF8()));
        if (type <= 2)   // bell/shelf: altura = ganho
        {
            const float db = juce::jlimit (-24.0f, 24.0f, 12.0f - 24.0f * (e.position.y - plot.getY()) / plot.getHeight());
            auto* pg = apvts.getParameter (ParamIDs::eq (dragBand, "gain"));
            pg->setValueNotifyingHost (pg->convertTo0to1 (db));
        }
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragBand > 0) for (auto f : { "freq", "gain", "q" }) apvts.getParameter (ParamIDs::eq (dragBand, f))->endChangeGesture();
        dragBand = -1;
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        for (int b = 1; b <= 6; ++b)
            if (e.position.getDistanceFrom (nodePos (b)) < 16.0f)
            {
                auto* q = apvts.getParameter (ParamIDs::eq (b, "q"));
                q->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, q->getValue() + w.deltaY * 0.1f));
                return;
            }
    }

private:
    float fx (float f) const { return plot.getX() + plot.getWidth() * std::log10 (f / 20.0f) / 3.0f; }
    float dy (float db) const { return plot.getY() + plot.getHeight() * (12.0f - db) / 24.0f; }

    float bandDb (int b, float f) const
    {
        auto& s = const_cast<APVTS&> (apvts);
        if (! pon (s, ParamIDs::eq (b, "on").toRawUTF8())) return 0.0f;
        const int type = juce::roundToInt (pv (s, ParamIDs::eq (b, "type").toRawUTF8()));
        const float fc = pv (s, ParamIDs::eq (b, "freq").toRawUTF8()), g = pv (s, ParamIDs::eq (b, "gain").toRawUTF8()), q = pv (s, ParamIDs::eq (b, "q").toRawUTF8());
        const int slope = juce::roundToInt (pv (s, ParamIDs::eq (b, "slope").toRawUTF8())) + 1;
        const double w = f / fc, A = std::pow (10.0, g / 40.0);
        auto mag = [w] (double n2, double n1, double n0, double d2, double d1, double d0)
        { return std::hypot (n0 - n2 * w * w, n1 * w) / std::hypot (d0 - d2 * w * w, d1 * w); };
        switch (type)
        {
            case 0: return (float) (20.0 * std::log10 (mag (1, A / q, 1, 1, 1 / (A * q), 1)));
            case 1: { const double qq = juce::jmin (2.0f, q); return (float) (20.0 * std::log10 (A * mag (1, std::sqrt (A) / qq, A, A, std::sqrt (A) / qq, 1))); }
            case 2: { const double qq = juce::jmin (2.0f, q); return (float) (20.0 * std::log10 (A * mag (A, std::sqrt (A) / qq, 1, 1, std::sqrt (A) / qq, A))); }
            case 3: return (float) (-10.0 * std::log10 (1.0 + std::pow (1.0 / w, 4.0 * slope)));
            case 4: return (float) (-10.0 * std::log10 (1.0 + std::pow (w, 4.0 * slope)));
            default: return (float) (20.0 * std::log10 (juce::jmax (1e-4, mag (1, 0, 1, 1, 1 / q, 1))));
        }
    }

    juce::Point<float> nodePos (int b) const
    {
        auto& s = const_cast<APVTS&> (apvts);
        const int type = juce::roundToInt (pv (s, ParamIDs::eq (b, "type").toRawUTF8()));
        const float f = pv (s, ParamIDs::eq (b, "freq").toRawUTF8());
        return { fx (f), dy (type <= 2 ? juce::jlimit (-12.0f, 12.0f, pv (s, ParamIDs::eq (b, "gain").toRawUTF8())) : 0.0f) };
    }

    // Faixa de controle de uma banda
    class Strip : public juce::Component
    {
    public:
        Strip (APVTS& s, int b) : band (b), apvts (s), onSw (s, ParamIDs::eq (b, "on"), "Banda " + juce::String (b) + " ligada", true),
            freq (s, ParamIDs::eq (b, "freq"), "Freq", 44), gain (s, ParamIDs::eq (b, "gain"), "Gain", 44), q (s, ParamIDs::eq (b, "q"), "Q", 44)
        {
            addAndMakeVisible (onSw);
            type.addItemList (ParamChoices::eqType, 1);
            slope.addItemList (ParamChoices::eqSlope, 1);
            for (auto* c : { &type, &slope }) addAndMakeVisible (*c);
            type.setTitle ("Tipo da banda " + juce::String (b));
            slope.setTitle (juce::String::fromUTF8 ("Inclinação da banda ") + juce::String (b));
            typeAtt = std::make_unique<APVTS::ComboBoxAttachment> (s, ParamIDs::eq (b, "type"), type);
            slopeAtt = std::make_unique<APVTS::ComboBoxAttachment> (s, ParamIDs::eq (b, "slope"), slope);
            for (auto* k : { &freq, &gain, &q }) addAndMakeVisible (*k);
            q.formatter = [] (float v) { return juce::String (v, 2); };
            type.onChange = [this] { updateVisibility(); };
            updateVisibility();
        }
        int band; bool selected = false;
        std::function<void()> onSelect;
        void updateVisibility()
        {
            const bool pass = type.getSelectedItemIndex() == 3 || type.getSelectedItemIndex() == 4;
            gain.setVisible (! pass); slope.setVisible (pass);
            resized();
        }
        void resized() override
        {
            onSw.setBounds (getWidth() - 46, 8, 36, 24);
            type.setBounds (12, 52, getWidth() - 24, 28);
            freq.setBounds (12, 92, 76, freq.preferredHeight());
            gain.setBounds (getWidth() - 88, 92, 76, gain.preferredHeight());
            q.setBounds (gain.isVisible() ? 54 : getWidth() - 88, 92 + (gain.isVisible() ? 0 : 0), 76, q.preferredHeight());
            if (gain.isVisible()) { freq.setBounds (4, 92, 60, freq.preferredHeight()); q.setBounds (62, 92, 60, q.preferredHeight()); gain.setBounds (120, 92, 60, gain.preferredHeight()); }
            else { freq.setBounds (12, 92, 76, freq.preferredHeight()); q.setBounds (96, 92, 76, q.preferredHeight()); }
            slope.setBounds (12, getHeight() - 40, getWidth() - 24, 28);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            const bool on = pon (apvts, ParamIDs::eq (band, "on").toRawUTF8());
            g.setColour (col::panel); g.fillRoundedRectangle (r, 12.0f);
            g.setColour (selected ? col::accent : col::line); g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
            g.setColour (on ? col::text : col::dim); g.setFont (Fonts::label (15.0f, true, 0.08f));
            g.drawText ("BANDA " + juce::String (band), 12, 10, 120, 20, juce::Justification::centredLeft);
            g.setColour (col::muted); g.setFont (Fonts::body (11.0f));
            g.drawText ("Tipo", 12, 36, 100, 14, juce::Justification::centredLeft);
        }
        void mouseDown (const juce::MouseEvent&) override { if (onSelect) onSelect(); }
    private:
        APVTS& apvts;
        Switch onSw;
        juce::ComboBox type, slope;
        std::unique_ptr<APVTS::ComboBoxAttachment> typeAtt, slopeAtt;
    public:
        Knob freq, gain, q;
    };

    OnButton eqOn;
    FlatButton reset { "ZERAR GANHOS", false };
    std::vector<std::unique_ptr<Strip>> strips;
    juce::Rectangle<float> plot { 66, 88, 1098, 218 };
    int selected = 4, dragBand = -1;
};
}
