# Confere a função de transferência derivada (ts_coeffs.txt) contra a simulação nodal (MNA)
# do circuito do tone stack. Rode depois de derive_tonestack.py.
import numpy as np
# Circuito TMB (Fender/Marshall): Vin -R4- A ; A -C2- X ; A -C3- Y ; Vin -C1- T
# treble pot: T -(t*R1)- W(saida) -((1-t)*R1)- X ; bass: X -(l*R2)- Y ; mid: Y -(m*R3)- GND
def mna(f, t, m, l, R1,R2,R3,R4,C1,C2,C3):
    s = 2j*np.pi*f
    # nos: 0=A,1=X,2=Y,3=T,4=W ; Vin=1 fonte ideal
    Y = np.zeros((5,5),complex); I = np.zeros(5,complex)
    def adm(a,b,y):
        if a>=0: Y[a,a]+=y
        if b>=0: Y[b,b]+=y
        if a>=0 and b>=0: Y[a,b]-=y; Y[b,a]-=y
    def src(a,y):  # elemento entre no a e Vin(=1)
        Y[a,a]+=y; I[a]+=y*1.0
    eps=1e-3
    src(0,1/R4); adm(0,1,s*C2); adm(0,2,s*C3); src(3,s*C1)
    adm(3,4,1/max(t*R1,eps)); adm(4,1,1/max((1-t)*R1,eps)); adm(1,2,1/max(l*R2,eps)); adm(2,-1,1/max(m*R3,eps))
    return np.linalg.solve(Y,I)[4]
fender=(250e3,250e3,10e3,100e3,250e-12,0.1e-6,0.047e-6)
marshall=(220e3,1e6,22e3,33e3,470e-12,22e-9,22e-9)
import re
code=open('ts_coeffs.txt').read()
def derived(f,t,m,l,R1,R2,R3,R4,C1,C2,C3):
    env=dict(t=t,m=m,l=l,R1=R1,R2=R2,R3=R3,R4=R4,C1=C1,C2=C2,C3=C3); exec(code.replace(';',''),{},env)
    s=2j*np.pi*f
    return sum(env[f'n{k}']*s**k for k in range(4))/sum(env[f'd{k}']*s**k for k in range(4))
worst=0
for vals in (fender,marshall):
  for t,m,l in [(0.5,0.5,0.5),(0.1,0.9,0.2),(0.9,0.1,0.95),(0.5,0.05,0.05),(0.99,0.99,0.99)]:
    for f in np.geomspace(20,20000,40):
      worst=max(worst,abs(20*np.log10(abs(mna(f,t,m,l,*vals)))-20*np.log10(abs(derived(f,t,m,l,*vals)))))
print("derivada x circuito: %.6f dB"%worst)
for name,vals in (("fender",fender),("marshall",marshall)):
  print(name, " ".join("%.1f"%(20*np.log10(abs(derived(f,.5,.5,.5,*vals)))) for f in (50,100,250,500,1000,2000,5000,10000)))
