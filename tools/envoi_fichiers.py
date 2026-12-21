#!/usr/bin/env python3
"""Envoie par le Wi-Fi les fichiers modifiés vers la carte PixelLED (lib/noyau/envoi_fichiers.h).

Zones : « sd » = carte microSD (modèle : dossier sdcard/), « page » = page des téléphones en
LittleFS (dossier data/). Compare les empreintes MD5 du Mac et de la carte, puis n'envoie que les
fichiers nouveaux ou modifiés. Ne supprime rien sur la carte sans --supprimer (la carte SD peut
contenir des sons qui ne sont pas dans le dépôt). La carte doit être au menu (pas en partie).

Exemples :
  python3 tools/envoi_fichiers.py --essai          # montre ce qui changerait, n'envoie rien
  python3 tools/envoi_fichiers.py                  # envoie les deux zones
  python3 tools/envoi_fichiers.py --zone page      # seulement la page des téléphones
Mot de passe : ota_mdp de secrets.ini (le même que les mises à jour par le Wi-Fi).
"""
import argparse
import configparser
import hashlib
import json
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

RACINE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOSSIERS = {"sd": "sdcard", "page": "data"}


def ignorer(nom):
    return nom.startswith(".") or nom.endswith(".tmp") or nom == "System Volume Information"


def fichiers_locaux(dossier):
    """{chemin carte: (chemin Mac, taille, md5)}"""
    resultat = {}
    base = os.path.join(RACINE, dossier)
    for racine, dossiers, noms in os.walk(base):
        dossiers[:] = sorted(d for d in dossiers if not ignorer(d))
        for nom in sorted(noms):
            if ignorer(nom):
                continue
            chemin_mac = os.path.join(racine, nom)
            chemin = "/" + os.path.relpath(chemin_mac, base).replace(os.sep, "/")
            with open(chemin_mac, "rb") as f:
                contenu = f.read()
            resultat[chemin] = (chemin_mac, len(contenu), hashlib.md5(contenu).hexdigest())
    return resultat


class Carte:
    def __init__(self, hote, mot_de_passe):
        self.base = f"http://{hote}"
        self.mot_de_passe = mot_de_passe

    def demande(self, methode, adresse, parametres, corps=None, delai=60):
        url = f"{self.base}{adresse}?{urllib.parse.urlencode(parametres)}"
        req = urllib.request.Request(url, data=corps, method=methode)
        req.add_header("X-Mot-De-Passe", self.mot_de_passe)
        if corps is not None:
            req.add_header("Content-Type", "application/octet-stream")
        try:
            with urllib.request.urlopen(req, timeout=delai) as r:
                return r.status, r.read().decode("utf-8", "replace")
        except urllib.error.HTTPError as e:
            return e.code, e.read().decode("utf-8", "replace")

    def liste(self, zone, verifier):
        parametres = {"zone": zone}
        if verifier:
            parametres["verifier"] = "1"
        debut = time.time()
        while time.time() - debut < 300:
            code, texte = self.demande("GET", "/fichiers/liste", parametres)
            if code != 200:
                sys.exit(f"Liste {zone} refusée ({code}) : {texte}")
            donnees = json.loads(texte)
            if donnees.get("erreur"):
                sys.exit(f"Liste {zone} : {donnees['erreur']}")
            if not donnees.get("encours"):
                return {f["chemin"]: (f["taille"], f["md5"]) for f in donnees["fichiers"]}
            time.sleep(1)
        sys.exit(f"Liste {zone} : pas de réponse après 5 min")


def mot_de_passe():
    config = configparser.ConfigParser()
    if not config.read(os.path.join(RACINE, "secrets.ini")) or not config.has_option("secrets", "ota_mdp"):
        sys.exit("secrets.ini absent ou sans ota_mdp (modèle : secrets.ini.exemple)")
    return config.get("secrets", "ota_mdp").strip()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--hote", default="pixelled.local", help="adresse de la carte (défaut : pixelled.local)")
    p.add_argument("--zone", choices=["sd", "page", "tout"], default="tout")
    p.add_argument("--essai", action="store_true", help="montre ce qui changerait, n'envoie rien")
    p.add_argument("--supprimer", action="store_true", help="supprime de la carte ce qui n'est pas sur le Mac")
    p.add_argument("--verifier", action="store_true", help="la carte relit tous ses fichiers (sans son cache)")
    args = p.parse_args()

    carte = Carte(args.hote, mot_de_passe())
    erreurs = 0
    for zone in (["sd", "page"] if args.zone == "tout" else [args.zone]):
        locaux = fichiers_locaux(DOSSIERS[zone])
        print(f"== Zone {zone} ({DOSSIERS[zone]}/ : {len(locaux)} fichier(s)) : liste de la carte...")
        debut = time.time()
        distants = carte.liste(zone, args.verifier)
        print(f"   {len(distants)} fichier(s) sur la carte ({time.time() - debut:.1f} s)")
        a_envoyer = [c for c, (_, t, m) in locaux.items() if distants.get(c) != (t, m)]
        en_trop = sorted(c for c in distants if c not in locaux)
        for c in a_envoyer:
            print(f"   {'nouveau ' if c not in distants else 'modifié '} {c} ({locaux[c][1]} octets)")
        for c in en_trop:
            print(f"   {'à supprimer' if args.supprimer else 'seulement sur la carte (gardé)'} : {c}")
        if not a_envoyer and not (args.supprimer and en_trop):
            print("   rien à envoyer")
        if args.essai:
            continue
        total = sum(locaux[c][1] for c in a_envoyer)
        debut, envoye = time.time(), 0
        for i, c in enumerate(a_envoyer, 1):
            chemin_mac, taille, md5 = locaux[c]
            if taille == 0:
                print(f"   [{i}/{len(a_envoyer)}] {c} : fichier vide, ignoré")
                continue
            with open(chemin_mac, "rb") as f:
                contenu = f.read()
            t0 = time.time()
            code, texte = carte.demande("POST", "/fichiers/envoi", {"zone": zone, "chemin": c, "md5": md5}, contenu, 120)
            envoye += taille
            etat = "ok" if code == 200 else f"ÉCHEC ({code} : {texte})"
            erreurs += code != 200
            print(f"   [{i}/{len(a_envoyer)}] {c} : {etat}, {time.time() - t0:.1f} s ({envoye * 100 // max(total, 1)} %)")
        if args.supprimer:
            for c in en_trop:
                code, texte = carte.demande("POST", "/fichiers/supprimer", {"zone": zone, "chemin": c})
                erreurs += code != 200
                print(f"   supprimé {c} : {'ok' if code == 200 else f'ÉCHEC ({code} : {texte})'}")
        if a_envoyer:
            duree = time.time() - debut
            print(f"   {total / 1024:.0f} Ko envoyés en {duree:.1f} s ({total / 1024 / max(duree, 0.001):.0f} Ko/s)")
    if erreurs:
        sys.exit(f"{erreurs} erreur(s)")


if __name__ == "__main__":
    main()
