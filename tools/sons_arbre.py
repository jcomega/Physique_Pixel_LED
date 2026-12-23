#!/usr/bin/env python3
"""Sons d'arbre écrasé (AVENTURE), calculés (originaux, libres de droits). Python standard seulement.

Usage :  python3 tools/sons_arbre.py <dossier de sortie>
WAV PCM 16 bits mono 22050 Hz, trois variantes (hasard à graine fixe). La variante retenue va dans sdcard/sons/arbre.wav,
puis python3 tools/catalogue_sons.py.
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


def ajouter(s, t, morceau, amp, attaque=0.001, chute=0.02):
    d = int(t * F)
    for k, v in enumerate(morceau):
        if d + k >= len(s): break
        x = k / F
        s[d + k] += amp * v * min(1, x / attaque) * math.exp(-x / chute)


def craquement(s, rng, debut, duree, nombre, amp):
    for _ in range(nombre):  # éclats de bois secs, de plus en plus serrés
        t = debut + duree * rng.random() ** 0.6
        ajouter(s, t, bruit(rng, 0.03, 600, 5000), amp * rng.uniform(0.35, 1), 0.0005, rng.uniform(0.002, 0.009))


def choc(s, t, f, amp):
    n = int(0.3 * F); ph = 0
    for k in range(n):
        ph += 2 * math.pi * f * (1 - 0.4 * k / n) / F
        i = int(t * F) + k
        if i < len(s): s[i] += amp * math.sin(ph) * math.exp(-k / F / 0.07) * min(1, k / 40)


def ecrire(nom, s):
    s = s[:]
    for k in range(min(len(s), 600)):  # fin sans clic
        s[-1 - k] *= k / 600
    m = max(abs(v) for v in s)
    data = b"".join(struct.pack("<h", int(v / m * 0.85 * 32767)) for v in s)
    with wave.open(str(SORTIE / nom), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(F); w.writeframes(data)


rng = random.Random(1222)
# a : écrasement sec et court
s = [0.0] * int(0.6 * F)
craquement(s, rng, 0.0, 0.18, 34, 1.0)
choc(s, 0.14, 110, 0.7)
ajouter(s, 0.15, bruit(rng, 0.4, 900, 6000), 0.5, 0.02, 0.11)
ecrire("arbre_a.wav", s)
# b : le tronc craque, puis l'arbre tombe dans son feuillage
s = [0.0] * int(1.1 * F)
craquement(s, rng, 0.0, 0.35, 26, 0.9)
ajouter(s, 0.28, bruit(rng, 0.6, 1200, 7000), 0.55, 0.25, 0.16)
choc(s, 0.55, 80, 1.0)
ajouter(s, 0.56, bruit(rng, 0.5, 700, 5000), 0.7, 0.01, 0.12)
ecrire("arbre_b.wav", s)
# c : grosse branche qui casse net
s = [0.0] * int(0.75 * F)
ajouter(s, 0.0, bruit(rng, 0.08, 300, 4000), 1.0, 0.0005, 0.018)
craquement(s, rng, 0.05, 0.25, 22, 0.7)
choc(s, 0.02, 170, 0.6)
choc(s, 0.28, 90, 0.8)
ajouter(s, 0.28, bruit(rng, 0.45, 800, 5500), 0.55, 0.03, 0.1)
ecrire("arbre_c.wav", s)
