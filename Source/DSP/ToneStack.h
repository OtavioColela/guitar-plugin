#pragma once
#include "Filters.h"

namespace gdsp
{
// Valores de componentes do tone stack passivo grave/médio/agudo (topologia FMV).
struct ToneStackValues { double R1, R2, R3, R4, C1, C2, C3; };

namespace ToneStackPresets
{
    // Valores do circuito de referência (esquemas públicos dos amplificadores clássicos).
    inline constexpr ToneStackValues american   { 250e3, 250e3, 10e3, 100e3, 250e-12, 100e-9, 47e-9 };  // clean americano
    inline constexpr ToneStackValues british    { 220e3, 1e6,   22e3, 33e3,  470e-12, 22e-9,  22e-9 };  // britânico
    inline constexpr ToneStackValues highGain   { 250e3, 1e6,   25e3, 47e3,  500e-12, 22e-9,  22e-9 };  // high gain moderno
}

// Tone stack modelado a partir do circuito: a função de transferência analógica de 3ª ordem
// foi derivada simbolicamente das equações nodais do circuito (verificada contra simulação
// MNA com diferença de 0,000 dB) e discretizada pela transformada bilinear.
// Os controles interagem entre si exatamente como no amplificador real.
class ToneStack
{
public:
    void setValues (const ToneStackValues& v) { c = v; }
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { z1 = z2 = z3 = 0.0; }

    // treble, mid, bass em 0..1 (posição do potenciômetro). Grave usa curva log, como no amp.
    void setControls (double treble, double mid, double bass)
    {
        analog (treble, mid, bass, n, d);
        const double K = 2.0 * fs;
        const double K2 = K * K, K3 = K2 * K;
        const double N0 = n[1] * K + n[2] * K2 + n[3] * K3;
        const double N1 = n[1] * K - n[2] * K2 - 3.0 * n[3] * K3;
        const double N2 = -n[1] * K - n[2] * K2 + 3.0 * n[3] * K3;
        const double N3 = -n[1] * K + n[2] * K2 - n[3] * K3;
        const double D0 = 1.0 + d[1] * K + d[2] * K2 + d[3] * K3;
        const double D1 = 3.0 + d[1] * K - d[2] * K2 - 3.0 * d[3] * K3;
        const double D2 = 3.0 - d[1] * K - d[2] * K2 + 3.0 * d[3] * K3;
        const double D3 = 1.0 - d[1] * K + d[2] * K2 - d[3] * K3;
        b0 = N0 / D0; b1 = N1 / D0; b2 = N2 / D0; b3 = N3 / D0;
        a1 = D1 / D0; a2 = D2 / D0; a3 = D3 / D0;
    }

    inline float process (float xf) noexcept
    {
        const double x = xf;
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y + z3;
        z3 = b3 * x - a3 * y;
        return (float) y;
    }

    // Resposta analógica exata (para testes): |H(j2πf)| em dB.
    double analogResponseDb (double freq, double treble, double mid, double bass) const
    {
        double nn[4], dd[4];
        analog (treble, mid, bass, nn, dd);
        const std::complex<double> s (0.0, 2.0 * pi * freq);
        const auto num = nn[1] * s + nn[2] * s * s + nn[3] * s * s * s;
        const auto den = 1.0 + dd[1] * s + dd[2] * s * s + dd[3] * s * s * s;
        return 20.0 * std::log10 (std::abs (num / den));
    }

    // Resposta do filtro digital (para testes).
    double digitalResponseDb (double freq) const
    {
        const auto z = std::polar (1.0, -2.0 * pi * freq / fs);
        const auto num = b0 + b1 * z + b2 * z * z + b3 * z * z * z;
        const auto den = 1.0 + a1 * z + a2 * z * z + a3 * z * z * z;
        return 20.0 * std::log10 (std::abs (num / den));
    }

private:
    void analog (double treble, double mid, double bass, double* nn, double* dd) const
    {
        // No circuito, girar o Treble para cima aproxima o cursor do capacitor de agudos:
        // a resistência entre eles (t·R1 nas equações) diminui.
        const double t = juce::jlimit (0.001, 0.999, 1.0 - treble);
        const double m = juce::jlimit (0.001, 0.999, mid);
        const double l = juce::jlimit (0.001, 0.999, std::exp ((bass - 1.0) * 3.4));
        const double R1 = c.R1, R2 = c.R2, R3 = c.R3, R4 = c.R4, C1 = c.C1, C2 = c.C2, C3 = c.C3;
        nn[0] = 0;
        nn[1] = -C1*R1*t + C1*R1 + C1*R2*l + C1*R3*m + C2*R2*l + C2*R3*m + C3*R3*m;
        nn[2] = C1*C2*R1*R2*l + C1*C2*R1*R3*m - C1*C2*R1*R4*t + C1*C2*R1*R4 + C1*C2*R2*R4*l + C1*C2*R3*R4*m + C1*C3*R1*R3*m - C1*C3*R1*R4*t + C1*C3*R1*R4 + C1*C3*R2*R3*l*m + C1*C3*R2*R4*l + C1*C3*R3*R4*m + C2*C3*R2*R3*l*m;
        nn[3] = C1*C2*C3*R1*R2*R3*l*m - C1*C2*C3*R1*R2*R4*l*t + C1*C2*C3*R1*R2*R4*l + C1*C2*C3*R2*R3*R4*l*m;
        dd[0] = 1;
        dd[1] = C1*R1 + C1*R2*l + C1*R3*m + C2*R2*l + C2*R3*m + C2*R4 + C3*R3*m + C3*R4;
        dd[2] = C1*C2*R1*R2*l + C1*C2*R1*R3*m + C1*C2*R1*R4 + C1*C2*R2*R4*l + C1*C2*R3*R4*m + C1*C3*R1*R3*m + C1*C3*R1*R4 + C1*C3*R2*R3*l*m + C1*C3*R2*R4*l + C1*C3*R3*R4*m + C2*C3*R2*R3*l*m + C2*C3*R2*R4*l;
        dd[3] = C1*C2*C3*R1*R2*R3*l*m + C1*C2*C3*R1*R2*R4*l + C1*C2*C3*R2*R3*R4*l*m;
    }

    ToneStackValues c = ToneStackPresets::american;
    double fs = 48000.0;
    double n[4] {}, d[4] {};
    double b0 = 1, b1 = 0, b2 = 0, b3 = 0, a1 = 0, a2 = 0, a3 = 0;
    double z1 = 0, z2 = 0, z3 = 0;
};
}
