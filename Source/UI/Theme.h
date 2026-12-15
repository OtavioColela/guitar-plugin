#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

// Cores, fontes e aparência (do design aprovado).
namespace ui
{
namespace col
{
    inline const juce::Colour bg       { 0xff0F1013 };
    inline const juce::Colour bar      { 0xff131417 };
    inline const juce::Colour stage    { 0xff141518 };
    inline const juce::Colour panel    { 0xff17191D };
    inline const juce::Colour raised   { 0xff1F2227 };
    inline const juce::Colour field    { 0xff1B1D21 };
    inline const juce::Colour line     { 0xff2A2D33 };
    inline const juce::Colour line2    { 0xff2E3238 };
    inline const juce::Colour divider  { 0xff23262C };
    inline const juce::Colour text     { 0xffECEEF1 };
    inline const juce::Colour soft     { 0xffC9CDD3 };
    inline const juce::Colour muted    { 0xffA3A9B2 };
    inline const juce::Colour dim      { 0xff8E959F };
    inline const juce::Colour faint    { 0xff9CA3AD };
    inline const juce::Colour accent   { 0xffF5A524 };
    inline const juce::Colour accentBg { 0xff2A2416 };
    inline const juce::Colour accentTx { 0xffF5D08A };
    inline const juce::Colour ledOff   { 0xff3A3E45 };
    inline const juce::Colour blue     { 0xff6EA8FE };
    inline const juce::Colour ink      { 0xff141517 };
    inline const juce::Colour red      { 0xffFF5A4E };
}

// Fontes embutidas (Inter para o texto, Barlow Condensed para títulos e rótulos).
struct Fonts
{
    enum Weight { Regular, SemiBold, Bold };
    static juce::Font body (float height, Weight w = Regular);
    static juce::Font label (float height, bool bold = true, float tracking = 0.08f);
};

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Fonts::body (12.5f, Fonts::SemiBold); }
    juce::Font getPopupMenuFont() override { return Fonts::body (14.0f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    // Knob claro (para faces de amp/pedal coloridas): propriedade "light" no Slider.
    static constexpr const char* lightProp = "light";
    static constexpr const char* accentProp = "accent";
};

// Painel padrão (fundo, borda e título opcional)
inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title = {}, juce::Colour fill = col::panel, juce::Colour border = col::line)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (border);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (col::text);
        g.setFont (Fonts::label (16.0f));
        g.drawText (title, r.reduced (16, 14).removeFromTop (20).toNearestInt(), juce::Justification::topLeft);
    }
}

inline void drawLed (juce::Graphics& g, juce::Point<float> c, float r, bool on, juce::Colour onColour = col::accent, juce::Colour offColour = col::ledOff)
{
    if (on)
    {
        g.setColour (onColour.withAlpha (0.35f));
        g.fillEllipse (c.x - r * 2.0f, c.y - r * 2.0f, r * 4.0f, r * 4.0f);
    }
    g.setColour (on ? onColour : offColour);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
}

// Formata o valor de um parâmetro como no design (0.0 dB, 380 ms, 2.2 kHz, 6.0...)
juce::String formatValue (const juce::RangedAudioParameter& p, float value);
}
