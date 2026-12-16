import numpy as np, json, sys
import fit
from common import *
th = np.array(json.load(open(sys.argv[1] if len(sys.argv) > 1 else 'best.json'))['theta'])
r = Renderer(fit.SEGS, 1)
x = r.render(th, [SETTINGS[k] for k in fit.FILES])
MB = {k: bands(x[i]) for i, k in enumerate(fit.FILES)}
ME = {k: env(x[i]) for i, k in enumerate(fit.FILES)}
sel = [3, 6, 9, 12, 15, 18, 21]   # ~100, 200, 400, 800, 1.6k, 3.2k, 6.3k Hz
print('arq  ' + ' '.join(f'{CENT[i]:7.0f}' for i in sel) + '   (modelo - real, dB, relativo ao arq 2)  env')
for k in fit.FILES:
    if k == 2: continue
    d = (MB[k] - MB[2]) - (fit.TB[k] - fit.TB[2])
    a = ME[k][fit.active]; b = fit.TE[k][fit.active]
    e = np.sqrt(np.mean(((a - a.mean()) - (b - b.mean())) ** 2))
    print(f'{k:3d}  ' + ' '.join(f'{d[i]:7.1f}' for i in sel) + f'   {e:.2f}  std {a.std():.2f}/{b.std():.2f}')
print('dyn arq2', np.sqrt(np.mean(((ME[2][fit.active]-ME[2][fit.active].mean())-(fit.TE[2][fit.active]-fit.TE[2][fit.active].mean()))**2)))
print('std env modelo/real arq2', ME[2][fit.active].std(), fit.TE[2][fit.active].std())
for n, v in zip(NAMES, th): print(f'{n:16s} {v:.4g}')
