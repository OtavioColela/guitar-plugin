# Grava os parâmetros ajustados em Source/DSP/HighGainFit.h. makeup: leva o RMS do modelo (sem caixa) a TARGET dBFS.
import numpy as np, json, sys
from common import NAMES
th = np.array(json.load(open(sys.argv[1]))['theta'])
TARGET = -16.0
rms = json.load(open('level.json'))['rms'] if len(sys.argv) < 3 else float(sys.argv[2])
th[-1] = th[-1] + (TARGET - rms)
lines = ",\n".join(f"    {v:.6g}f /* {n} */" for n, v in zip(NAMES, th))
open('/home/claude/guitar-plugin/Source/DSP/HighGainFit.h', 'w').write(
    '#pragma once\n#include "HighGainModel.h"\n\n// Gerado por tools/hgfit/bake.py a partir do ajuste nas 23 gravações (não editar à mão).\n'
    'namespace gdsp::hg\n{\ninline const std::array<float, NumParams> fitted {\n' + lines + '\n};\n}\n')
print('makeup', th[-1])
