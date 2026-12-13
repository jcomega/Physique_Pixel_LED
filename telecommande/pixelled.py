# -*-coding:utf-8-*-
# Programme PixelLED de la télécommande CyberBrick (ESP32-C3, MicroPython 1.23, shield émetteur X12).
# Lancé par boot.py quand l'interrupteur 3 positions est au centre ou à droite à l'allumage.
#
# La télécommande reste « bête » : elle lit ses commandes et envoie leur état brut 50 fois par seconde
# en ESP-NOW (diffusion, canal CANAL), sans rien interpréter. La table (ESP32-S3) fait le reste.
#
# Trame (17 octets, petit-boutiste) :
#   "PX" | version (1) | numéro (0-255, compte les trames perdues)
#   | 5 axes int16 centrés sur la position au repos : joystick G X, G Y, levier, joystick D X, D Y
#     (-4095..4095 ; plus la position mesurée à l'allumage)
#   | interrupteur uint16 brut (0-4095) | boutons (bit 0 = bouton, 1 = appuyé)
#
# Retour de la table, diffusé 5 fois par seconde pour toutes les télécommandes :
#   "PC" | version (1) | nombre n | n x (adresse 6 octets, joueur 1-4, rouge, vert, bleu).
# Chaque télécommande y cherche sa propre adresse ; absente de la liste = pas de place.
# La LED prend la couleur du joueur (courbe au carré, au plus LUMINOSITE_LED) ; blanc faible tant que la table n'a pas donné
# de place (table éteinte, pleine) ou si elle ne dit plus rien depuis SILENCE_TABLE_MS.
#
# Ctrl-C (Thonny : Stop) arrête le programme et rend la console.
import struct
import time

import espnow
import network
from machine import ADC, Pin
from neopixel import NeoPixel

CANAL = 1             # même canal que le point d'accès PixelLED (à fixer côté table)
PERIODE_MS = 20       # 50 trames par seconde
VERSION = 1
DIFFUSION = b"\xff" * 6
SILENCE_TABLE_MS = 3000  # la table diffuse les couleurs 5 fois par seconde
ATTENTE = (8, 8, 8)      # blanc faible : pas de place
LUMINOSITE_LED = 80      # composante la plus forte (0-255)

# Broches du shield émetteur (mesurées le 2026-12-13)
BROCHE_INTERRUPTEUR = 0
BROCHES_AXES = (1, 2, 3, 4, 5)  # joystick G X, G Y, levier d'épaule, joystick D X, D Y
BROCHE_BOUTON = 6               # 0 = appuyé
BROCHE_LED = 8


def couleur_led(r, v, b):
    # Courbe au carré (proche de l'œil), puis composantes sous le quart de la plus forte mises à 0 :
    # même faibles, elles se voient sur cette LED (rouge 80 + 5 + 5 paraît rose)
    c = [x * x * LUMINOSITE_LED // (255 * 255) for x in (r, v, b)]
    plus_forte = max(c)
    return tuple(x if 4 * x >= plus_forte else 0 for x in c)


def adc(broche):
    a = ADC(Pin(broche))
    a.atten(ADC.ATTN_11DB)  # 0 à ~2,5 V
    return a


def principal():
    led = NeoPixel(Pin(BROCHE_LED), 1)
    couleur = ATTENTE
    led[0] = couleur
    led.write()

    interrupteur = adc(BROCHE_INTERRUPTEUR)
    axes = [adc(b) for b in BROCHES_AXES]
    bouton = Pin(BROCHE_BOUTON, Pin.IN, Pin.PULL_UP)

    # Radio : station Wi-Fi sans connexion, sur le canal de la table
    sta = network.WLAN(network.STA_IF)
    sta.active(True)
    sta.disconnect()
    sta.config(channel=CANAL)
    e = espnow.ESPNow()
    e.active(True)
    e.add_peer(DIFFUSION)

    # Position au repos de chaque axe (ne pas toucher aux commandes à l'allumage)
    centres = [0] * len(axes)
    for _ in range(16):
        for i, a in enumerate(axes):
            centres[i] += a.read()
        time.sleep_ms(5)
    centres = [c // 16 for c in centres]
    print("PixelLED : canal", CANAL, "centres", centres)

    moi = sta.config("mac")  # adresse de cette télécommande, cherchée dans la liste de la table
    numero = 0
    prochaine = time.ticks_ms()
    derniere_table = None  # ticks_ms du dernier message de la table
    while True:
        # Messages de la table (sans attendre) : couleur du joueur
        while True:
            _, message = e.recv(0)
            if not message:
                break
            if (len(message) >= 4 and message[0:2] == b"PC" and message[2] == 1
                    and len(message) == 4 + 10 * message[3]):
                derniere_table = time.ticks_ms()
                nouvelle = ATTENTE  # pas dans la liste : pas de place
                for i in range(4, len(message), 10):
                    if message[i:i + 6] == moi:
                        nouvelle = couleur_led(message[i + 7], message[i + 8], message[i + 9])
                if nouvelle != couleur:
                    couleur = nouvelle
                    led[0] = couleur
                    led.write()
        if (couleur != ATTENTE and derniere_table is not None
                and time.ticks_diff(time.ticks_ms(), derniere_table) > SILENCE_TABLE_MS):
            couleur = ATTENTE
            led[0] = couleur
            led.write()

        valeurs = [a.read() - c for a, c in zip(axes, centres)]
        boutons = 1 if bouton.value() == 0 else 0
        trame = struct.pack("<2sBB5hHB", b"PX", VERSION, numero, *valeurs, interrupteur.read(), boutons)
        e.send(DIFFUSION, trame, False)
        numero = (numero + 1) & 0xFF
        prochaine = time.ticks_add(prochaine, PERIODE_MS)
        attente = time.ticks_diff(prochaine, time.ticks_ms())
        if attente > 0:
            time.sleep_ms(attente)
        else:
            prochaine = time.ticks_ms()  # en retard : on repart de maintenant


principal()
