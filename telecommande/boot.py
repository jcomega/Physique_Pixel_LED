# -*-coding:utf-8-*-
#
# boot.py de la télécommande CyberBrick, modifié pour PixelLED : choix du programme à l'allumage.
#   - sur le shield émetteur (GPIO 10 = 1), interrupteur 3 positions au centre ou à droite : pixelled.py ;
#   - sinon (interrupteur à gauche, carte récepteur, pixelled.py absent) : programme Bambu d'origine,
#     exactement comme le boot.py d'origine (lignes « Bambu » ci-dessous, recopiées telles quelles).
# Revenir à l'origine : remettre le boot.py sauvegardé (~/Documents/CyberBrick-sauvegarde/boot.py).
#
# Partie Bambu : The CyberBrick Codebase License, see the file LICENSE for details.
# Copyright (c) 2025 MakerWorld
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
    # ----- Bambu (boot.py d'origine) -----
    import bbl_product
    import gc

    _PRODUCT_NAME = "RC"
    _PRODUCT_VERSION = "01.00.00.20"

    bbl_product.set_app_name(_PRODUCT_NAME)
    bbl_product.set_app_version(_PRODUCT_VERSION)
    del bbl_product

    gc.collect()

    exec(open('./app/rc_main.py').read(), globals())
