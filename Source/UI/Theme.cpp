#include "Theme.h"
#include "BinaryData.h"

namespace ui
{
namespace
{
    juce::Typeface::Ptr tf (const void* data, size_t size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular  = tf (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
        juce::Typeface::Ptr semibold = tf (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
        juce::Typeface::Ptr bold     = tf (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize);
        juce::Typeface::Ptr condSemi = tf (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
        juce::Typeface::Ptr condBold = tf (BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }
}

juce::Font Fonts::body (float h, Weight w)
{
    auto& f = faces();
    auto face = w == Bold ? f.bold : (w == SemiBold ? f.semibold : f.regular);
    return juce::Font (juce::FontOptions (face).withHeight (h));
}

juce::Font Fonts::label (float h, bool bold, float tracking)
{
    auto& f = faces();
    return juce::Font (juce::FontOptions (bold ? f.condBold : f.condSemi).withHeight (h).withKerningFactor (tracking));
}

LookAndFeel::LookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, col::raised);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accentBg);
    setColour (juce::PopupMenu::highlightedTextColourId, col::accentTx);
    setColour (juce::PopupMenu::headerTextColourId, col::muted);
    setColour (juce::ComboBox::textColourId, col::text);
    setColour (juce::ComboBox::backgroundColourId, col::raised);
    setColour (juce::ComboBox::outlineColourId, col::line2);
    setColour (juce::ComboBox::arrowColourId, col::soft);
    setColour (juce::TextEditor::backgroundColourId, col::field);
    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::outlineColourId, col::line2);
    setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
    setColour (juce::AlertWindow::backgroundColourId, col::panel);
    setColour (juce::AlertWindow::textColourId, col::text);
    setColour (juce::AlertWindow::outlineColourId, col::line2);
    setColour (juce::TextButton::buttonColourId, col::raised);
    setColour (juce::TextButton::textColourOffId, col::text);
    setColour (juce::TooltipWindow::backgroundColourId, col::raised);
    setColour (juce::TooltipWindow::textColourId, col::text);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return faces().regular;
    return juce::LookAndFeel_V4::getTypefaceForFont (f);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const bool light = (bool) s.getProperties().getWithDefault (lightProp, false);
    const auto accent = juce::Colour ((juce::uint32) (juce::int64) s.getProperties().getWithDefault (accentProp, (juce::int64) col::accent.getARGB()));
    const float size = (float) juce::jmin (w, h);
    const auto b = juce::Rectangle<float> (size, size).withCentre ({ x + w * 0.5f, y + h * 0.5f });
    const float u = size / 100.0f;
    const auto c = b.getCentre();

    g.setColour (juce::Colour (0xff24272D));
    g.fillEllipse (b.withSizeKeepingCentre (78 * u, 78 * u));
    g.setColour (juce::Colour (0xff3B3F47));
    g.drawEllipse (b.withSizeKeepingCentre (76 * u, 76 * u), 2 * u);
    g.setColour (light ? juce::Colour (0xff2B2E34) : juce::Colour (0xff1A1C20));
    g.fillEllipse (b.withSizeKeepingCentre (62 * u, 62 * u));
    g.setColour (juce::Colour (0xff0B0C0E));
    g.drawEllipse (b.withSizeKeepingCentre (62 * u, 62 * u), 1.5f * u);

    const float r = 46 * u;
    juce::Path track;
    track.addCentredArc (c.x, c.y, r, r, 0.0f, start, end, true);
    g.setColour (light ? juce::Colours::black.withAlpha (0.28f) : juce::Colour (0xff34383F));
    g.strokePath (track, juce::PathStrokeType (5 * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float ang = start + pos * (end - start);
    if (pos > 0.002f)
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, r, r, 0.0f, start, ang, true);
        g.setColour (accent);
        g.strokePath (arc, juce::PathStrokeType (5 * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    const auto p1 = c.getPointOnCircumference (12 * u, ang), p2 = c.getPointOnCircumference (27 * u, ang);
    g.setColour (juce::Colour (0xffF2F3F5));
    g.drawLine ({ p1, p2 }, 4.5f * u);
    g.fillEllipse (juce::Rectangle<float> (4.5f * u, 4.5f * u).withCentre (p1));
    g.fillEllipse (juce::Rectangle<float> (4.5f * u, 4.5f * u).withCentre (p2));
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&)
{
    const float cy = y + h * 0.5f;
    g.setColour (col::line2);
    g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
    g.setColour (col::accent);
    g.fillRoundedRectangle ((float) x, cy - 2.0f, pos - x, 4.0f, 2.0f);
    g.setColour (col::accent);
    g.fillEllipse (pos - 8.0f, cy - 8.0f, 16.0f, 16.0f);
    g.setColour (col::ink);
    g.fillEllipse (pos - 3.0f, cy - 3.0f, 6.0f, 6.0f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    juce::Path arrow;
    const float ax = w - 14.0f, ay = h * 0.5f;
    arrow.startNewSubPath (ax - 4, ay - 2); arrow.lineTo (ax, ay + 2); arrow.lineTo (ax + 4, ay - 2);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId));
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 0, box.getWidth() - 26, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::raised);
    g.setColour (col::line2);
    g.drawRect (0, 0, w, h);
}

juce::String formatValue (const juce::RangedAudioParameter& p, float v)
{
    const auto unit = p.getLabel();
    if (unit == "dB") return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB";
    if (unit == "Hz") return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
    if (unit == "ms") return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms";
    if (unit == "s")  return juce::String (v, v < 10.0f ? 1 : 0) + " s";
    if (unit == "%")  return juce::String (juce::roundToInt (v)) + "%";
    if (unit == "cm") return juce::String (v, v < 10.0f ? 1 : 0) + " cm";
    if (dynamic_cast<const juce::AudioParameterFloat*> (&p) != nullptr) return juce::String (v, 1);
    return p.getCurrentValueAsText();
}
}
