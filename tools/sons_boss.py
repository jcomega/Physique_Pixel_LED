#!/usr/bin/env python3
"""Sons du boss final (AVENTURE), calculés (originaux, libres de droits). Python standard seulement.

Usage :  python3 tools/sons_boss.py <dossier de sortie>
WAV PCM 16 bits mono 22050 Hz, trois variantes de chacun (hasard à graine fixe), et ecoute.html pour les comparer.
Retenues par l'utilisateur (2026-12-29) : arrivee c, eventail b, visee b, couronne b, lave b, choc c, dans sdcard/sons/
sous le nom boss_<moment>.wav (boss_canon.wav : un vrai enregistrement, voir catalogue.csv), puis python3 tools/catalogue_sons.py.
"""
import base64, math, random, struct, sys, wave
from pathlib import Path

F = 22050
SORTIE = Path(sys.argv[1])
SORTIE.mkdir(parents=True, exist_ok=True)
rng = random.Random(1229)


def passe_bas(s, fc):
    a = 1 - math.exp(-2 * math.pi * fc / F); y = 0; out = []
    for v in s:
        y += a * (v - y); out.append(y)
    return out


def bruit(duree, bas, haut):
    b = passe_bas([rng.uniform(-1, 1) for _ in range(int(duree * F))], haut)
    return [v - w for v, w in zip(b, passe_bas(b, bas))]


def vide(duree):
    return [0.0] * int(duree * F)


def ajouter(s, t, morceau, amp, enveloppe):  # enveloppe(x en secondes)
    d = int(t * F)
    for k, v in enumerate(morceau):
        if d + k >= len(s): break
        s[d + k] += amp * v * enveloppe(k / F) * min(1, k / 30)


def coup(chute):
    return lambda x: math.exp(-x / chute)


def scie(ph):
    return sum(math.sin(h * ph) / h for h in range(1, 9)) * 0.6


def glisse(s, t, duree, f0, f1, amp, forme=math.sin, enveloppe=lambda x: 1, vibrato=0, fv=9):  # enveloppe(x de 0 à 1)
    ph = 0; n = int(duree * F)
    for k in range(n):
        x = k / n
        ph += 2 * math.pi * f0 * (f1 / f0) ** x * (1 + vibrato * math.sin(2 * math.pi * fv * k / F)) / F
        i = int(t * F) + k
        if i < len(s): s[i] += amp * forme(ph) * enveloppe(x) * min(1, k / 80, (n - k) / 200)


def metal(s, t, f, amp, duree=0.6):  # partiels d'une grosse plaque
    for r, a in ((1, 1), (1.51, 0.7), (2.27, 0.5), (3.13, 0.35)):
        glisse(s, t, duree, f * r, f * r * 0.98, amp * a, enveloppe=lambda x: math.exp(-5 * x))


def boum(s, t, amp, chute, f=130, haut=1800):
    ajouter(s, t, bruit(chute * 5, 70, haut), amp * 2.5, coup(chute))
    glisse(s, t, chute * 3, f, f * 0.35, amp * 0.6, enveloppe=lambda x: math.exp(-3 * x))


SONS = []  # (groupe, variante, description, fichier)


def ecrire(groupe, variante, description, s):
    m = max(abs(v) for v in s)
    s = [math.tanh(2.2 * v / m) for v in s]  # plus fort sur le petit haut-parleur
    for k in range(min(len(s), 600)):  # fin sans clic
        s[-1 - k] *= k / 600
    m = max(abs(v) for v in s)
    nom = f"boss_{groupe}_{variante}.wav"
    with wave.open(str(SORTIE / nom), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(F)
        w.writeframes(b"".join(struct.pack("<h", int(v / m * 0.85 * 32767)) for v in s))
    SONS.append((groupe, variante, description, nom))


# ---------- Arrivée (3 s) ----------
s = vide(3)
ajouter(s, 0, bruit(3, 90, 900), 2.2, lambda x: (x / 3) ** 1.5 * (1 + 0.6 * math.sin(2 * math.pi * 11 * x)))
glisse(s, 0.3, 2.5, 70, 190, 0.7, scie, lambda x: x, 0.03)
boum(s, 2.55, 1.6, 0.13)
ecrire("arrivee", "a", "la terre tremble, un moteur monte, puis un choc", s)
s = vide(3)
glisse(s, 0.1, 2.6, 260, 120, 0.9, scie, lambda x: math.sin(math.pi * x) ** 0.5, 0.06, 23)
ajouter(s, 0.1, bruit(2.6, 300, 2500), 1.3, lambda x: math.sin(math.pi * min(1, x / 2.6)) * (0.6 + 0.4 * math.sin(2 * math.pi * 23 * x)))
ecrire("arrivee", "b", "un rugissement de monstre mécanique", s)
s = vide(3)
for t in (0, 0.75, 1.5):
    glisse(s, t, 0.6, 330, 330, 0.6, scie, lambda x: 1 - 0.3 * x)
    glisse(s, t, 0.6, 233, 233, 0.5, scie, lambda x: 1 - 0.3 * x)
boum(s, 2.25, 1.8, 0.15)
ecrire("arrivee", "c", "une sirène d'alarme, trois fois, puis un choc", s)

# ---------- Éventail : trois obus d'un coup ----------
s = vide(0.8); boum(s, 0, 1.6, 0.11, 160, 2600)
ecrire("eventail", "a", "un gros coup de canon grave", s)
s = vide(0.8)
for k in range(3): boum(s, 0.07 * k, 1.2, 0.06, 210 + 40 * k, 3200)
ecrire("eventail", "b", "trois coups très rapprochés", s)
s = vide(0.8); boum(s, 0, 1.3, 0.09, 150, 2200); metal(s, 0.02, 410, 0.35, 0.6)
ecrire("eventail", "c", "un canon avec un écho de métal", s)

# ---------- Visée : 0,9 s, le temps du trait rouge ----------
s = vide(0.9); glisse(s, 0, 0.9, 420, 1700, 0.8, scie, lambda x: 0.3 + 0.7 * x)
ecrire("visee", "a", "une charge électrique qui monte", s)
s = vide(0.9)
for t in (0, 0.2, 0.37, 0.5, 0.6, 0.68, 0.75, 0.81, 0.86): glisse(s, t, 0.035, 1250, 1250, 0.8, scie)
ecrire("visee", "b", "des bips de plus en plus rapides", s)
s = vide(0.9)
glisse(s, 0, 0.55, 700, 900, 0.5, math.sin, lambda x: 0.4 + 0.6 * x, 0.04, 14)
glisse(s, 0.55, 0.35, 1400, 1400, 0.8, scie)
ecrire("visee", "c", "un sifflement, puis une note fixe quand le trait se fige", s)

# ---------- Tir du canon latéral ----------
s = vide(0.6); boum(s, 0, 1.3, 0.05, 320, 5000)
ecrire("canon", "a", "un tir sec et rapide", s)
s = vide(0.6); glisse(s, 0, 0.35, 1900, 220, 0.9, scie, lambda x: math.exp(-3 * x)); boum(s, 0, 0.6, 0.04, 250, 4000)
ecrire("canon", "b", "un rayon laser grave", s)
s = vide(0.6); boum(s, 0, 1.2, 0.05, 260, 3500)
ajouter(s, 0.05, bruit(0.5, 900, 4500), 0.9, coup(0.13))
ecrire("canon", "c", "un tir suivi du sifflement de l'obus", s)

# ---------- Couronne de huit obus ----------
s = vide(0.9)
for k in range(8): boum(s, 0.045 * k, 0.8, 0.035, 200 + 30 * k, 3500)
ecrire("couronne", "a", "huit petits tirs en roulement", s)
s = vide(0.9); glisse(s, 0, 0.7, 240, 900, 0.7, scie, lambda x: math.exp(-2.5 * x), 0.08, 30); boum(s, 0, 1.2, 0.09, 180, 2400)
ecrire("couronne", "b", "une onde de choc qui s'élargit", s)
s = vide(0.9); boum(s, 0, 1.1, 0.07, 170, 2600); metal(s, 0, 620, 0.5, 0.8)
ecrire("couronne", "c", "une cloche de métal frappée", s)

# ---------- La lave monte ----------
s = vide(2.4)
ajouter(s, 0, bruit(2.4, 120, 1100), 2.2, lambda x: math.sin(math.pi * min(1, x / 2.4)) ** 0.7)
for _ in range(16):
    t, f = rng.uniform(0.2, 2.1), rng.uniform(180, 420)
    glisse(s, t, 0.12, f, f * 2.2, 0.6, enveloppe=lambda x: 1 - x)
ecrire("lave", "a", "un grondement avec des bulles", s)
s = vide(2.4)
for t in (0, 0.8, 1.6): glisse(s, t, 0.7, 380, 640, 0.7, scie, lambda x: 0.9)
ajouter(s, 0, bruit(2.4, 120, 800), 1.0, lambda x: x / 2.4)
ecrire("lave", "b", "une alarme qui monte, trois fois", s)
s = vide(2.4)
ajouter(s, 0, bruit(2.4, 700, 5000), 1.3, lambda x: (x / 2.4) ** 1.2)
ajouter(s, 0, bruit(2.4, 80, 600), 2.4, lambda x: (x / 2.4) ** 0.6)
ecrire("lave", "c", "un souffle de vapeur qui enfle", s)

# ---------- Le boss heurte le tank ----------
s = vide(0.7); boum(s, 0, 1.3, 0.05, 150, 2500); metal(s, 0, 290, 0.6)
ecrire("choc", "a", "une grosse tôle frappée", s)
s = vide(0.7); boum(s, 0, 1.2, 0.04, 170, 3000)
ajouter(s, 0.04, bruit(0.6, 900, 5000), 1.2, lambda x: math.exp(-x / 0.16) * (0.5 + 0.5 * math.sin(2 * math.pi * 38 * x)))
ecrire("choc", "b", "un choc, puis du métal qui racle", s)
s = vide(0.7); boum(s, 0, 1.8, 0.09, 110, 1500)
ecrire("choc", "c", "un coup sourd et lourd", s)

TITRES = {"arrivee": "Le boss sort du cratère", "eventail": "Tir en éventail (chenilles)", "visee": "Trait rouge : il vise",
          "canon": "Tir du canon, juste après le trait rouge", "couronne": "Couronne de huit obus (tourelle)",
          "lave": "La lave monte (cœur)", "choc": "Le boss touche votre tank"}
html = ["""<!doctype html><html lang="fr"><meta charset="utf-8"><title>Sons du boss</title>
<style>body{font:17px system-ui;max-width:760px;margin:2em auto;padding:0 1em;background:#1b1716;color:#f2e9e2}
h2{font-size:1.1em;margin:1.6em 0 .4em;color:#ffb35c}label{display:flex;gap:.8em;align-items:center;padding:.35em 0}
button{font:inherit;padding:.35em 1em;border:0;border-radius:6px;background:#d8502c;color:#fff;cursor:pointer}
#choix{position:sticky;bottom:0;background:#2b2422;padding:.8em;margin-top:2em;border-radius:8px}</style>
<h1>Sons du boss final</h1><p>Écoutez, cochez votre préféré pour chaque moment, puis recopiez-moi la ligne du bas.</p>"""]
for g, titre in TITRES.items():
    html.append(f"<h2>{titre}</h2>")
    for groupe, v, d, nom in SONS:
        if groupe == g:
            b64 = base64.b64encode((SORTIE / nom).read_bytes()).decode()
            html.append(f'<label><button type="button" onclick="this.nextElementSibling.currentTime=0;this.nextElementSibling.play()">'
                        f'Écouter {v.upper()}</button><audio src="data:audio/wav;base64,{b64}"></audio>'
                        f'<input type="radio" name="{g}" value="{v.upper()}">{d}</label>')
html.append("""<div id="choix">Vos choix : <b id="l">aucun</b></div><script>
document.addEventListener("change",()=>{l.textContent=[...document.querySelectorAll("input:checked")].map(i=>i.name+" "+i.value).join(", ")})
</script></html>""")
(SORTIE / "ecoute.html").write_text("\n".join(html), encoding="utf-8")
