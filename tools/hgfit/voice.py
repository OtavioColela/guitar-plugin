# Mede a diferença de timbre entre o plugin (amp HG + caixa padrão) e as gravações,
# e ajusta um EQ fixo de saída do amp (bells + shelves) que a corrige. Gera Source/DSP/HighGainVoice.h.
import numpy as np, soundfile as sf, subprocess, os, sys
from scipy.optimize import least_squares
from common import *

R = '/home/claude/guitar-plugin/build/Render_artefacts/Release/Render'
OUT = '/home/claude/val'
files = [int(x) for x in sys.argv[1:]] or [2, 3, 4, 7, 14, 17, 20, 23]
names = ['hg_gain', 'hg_bass', 'hg_mid', 'hg_treble', 'hg_presence', 'hg_master']

def render(k, tag):
    fn = f'{OUT}/{tag}_{k:02d}.wav'
    args = [R, f'{OUT}/di.wav', fn, 'amp_model=0'] + [f'{n}={v*10:.2f}' for n, v in zip(names, SETTINGS[k])]
    subprocess.run(args, check=True, capture_output=True)
    x, _ = sf.read(fn); return x[:, 0]

def ltas(x, n=8192):
    w = np.hanning(n); P = 0
    for i in range(0, len(x) - n, n // 4): P = P + np.abs(np.fft.rfft(x[i:i+n] * w)) ** 2
    return np.fft.rfftfreq(n, 1 / SR), P

if __name__ == '__main__':
    tag = os.environ.get('TAG', 'v0')
    acc = 0
    for k in ([] if os.environ.get('REUSE') else files):
        p = render(k, tag); t = load(k)
        s0 = int(1 * SR); n = int(47 * SR)
        f, a = ltas(p[s0:s0+n]); _, b = ltas(t[s0+LAG[k]: s0+LAG[k]+n])
        acc = acc + 10 * np.log10((b + 1e-14) / (a + 1e-14))
    PPO = 6; pts = 20 * 2 ** (np.arange(0, 61) / PPO)
    if os.environ.get('REUSE'): pts, sm = np.load(f'{OUT}/diff_{tag}.npy'); f = None
    else:
      d = acc / len(files)
      sm = np.array([d[(f >= c * 2 ** (-1/12)) & (f <= c * 2 ** (1/12))].mean() if ((f >= c * 2 ** (-1/12)) & (f <= c * 2 ** (1/12))).any()
                   else d[np.argmin(np.abs(f - c))] for c in pts])
    if not os.environ.get('REUSE'): sm -= 0
    use = (pts >= 70) & (pts <= 10500)
    sm -= sm[(pts >= 300) & (pts <= 3000)].mean()
    print('diferença real - plugin (1/6 oit):')
    for c, v in zip(pts[use][::2], sm[use][::2]): print(f'  {c:7.0f} Hz {v:6.1f}')
    np.save(f'{OUT}/diff_{tag}.npy', np.stack([pts, sm]))
    if os.environ.get('NOFIT'): sys.exit()
    np.save(f'{OUT}/diff_full_{tag}.npy', np.stack([pts, sm]))

    # ajuste: low shelf + high shelf + N bells, resposta analógica (s = j f/fc)
    NB = 10
    def bell(f, fc, db, q):
        A = 10 ** (db / 40); s = 1j * f / fc
        return 20 * np.log10(np.abs((s*s + s*A/q + 1) / (s*s + s/(A*q) + 1)))
    def shelf(f, fc, db, hi):
        A = 10 ** (db / 40); s = 1j * f / fc; q = 0.707
        if hi: H = A * (A*s*s + np.sqrt(A)/q*s + 1) / (s*s + np.sqrt(A)/q*s + A)
        else:  H = A * (s*s + np.sqrt(A)/q*s + A) / (A*s*s + np.sqrt(A)/q*s + 1)
        return 20 * np.log10(np.abs(H))
    fz = pts[use]; tz = sm[use].copy()
    # pontos de guarda fora da faixa medida: sem reforço de subgrave; acima de 10,5 kHz volta a 0 dB em 20 kHz
    fz = np.concatenate([[30, 40, 50, 60], fz, [12500, 15000, 20000]])
    tz = np.concatenate([[tz[0]] * 4, tz, tz[-1] * np.array([0.7, 0.4, 0.0])])
    def model(p, f):
        y = shelf(f, np.exp(p[0]), p[1], False) + shelf(f, np.exp(p[2]), p[3], True) + p[4]
        for i in range(NB): y += bell(f, np.exp(p[5+3*i]), p[6+3*i], np.exp(p[7+3*i]))
        return y
    p0 = [np.log(100), 0, np.log(5000), 0, 0]
    for c in np.geomspace(90, 8000, NB): p0 += [np.log(c), 0, np.log(1.5)]
    lo = [np.log(40), -12, np.log(1500), -30, -30] + [np.log(50), -12, np.log(0.4)] * NB
    hi = [np.log(400), 12, np.log(12000), 30, 30] + [np.log(12000), 15, np.log(6)] * NB
    r = least_squares(lambda p: model(p, fz) - tz, p0, bounds=(lo, hi))
    err = model(r.x, fz) - tz
    for a_, b_ in zip(fz, err): print(f'    {a_:7.0f} {b_:5.1f}', end='')
    print()
    print(f'erro do EQ ajustado: médio {np.abs(err).mean():.2f} dB, max {np.abs(err).max():.2f} dB')
    p = r.x
    bands = [('LowShelf', np.exp(p[0]), 0.707, p[1]), ('HighShelf', np.exp(p[2]), 0.707, p[3])]
    bands += [('Bell', np.exp(p[5+3*i]), np.exp(p[7+3*i]), p[6+3*i]) for i in range(NB) if abs(p[6+3*i]) > 0.1]
    body = ",\n".join(f"    {{ Svf::Type::{t}, {fc:.1f}, {q:.3f}, {db:.2f}f }}" for t, fc, q, db in bands)
    open('/home/claude/guitar-plugin/Source/DSP/HighGainVoice.h', 'w').write(
        '#pragma once\n#include "AmpCircuit.h"\n#include <vector>\n\n'
        '// Gerado por tools/hgfit/voice.py: EQ fixo de saída do High Gain, medido para que o amp com a caixa\n'
        '// padrão (4x12 fechada, Vintage 30W, dinâmico, 30%, 3 cm) soe como as gravações do amp real.\n'
        'namespace gdsp::hg\n{\ninline const std::vector<AmpCircuit::Structure::PostBand> voice {\n' + body + '\n};\n}\n')
    open(f'{OUT}/offset.txt','w').write(str(p[4]))
    print('nível médio (offset) %.2f dB' % p[4]); print(body)
