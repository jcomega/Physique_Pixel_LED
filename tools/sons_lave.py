#!/usr/bin/env python3
"""Sons de lave de LAVE RUSH, calculés (originaux, libres de droits). Python standard seulement.

Usage :  python3 tools/sons_lave.py <dossier de sortie>
WAV PCM 16 bits mono 22050 Hz, plusieurs variantes par son. Retenues (2026-12-21), copiées dans sdcard/sons :
lave_grondement_g2 -> lave_grondement.wav, brulure_b -> brulure.wav, vapeur_b -> vapeur.wav, perdu_b -> perdu.wav
(écartés : les bips d'alerte, alerte_a et alerte_b, et les grondements a à d, f). Hasard à graine fixe : mêmes fichiers à chaque passage (garder l'ordre des appels).
Après un changement : copier, puis python3 tools/catalogue_sons.py.
"""
import math, random, struct, sys, wave
from pathlib import Path

F = 22050
SORTIE = Path(sys.argv[1])
SORTIE.mkdir(exist_ok=True)


def ecrire(nom, s, crete=0.6):
    m = max(1e-9, max(abs(v) for v in s))
    data = b"".join(struct.pack("<h", int(max(-1, min(1, v / m * crete)) * 32767)) for v in s)
    with wave.open(str(SORTIE / nom), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(F); w.writeframes(data)


def passe_bas(s, fc):
    a = 1 - math.exp(-2 * math.pi * fc / F); y = 0; out = []
    for v in s:
        y += a * (v - y); out.append(y)
    return out


def passe_haut(s, fc):
    b = passe_bas(s, fc)
    return [v - w for v, w in zip(s, b)]


def bulle(s, debut, duree, f0, f1, amp):
    n = int(duree * F); ph = 0
    for k in range(n):
        i = debut + k
        if i >= len(s): break
        t = k / n
        f = f0 * (f1 / f0) ** t          # « bloup » qui monte
        ph += 2 * math.pi * f / F
        s[i] += amp * math.sin(ph) * math.sin(math.pi * t) ** 2


def boucle(s, fondu):
    # Fondu de la fin sur le début : boucle sans clic
    n = int(fondu * F); out = s[n:]
    for k in range(n):
        t = k / n
        out[len(out) - n + k] = out[len(out) - n + k] * (1 - t) + s[k] * t
    return out


def grondement(nom, duree, bulles_par_s, grave, rng):
    n = int((duree + 0.5) * F)
    bruit = [rng.uniform(-1, 1) for _ in range(n)]
    r = passe_bas(passe_bas(bruit, 90), 90)                  # grondement
    lent = passe_bas([rng.uniform(-1, 1) for _ in range(n)], 1.5)
    m = max(abs(v) for v in lent) or 1
    s = [v * grave * (0.7 + 0.3 * l / m) * 40 for v, l in zip(r, lent)]
    t = 0.05
    while t < duree + 0.4:
        bulle(s, int(t * F), rng.uniform(0.04, 0.12), rng.uniform(70, 140), rng.uniform(220, 480), rng.uniform(0.15, 0.45))
        t += rng.expovariate(bulles_par_s)
    ecrire(nom, boucle(s, 0.5), 0.5)


def brulure(nom, duree, souffle, rng):
    n = int(duree * F)
    bruit = [rng.uniform(-1, 1) for _ in range(n)]
    gres = passe_haut(bruit, 2500)                          # grésillement
    flam = passe_bas(bruit, 600)                            # souffle de flamme
    s = []
    for k in range(n):
        t = k / n
        env = min(1, t * 30) * (1 - t) ** 1.5
        crepite = 1 + (6 if rng.random() < 0.004 else 0)    # petits craquements
        s.append(env * (gres[k] * 0.8 * crepite + flam[k] * souffle * 3))
    # coup sourd au début
    for k in range(int(0.12 * F)):
        s[k] += 0.6 * math.sin(2 * math.pi * 70 * k / F) * (1 - k / (0.12 * F)) ** 2
    ecrire(nom, s, 0.7)


def notes(nom, suite, forme, vibrato=0.0, crete=0.6):
    s = []
    for f, d in suite:
        n = int(d * F); ph = 0
        for k in range(n):
            t = k / F
            fv = f * (1 + vibrato * math.sin(2 * math.pi * 6 * t) * min(1, t * 4))
            ph += 2 * math.pi * fv / F
            if forme == "carre": v = 0.6 if math.sin(ph) > 0 else -0.6
            elif forme == "scie": v = ((ph / (2 * math.pi)) % 1) * 2 - 1
            else: v = 2 / math.pi * math.asin(math.sin(ph))   # triangle
            env = min(1, k / (0.005 * F)) * min(1, (n - k) / (0.03 * F))
            s.append(v * env)
    ecrire(nom, passe_bas(s, 3000), crete)


def passe_bas_glissant(s, fc0, fc1):
    # Passe-bas dont la coupure glisse de fc0 à fc1 (jet qui monte)
    y = 0; out = []; n = len(s)
    for k, v in enumerate(s):
        fc = fc0 * (fc1 / fc0) ** (k / n)
        y += (1 - math.exp(-2 * math.pi * fc / F)) * (v - y); out.append(y)
    return out


def grondement_medium(nom, duree, bulles_par_s, souffle, rng):
    # Rendu par un petit haut-parleur : bulles dans les médiums (200 à 900 Hz), bande de bruit 300-1500 Hz
    # qui ondule lentement, quelques crépitements ; un peu de grave seulement
    n = int((duree + 0.5) * F)
    bruit = [rng.uniform(-1, 1) for _ in range(n)]
    bande = passe_bas(passe_haut(bruit, 300), 1500)
    grave = passe_bas(passe_bas([rng.uniform(-1, 1) for _ in range(n)], 120), 120)
    lent = passe_bas([rng.uniform(-1, 1) for _ in range(n)], 2)
    m = max(abs(v) for v in lent) or 1
    s = [b * souffle * (0.6 + 0.4 * l / m) + g * 12 for b, g, l in zip(bande, grave, lent)]
    t = 0.03
    while t < duree + 0.4:
        bulle(s, int(t * F), rng.uniform(0.03, 0.09), rng.uniform(200, 380), rng.uniform(500, 900), rng.uniform(0.2, 0.5))
        t += rng.expovariate(bulles_par_s)
    for _ in range(int(duree * 6)):  # crépitements
        i = rng.randrange(n - 200)
        for k in range(120):
            s[i + k] += rng.uniform(-0.5, 0.5) * (1 - k / 120) ** 2
    ecrire(nom, boucle(s, 0.5), 0.7)


def vapeur(nom, duree, chute, rng):
    # Jet de vapeur « pschhh » qui monte (bruit aigu, coupure qui glisse vers le haut) puis coupe net ;
    # chute : petit son qui tombe juste après (triangle 700 -> 280 Hz)
    n = int(duree * F)
    bruit = passe_haut([rng.uniform(-1, 1) for _ in range(n)], 900)
    jet = passe_bas_glissant(bruit, 1800, 7000)
    s = []
    for k in range(n):
        t = k / n
        env = min(1, t * 12) * (0.7 + 0.3 * t) * min(1, (n - k) / (0.015 * F))
        s.append(jet[k] * env)
    if chute:
        m = int(0.22 * F); ph = 0
        for k in range(m):
            t = k / m
            ph += 2 * math.pi * 700 * (280 / 700) ** t / F
            s.append(0.35 * (2 / math.pi * math.asin(math.sin(ph))) * (1 - t) ** 1.5)
    ecrire(nom, s, 0.7)


def blop(s, debut, duree, f0, f1, amp, rng):
    # Grosse bulle de lave : monte lentement en hauteur puis éclate (petit « pop » sourd)
    bulle(s, debut, duree, f0, f1, amp)
    i = debut + int(duree * F)
    m = int(0.025 * F)
    pop = passe_bas([rng.uniform(-1, 1) for _ in range(m)], 900)
    for k in range(m):
        if i + k < len(s): s[i + k] += amp * 3 * pop[k] * (1 - k / m) ** 2


def lave(nom, duree, blops_par_s, f0, f1, souffle, rng, crete=0.7):
    # Bulles épaisses qui éclatent sur un léger fond grave, sans aigus ni grésillement (f0, f1 : plages de
    # la note de départ et d'arrivée de chaque bulle, Hz)
    n = int((duree + 0.5) * F)
    bande = passe_bas(passe_haut([rng.uniform(-1, 1) for _ in range(n)], 150), 700)
    lent = passe_bas([rng.uniform(-1, 1) for _ in range(n)], 1.5)
    m = max(abs(v) for v in lent) or 1
    s = [b * souffle * (0.5 + 0.5 * l / m) for b, l in zip(bande, lent)]
    t = 0.03
    while t < duree + 0.4:
        blop(s, int(t * F), rng.uniform(0.07, 0.16), rng.uniform(*f0), rng.uniform(*f1), rng.uniform(0.25, 0.6), rng)
        t += rng.expovariate(blops_par_s)
    ecrire(nom, boucle(s, 0.5), crete)

def grondement_doux(nom, duree, sature, bulles, force, rng):
    # Grondement grave de la variante a, sans bruit dans les aigus (il grésillait) : le médium vient d'une
    # saturation douce du grondement (harmoniques, pas de souffle) et de bulles qui éclatent
    n = int((duree + 0.5) * F)
    r = passe_bas(passe_bas([rng.uniform(-1, 1) for _ in range(n)], 90), 90)
    lent = passe_bas([rng.uniform(-1, 1) for _ in range(n)], 1.5)
    m = max(abs(v) for v in lent) or 1
    mr = max(abs(v) for v in r) or 1
    s = [math.tanh(sature * v / mr) * (0.7 + 0.3 * l / m) for v, l in zip(r, lent)]
    t = 0.05
    while t < duree + 0.4:
        blop(s, int(t * F), rng.uniform(0.06, 0.13), rng.uniform(150, 260), rng.uniform(380, 650),
             rng.uniform(0.6, 1.0) * force, rng)
        t += rng.expovariate(bulles)
    ecrire(nom, boucle(s, 0.5), 0.7)


rng = random.Random(14)
grondement("lave_grondement_a.wav", 3.0, 3, 1.0, rng)     # surtout grondement, quelques bulles
grondement("lave_grondement_b.wav", 3.0, 9, 0.5, rng)     # bouillonnement
brulure("brulure_a.wav", 0.8, 0.3, rng)                   # grésillement sec
brulure("brulure_b.wav", 1.1, 1.0, rng)                   # flamme + grésillement
notes("alerte_a.wav", [(880, 0.09), (0, 0.06), (880, 0.09)], "carre", crete=0.45)
notes("alerte_b.wav", [(1046, 0.08), (0, 0.04), (784, 0.12)], "triangle", crete=0.5)
notes("perdu_a.wav", [(784, 0.16), (659, 0.16), (523, 0.16), (392, 0.5)], "carre", crete=0.45)
notes("perdu_b.wav", [(311, 0.3), (294, 0.3), (277, 0.3), (262, 0.9)], "scie", vibrato=0.012, crete=0.5)
# Deuxième série (2026-12-21) : grondement plus audible, jet de vapeur quand on perd un cœur dans la lave
rng = random.Random(21)
grondement_medium("lave_grondement_c.wav", 3.0, 10, 2.0, rng)  # bouillonnement médium
grondement_medium("lave_grondement_d.wav", 3.0, 16, 3.5, rng)  # plus dense, plus de souffle
vapeur("vapeur_a.wav", 0.7, False, rng)                          # pschhh seul
vapeur("vapeur_b.wav", 0.6, True, rng)                           # pschhh + son qui tombe
# Troisième série : lave sans grésillement (les crépitements de c et d ne faisaient pas lave)
rng = random.Random(31)
lave("lave_grondement_e.wav", 3.0, 8, (150, 250), (350, 600), 1.2, rng)  # blops moyens, peu de souffle
lave("lave_grondement_f.wav", 3.0, 5, (110, 180), (250, 420), 2.0, rng)  # plus lent, plus épais
# Quatrième série : la a avec du médium et des bulles, sans grésillement
rng = random.Random(51)
grondement_doux("lave_grondement_g2.wav", 3.0, 3.0, 4, 0.8, rng)  # retenue
grondement_doux("lave_grondement_h2.wav", 3.0, 4.0, 7, 1.0, rng)  # plus de bulles, plus saturée
print("ok")
