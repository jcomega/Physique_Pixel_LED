#!/usr/bin/env python3
"""Programme du Mac pour l'écran ASSISTANT de PixelLED (src/jeux/assistant/).

Se connecte à la carte, reçoit chaque enregistrement des micros, le range dans un fichier WAV
(hors du dépôt : les voix de la famille ne vont pas sur GitHub), demande à Mistral le texte et la
réponse (tools/essai_mistral.py, clé mistral_cle) et envoie sa voix à la carte, qui la dit.
La conversation est gardée tant que l'écran ASSISTANT reste ouvert.

  python3 tools/assistant.py                # à lancer, puis ouvrir ASSISTANT sur la table
Mot de passe : ota_mdp de secrets.ini. Arrêt : Ctrl-C.
"""
import argparse
import os
import array
import socket
import tempfile
import time
import wave

import essai_mistral as mistral
from envoi_fichiers import mot_de_passe

PORT = 8124
REPONSE_MAX = 30 * 24000 * 2  # octets, comme sur la carte
ECHANGES_GARDES = 10  # questions et réponses rappelées à Mistral


def voix_de(texte, chemin):
    """(fréquence, échantillons) de la réponse dite par Mistral, au plus fort sans saturer"""
    mistral.parler(texte, chemin)
    with wave.open(chemin) as f:
        if f.getnchannels() != 1 or f.getsampwidth() != 2:
            raise ValueError("voix reçue dans un format inattendu")
        frequence = f.getframerate()
        son = array.array("h", f.readframes(f.getnframes()))
    gain = min(4.0, 29000 / max(1, max(map(abs, son), default=1)))
    son = array.array("h", (int(e * gain) for e in son))
    return frequence, son.tobytes()[:REPONSE_MAX]


def traiter(liaison, chemin, dossier, historique):
    """Question -> texte, réponse -> voix, envoyée à la carte"""
    def erreur(texte):  # 21 caractères au plus, sans accent (écran de la carte)
        liaison.sendall(f"ERREUR {texte}\n".encode())

    try:
        question = mistral.transcrire(chemin)
        print(f"Question : {question}", flush=True)
        if not question:
            erreur("RIEN ENTENDU")
            return
        reponse = mistral.repondre(question, historique)
        print(f"Réponse : {reponse}", flush=True)
        frequence, son = voix_de(reponse, os.path.join(dossier, "reponse.wav"))
    except (Exception, SystemExit) as e:  # sys.exit() d'essai_mistral : erreur de Mistral
        print(f"Échec : {e}", flush=True)
        erreur("PAS DE REPONSE")
        return
    historique += [{"role": "user", "content": question}, {"role": "assistant", "content": reponse}]
    del historique[: -2 * ECHANGES_GARDES]
    liaison.sendall(f"VOIX {frequence} {len(son)}\n".encode() + son)


def servir(liaison, dossier):
    """Reçoit les enregistrements jusqu'à la coupure"""
    flux = liaison.makefile("rb")
    liaison.sendall(f"PIXELLED {mot_de_passe()}\n".encode())
    if flux.readline() != b"OK\n":
        raise ConnectionError("refusé par la carte (mot de passe ?)")
    print("Relié à la carte", flush=True)
    historique = []  # une liaison = l'écran ASSISTANT ouvert : le retour au menu efface tout
    while True:
        entete = flux.readline().split()
        if len(entete) != 3 or entete[0] != b"VOIX":
            raise ConnectionError("liaison coupée")
        frequence, taille = int(entete[1]), int(entete[2])
        donnees = flux.read(taille)
        if len(donnees) != taille:
            raise ConnectionError("enregistrement incomplet")
        chemin = os.path.join(dossier, time.strftime("voix_%Y%m%d_%H%M%S.wav"))
        with wave.open(chemin, "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(frequence)
            f.writeframes(donnees)
        print(f"Reçu {taille / 2 / frequence:.1f} s : {chemin}", flush=True)
        traiter(liaison, chemin, dossier, historique)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--hote", default="pixelled.local", help="adresse de la carte (défaut : pixelled.local)")
    p.add_argument("--dossier", default=os.path.join(tempfile.gettempdir(), "pixelled_voix"))
    args = p.parse_args()
    os.makedirs(args.dossier, exist_ok=True)
    print("En attente de l'écran ASSISTANT…", flush=True)
    while True:
        try:
            with socket.create_connection((args.hote, PORT), timeout=5) as liaison:
                # Carte éteinte sans prévenir : la coupure se voit quand même en ~30 s
                liaison.settimeout(None)
                liaison.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
                if hasattr(socket, "TCP_KEEPALIVE"):
                    liaison.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPALIVE, 15)
                    liaison.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPINTVL, 5)
                    liaison.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPCNT, 3)
                servir(liaison, args.dossier)
        except ConnectionRefusedError:
            pass  # la carte n'est pas sur l'écran ASSISTANT
        except OSError as e:
            print(f"Pas de liaison : {e}", flush=True)
        time.sleep(1)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
