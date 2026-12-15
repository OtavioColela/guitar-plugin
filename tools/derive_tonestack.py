# Deriva simbolicamente (sympy) a função de transferência do tone stack TMB a partir das
# equações nodais do circuito. Gera ts_coeffs.txt, usado em Source/DSP/ToneStack.h.
import sympy as sp
s,t,m,l,R1,R2,R3,R4,C1,C2,C3 = sp.symbols('s t m l R1 R2 R3 R4 C1 C2 C3', positive=True)
A,X,Y,T,W = sp.symbols('A X Y T W')
Vin = 1
# impedancias dos potenciômetros
Rt, Rb, Rl, Rm = t*R1, (1-t)*R1, l*R2, m*R3
eqs = [
  sp.Eq((A-Vin)/R4 + (A-X)*s*C2 + (A-Y)*s*C3, 0),
  sp.Eq((T-Vin)*s*C1 + (T-W)/Rt, 0),
  sp.Eq((W-T)/Rt + (W-X)/Rb, 0),
  sp.Eq((X-A)*s*C2 + (X-W)/Rb + (X-Y)/Rl, 0),
  sp.Eq((Y-A)*s*C3 + (Y-X)/Rl + Y/Rm, 0),
]
sol = sp.solve(eqs, [A,X,Y,T,W], dict=True)[0]
H = sp.together(sol[W])
num, den = sp.fraction(H)
num = sp.Poly(sp.expand(num), s); den = sp.Poly(sp.expand(den), s)
print("grau num", num.degree(), "grau den", den.degree())
nc = [sp.factor(num.coeff_monomial(s**k)) for k in range(4)]
dc = [sp.factor(den.coeff_monomial(s**k)) for k in range(4)]
# remove fator comum t*(1-t)*l*m... dividindo pelo coeficiente comum
common = sp.gcd_list(nc+dc)
nc = [sp.expand(sp.cancel(c/common)) for c in nc]; dc = [sp.expand(sp.cancel(c/common)) for c in dc]
print("fator comum removido:", common)
with open('ts_coeffs.txt','w') as f:
    for k,c in enumerate(nc): f.write(f"n{k} = {sp.cxxcode(c)};\n")
    for k,c in enumerate(dc): f.write(f"d{k} = {sp.cxxcode(c)};\n")
