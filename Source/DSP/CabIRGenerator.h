#pragma once
#include <vector>
#include <complex>
#include <cmath>
#include <array>
#include <algorithm>
#include "CapturedCab.h"

namespace gdsp
{
// Gera a resposta ao impulso (IR) de gabinete + falante + microfone a partir de modelos de
// resposta de frequência, e converte em IR de fase mínima (como a de um alto-falante real)
// pelo método do cepstro. Inclui:
//  - falante: ressonância do cone, picos/vales de breakup, queda acima de 5-8 kHz;
//  - gabinete: fechado (graves firmes, ressonância da caixa) ou aberto (cancelamento traseiro);
//  - microfone: resposta própria + efeito de proximidade (cresce perto do falante);
//  - posição: centro do cone = mais brilho; borda = mais escuro e encorpado;
//  - distância: proximidade e reflexão do chão (filtro pente) que aparece com o mic mais longe.
struct CabSettings
{
    int cab = 0, speaker = 2, mic = 0;
    float position = 0.3f;     // 0 = centro, 1 = borda
    float distanceCm = 3.0f;   // 1 a 60 cm
    bool operator== (const CabSettings& o) const
    {
        return cab == o.cab && speaker == o.speaker && mic == o.mic
            && std::abs (position - o.position) < 1e-4f && std::abs (distanceCm - o.distanceCm) < 1e-4f;
    }
};

class CabIRGenerator
{
public:
    struct Band { double f, db, q; };

    // Magnitude (dB) do conjunto, em uma frequência. Usado na geração e nos testes.
    static double magnitudeDb (double f, const CabSettings& s)
    {
        if (s.cab == capturedCabIndex) return capturedDb (f, s);
        const auto& sp = speakers()[(size_t) clampIdx (s.speaker, 5)];
        const auto& cb = cabs()[(size_t) clampIdx (s.cab, 4)];

        double db = 0.0;
        db += hp2Db (f, sp.resHz, sp.resQ);
        db += lpButterDb (f, sp.lpHz, 4);
        for (auto& b : sp.bands) db += bellDb (f, b);

        db += hp2Db (f, cb.hpHz, cb.hpQ);
        for (auto& b : cb.bands) db += bellDb (f, b);

        db += micDb (f, s.mic, s.distanceCm);

        return db + positionDb (f, s.position);
    }

    // Caixa capturada (índice 4): resposta medida da gravação real (caixa + falante + mic dela).
    // Microfone, posição e distância entram como diferenças em relação ao que foi usado na captura
    // (dinâmico cardioide, posição 0,3, 3 cm); o seletor de falante não se aplica.
    static constexpr int capturedCabIndex = 4;
    static double capturedDb (double f, const CabSettings& s)
    {
        const auto& t = captured::magnitudeDb;
        const double x = std::log2 (std::clamp (f, captured::f0, captured::f0 * std::pow (2.0, (t.size() - 1) / captured::pointsPerOctave)) / captured::f0) * captured::pointsPerOctave;
        const size_t i = std::min ((size_t) x, t.size() - 2);
        const double fr = x - (double) i;
        double db = t[i] + (t[i + 1] - t[i]) * fr;
        db += micDb (f, s.mic, s.distanceCm) - micDb (f, 0, 3.0f);
        db += positionDb (f, s.position) - positionDb (f, 0.3f);
        return db;
    }

    // Gera a IR normalizada (nível médio de 0 dB entre 300 Hz e 3 kHz).
    static std::vector<float> generate (double sampleRate, const CabSettings& s)
    {
        const int L = irLength (sampleRate);
        int N = 1;
        while (N < L * 4) N <<= 1;

        // 1) magnitude desejada em cada bin
        std::vector<std::complex<double>> X ((size_t) N);
        double normAcc = 0.0; int normCount = 0;
        for (int k = 0; k <= N / 2; ++k)
        {
            const double f = juce_max (1.0, k * sampleRate / N);
            const double db = magnitudeDb (f, s);
            X[(size_t) k] = std::log (std::pow (10.0, db / 20.0) + 1e-9);
            if (f >= 300.0 && f <= 3000.0) { normAcc += std::pow (10.0, db / 10.0); ++normCount; }
        }
        for (int k = 1; k < N / 2; ++k) X[(size_t) (N - k)] = X[(size_t) k];

        // 2) cepstro real -> janela causal -> exp: espectro de fase mínima
        fft (X, true);
        for (int n = 1; n < N / 2; ++n) { X[(size_t) n] *= 2.0; X[(size_t) (N - n)] = 0.0; }
        fft (X, false);
        for (auto& v : X) v = std::exp (v);
        fft (X, true);

        // 3) recorta, aplica fade final e normaliza o nível
        const double norm = 1.0 / std::sqrt (normAcc / juce_max (1, normCount));
        std::vector<float> ir ((size_t) L);
        const int fadeStart = L * 3 / 4;
        for (int n = 0; n < L; ++n)
        {
            double w = 1.0;
            if (n >= fadeStart) w = 0.5 * (1.0 + std::cos (3.14159265358979 * (n - fadeStart) / (double) (L - fadeStart)));
            ir[(size_t) n] = (float) (X[(size_t) n].real() * norm * w);
        }

        // 4) reflexão do chão: caminho extra de quem reflete no piso (falante a ~35 cm de altura)
        const double d = s.distanceCm * 0.01, h = 0.35;
        const double extra = std::sqrt (d * d + 4.0 * h * h) - d;
        const int delay = (int) std::lround (extra / 343.0 * sampleRate);
        const float g = (float) (0.45 * d / (d + extra));
        if (delay > 0 && delay < L)
        {
            std::vector<float> direct = ir;
            for (int n = delay; n < L; ++n) ir[(size_t) n] += g * direct[(size_t) (n - delay)];
        }
        return ir;
    }

    static double micDb (double f, int mic, float distanceCm)
    {
        const auto& mc = mics()[(size_t) clampIdx (mic, 3)];
        double db = hp2Db (f, mc.hpHz, 0.707);
        db += lpButterDb (f, mc.lpHz, 2);
        if (mc.lp1Hz > 0) db += lp1Db (f, mc.lp1Hz);
        for (auto& b : mc.bands) db += bellDb (f, b);
        // Distância: efeito de proximidade (graves sobem com o mic encostado).
        const double closeness = std::clamp (1.0 - std::log ((double) distanceCm) / std::log (60.0), 0.0, 1.0);
        return db + lowShelfDb (f, mc.proxHz, mc.proxDb * std::pow (closeness, 1.5));
    }

    // Posição no cone: borda = menos agudos, menos presença, mais corpo.
    static double positionDb (double f, float position)
    {
        const double p = std::clamp ((double) position, 0.0, 1.0);
        return lp1Db (f, 14000.0 * std::pow (0.22, p)) + bellDb (f, { 3000.0, -5.0 * p, 1.0 }) + bellDb (f, { 350.0, 2.0 * p, 1.0 });
    }

    static int irLength (double sampleRate)
    {
        int L = 256;
        while (L < sampleRate * 0.045) L <<= 1;   // ~46 ms (2048 amostras a 44,1/48 kHz)
        return L;
    }

private:
    struct Speaker { double resHz, resQ, lpHz; std::array<Band, 4> bands; };
    struct Cab { double hpHz, hpQ; std::array<Band, 4> bands; };
    struct Mic { double hpHz, lpHz, lp1Hz, proxHz, proxDb; std::array<Band, 3> bands; };

    static int clampIdx (int i, int n) { return i < 0 ? 0 : (i >= n ? n - 1 : i); }
    template <typename T> static T juce_max (T a, T b) { return a > b ? a : b; }

    static const std::array<Speaker, 5>& speakers()
    {
        static const std::array<Speaker, 5> s { {
            { 75.0, 1.4, 5200.0, { { { 1500, 2.5, 1.2 }, { 2500, 4.0, 2.0 }, { 3500, -4.0, 2.5 }, { 4500, 2.0, 3.0 } } } },  // British 25W: médios quentes
            { 85.0, 1.2, 6000.0, { { { 700, -3.5, 0.9 }, { 2800, 3.0, 1.8 }, { 4200, 4.0, 2.5 }, { 5200, -3.0, 3.0 } } } },  // British 75W: médios escavados, mais agudo
            { 80.0, 1.3, 5500.0, { { { 1200, -2.0, 1.5 }, { 2300, 5.0, 1.6 }, { 3300, 3.0, 2.5 }, { 4500, -5.0, 3.0 } } } }, // Vintage 30W: médio-agudo agressivo
            { 95.0, 1.1, 7000.0, { { { 600, -1.5, 1.0 }, { 2000, 3.0, 1.4 }, { 3800, 4.5, 2.0 }, { 5800, 2.0, 3.0 } } } },   // American Alnico: brilho e "chime"
            { 70.0, 1.0, 8000.0, { { { 300, 1.0, 1.0 }, { 1500, -1.0, 1.0 }, { 3000, 2.5, 1.5 }, { 6000, 3.0, 2.5 } } } },   // American Ceramic: limpo, estendido
        } };
        return s;
    }

    static const std::array<Cab, 4>& cabs()
    {
        static const std::array<Cab, 4> c { {
            { 65.0, 0.9, { { { 100, 4.0, 1.5 }, { 180, 1.5, 2.0 }, { 350, -2.5, 2.0 }, { 900, -1.0, 3.0 } } } },   // 4x12 fechado
            { 70.0, 0.9, { { { 110, 3.0, 1.5 }, { 420, -2.0, 2.0 }, { 1500, 0.5, 2.0 }, { 4000, 0.0, 1.0 } } } },  // 2x12 fechado
            { 85.0, 0.7, { { { 90, -3.0, 1.0 }, { 250, 1.5, 1.5 }, { 1200, 1.0, 2.0 }, { 4000, 0.0, 1.0 } } } },   // 2x12 aberto
            { 95.0, 0.7, { { { 150, 2.0, 1.5 }, { 300, -1.0, 2.0 }, { 900, 1.5, 1.5 }, { 4000, 0.0, 1.0 } } } },   // 1x12 aberto
        } };
        return c;
    }

    static const std::array<Mic, 3>& mics()
    {
        static const std::array<Mic, 3> m { {
            { 100.0, 14500.0, 0.0, 180.0, 6.0, { { { 400, -1.5, 1.0 }, { 5500, 5.5, 1.4 }, { 9000, 2.0, 2.0 } } } },   // dinâmico cardioide: corte de graves, presença em 5,5 kHz
            { 40.0, 12500.0, 0.0, 160.0, 5.0, { { { 250, 2.0, 0.8 }, { 1200, -3.0, 1.0 }, { 3800, 3.0, 1.2 } } } },    // dinâmico de diafragma grande: graves cheios, médio escavado
            { 30.0, 15000.0, 7000.0, 150.0, 9.0, { { { 2000, -1.0, 0.7 }, { 800, 0.5, 1.0 }, { 5000, 0.0, 1.0 } } } }, // ribbon figura-8
        } };
        return m;
    }

    // Respostas analógicas (magnitude) avaliadas em s = j f/fc.
    static double hp2Db (double f, double fc, double q)
    {
        const std::complex<double> s (0.0, f / fc);
        return 20.0 * std::log10 (std::abs (s * s / (s * s + s / q + 1.0)));
    }
    static double lp1Db (double f, double fc) { return -10.0 * std::log10 (1.0 + (f / fc) * (f / fc)); }
    static double lpButterDb (double f, double fc, int order) { return -10.0 * std::log10 (1.0 + std::pow (f / fc, 2.0 * order)); }
    static double bellDb (double f, const Band& b)
    {
        if (std::abs (b.db) < 1e-6) return 0.0;
        const double A = std::pow (10.0, b.db / 40.0);
        const std::complex<double> s (0.0, f / b.f);
        return 20.0 * std::log10 (std::abs ((s * s + s * (A / b.q) + 1.0) / (s * s + s / (A * b.q) + 1.0)));
    }
    static double lowShelfDb (double f, double fc, double db)
    {
        if (std::abs (db) < 1e-6) return 0.0;
        const double A = std::pow (10.0, db / 40.0), q = 0.707;
        const std::complex<double> s (0.0, f / fc);
        return 20.0 * std::log10 (std::abs (A * (s * s + std::sqrt (A) / q * s + A) / (A * s * s + std::sqrt (A) / q * s + 1.0)));
    }

    // FFT complexa radix-2 (in-place). inverse=true divide por N.
    static void fft (std::vector<std::complex<double>>& a, bool inverse)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double ang = 2.0 * 3.14159265358979323846 / (double) len * (inverse ? 1.0 : -1.0);
            const std::complex<double> wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w (1.0);
                for (size_t j = 0; j < len / 2; ++j)
                {
                    const auto u = a[i + j], v = a[i + j + len / 2] * w;
                    a[i + j] = u + v;
                    a[i + j + len / 2] = u - v;
                    w *= wl;
                }
            }
        }
        if (inverse) for (auto& v : a) v /= (double) n;
    }
};
}
