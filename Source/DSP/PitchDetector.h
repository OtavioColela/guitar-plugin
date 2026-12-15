#pragma once
#include <vector>
#include <cmath>
#include <string>

namespace gdsp
{
// Detector de afinação pelo algoritmo YIN (de Cheveigné & Kawahara), com interpolação
// parabólica do mínimo: precisão de fração de cent em notas sustentadas de guitarra.
// Roda fora da thread de áudio (na interface), sobre amostras copiadas da entrada.
class PitchDetector
{
public:
    struct Result { bool valid = false; double frequency = 0.0, clarity = 0.0; };

    void prepare (double sampleRate, int windowSize = 4096)
    {
        sr = sampleRate;
        // A janela precisa de ~2 períodos da nota mais grave (Lá de 27,5 Hz em afinações muito baixas
        // fica de fora; o mínimo aqui é ~38 Hz, abaixo do Mi de um baixo/guitarra em Drop C).
        int w = 1;
        while (w < (int) (windowSize * sampleRate / 48000.0)) w <<= 1;
        window = w;
        diff.assign ((size_t) window / 2, 0.0f);
    }

    int getWindowSize() const { return window; }

    Result detect (const float* x)
    {
        const int half = window / 2;
        const int tauMin = juce_max (2, (int) (sr / 1400.0)), tauMax = juce_min (half - 2, (int) (sr / 38.0));

        double energy = 0.0;
        for (int i = 0; i < window; ++i) energy += (double) x[i] * x[i];
        if (energy / window < 1e-8) return {};   // silêncio (~ -80 dBFS)

        // Função diferença e diferença normalizada cumulativa
        auto& d = diff;
        d[0] = 1.0f;
        double running = 0.0;
        for (int tau = 1; tau < half; ++tau)
        {
            double s = 0.0;
            for (int i = 0; i < half; ++i) { const double v = (double) x[i] - x[i + tau]; s += v * v; }
            running += s;
            d[(size_t) tau] = running > 0.0 ? (float) (s * tau / running) : 1.0f;
        }

        int best = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (d[(size_t) tau] < 0.15f)
            {
                while (tau + 1 <= tauMax && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0) return {};

        // Interpolação parabólica em volta do mínimo
        const double y0 = d[(size_t) best - 1], y1 = d[(size_t) best], y2 = d[(size_t) best + 1];
        const double den = y0 - 2.0 * y1 + y2;
        const double shift = std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0;
        Result r;
        r.valid = true;
        r.frequency = sr / (best + shift);
        r.clarity = 1.0 - y1;
        return r;
    }

    // Nota mais próxima (Lá 440) e desvio em cents.
    static void toNote (double freq, std::string& name, int& octave, double& cents)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
        const int n = (int) std::lround (midi);
        cents = (midi - n) * 100.0;
        name = names[((n % 12) + 12) % 12];
        octave = n / 12 - 1;
    }

private:
    template <typename T> static T juce_max (T a, T b) { return a > b ? a : b; }
    template <typename T> static T juce_min (T a, T b) { return a < b ? a : b; }
    double sr = 48000.0;
    int window = 4096;
    std::vector<float> diff;
};
}
