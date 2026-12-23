#!/usr/bin/env python3
"""Sons du volcan (AVENTURE), calculés (originaux, libres de droits). Python standard seulement.

Usage :  python3 tools/sons_volcan.py <dossier de sortie>
WAV PCM 16 bits mono 22050 Hz, deux variantes de chacun (hasard à graine fixe) : boule de feu qui tombe (1,2 s, la durée
de l'annonce), chef détruit, monde sauvé. Retenues (les trois variantes b) : boule_feu.wav, chef_detruit.wav et
monde_sauve.wav dans sdcard/sons/, puis python3 tools/catalogue_sons.py.
"""
import math, random, struct, sys, wave
from pathlib import Path

F = 22050
SORTIE = Path(sys.argv[1])
SORTIE.mkdir(parents=True, exist_ok=True)


def passe_bas(s, fc):
    a = 1 - math.exp(-2 * math.pi * fc / F); y = 0; out = []
    for v in s:
        y += a * (v - y); out.append(y)
    return out


def bruit(rng, duree, bas, haut):
    s = [rng.uniform(-1, 1) for _ in range(int(duree * F))]
    b = passe_bas(s, haut)
    return [v - w for v, w in zip(b, passe_bas(b, bas))]


def vide(duree):
    return [0.0] * int(duree * F)


def ajouter(s, t, morceau, amp, attaque=0.001, chute=0.02):
    d = int(t * F)
    for k, v in enumerate(morceau):
        if d + k >= len(s): break
        x = k / F
        s[d + k] += amp * v * min(1, x / attaque) * math.exp(-x / chute)


def glisse(s, t, duree, f0, f1, amp, forme=math.sin, enveloppe=lambda x: 1, vibrato=0):
    ph = 0; n = int(duree * F)
    for k in range(n):
        x = k / n
        ph += 2 * math.pi * f0 * (f1 / f0) ** x * (1 + vibrato * math.sin(2 * math.pi * 9 * k / F)) / F
        i = int(t * F) + k
        if i < len(s): s[i] += amp * forme(ph) * enveloppe(x) * min(1, k / 80, (n - k) / 200)


def cuivre(ph):
    return sum(math.sin(h * ph) / h for h in range(1, 7)) * 0.6


def note(s, t, duree, midi, amp, forme=cuivre):
    f = 440 * 2 ** ((midi - 69) / 12)
    glisse(s, t, duree, f, f, amp, forme, lambda x: math.exp(-1.6 * x))


def cordes(s, t, midi, amp, duree=1.2):  # corde pincée, façon harpe (Karplus-Strong)
    n = int(F / (440 * 2 ** ((midi - 69) / 12)))
    rng = random.Random(midi)
    boucle = [rng.uniform(-1, 1) for _ in range(n)]
    for k in range(int(duree * F)):
        v = boucle[k % n]
        boucle[k % n] = 0.498 * (v + boucle[(k + 1) % n])
        i = int(t * F) + k
        if i < len(s): s[i] += amp * v


def ecrire(nom, s):
    s = s[:]
    for k in range(min(len(s), 600)):  # fin sans clic
        s[-1 - k] *= k / 600
    m = max(abs(v) for v in s)
    data = b"".join(struct.pack("<h", int(v / m * 0.85 * 32767)) for v in s)
    with wave.open(str(SORTIE / nom), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(F); w.writeframes(data)


rng = random.Random(1223)

# Boule de feu a : sifflement qui descend, puis petit impact
s = vide(1.5)
glisse(s, 0, 1.2, 1900, 450, 0.5, enveloppe=lambda x: 0.25 + 0.75 * x, vibrato=0.02)
ajouter(s, 1.18, bruit(rng, 0.3, 100, 1800), 1.6, 0.002, 0.07)
ecrire("boule_a.wav", s)
# Boule de feu b : souffle de flammes qui grossit, puis « pouf »
s = vide(1.6)
souffle = bruit(rng, 1.2, 300, 2200)
for k in range(len(souffle)):
    x = k / len(souffle)
    s[k] = souffle[k] * x * x * (1 + 0.5 * math.sin(2 * math.pi * 23 * k / F)) * 1.3
glisse(s, 0.2, 1.0, 700, 250, 0.25, enveloppe=lambda x: x)
ajouter(s, 1.18, bruit(rng, 0.4, 60, 900), 3.0, 0.004, 0.11)
ecrire("boule_b.wav", s)

# Chef a : grosse explosion grave, puis débris
s = vide(1.8)
ajouter(s, 0.0, bruit(rng, 1.6, 40, 900), 3.0, 0.002, 0.4)
ajouter(s, 0.0, bruit(rng, 0.3, 800, 6000), 0.9, 0.001, 0.05)
glisse(s, 0, 0.9, 110, 35, 1.2, enveloppe=lambda x: math.exp(-3 * x))
for _ in range(30):
    ajouter(s, 0.2 + 1.2 * rng.random() ** 1.5, bruit(rng, 0.05, 700, 4000), rng.uniform(0.15, 0.5), 0.001, 0.012)
ecrire("chef_a.wav", s)
# Chef b : trois explosions qui se suivent, la dernière plus forte, avec le métal qui casse
s = vide(2.0)
for t, amp in [(0.0, 1.4), (0.28, 1.6), (0.65, 3.0)]:
    ajouter(s, t, bruit(rng, 1.2, 50, 1200), amp, 0.002, 0.1 if t < 0.6 else 0.35)
    glisse(s, t, 0.4, 130, 45, amp * 0.4, enveloppe=lambda x: math.exp(-3 * x))
for f in (523, 787, 1171):
    glisse(s, 0.67, 0.6, f, f * 0.94, 0.16, enveloppe=lambda x: math.exp(-5 * x))
ecrire("chef_b.wav", s)

# Monde sauvé a : fanfare
s = vide(3.4)
for t, d, m in [(0.0, 0.18, 67), (0.2, 0.18, 72), (0.4, 0.18, 76), (0.6, 0.45, 79), (1.1, 0.2, 76), (1.35, 1.8, 84)]:
    note(s, t, d, m, 0.6)
for m in (60, 64, 67):
    note(s, 1.35, 1.8, m, 0.28)
for t, m in [(0.0, 48), (0.6, 43), (1.35, 48)]:
    note(s, t, 0.5 if t < 1 else 1.8, m, 0.4)
ecrire("victoire_a.wav", s)
# Monde sauvé b : harpe qui monte, puis accord et clochettes
s = vide(3.6)
for k, m in enumerate([48, 55, 60, 64, 67, 72, 76, 79, 84]):
    cordes(s, k * 0.11, m, 0.55)
for m in (60, 67, 72, 76, 84):
    cordes(s, 1.2, m, 0.5, 2.3)
for k, m in enumerate([91, 88, 96, 91, 100]):
    glisse(s, 1.5 + 0.2 * k, 0.8, 440 * 2 ** ((m - 69) / 12), 440 * 2 ** ((m - 69) / 12), 0.12, enveloppe=lambda x: math.exp(-5 * x))
ecrire("victoire_b.wav", s)
