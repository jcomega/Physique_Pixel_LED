#!/usr/bin/env python3
"""Essai de l'assistant vocal sur le Mac seul : voix -> texte -> réponse -> voix (Mistral).

  python3 tools/essai_mistral.py                        # dernier enregistrement de la table
  python3 tools/essai_mistral.py question.wav           # un enregistrement précis
  python3 tools/essai_mistral.py --texte "Pourquoi le ciel est bleu ?"
  python3 tools/essai_mistral.py --muet …               # sans jouer la réponse
Clé : mistral_cle de secrets.ini (hors de git). La voix et le texte partent chez Mistral.
"""
import argparse
import base64
import configparser
import glob
import json
import os
import ssl
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
import uuid

RACINE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
API = "https://api.mistral.ai/v1/"
DOSSIER = os.path.join(tempfile.gettempdir(), "pixelled_voix")  # comme tools/assistant.py
MODELE_ECOUTE = "voxtral-mini-latest"
MODELE_REPONSE = "mistral-small-latest"
MODELE_VOIX = "voxtral-mini-tts-latest"
VOIX = "fr_marie_neutral"
CONSIGNE = (
    "Tu es l'assistant d'une table de jeu familiale ; un enfant de 9 ans peut te parler. "
    "Réponds en français, en 1 ou 2 phrases courtes et simples (200 caractères au plus), "
    "adaptées à toute la famille. "
    "Ta réponse sera lue à voix haute : pas de liste, pas de symboles, pas d'émoji."
)


def cle():
    config = configparser.ConfigParser(interpolation=None)
    config.read(os.path.join(RACINE, "secrets.ini"))
    valeur = config.get("secrets", "mistral_cle", fallback="").strip()
    if not valeur:
        sys.exit("secrets.ini absent ou sans mistral_cle (modèle : secrets.ini.exemple)")
    return valeur


def contexte_tls():
    # Le Python de PlatformIO n'a pas les certificats : on prend ceux du Mac
    contexte = ssl.create_default_context()
    if os.path.exists("/etc/ssl/cert.pem"):
        contexte.load_verify_locations("/etc/ssl/cert.pem")
    return contexte


def appeler(adresse, corps, type_contenu="application/json"):
    demande = urllib.request.Request(
        API + adresse, data=corps, headers={"Authorization": "Bearer " + cle(), "Content-Type": type_contenu}
    )
    try:
        with urllib.request.urlopen(demande, timeout=60, context=contexte_tls()) as reponse:
            return json.load(reponse)
    except urllib.error.HTTPError as e:
        sys.exit(f"Mistral ({adresse}) : erreur {e.code} : {e.read()[:300].decode(errors='replace')}")


def transcrire(chemin):
    limite = uuid.uuid4().hex
    corps = bytearray()
    for nom, valeur in (("model", MODELE_ECOUTE), ("language", "fr")):
        corps += f'--{limite}\r\nContent-Disposition: form-data; name="{nom}"\r\n\r\n{valeur}\r\n'.encode()
    corps += (
        f'--{limite}\r\nContent-Disposition: form-data; name="file"; filename="voix.wav"\r\n'
        "Content-Type: audio/wav\r\n\r\n"
    ).encode()
    with open(chemin, "rb") as f:
        corps += f.read()
    corps += f"\r\n--{limite}--\r\n".encode()
    return appeler("audio/transcriptions", bytes(corps), f"multipart/form-data; boundary={limite}")["text"].strip()


def repondre(question, historique=()):
    """historique : messages précédents de la conversation"""
    corps = {
        "model": MODELE_REPONSE,
        "messages": [{"role": "system", "content": CONSIGNE}, *historique, {"role": "user", "content": question}],
        "max_tokens": 200,
    }
    return appeler("chat/completions", json.dumps(corps).encode())["choices"][0]["message"]["content"].strip()


def parler(texte, chemin):
    corps = {"model": MODELE_VOIX, "input": texte, "voice_id": VOIX, "response_format": "wav"}
    donnees = base64.b64decode(appeler("audio/speech", json.dumps(corps).encode())["audio_data"])
    with open(chemin, "wb") as f:
        f.write(donnees)


def chronometrer(nom, fonction, *arguments):
    debut = time.monotonic()
    resultat = fonction(*arguments)
    print(f"  ({nom} : {time.monotonic() - debut:.1f} s)")
    return resultat


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("fichier", nargs="?", help="enregistrement WAV (défaut : le dernier de la table)")
    p.add_argument("--texte", help="question écrite, sans enregistrement")
    p.add_argument("--muet", action="store_true", help="ne joue pas la réponse")
    args = p.parse_args()

    question = args.texte
    if not question:
        fichiers = sorted(glob.glob(os.path.join(DOSSIER, "voix_*.wav")))
        chemin = args.fichier or (fichiers[-1] if fichiers else None)
        if not chemin:
            sys.exit(f"Aucun enregistrement dans {DOSSIER}")
        print(f"Enregistrement : {chemin}")
        question = chronometrer("écoute", transcrire, chemin)
    print(f"Question : {question}")
    if not question:
        sys.exit("Rien entendu")
    reponse = chronometrer("réponse", repondre, question)
    print(f"Réponse : {reponse}")
    os.makedirs(DOSSIER, exist_ok=True)
    sortie = os.path.join(DOSSIER, "reponse.wav")
    chronometrer("voix", parler, reponse, sortie)
    print(f"Voix : {sortie}")
    if not args.muet:
        subprocess.run(["afplay", sortie], check=False)


if __name__ == "__main__":
    main()
