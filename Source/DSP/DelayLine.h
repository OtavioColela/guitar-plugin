#pragma once
#include <vector>
#include <cmath>

namespace gdsp
{
// Linha de atraso circular com leitura fracionária por interpolação cúbica (Hermite):
// permite modular o tempo (chorus, glide do delay) sem zíper nem perda de agudos excessiva.
struct FracDelay
{
    void prepare (int maxSamples) { buf.assign ((size_t) maxSamples + 4, 0.0f); size = (int) buf.size(); pos = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
    inline void push (float x) noexcept { buf[(size_t) pos] = x; if (++pos >= size) pos = 0; }

    // Lê o valor de 'delay' amostras atrás (delay >= 1).
    inline float read (float delay) const noexcept
    {
        const float d = delay < 1.0f ? 1.0f : (delay > (float) (size - 4) ? (float) (size - 4) : delay);
        const int di = (int) d;
        const float f = d - (float) di;
        auto at = [&] (int k) { int i = pos - k; if (i < 0) i += size; return buf[(size_t) i]; };
        const float y0 = at (di - 1), y1 = at (di), y2 = at (di + 1), y3 = at (di + 2);
        const float c0 = y1, c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    inline float readInt (int delay) const noexcept { int i = pos - delay; while (i < 0) i += size; return buf[(size_t) i]; }

    std::vector<float> buf;
    int size = 1, pos = 0;
};

// Curva de mistura usada nos efeitos de guitarra: o sinal seco fica em 100% até o Mix
// passar de 50%, e o efeito chega a 100% em 50% (mesmo comportamento de pedais com mix).
inline void mixGains (float mix01, float& dry, float& wet)
{
    dry = mix01 < 0.5f ? 1.0f : 2.0f * (1.0f - mix01);
    wet = mix01 > 0.5f ? 1.0f : 2.0f * mix01;
}
}
