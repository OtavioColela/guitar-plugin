import numpy as np, soundfile as sf, subprocess, os

RAW = '/home/claude/hgdata/raw/Amp hi gain/'
EXE = '/home/claude/guitar-plugin/build/HgFit_artefacts/Release/HgFit'
SR = 48000
NAMES = ["drive1","drive2","drive3","drive4","bias2","bias3","couple2Hz","couple3Hz","miller2Hz","miller3Hz",
         "gainMinDb","gainCurve","bassHz","bassCutDb","bassBoostDb","midHz","midQ","midRangeDb",
         "trebleHz","trebleRangeDb","presenceHz","presenceRangeDb","masterRangeDb","powerDrive","sag","tightHz","makeupDb"]
LO = np.array([1,1.5,1,.5,-.7,-.7,30,20,2500,2500,-75,.4,50,0,0,250,.3,0,800,0,1200,0,0,.15,0,20,-30],float)
HI = np.array([25,25,20,10,.3,.3,500,400,18000,18000,-8,3,300,16,12,2000,2.5,12,10000,12,7000,12,30,5,1.5,400,30],float)
LOG = np.array([1,1,1,1,0,0,1,1,1,1,0,1,1,0,0,1,1,0,1,0,1,0,0,1,0,1,0],bool)

def to_theta(u):
    u = np.clip(u, 0, 1)
    return np.where(LOG, LO * (HI / LO) ** u, LO + (HI - LO) * u)
def to_u(t):
    t = np.asarray(t, float)
    return np.where(LOG, np.log(t / LO) / np.log(HI / LO), (t - LO) / (HI - LO))

# knobs (gain, bass, mid, treble, presence, master) per arquivo
def K(**kw):
    k = dict(gain=.5, bass=.5, mid=.5, treble=.5, presence=.5, master=.5); k.update(kw)
    return [k['gain'], k['bass'], k['mid'], k['treble'], k['presence'], k['master']]
SETTINGS = {2: K(), 3: [.25]*6, 4: [.75]*6,
    5: K(gain=.1), 6: K(gain=.3), 7: K(gain=.7), 8: K(gain=.9),
    9: K(bass=0), 10: K(bass=.25), 11: K(bass=.75), 12: K(bass=.95),
    13: K(mid=.25), 14: K(mid=.75), 15: K(mid=.95),
    16: K(treble=.25), 17: K(treble=.75), 18: K(treble=.95),
    19: K(presence=.25), 20: K(presence=.75), 21: K(presence=.95),
    22: K(master=.25), 23: K(master=.75), 24: K(master=.95),
    25: [.68, .39, .62, .64, .58, .72]}
LAG = {k: 2253 for k in SETTINGS}; LAG[2] = -3747

def load(k):
    x, sr = sf.read(RAW + f'{k}.wav', dtype='float32'); assert sr == SR
    return x if x.ndim == 1 else x[:, 0]

EDGES = 1000 * 2 ** (np.arange(-14.5, 12.0, 1) / 3)    # bandas de 1/3 de oitava ~45 Hz..17 kHz
CENT = np.sqrt(EDGES[:-1] * EDGES[1:])
def bands(x):
    n = 4096; w = np.hanning(n); P = np.zeros(n // 2 + 1)
    for i in range(0, len(x) - n, n // 2): P += np.abs(np.fft.rfft(x[i:i+n] * w)) ** 2
    f = np.fft.rfftfreq(n, 1 / SR)
    return np.array([10 * np.log10(P[(f >= a) & (f < b)].sum() + 1e-12) for a, b in zip(EDGES[:-1], EDGES[1:])])
def env(x, fr=480):
    m = len(x) // fr
    return 10 * np.log10(np.mean(x[:m*fr].reshape(m, fr) ** 2, 1) + 1e-10)

class Renderer:
    def __init__(self, segs, os_log2=1):
        self.segs = segs
        args = [EXE, RAW + '1.wav', str(os_log2)]
        for s, d in segs: args += [str(s), str(d)]
        self.p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.n = sum(int(d * SR) for _, d in segs)
    def render(self, theta, knobsets):
        line = ",".join(f"{v:.6g}" for v in theta) + ";" + "|".join(",".join(f"{v:.4f}" for v in k) for k in knobsets) + "\n"
        self.p.stdin.write(line.encode()); self.p.stdin.flush()
        tot = self.n * len(knobsets) * 4; b = b''
        while len(b) < tot: b += self.p.stdout.read(tot - len(b))
        x = np.frombuffer(b, np.float32).reshape(len(knobsets), self.n)
        return x
