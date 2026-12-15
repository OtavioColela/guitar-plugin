#pragma once
#include "TestUtils.h"

// Ferramentas de medição usadas nos testes (espectro, THD, aliasing, bandas, RT60...).
namespace analysis
{
    // Espectro de magnitude (janela Blackman-Harris), n = potência de 2.
    inline std::vector<double> spectrum (const float* x, int n)
    {
        std::vector<std::complex<double>> a ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = 2.0 * juce::MathConstants<double>::pi * i / (n - 1);
            const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
            a[(size_t) i] = x[i] * w;
        }
        // FFT radix-2
        for (size_t i = 1, j = 0; i < (size_t) n; ++i)
        {
            size_t bit = (size_t) n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= (size_t) n; len <<= 1)
        {
            const double ang = -2.0 * juce::MathConstants<double>::pi / (double) len;
            const std::complex<double> wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < (size_t) n; i += len)
            {
                std::complex<double> w (1.0);
                for (size_t j = 0; j < len / 2; ++j)
                {
                    const auto u = a[i + j], v = a[i + j + len / 2] * w;
                    a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl;
                }
            }
        }
        std::vector<double> mag ((size_t) n / 2);
        for (int k = 0; k < n / 2; ++k) mag[(size_t) k] = std::abs (a[(size_t) k]);
        return mag;
    }

    // Frequência "no centro do bin" mais próxima de f (evita vazamento espectral nos testes).
    inline double binFreq (double f, double sr, int n) { return std::round (f * n / sr) * sr / n; }

    inline double power (const std::vector<double>& m, int k0, int k1)
    {
        double p = 0; for (int k = juce::jmax (0, k0); k <= juce::jmin ((int) m.size() - 1, k1); ++k) p += m[(size_t) k] * m[(size_t) k];
        return p;
    }

    // THD (razão de amplitude harmônicos/fundamental), em %.
    inline double thdPercent (const float* x, int n, double sr, double f0)
    {
        auto m = spectrum (x, n);
        const int k0 = (int) std::lround (f0 * n / sr);
        const double fund = power (m, k0 - 4, k0 + 4);
        double harm = 0;
        for (int h = 2; h <= 20; ++h) { const int k = k0 * h; if (k + 4 >= n / 2) break; harm += power (m, k - 4, k + 4); }
        return 100.0 * std::sqrt (harm / (fund + 1e-30));
    }

    // Nível do 2º harmônico relativo à fundamental (dB).
    inline double h2Db (const float* x, int n, double sr, double f0)
    {
        auto m = spectrum (x, n);
        const int k0 = (int) std::lround (f0 * n / sr);
        return 10.0 * std::log10 (power (m, 2 * k0 - 4, 2 * k0 + 4) / (power (m, k0 - 4, k0 + 4) + 1e-30) + 1e-30);
    }

    // Aliasing: energia fora dos harmônicos de f0 (e fora do DC), relativa à energia total (dB).
    inline double aliasDb (const float* x, int n, double sr, double f0)
    {
        auto m = spectrum (x, n);
        const int k0 = (int) std::lround (f0 * n / sr);
        double total = 0, harm = 0;
        for (int k = 8; k < n / 2; ++k)
        {
            const double p = m[(size_t) k] * m[(size_t) k];
            total += p;
            const int nearest = (int) std::lround ((double) k / k0) * k0;
            if (std::abs (k - nearest) <= 5) harm += p;
        }
        return 10.0 * std::log10 ((total - harm) / (total + 1e-30) + 1e-30);
    }

    // Nível médio (dB) por banda de frequência, com médias de Welch (sinais de banda larga).
    inline double bandDb (const juce::AudioBuffer<float>& b, int ch, double sr, double f1, double f2, int start = 0)
    {
        const int n = 4096;
        double acc = 0; int frames = 0;
        for (int pos = start; pos + n <= b.getNumSamples(); pos += n / 2, ++frames)
        {
            auto m = spectrum (b.getReadPointer (ch, pos), n);
            acc += power (m, (int) (f1 * n / sr), (int) (f2 * n / sr));
        }
        return 10.0 * std::log10 (acc / juce::jmax (1, frames) + 1e-30);
    }

    inline double rmsDb (const juce::AudioBuffer<float>& b, int ch, int start, int len)
    {
        return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (ch, start, len), -200.0);
    }

    // RT60 pela integração de Schroeder (ajuste linear entre -5 e -35 dB, extrapolado para 60 dB).
    inline double rt60 (const std::vector<double>& energy, double sr)
    {
        std::vector<double> edc (energy.size());
        double acc = 0;
        for (size_t i = energy.size(); i-- > 0;) { acc += energy[i]; edc[i] = acc; }
        const double e0 = edc[0];
        int i5 = -1, i35 = -1;
        for (size_t i = 0; i < edc.size(); ++i)
        {
            const double db = 10.0 * std::log10 (edc[i] / e0 + 1e-30);
            if (i5 < 0 && db <= -5.0) i5 = (int) i;
            if (i35 < 0 && db <= -35.0) { i35 = (int) i; break; }
        }
        if (i5 < 0 || i35 < 0) return -1.0;
        return 2.0 * (i35 - i5) / sr;   // T30 x 2
    }

    inline double correlation (const float* a, const float* b, int n)
    {
        double ab = 0, aa = 0, bb = 0;
        for (int i = 0; i < n; ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
        return ab / std::sqrt (aa * bb + 1e-30);
    }

    inline juce::AudioBuffer<float> noise (double sr, double seconds, float amp, int ch = 2, int seed = 1)
    {
        juce::AudioBuffer<float> b (ch, (int) (sr * seconds));
        juce::Random r (seed);
        for (int n = 0; n < b.getNumSamples(); ++n)
        {
            const float v = amp * (r.nextFloat() * 2.0f - 1.0f);
            for (int c = 0; c < ch; ++c) b.setSample (c, n, v);
        }
        return b;
    }

    // Converte um buffer mono em estéreo (L = R) para processar pelo plugin.
    inline juce::AudioBuffer<float> toStereo (const juce::AudioBuffer<float>& m)
    {
        juce::AudioBuffer<float> b (2, m.getNumSamples());
        b.copyFrom (0, 0, m, 0, 0, m.getNumSamples());
        b.copyFrom (1, 0, m, 0, 0, m.getNumSamples());
        return b;
    }

    // Maior salto entre amostras consecutivas (detecta descontinuidades/cliques).
    inline float maxStep (const juce::AudioBuffer<float>& b, int ch, int start, int end)
    {
        float m = 0; const float* d = b.getReadPointer (ch);
        for (int i = juce::jmax (1, start); i < juce::jmin (end, b.getNumSamples()); ++i) m = juce::jmax (m, std::abs (d[i] - d[i - 1]));
        return m;
    }
}
