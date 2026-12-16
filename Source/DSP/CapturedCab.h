#pragma once
#include <array>

// Gerado por tools/hgfit/cabfit.py: resposta da caixa medida nas gravações do amp High Gain
// (espectro médio real / espectro do modelo sem caixa, suavizado em 1/6 de oitava).
namespace gdsp::captured
{
inline constexpr double f0 = 20.0;
inline constexpr double pointsPerOctave = 6;
inline constexpr std::array<double, 61> magnitudeDb { -12.64, -10.64, -8.64, -6.64, -4.64, -2.64, -0.64, 1.36, 3.36, 5.36, 6.75, 7.03, 7.39, 6.74, 5.17, 6.07, 5.30, 2.74, 1.78, 1.07, -1.47, -1.64, -1.96, -2.19, -2.89, -3.59, -3.12, -3.19, -3.09, -2.85, -2.48, -1.58, -1.46, -0.88, -0.06, 0.37, 1.14, 1.26, 2.03, 2.88, 3.45, 3.87, 4.85, 5.33, 5.67, 5.96, 6.05, 6.26, 6.38, 6.31, 6.08, 5.87, 5.64, 5.35, 5.15, 4.85, 0.85, -3.15, -7.15, -11.15, -15.15 };
}
