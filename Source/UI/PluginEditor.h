#pragma once
#include "PagesFx.h"
#include "../DSP/PitchDetector.h"

namespace ui
{
// Afinador: cobre a área das telas; lê a entrada pela fila do processador e detecta a nota.
class TunerOverlay : public juce::Component
{
public:
    explicit TunerOverlay (GuitarAudioProcessor& p) : proc (p) { addAndMakeVisible (close); close.onClick = [this] { if (onClose) onClose(); }; }
    std::function<void()> onClose;

    void start (double sr) { detector.prepare (sr); window.assign ((size_t) detector.getWindowSize(), 0.0f); fill = 0; }

    void update()
    {
        std::array<float, 4096> tmp;
        int n;
        while ((n = proc.readTunerSamples (tmp.data(), (int) tmp.size())) > 0)
        {
            // janela deslizante com as amostras mais recentes
            const int w = (int) window.size();
            if (n >= w) std::copy (tmp.begin() + (n - w), tmp.begin() + n, window.begin());
            else { std::move (window.begin() + n, window.end(), window.begin()); std::copy_n (tmp.begin(), n, window.end() - n); }
            fill = juce::jmin (w, fill + n);
        }
        if (fill >= (int) window.size())
        {
            const auto r = detector.detect (window.data());
            if (r.valid && r.clarity > 0.85)
            {
                std::string name; int oct; double cents;
                gdsp::PitchDetector::toNote (r.frequency, name, oct, cents);
                const bool sameNote = note == juce::String (name) && octave == oct;
                note = name; octave = oct; freq = r.frequency;
                smoothCents = sameNote ? 0.7 * smoothCents + 0.3 * cents : cents;
                silentFrames = 0;
            }
            else if (++silentFrames > 20) note.clear();
        }
        repaint();
    }

    void resized() override { close.setBounds (getWidth() - 150, 20, 126, 36); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg.withAlpha (0.96f));
        g.setColour (col::text); g.setFont (Fonts::label (27.0f, true, 0.08f));
        g.drawText ("AFINADOR", 24, 16, 400, 32, juce::Justification::centredLeft);
        g.setColour (col::muted); g.setFont (Fonts::body (13.0f));
        g.drawText (proc.tunerMutesOutput.load() ? juce::String::fromUTF8 ("A saída fica em silêncio enquanto o afinador está aberto · Lá = 440 Hz")
                                                  : juce::String::fromUTF8 ("Lá = 440 Hz"), 24, 46, 700, 18, juce::Justification::centredLeft);
        const auto c = getLocalBounds().toFloat().getCentre().translated (0, 20);
        const bool has = note.isNotEmpty();
        const bool inTune = has && std::abs (smoothCents) < 3.0;

        // Escala de -50 a +50 cents
        const float w = 760.0f;
        for (int k = -50; k <= 50; k += 5)
        {
            const float x = c.x + w * k / 100.0f;
            const float h = k == 0 ? 50.0f : (k % 10 == 0 ? 30.0f : 16.0f);
            g.setColour (k == 0 ? col::accent : col::line2);
            g.fillRect (x - 1.0f, c.y + 70.0f - h, 2.0f, h);
            if (k % 10 == 0 && k != 0) { g.setColour (col::faint); g.setFont (Fonts::body (11.0f)); g.drawText (juce::String (k), (int) x - 20, (int) c.y + 76, 40, 14, juce::Justification::centred); }
        }
        if (has)
        {
            const float x = c.x + w * (float) juce::jlimit (-50.0, 50.0, smoothCents) / 100.0f;
            g.setColour (inTune ? col::accent : col::text);
            g.fillRoundedRectangle (x - 3.0f, c.y + 6.0f, 6.0f, 70.0f, 3.0f);
        }
        g.setColour (has ? (inTune ? col::accent : col::text) : col::dim);
        g.setFont (Fonts::label (150.0f, true, 0.0f));
        g.drawText (has ? note : "-", juce::Rectangle<float> (300, 160).withCentre (c.translated (0, -110)), juce::Justification::centred);
        if (has)
        {
            g.setFont (Fonts::body (16.0f, Fonts::SemiBold)); g.setColour (col::muted);
            g.drawText (juce::String (octave), juce::Rectangle<float> (40, 30).withPosition (c.x + 70, c.y - 140), juce::Justification::centredLeft);
            g.setFont (Fonts::body (15.0f));
            g.drawText (juce::String (freq, 1) + juce::String::fromUTF8 (" Hz · ") + (smoothCents >= 0 ? "+" : "") + juce::String (smoothCents, 1) + " cents",
                        juce::Rectangle<float> (400, 24).withCentre (c.translated (0, 120)), juce::Justification::centred);
        }
        else
        {
            g.setFont (Fonts::body (15.0f)); g.setColour (col::muted);
            g.drawText ("Toque uma corda solta", juce::Rectangle<float> (400, 24).withCentre (c.translated (0, 120)), juce::Justification::centred);
        }
    }

private:
    GuitarAudioProcessor& proc;
    gdsp::PitchDetector detector;
    std::vector<float> window;
    int fill = 0, silentFrames = 0, octave = 0;
    juce::String note;
    double freq = 0.0, smoothCents = 0.0;
    FlatButton close { "FECHAR" };
};

// Conteúdo da janela (1200 x 800 em escala 100%)
class EditorContent : public juce::Component, private juce::Timer
{
public:
    explicit EditorContent (GuitarAudioProcessor& p) : proc (p), header (p), tuner (p)
    {
        addAndMakeVisible (header);
        pages.push_back (std::make_unique<RigPage> (p));
        pages.push_back (std::make_unique<PedalsPage> (p));
        pages.push_back (std::make_unique<AmpPage> (p));
        pages.push_back (std::make_unique<CabPage> (p));
        pages.push_back (std::make_unique<EffectsPage> (p));
        pages.push_back (std::make_unique<ReverbPage> (p));
        pages.push_back (std::make_unique<EqPage> (p));
        for (auto& pg : pages) { addChildComponent (*pg); pg->onNavigate = [this] (Page x) { showPage (x); }; }
        addChildComponent (tuner);
        header.onNavigate = [this] (Page x) { showPage (x); };
        header.onTuner = [this] (bool on) { setTuner (on); };
        tuner.onClose = [this] { setTuner (false); header.setTunerShown (false); };
        p.presets.onChange = [this] { header.refresh(); };
        showPage (Page::Rig);
        setSize (1200, 800);
        startTimerHz (15);
    }
    ~EditorContent() override { proc.tunerActive.store (false); proc.presets.onChange = nullptr; }

    std::function<void (juce::Component&)> onSettings;
    void setSettingsCallback (std::function<void (juce::Component&)> f) { header.onSettings = std::move (f); }

    void showPage (Page p)
    {
        current = p;
        for (size_t i = 0; i < pages.size(); ++i) pages[i]->setVisible ((int) i == (int) p);
        header.setActive (p);
        pages[(size_t) p]->refresh();
    }
    Page getPage() const { return current; }

    void setTuner (bool on)
    {
        if (on) tuner.start (proc.currentSampleRate.load());
        proc.tunerActive.store (on);
        tuner.setVisible (on);
        if (on) tuner.toFront (false);
    }

    void resized() override
    {
        header.setBounds (0, 0, 1200, 144);
        for (auto& pg : pages) pg->setBounds (0, 144, 1200, 624);
        tuner.setBounds (0, 144, 1200, 624);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        g.setColour (col::bar); g.fillRect (0, 768, 1200, 32);
        g.setColour (col::divider); g.fillRect (0, 768, 1200, 1);
        g.setColour (col::faint); g.setFont (Fonts::body (11.0f));
        const double sr = proc.currentSampleRate.load();
        const int lat = proc.getLatencySamples();
        const auto layout = proc.getTotalNumInputChannels() == 1 ? juce::String::fromUTF8 ("Entrada mono → saída ") : juce::String::fromUTF8 ("Entrada estéreo → saída ");
        const juce::String items[] = {
            juce::String (sr / 1000.0, sr == 44100.0 ? 1 : 0) + juce::String::fromUTF8 (" kHz · buffer ") + juce::String (proc.currentBlockSize.load()),
            juce::String::fromUTF8 ("Latência ") + juce::String (lat * 1000.0 / juce::jmax (1.0, sr), 2).replace (".", ",") + " ms",
            "CPU " + juce::String (juce::roundToInt (proc.cpuLoad.load() * 100.0f)) + "%",
            proc.presets.getActiveSlot() == 0 ? juce::String (juce::String::fromUTF8 ("Memória A")) : juce::String (juce::String::fromUTF8 ("Memória B")) };
        int x = 24;
        for (auto& t : items) { g.drawText (t, x, 768, 220, 32, juce::Justification::centredLeft); x += juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), t) + 28; }
        g.drawText (layout + (proc.getTotalNumOutputChannels() == 1 ? "mono" : juce::String::fromUTF8 ("estéreo")), 700, 768, 476, 32, juce::Justification::centredRight);
    }

private:
    void timerCallback() override
    {
        header.refresh();
        pages[(size_t) current]->refresh();
        if (tuner.isVisible()) tuner.update();
        repaint (0, 768, 1200, 32);
    }

    GuitarAudioProcessor& proc;
    Header header;
    std::vector<std::unique_ptr<PageBase>> pages;
    TunerOverlay tuner;
    Page current = Page::Rig;
};
}

// Janela do plugin: conteúdo fixo de 1200x800, escalado pelo tamanho escolhido (75% a 150%).
class GuitarEditor : public juce::AudioProcessorEditor
{
public:
    explicit GuitarEditor (GuitarAudioProcessor&);
    ~GuitarEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (ui::col::bg); }
    ui::EditorContent& getContent() { return content; }
    void setUiScale (float s);

private:
    void showSettings (juce::Component& anchor);
    GuitarAudioProcessor& proc;
    ui::LookAndFeel lnf;
    ui::EditorContent content;
    float scale = 1.0f;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::TooltipWindow> tooltips;
};
