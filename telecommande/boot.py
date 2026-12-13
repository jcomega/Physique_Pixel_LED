# -*-coding:utf-8-*-
#
# boot.py de la télécommande CyberBrick, modifié pour PixelLED : choix du programme à l'allumage.
#   - sur le shield émetteur (GPIO 10 = 1), interrupteur 3 positions au centre ou à droite : pixelled.py ;
#   - sinon (interrupteur à gauche, carte récepteur, pixelled.py absent) : programme Bambu d'origine,
#     lancé par boot_bambu.py = le boot.py d'origine de CETTE télécommande, renommé sans modification
#     (chaque télécommande garde ainsi sa propre version du programme Bambu).
# Installation : boot.py d'origine copié en :boot_bambu.py, puis pixelled.py, puis ce fichier en :boot.py.
# Revenir à l'origine : remettre le boot.py sauvegardé (ou renommer boot_bambu.py en boot.py).
#
# This file is executed on every boot (including wake-boot from deepsleep)

from machine import ADC, Pin

# Interrupteur à gauche : GPIO 0 lit ~5 (centre ~2290, droite 4095 ; mesuré le 2026-12-13)
SEUIL_GAUCHE = 500


def _programme_pixelled():
    try:
        if Pin(10, Pin.IN).value() != 1:  # pas sur le shield émetteur
            return False
        a = ADC(Pin(0))
        a.atten(ADC.ATTN_11DB)
        if a.read() < SEUIL_GAUCHE:
            return False
        open('./pixelled.py').close()  # présent ?
        return True
    except Exception:
        return False


if _programme_pixelled():
    exec(open('./pixelled.py').read(), globals())
else:
    exec(open('./boot_bambu.py').read(), globals())
