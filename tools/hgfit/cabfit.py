# Deriva a resposta da caixa capturada (LTAS real / LTAS do modelo só-amp) e gera os headers do plugin.
import numpy as np, json, sys
from common import *

th = np.array(json.load(open(sys.argv[1]))['theta'])
SEG = (1.0, 47.0)
r = Renderer([SEG], 3)

def ltas(x, n=8192):
    w = np.hanning(n); P = np.zeros(n // 2 + 1)
    for i in range(0, len(x) - n, n // 4): P += np.abs(np.fft.rfft(x[i:i+n] * w)) ** 2
    return np.fft.rfftfreq(n, 1 / SR), P

# usa vários ajustes para a média (reduz o viés de um único ajuste)
files = [2, 3, 4, 6, 7, 11, 14, 17, 20, 23]
Pm = 0; Pt = 0
xs = r.render(th, [SETTINGS[k] for k in files])
for i, k in enumerate(files):
    t = load(k); s0 = int(SEG[0] * SR) + LAG[k]; t = t[s0: s0 + int(SEG[1] * SR)]
    f, a = ltas(xs[i]); _, b = ltas(t)
    Pm = Pm + np.log(a + 1e-14); Pt = Pt + np.log(b + 1e-14)
ratio_db = 10 / np.log(10) * (Pt - Pm) / len(files)

# suavização de 1/6 de oitava e amostragem em pontos de 1/6 de oitava a partir de 20 Hz
PPO = 6; F0 = 20.0
pts = F0 * 2 ** (np.arange(0, 10 * PPO + 1) / PPO)
sm = []
for fc in pts:
    m = (f >= fc * 2 ** (-1 / 12)) & (f <= fc * 2 ** (1 / 12))
    if m.sum() == 0: m = np.abs(f - fc) == np.abs(f - fc).min()
    sm.append(ratio_db[m].mean())
sm = np.array(sm)
# extremos sem energia de guitarra: abaixo de 60 Hz cai 12 dB/oit, acima de 11 kHz cai 24 dB/oit a partir do valor medido
i60 = np.argmin(np.abs(pts - 60)); i11 = np.argmin(np.abs(pts - 11000))
for i in range(i60): sm[i] = sm[i60] - 12 * np.log2(pts[i60] / pts[i])
for i in range(i11 + 1, len(pts)): sm[i] = sm[i11] - 24 * np.log2(pts[i] / pts[i11])
ref = sm[(pts >= 300) & (pts <= 3000)].mean(); sm -= ref
for fc, v in zip(pts[::3], sm[::3]): print(f'{fc:8.0f} Hz {v:6.1f} dB')

# nível do modelo (sem caixa) no ajuste padrão, para o makeup
x2 = xs[0]; rms = 20 * np.log10(np.sqrt(np.mean(x2 ** 2)))
print('RMS modelo arq2 (sem caixa):', rms)

with open('/home/claude/guitar-plugin/Source/DSP/CapturedCab.h', 'w') as fo:
    fo.write('#pragma once\n#include <array>\n\n// Gerado por tools/hgfit/cabfit.py: resposta da caixa medida nas gravações do amp High Gain\n'
             '// (espectro médio real / espectro do modelo sem caixa, suavizado em 1/6 de oitava).\n'
             'namespace gdsp::captured\n{\n'
             f'inline constexpr double f0 = {F0};\ninline constexpr double pointsPerOctave = {PPO};\n'
             f'inline constexpr std::array<double, {len(sm)}> magnitudeDb {{ {", ".join(f"{v:.2f}" for v in sm)} }};\n}}\n')
json.dump({'rms': rms}, open('level.json', 'w'))
