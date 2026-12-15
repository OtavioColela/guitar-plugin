#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace ui
{
using APVTS = juce::AudioProcessorValueTreeState;

// ---------------------------------------------------------------------------------------------
// Knob: potenciômetro rotativo ligado a um parâmetro, com rótulo e valor embaixo.
// Arrastar (vertical/horizontal), roda do mouse, duplo clique volta ao padrão, Alt/Ctrl = ajuste fino.
// ---------------------------------------------------------------------------------------------
class Knob : public juce::Component
{
public:
    Knob (APVTS& s, const juce::String& paramId, const juce::String& labelText, int knobSize = 64, bool lightFace = false,
          juce::Colour accent = col::accent)
        : param (*s.getParameter (paramId)), label (labelText.toUpperCase()), size (knobSize), light (lightFace)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        slider.setMouseDragSensitivity (220);
        slider.setVelocityBasedMode (false);
        slider.getProperties().set (LookAndFeel::lightProp, light);
        slider.getProperties().set (LookAndFeel::accentProp, (juce::int64) accent.getARGB());
        slider.setPopupMenuEnabled (false);
        slider.setTitle (labelText);
        addAndMakeVisible (slider);
        attachment = std::make_unique<APVTS::SliderAttachment> (s, paramId, slider);
        slider.setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
        slider.onValueChange = [this] { repaint(); };
        setTitle (labelText);
    }

    int preferredWidth() const { return juce::jmax (size + 16, 72); }
    int preferredHeight() const { return size + 36; }
    void setLabel (const juce::String& t) { label = t.toUpperCase(); repaint(); }
    std::function<juce::String (float)> formatter;   // texto do valor sob medida (opcional)
    juce::Slider slider;

    void resized() override { slider.setBounds (getLocalBounds().withHeight (size).withSizeKeepingCentre (size, size).withY (0)); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().withTrimmedTop (size + 4);
        g.setColour (light ? col::ink : juce::Colour (0xffE6E8EB));
        g.setFont (Fonts::label (13.0f, false, 0.03f));
        g.drawText (label, r.removeFromTop (15), juce::Justification::centred, false);
        g.setColour (light ? juce::Colour (0xff2C2F35) : col::muted);
        g.setFont (Fonts::body (11.0f));
        const float v = (float) slider.getValue();
        g.drawText (formatter ? formatter (v) : formatValue (param, v), r.removeFromTop (14), juce::Justification::centred, false);
    }

private:
    juce::RangedAudioParameter& param;
    juce::String label;
    int size;
    bool light;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// ---------------------------------------------------------------------------------------------
// Switch liga/desliga (pílula) ligado a um parâmetro booleano.
// ---------------------------------------------------------------------------------------------
class Switch : public juce::ToggleButton
{
public:
    Switch (APVTS& s, const juce::String& paramId, const juce::String& name, bool small = false)
        : compact (small)
    {
        setTitle (name);
        setTooltip (name);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
    }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (compact ? 30.0f : 44.0f, compact ? 18.0f : 24.0f);
        const bool on = getToggleState();
        g.setColour (on ? col::accent : col::line2.brighter (over ? 0.15f : 0.0f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        const float d = r.getHeight() - 6.0f;
        g.setColour (on ? col::ink : col::dim);
        g.fillEllipse (on ? r.getRight() - 3.0f - d : r.getX() + 3.0f, r.getY() + 3.0f, d, d);
    }
private:
    bool compact;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// ---------------------------------------------------------------------------------------------
// Seletor segmentado (escolha única) ligado a um parâmetro de escolha ou booleano.
// Estilos: barra horizontal (abas), coluna com LED (painel de amp), claro (faces douradas/prateadas).
// ---------------------------------------------------------------------------------------------
class Segmented : public juce::Component
{
public:
    enum class Style { Tabs, Column, LightColumn, Pills, Cards };

    Segmented (APVTS& s, const juce::String& paramId, juce::StringArray labels, Style st = Style::Tabs, juce::StringArray subtitles = {})
        : items (std::move (labels)), subs (std::move (subtitles)), style (st)
    {
        auto* p = s.getParameter (paramId);
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { selected = juce::roundToInt (v); repaint(); });
        attachment->sendInitialUpdate();
        setTitle (p->getName (64));
        setWantsKeyboardFocus (true);
    }

    int getSelected() const { return selected; }

    void paint (juce::Graphics& g) override
    {
        const int n = items.size();
        if (style == Style::Tabs)
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (col::panel); g.fillRoundedRectangle (r, 10.0f);
            g.setColour (col::line2); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
        }
        for (int i = 0; i < n; ++i)
        {
            const auto b = itemBounds (i).toFloat();
            const bool on = i == selected, over = i == hover;
            g.setFont (Fonts::body (style == Style::Cards ? 13.0f : 12.5f, Fonts::SemiBold));
            switch (style)
            {
                case Style::Tabs:
                    if (on) { g.setColour (col::accent); g.fillRoundedRectangle (b, 7.0f); }
                    else if (over) { g.setColour (col::raised); g.fillRoundedRectangle (b, 7.0f); }
                    g.setColour (on ? col::ink : col::soft);
                    g.drawText (items[i], b, juce::Justification::centred);
                    break;
                case Style::Pills:
                    g.setColour (on ? col::accentBg : col::raised); g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
                    g.setColour (on ? col::accent : col::line2); g.drawRoundedRectangle (b.reduced (0.5f), b.getHeight() * 0.5f, 1.0f);
                    g.setColour (on ? col::accentTx : col::soft);
                    g.drawText (items[i], b, juce::Justification::centred);
                    break;
                case Style::Column:
                case Style::Cards:
                {
                    g.setColour (on ? col::accentBg : (over ? col::raised : (style == Style::Cards ? col::panel : juce::Colour (0xff1D1F22))));
                    g.fillRoundedRectangle (b, style == Style::Cards ? 10.0f : 6.0f);
                    g.setColour (on ? col::accent : col::line2);
                    g.drawRoundedRectangle (b.reduced (0.5f), style == Style::Cards ? 10.0f : 6.0f, 1.0f);
                    auto t = b.reduced (10.0f, 0.0f);
                    if (style == Style::Column || subs.isEmpty())
                    {
                        if (style == Style::Column) { drawLed (g, { t.getX() + 4.0f, t.getCentreY() }, 4.0f, on); t.removeFromLeft (14.0f); }
                        g.setColour (on ? col::accentTx : col::soft);
                        if (style == Style::Column && subs.size() > i)
                        {
                            g.drawText (items[i], t.removeFromLeft (150.0f), juce::Justification::centredLeft);
                            g.setColour (col::muted); g.setFont (Fonts::body (12.0f));
                        }
                        g.drawText (style == Style::Column && subs.size() > i ? subs[i] : items[i], t,
                                    style == Style::Column ? juce::Justification::centredLeft : juce::Justification::centred);
                    }
                    else
                    {
                        t = t.reduced (0.0f, 8.0f);
                        g.setColour (col::text);
                        g.drawText (items[i], t.removeFromTop (18.0f), juce::Justification::topLeft);
                        g.setColour (col::muted); g.setFont (Fonts::body (11.0f));
                        g.drawFittedText (subs[i], t.toNearestInt(), juce::Justification::topLeft, 2);
                    }
                    break;
                }
                case Style::LightColumn:
                    g.setColour (on ? col::ink : juce::Colours::black.withAlpha (0.12f)); g.fillRoundedRectangle (b, 6.0f);
                    g.setColour (col::ink); g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
                    g.setColour (on ? col::accentTx : col::ink);
                    g.drawText (items[i], b, juce::Justification::centred);
                    break;
            }
        }
        if (hasKeyboardFocus (false)) { g.setColour (col::accent.withAlpha (0.6f)); g.drawRect (getLocalBounds(), 1); }
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = indexAt (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { const int i = indexAt (e.position); if (i >= 0) choose (i); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::leftKey || k == juce::KeyPress::upKey) { choose (juce::jmax (0, selected - 1)); return true; }
        if (k == juce::KeyPress::rightKey || k == juce::KeyPress::downKey) { choose (juce::jmin (items.size() - 1, selected + 1)); return true; }
        return false;
    }
    std::function<void (int)> onChoose;

private:
    bool vertical() const { return style == Style::Column || style == Style::LightColumn; }
    juce::Rectangle<int> itemBounds (int i) const
    {
        const int n = items.size();
        auto r = getLocalBounds();
        if (style == Style::Tabs) r = r.reduced (4);
        const int gap = style == Style::Tabs ? 4 : (style == Style::Pills || style == Style::Cards ? 8 : 6);
        if (vertical())
        {
            const int h = (r.getHeight() - gap * (n - 1)) / n;
            return r.withHeight (h).withY (r.getY() + i * (h + gap));
        }
        const int w = (r.getWidth() - gap * (n - 1)) / n;
        return r.withWidth (w).withX (r.getX() + i * (w + gap));
    }
    int indexAt (juce::Point<float> p) const { for (int i = 0; i < items.size(); ++i) if (itemBounds (i).toFloat().contains (p)) return i; return -1; }
    void choose (int i)
    {
        attachment->setValueAsCompleteGesture ((float) i);
        if (onChoose) onChoose (i);
    }

    juce::StringArray items, subs;
    Style style;
    int selected = 0, hover = -1;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// ---------------------------------------------------------------------------------------------
// Footswitch de pedal (metal) ligado ao On/Off do pedal.
// ---------------------------------------------------------------------------------------------
class Footswitch : public juce::Button
{
public:
    Footswitch (APVTS& s, const juce::String& paramId, const juce::String& name) : juce::Button (name)
    {
        setClickingTogglesState (true);
        setTitle (name);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre (70.0f, 70.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillEllipse (r.translated (0, 4));
        g.setColour (juce::Colour (0xff2A2C30)); g.fillEllipse (r);
        auto inner = r.reduced (5.0f);
        g.setColour (juce::Colour (0xff8D9299)); g.fillEllipse (inner);
        g.setColour (juce::Colour (0xffC6CAD0).brighter (over ? 0.08f : 0.0f)); g.fillEllipse (inner.withTrimmedBottom (down ? 3.0f : 6.0f));
    }
private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// ---------------------------------------------------------------------------------------------
// Botão de texto plano no estilo do cabeçalho.
// ---------------------------------------------------------------------------------------------
class FlatButton : public juce::Button
{
public:
    FlatButton (const juce::String& text, bool accentWhenOn = true) : juce::Button (text), accentOn (accentWhenOn) {}
    juce::Colour fill = col::field, border = col::line2, textColour = col::text;
    float fontSize = 12.0f;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const bool on = getToggleState() && accentOn;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (on ? col::accent : fill.brighter (over ? 0.08f : 0.0f).darker (down ? 0.1f : 0.0f));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (on ? col::accent : border);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setColour (on ? col::ink : textColour);
        g.setFont (Fonts::body (fontSize, Fonts::SemiBold).withExtraKerningFactor (0.04f));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }
private:
    bool accentOn;
};

// ---------------------------------------------------------------------------------------------
// Medidor vertical de nível (dBFS) com retenção de pico.
// ---------------------------------------------------------------------------------------------
struct Meter
{
    float levelDb = -100.0f, peakDb = -100.0f;
    int holdFrames = 0;
    void push (float linear)
    {
        const float db = juce::Decibels::gainToDecibels (linear, -100.0f);
        levelDb = db > levelDb ? db : juce::jmax (db, levelDb - 1.5f);   // queda de ~22 dB/s a 15 Hz
        if (db >= peakDb) { peakDb = db; holdFrames = 20; } else if (--holdFrames < 0) peakDb = juce::jmax (-100.0f, peakDb - 1.5f);
    }
    static float toPos (float db, float floorDb = -60.0f) { return juce::jlimit (0.0f, 1.0f, (db - floorDb) / -floorDb); }
    void draw (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c = col::accent, bool fromTop = false) const
    {
        g.setColour (juce::Colour (0xff24272D)); g.fillRoundedRectangle (r, 3.0f);
        const float h = r.getHeight() * toPos (levelDb);
        if (fromTop) { g.setColour (c); g.fillRoundedRectangle (r.withHeight (h), 3.0f); return; }
        g.setColour (levelDb > -1.0f ? col::red : c);
        g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() - h), 3.0f);
        if (peakDb > -59.0f)
        {
            const float y = r.getBottom() - r.getHeight() * toPos (peakDb);
            g.setColour (col::text.withAlpha (0.8f)); g.fillRect (r.getX(), y, r.getWidth(), 2.0f);
        }
    }
};

// Utilitário: lê um parâmetro (valor real) pela thread da interface
inline float pv (APVTS& s, const char* id) { return s.getRawParameterValue (id)->load(); }
inline bool  pon (APVTS& s, const char* id) { return pv (s, id) > 0.5f; }

// Seta o valor real de um parâmetro como um gesto completo (para cliques da interface)
inline void setParam (APVTS& s, const juce::String& id, float realValue)
{
    if (auto* p = s.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

// Grid de knobs em linha, distribuídos por igual na área
template <typename KnobPtrs>
inline void layoutRow (KnobPtrs& knobs, juce::Rectangle<int> area)
{
    const int n = (int) knobs.size();
    if (n == 0) return;
    const int w = area.getWidth() / n;
    for (int i = 0; i < n; ++i)
    {
        auto& k = *knobs[(size_t) i];
        k.setBounds (juce::Rectangle<int> (k.preferredWidth(), k.preferredHeight())
                         .withCentre ({ area.getX() + w * i + w / 2, area.getY() + k.preferredHeight() / 2 }));
    }
}
}
