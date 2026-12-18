#!/usr/bin/env python3
"""Tient à jour la base de données des sons : sdcard/sons/catalogue.csv (une ligne par son).

Usage :  python3 tools/catalogue_sons.py [dossier sons de la microSD]
         ex. : python3 tools/catalogue_sons.py /Volumes/DATA/sons

- Calculé à chaque passage : durée, niveau (200 ms les plus forts, en dB au-dessus de 500 Hz : ce
  que rend un petit haut-parleur ; sous -25 = sans doute inaudible sur la table), jeux qui
  l'utilisent (cherchés dans src/ et lib/), présence dans le projet et sur la microSD.
- Écrit à la main et toujours conservé : categorie, source, licence, note.
- Son disparu : sa ligne reste (colonnes projet et microsd à « non »).
- Sans microSD en argument, la colonne microsd et les mesures des sons absents du projet restent.
Python standard seulement. Les sons de COURT-CIRCUIT, calculés par la carte, n'y sont pas.
"""
import array
import csv
import math
import re
import sys
import wave
from pathlib import Path

RACINE = Path(__file__).resolve().parent.parent
PROJET = RACINE / "sdcard" / "sons"
CATALOGUE = PROJET / "catalogue.csv"
COLONNES = ["fichier", "categorie", "duree_s", "niveau_db", "utilise_par", "projet", "microsd", "source", "licence", "note"]


def mesurer(chemin):
    with wave.open(str(chemin)) as w:
        freq, canaux, n = w.getframerate(), w.getnchannels(), w.getnframes()
        if w.getsampwidth() != 2:
            raise ValueError("pas en 16 bits")
        x = array.array("h", w.readframes(n))[::canaux]
    a, y, avant, bloc, somme, blocs = math.exp(-2 * math.pi * 500 / freq), 0.0, 0, freq // 50, 0.0, []
    for i, v in enumerate(x, 1):
        y = a * (y + v - avant)
        avant = v
        somme += y * y
        if i % bloc == 0:
            blocs.append(math.sqrt(somme / bloc) / 32768)
            somme = 0.0
    fort = sum(sorted(blocs, reverse=True)[:10]) / 10
    return f"{n / freq:.2f}", f"{20 * math.log10(max(fort, 1e-5)):.0f}"


def usages():
    """{nom de fichier: {jeux}} d'après les chemins « /sons/… » et les constantes de sons.h."""
    textes = {f: f.read_text(encoding="utf-8") for d in ("src", "lib") for f in (RACINE / d).rglob("*")
              if f.suffix in (".cpp", ".h") and "diagnostics" not in f.parts}
    def jeu(f):
        return f.parent.name if "jeux" in f.parts else "menu"
    resultat, constantes = {}, {}
    for f, texte in textes.items():
        code = re.sub(r"//.*", "", texte)
        if f.name == "sons.h":
            constantes = dict(re.findall(r'(\w+) = "/sons/([^"]+\.wav)"', code))
            continue
        for nom in re.findall(r'"/sons/([^"]+\.wav)"', code):
            resultat.setdefault(nom, set()).add(jeu(f))
    for f, texte in textes.items():
        for c, nom in constantes.items():
            if re.search(rf"\bsons::{c}\b", re.sub(r"//.*", "", texte)):
                resultat.setdefault(nom, set()).add(jeu(f))
    return resultat


def wavs(dossier):
    return {str(f.relative_to(dossier)): f for f in dossier.rglob("*.wav") if not f.name.startswith("._")}


def main():
    carte = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    if carte and not carte.is_dir():
        sys.exit(f"Dossier introuvable : {carte}")
    lignes = {}
    if CATALOGUE.exists():
        with CATALOGUE.open(encoding="utf-8", newline="") as f:
            lignes = {l["fichier"]: l for l in csv.DictReader(f)}
    projet, sd, utilise = wavs(PROJET), wavs(carte) if carte else {}, usages()
    for nom in sorted(set(lignes) | set(projet) | set(sd) | set(utilise)):
        l = lignes.setdefault(nom, {c: "" for c in COLONNES} | {"fichier": nom, "microsd": "?"})
        fichier = projet.get(nom) or sd.get(nom)
        if fichier:
            try:
                l["duree_s"], l["niveau_db"] = mesurer(fichier)
            except (wave.Error, ValueError, EOFError) as e:
                print(f"{nom} : illisible par la table ({e})")
        l["utilise_par"] = " ".join(sorted(utilise.get(nom, ())))
        l["projet"] = "oui" if nom in projet else "non"
        if carte:
            l["microsd"] = "oui" if nom in sd else "non"
        if l["utilise_par"] and l["microsd"] == "non":
            print(f"ATTENTION : {nom} est utilisé ({l['utilise_par']}) mais absent de la microSD")
    with CATALOGUE.open("w", encoding="utf-8", newline="") as f:
        sortie = csv.DictWriter(f, COLONNES, lineterminator="\n")
        sortie.writeheader()
        sortie.writerows(lignes[n] for n in sorted(lignes, key=lambda n: ("/" in n, n)))
    print(f"{len(lignes)} sons, dont {sum(bool(l['utilise_par']) for l in lignes.values())} utilisés : {CATALOGUE.relative_to(RACINE)}")


if __name__ == "__main__":
    main()
