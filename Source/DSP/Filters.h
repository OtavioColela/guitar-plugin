#pragma once
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <complex>

namespace gdsp
{
constexpr double pi = juce::MathConstants<double>::pi;

// Filtro de estado variável (TPT / Cytomic). Estável sob modulação rápida de parâmetros,
// por isso é a base do EQ e dos filtros internos dos amps.
struct Svf
{
    enum class Type { Bell, LowShelf, HighShelf, HighPass, LowPass, BandPass, Notch };

    void setup (Type t, double sampleRate, double freq, double q, double gainDb = 0.0)
    {
        freq = juce::jlimit (5.0, sampleRate * 0.49, freq);
        q = juce::jmax (0.025, q);
        const double A = std::pow (10.0, gainDb / 40.0);
        g = std::tan (pi * freq / sampleRate);
        k = 1.0 / q;
        switch (t)
        {
            case Type::LowPass:   m0 = 0; m1 = 0; m2 = 1; break;
            case Type::HighPass:  m0 = 1; m1 = -k; m2 = -1; break;
            case Type::BandPass:  m0 = 0; m1 = k; m2 = 0; break;
            case Type::Notch:     m0 = 1; m1 = -k; m2 = 0; break;
            case Type::Bell:      k = 1.0 / (q * A); m0 = 1; m1 = k * (A * A - 1.0); m2 = 0; break;
            case Type::LowShelf:  g /= std::sqrt (A); m0 = 1; m1 = k * (A - 1.0); m2 = A * A - 1.0; break;
            case Type::HighShelf: g *= std::sqrt (A); m0 = A * A; m1 = k * (1.0 - A) * A; m2 = 1.0 - A * A; break;
        }
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    inline float process (float x) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return (float) (m0 * x + m1 * v1 + m2 * v2);
    }

    void reset() noexcept { ic1 = ic2 = 0.0; }

    double g = 0, k = 1, a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, ic1 = 0, ic2 = 0;
};

// Filtro de 1 polo (TPT): passa-baixas / passa-altas suaves de 6 dB/oitava.
struct OnePole
{
    void setup (double sampleRate, double freq)
    {
        const double g = std::tan (pi * juce::jlimit (1.0, sampleRate * 0.49, freq) / sampleRate);
        G = (float) (g / (1.0 + g));
    }
    inline float lp (float x) noexcept { const float v = (x - s) * G; const float y = v + s; s = y + v; return y; }
    inline float hp (float x) noexcept { return x - lp (x); }
    void reset() noexcept { s = 0.0f; }
    float G = 0.5f, s = 0.0f;
};

// Bloqueador de DC (passa-altas de 1ª ordem bem abaixo do audível).
struct DcBlocker
{
    void setup (double sampleRate, double freq = 5.0) { R = (float) std::exp (-2.0 * pi * freq / sampleRate); }
    inline float process (float x) noexcept { const float y = x - x1 + R * y1; x1 = x; y1 = y; return y; }
    void reset() noexcept { x1 = y1 = 0.0f; }
    float R = 0.9995f, x1 = 0.0f, y1 = 0.0f;
};

// Aproximações rápidas e suaves (sem descontinuidades) para os waveshapers.
// tanh por aproximação de Padé (7,6): erro < 1e-4 até |x| = 5, onde a derivada já é ~0
// (sem "quina" que geraria aliasing).
inline float tanhFast (float x) noexcept
{
    x = juce::jlimit (-5.0f, 5.0f, x);
    const float x2 = x * x;
    const float num = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float den = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return juce::jlimit (-1.0f, 1.0f, num / den);
}

// Saturação de joelho ajustável: k=2 suave, k maior = mais duro. Ganho 1 para sinais pequenos.
inline float softClip2 (float x) noexcept { return x / std::sqrt (1.0f + x * x); }
inline float hardishClip (float x) noexcept
{
    const float x2 = x * x;
    return x / std::sqrt (std::sqrt (1.0f + x2 * x2));   // joelho de 4ª ordem
}

// Saturação tanh com anti-aliasing por antiderivada de 1ª ordem (ADAA1):
// y = (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1]), F(x) = log(cosh(x)).
// Reduz muito o aliasing de clipagens fortes, somado ao oversampling.
struct TanhADAA
{
    static inline double F (double x) noexcept
    {
        const double a = std::abs (x);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453;
    }
    inline float process (float xf) noexcept
    {
        const double x = xf;
        const double d = x - x1;
        double y;
        if (std::abs (d) < 1e-5) y = std::tanh (0.5 * (x + x1));
        else                     y = (F (x) - F1 (x)) / d;
        x1 = x; f1 = F (x);
        return (float) y;
    }
    inline double F1 (double) const noexcept { return f1; }
    void reset() noexcept { x1 = 0.0; f1 = F (0.0); }
    double x1 = 0.0, f1 = 0.0;
};

// Converte um valor de knob 0..10 em ganho com curva de potenciômetro logarítmico (audio taper).
inline float audioTaper (float knob0to10, float minDb = -40.0f)
{
    const float x = juce::jlimit (0.0f, 1.0f, knob0to10 / 10.0f);
    return x <= 0.0f ? 0.0f : juce::Decibels::decibelsToGain (minDb * (1.0f - x) * (1.0f - x) * 0.5f + minDb * (1.0f - x) * 0.5f);
}
}
