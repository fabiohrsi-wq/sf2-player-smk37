#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Mede o motor no computador: afinacao, volume entre timbres, saturacao, laco, vozes, ajustes extremos."""
import ctypes as C, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
APP = Path(__file__).resolve().parents[1]
so = Path(tempfile.mkdtemp()) / "sf.so"
subprocess.check_call(["cc", "-O2", "-shared", "-fPIC", "-std=c99", "-DPLAT_HOST", "-ffp-contract=off", "-o", so, APP / "dsp/sf.c"])
L = C.CDLL(str(so))
for f in ("sf_bend",): getattr(L, f).argtypes = [C.c_float]
bank = (C.c_uint8 * 64)()
img = (APP / "assets/fabrica.bank").read_bytes()
buf = C.create_string_buffer(img, len(img) + 8); adr = (C.addressof(buf) + 7) & ~7; C.memmove(adr, img, len(img))
assert L.sf_open(bank, C.c_void_p(adr), len(img)) == 0
npre = int.from_bytes(img[12:14], "little")
name = [(img[48 + 36 * i:62 + 36 * i].split(b"\0")[0] + b" " + img[62 + 36 * i:76 + 36 * i].split(b"\0")[0]).decode("latin1") for i in range(npre)]
drum = [img[48 + 36 * i + 29] for i in range(npre)]
class Fx(C.Structure): _fields_ = [(k, C.c_uint8) for k in "rev type size pre bri lo mi hi cmp cho dl dtime".split()]
DRY = Fx(0, 2, 50, 20, 50, 50, 50, 50, 0, 0, 0, 50)
def E(*v): return (C.c_int8 * 8)(*(list(v) + [0] * (8 - len(v))))
def start(p, fx=DRY, e=E()): L.sf_init(); L.sf_part(0, bank, p, e, 100); L.sf_fx_set(C.byref(fx))
def run(sec):
    n = int(sec * 44100) // 64 * 64; o = (C.c_int32 * (2 * n))(); L.sf_render(o, n, 4096)
    return np.frombuffer(o, np.int32).reshape(-1, 2) / 8388608.0
bad = 0
def ok(c, t):
    global bad
    print(("  ok    " if c else "  FALHA ") + t); bad += not c
def cents(x, f0):
    w = np.hanning(len(x)); n = 1 << 18; X = np.abs(np.fft.rfft(x * w, n)); f = np.fft.rfftfreq(n, 1 / 44100); best = None; tot = 0; acc = 0
    for h in range(1, 7):                    # media ponderada dos harmonicos
        a, b = f0 * h * 2 ** (-70 / 1200), f0 * h * 2 ** (70 / 1200); i0, i1 = np.searchsorted(f, [a, b])
        if i1 >= len(X) - 1 or b > 12000: break
        k = i0 + np.argmax(X[i0:i1]); m = X[k] ** 2; acc += m * 1200 * np.log2(f[k] / (f0 * h)); tot += m
    return acc / max(tot, 1e-30)
lv = []
for p in range(npre):
    if drum[p]: start(p); L.sf_note_on(0, 38, 100); x = run(0.4); lv.append(20 * np.log10(np.sqrt((x[:8820] ** 2).mean()) + 1e-9)); continue
    ce, rm = [], []
    for note in range(36, 90, 3):
        start(p); L.sf_note_on(0, note, 100); x = run(1.0).mean(1); s = x[1300:15000] if name[p].startswith('Pizz') else x[8820:8820 + 22050]
        if np.sqrt((s ** 2).mean()) < 1e-5: continue
        ce.append((note, cents(s, 440 * 2 ** ((note - 69) / 12)))); rm.append(20 * np.log10(np.sqrt((x[:30000] ** 2).mean()) + 1e-9))
    lv.append(float(np.median(rm))); w = max(ce, key=lambda t: abs(t[1]))
    ok(abs(w[1]) < (35 if 'Coro' in name[p] else 55 if 'Pizz' in name[p] else 25) and np.median([abs(c[1]) for c in ce]) < 12, f"{name[p]:22s} afinacao: mediana {np.median([c[1] for c in ce]):+5.1f}, pior {w[1]:+5.1f} cents (nota {w[0]}); volume {lv[-1]:6.1f} dB")
print("  volumes", " ".join(f"{v:.0f}" for v in lv)); ok(max(lv) - min(lv) < 14, f"volumes entre timbres: {max(lv) - min(lv):.1f} dB de diferenca")
# laco: uma nota longa nao pulsa; o piano decai
for p in (4, 5, 6, 8, 9, 10, 11, 12):
    start(p); L.sf_note_on(0, 60, 100); x = run(6).mean(1)[44100 * 2:]; e = 20 * np.log10(np.sqrt((x[:len(x) // 4410 * 4410].reshape(-1, 4410) ** 2).mean(1)) + 1e-9); ok(e.std() < 2.6 and e.max() - e.min() < 11, f"{name[p]:22s} nota longa: oscila {e.std():.1f} dB, queda {e[:5].mean() - e[-5:].mean():+.1f} dB em 4 s")
for p in (0, 1):
    start(p); L.sf_note_on(0, 60, 100); x = run(8).mean(1); d = [20 * np.log10(np.sqrt((x[int(t * 44100):int((t + .3) * 44100)] ** 2).mean()) + 1e-9) for t in (0.1, 1, 3, 6)]; ok(d[0] > d[1] > d[2] > d[3] and 8 < d[0] - d[3] < 80, f"{name[p]} decai: " + " ".join(f"{v:.0f}" for v in d) + " dB em 0,1/1/3/6 s")
# tudo ao mesmo tempo, forte, com todos os efeitos
hot = Fx(100, 2, 100, 50, 100, 100, 100, 100, 100, 100, 100, 100); worst = 0
for p in range(npre):
    start(p, hot)
    for k in range(40): L.sf_note_on(0, 36 + k, 127)
    x = run(2.0); worst = max(worst, np.abs(x).max()); assert L.sf_active() <= 28
    L.sf_all_off(); x = run(1.0); worst = max(worst, np.abs(x).max())
ok(np.isfinite(worst) and worst < 1.0, f"40 notas fortes com todos os efeitos no maximo: pico {worst:.3f} do fundo de escala")
# o reverb e o delay morrem (nada realimenta para sempre)
for ty in range(4):
    start(0, Fx(100, ty, 100, 100, 100, 50, 50, 50, 0, 0, 100, 100)); L.sf_note_on(0, 60, 127); run(0.3); L.sf_all_off(); a = np.abs(run(1.0)).max(); run(18); b = np.abs(run(1.0)).max()
    ok(b < a * 0.01, f"cauda do reverb {['Room', 'Stage', 'Hall', 'Plate'][ty]} no maximo: some ({20 * np.log10(b / a + 1e-9):.0f} dB em 19 s)")
start(0); ok(np.abs(run(0.5)).max() == 0, "silencio absoluto parado")
# envelope: ataque, release e sustain obedecem
start(6, DRY, E(60)); L.sf_note_on(0, 60, 110); x = np.abs(run(2)).max(1); t = np.argmax(x > 0.5 * x.max()) / 44100; start(6); L.sf_note_on(0, 60, 110); y = np.abs(run(2)).max(1); u = np.argmax(y > 0.5 * y.max()) / 44100
ok(t > u + 0.15, f"attack maior atrasa a subida: {u * 1000:.0f} -> {t * 1000:.0f} ms")
def tail(e): start(6, DRY, e); L.sf_note_on(0, 60, 110); run(1); L.sf_note_off(0, 60); return np.sqrt((run(0.6)[13230:] ** 2).mean())
ok(tail(E(0, 0, 0, -60)) < tail(E()) < tail(E(0, 0, 0, 40)), "release menor corta, maior prolonga")
def bright(e): start(10, DRY, e); L.sf_note_on(0, 60, 110); x = run(1).mean(1); X = np.abs(np.fft.rfft(x)) ** 2; return (X[3000:].sum()) / X.sum()
ok(bright(E(0, 0, 0, 0, -40)) < bright(E()) * 0.5, "fechar o corte tira os agudos")
start(6); L.sf_note_on(0, 60, 110); run(1); L.sf_part(0, bank, 6, E(0, 0, 0, 0, -60), 100); run(0.1); a = run(0.5).mean(1); A = np.abs(np.fft.rfft(a)) ** 2; ok(A[700:].sum() / A.sum() < 0.02, "o corte muda a nota que ja esta soando")
# pedal, roda, oitavas extremas, notas repetidas
start(0); L.sf_sustain(1); L.sf_note_on(0, 60, 100); run(0.2); L.sf_note_off(0, 60); run(0.3); a = L.sf_active(); L.sf_sustain(0); run(3); ok(a >= 1 and L.sf_active() == 0, "pedal segura e solta")
start(6); L.sf_bend(2 ** (2 / 12)); L.sf_note_on(0, 60, 100); x = run(1).mean(1)[8820:30870]; ok(abs(cents(x, 440 * 2 ** (-7 / 12))) < 15, "pitch bend de 2 semitons afinado")
for p in range(npre):
    start(p, hot, E(100, 100, 100, 100, 100, 100, 100, 100))
    for k in (0, 1, 12, 64, 115, 127): L.sf_note_on(0, k, 127)
    x = run(0.5); assert np.isfinite(x).all() and np.abs(x).max() < 1
    start(p, hot, E(*[-100] * 8))
    for k in (0, 1, 12, 64, 115, 127): L.sf_note_on(0, k, 1)
    x = run(0.5); assert np.isfinite(x).all() and np.abs(x).max() < 1
ok(True, "notas e ajustes extremos em todos os timbres")
# estalos: o salto entre amostras no corte por falta de vozes e ao trocar de nota
start(6)
m = 0
for k in range(60): L.sf_note_on(0, 48 + (k * 7) % 36, 90); x = run(0.03)[:, 0]; m = max(m, np.abs(np.diff(x)).max())
start(6)
for k in range(8): L.sf_note_on(0, 48 + (k * 7) % 36, 90)
run(1); r = np.abs(np.diff(run(1)[:, 0])).max(); ok(m < r * 4, f"roubo de voz sem estalo (salto {m:.3f}, normal {r:.3f})")
print("SOM: " + ("tudo certo" if not bad else f"{bad} falha(s)")); sys.exit(bad != 0)
