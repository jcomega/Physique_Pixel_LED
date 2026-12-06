#!/usr/bin/env python3
"""Convertit une image PNG en .raw pour PixelLED (format de lib/formats/raw.h).

.raw = largeur et hauteur (2 x 16 bits petit-boutistes), puis les pixels en RGB565
(16 bits petit-boutistes), ligne par ligne, de haut en bas.

Usage :  python3 tools/png2raw.py image.png [sortie.raw]
         (sortie par défaut : même nom, extension .raw)

PNG acceptés : couleurs 8 bits RGB ou RGBA, non entrelacés (cas courant). Les pixels
transparents deviennent noirs (fond de l'écran). Python standard seulement (pas de Pillow).
Exemple : icône de jeu 32 x 32 -> 2052 octets, à copier dans /jeux/<id>/icone.raw sur la SD.
"""
import struct
import sys
import zlib
from pathlib import Path


def lire_png(chemin):
    """Retourne (largeur, hauteur, pixels) ; pixels = liste de lignes de tuples (r, g, b, a)."""
    donnees = Path(chemin).read_bytes()
    if donnees[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("ce n'est pas un fichier PNG")
    pos, idat, entete = 8, b"", None
    while pos < len(donnees):
        taille, type_bloc = struct.unpack(">I4s", donnees[pos:pos + 8])
        contenu = donnees[pos + 8:pos + 8 + taille]
        if type_bloc == b"IHDR":
            entete = struct.unpack(">IIBBBBB", contenu)
        elif type_bloc == b"IDAT":
            idat += contenu
        elif type_bloc == b"IEND":
            break
        pos += 12 + taille
    largeur, hauteur, bits, couleur, _, _, entrelace = entete
    if bits != 8 or couleur not in (2, 6) or entrelace:
        raise ValueError("PNG non pris en charge (attendu : RGB ou RGBA 8 bits, non entrelacé) ; "
                         "le réenregistrer depuis un logiciel de dessin")
    canaux = 4 if couleur == 6 else 3
    brut = zlib.decompress(idat)
    largeur_ligne = largeur * canaux
    precedente = bytearray(largeur_ligne)
    lignes, pos = [], 0
    for _ in range(hauteur):
        filtre = brut[pos]
        ligne = bytearray(brut[pos + 1:pos + 1 + largeur_ligne])
        pos += 1 + largeur_ligne
        for i in range(largeur_ligne):  # filtres PNG (prédiction des octets)
            a = ligne[i - canaux] if i >= canaux else 0
            b = precedente[i]
            c = precedente[i - canaux] if i >= canaux else 0
            if filtre == 1:
                ligne[i] = (ligne[i] + a) & 0xFF
            elif filtre == 2:
                ligne[i] = (ligne[i] + b) & 0xFF
            elif filtre == 3:
                ligne[i] = (ligne[i] + (a + b) // 2) & 0xFF
            elif filtre == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                ligne[i] = (ligne[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        lignes.append([tuple(ligne[x * canaux:x * canaux + canaux]) + ((255,) if canaux == 3 else ())
                       for x in range(largeur)])
        precedente = ligne
    return largeur, hauteur, lignes


def en_raw(largeur, hauteur, lignes):
    sortie = bytearray(struct.pack("<HH", largeur, hauteur))
    for ligne in lignes:
        for r, g, b, a in ligne:
            if a < 128:  # transparent -> noir
                r = g = b = 0
            sortie += struct.pack("<H", ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    return bytes(sortie)


def main():
    if len(sys.argv) not in (2, 3):
        print(__doc__)
        return 1
    entree = Path(sys.argv[1])
    sortie = Path(sys.argv[2]) if len(sys.argv) == 3 else entree.with_suffix(".raw")
    largeur, hauteur, lignes = lire_png(entree)
    if largeur > 65535 or hauteur > 65535:
        raise ValueError("image trop grande")
    sortie.write_bytes(en_raw(largeur, hauteur, lignes))
    print(f"{entree} -> {sortie} : {largeur} x {hauteur}, {4 + largeur * hauteur * 2} octets")
    return 0


if __name__ == "__main__":
    sys.exit(main())
