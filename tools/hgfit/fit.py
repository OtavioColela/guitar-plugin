import numpy as np, cma, sys, json, time
from concurrent.futures import ThreadPoolExecutor
from common import *

SEGS = [(2.0, 1.5), (17.0, 1.5), (41.5, 1.5)]
FILES = [k for k in range(2, 25)]
# alvos: espectro por banda e envelope por arquivo, nos mesmos trechos
def segcat(x, lag):
    return np.concatenate([x[int(s*SR)+lag: int(s*SR)+lag+int(d*SR)] for s, d in SEGS])
T = {k: segcat(load(k), LAG[k]) for k in FILES}
TB = {k: bands(T[k]) for k in FILES}
TE = {k: env(T[k]) for k in FILES}
active = TE[2] > TE[2].max() - 40
W = np.where((CENT > 70) & (CENT < 9000), 1.0, 0.25)
FIXED_MAKEUP = 0.0
import os
DW = float(os.environ.get('DW', '0.5'))

def loss_parts(x):
    MB = {k: bands(x[i]) for i, k in enumerate(FILES)}
    ME = {k: env(x[i]) for i, k in enumerate(FILES)}
    spec = 0; dyn = 0
    for k in FILES:
        if k != 2:
            d = (MB[k] - MB[2]) - (TB[k] - TB[2])
            spec += np.sum(W * d ** 2) / W.sum()
        dyn += (ME[k][active].std() - TE[k][active].std()) ** 2
        if k in (3, 5, 6):   # ganho baixo: o envelope real segue a DI, então compara a trajetória
            a = ME[k][active] - ME[k][active].mean(); b = TE[k][active] - TE[k][active].mean()
            dyn += np.mean((a - b) ** 2)
    return spec / (len(FILES) - 1), dyn / len(FILES)

def loss(x):
    s, d = loss_parts(x)
    return s + DW * d

rs = [Renderer(SEGS, 1), Renderer(SEGS, 1)]
def evaluate(u, r):
    th = to_theta(u); th[-1] = FIXED_MAKEUP
    x = r.render(th, [SETTINGS[k] for k in FILES])
    if not np.all(np.isfinite(x)): return 1e6
    return loss(x)

if __name__ == '__main__':
    th0 = np.array([3,8,6,2,-.2,-.3,150,100,9000,8000,-40,1,120,8,5,700,.8,6,2500,6,3500,8,12,1,.4,100,0])
    u0 = to_u(th0)
    if len(sys.argv) > 1 and sys.argv[1]: u0 = to_u(np.array(json.load(open(sys.argv[1]))['theta']))
    sigma = float(sys.argv[2]) if len(sys.argv) > 2 else 0.2
    gens = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    es = cma.CMAEvolutionStrategy(u0, sigma, {'bounds': [0, 1], 'popsize': 12, 'seed': 3, 'verbose': -9})
    best = (evaluate(u0, rs[0]), u0); print('inicio', best[0], flush=True)
    pool = ThreadPoolExecutor(2)
    t0 = time.time()
    for g in range(gens):
        X = es.ask()
        F = list(pool.map(lambda i: evaluate(X[i], rs[i % 2]), range(len(X))))
        es.tell(X, F)
        i = int(np.argmin(F))
        if F[i] < best[0]: best = (F[i], np.array(X[i]))
        print(g, round(min(F), 3), round(best[0], 3), round(time.time() - t0), flush=True)
        th = to_theta(best[1]); th[-1] = FIXED_MAKEUP
        json.dump({'loss': best[0], 'theta': th.tolist()}, open('best.json', 'w'))
