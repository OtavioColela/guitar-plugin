#pragma once
#include "AmpCircuit.h"
#include <vector>

// Gerado por tools/hgfit/voice.py: EQ fixo de saída do High Gain, medido para que o amp com a caixa
// padrão (4x12 fechada, Vintage 30W, dinâmico, 30%, 3 cm) soe como as gravações do amp real.
namespace gdsp::hg
{
inline const std::vector<AmpCircuit::Structure::PostBand> voice {
    { Svf::Type::LowShelf, 88.1, 0.707, 12.00f },
    { Svf::Type::HighShelf, 12000.0, 0.707, -6.92f },
    { Svf::Type::Bell, 401.5, 2.718, 3.00f },
    { Svf::Type::Bell, 6553.5, 0.714, 12.07f },
    { Svf::Type::Bell, 1713.9, 6.000, 2.25f },
    { Svf::Type::Bell, 1283.3, 2.790, 3.99f },
    { Svf::Type::Bell, 853.5, 4.371, -4.95f },
    { Svf::Type::Bell, 12000.0, 1.010, 15.00f },
    { Svf::Type::Bell, 302.5, 6.000, 2.86f },
    { Svf::Type::Bell, 6033.1, 3.004, -6.40f },
    { Svf::Type::Bell, 863.4, 2.208, 8.43f },
    { Svf::Type::Bell, 10372.2, 2.382, 15.00f }
};
}
