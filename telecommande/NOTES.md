# Télécommande CyberBrick : notes d'étude (2026-12-13)

Étude de faisabilité seulement : **aucun code écrit**, rien de décidé au-delà de ce qui est marqué « décision ».
Rédigé pour que Claude Code (VS Code) retrouve le contexte. Les points non vérifiés sont signalés.

## Objectif
Piloter le jeu avec la télécommande CyberBrick (kit Bambu Lab de Jean-Christophe), en **complément** des téléphones
(pas en remplacement : réglages, menu et jusqu'à 4 joueurs restent sur les téléphones).

## Matériel (kit de l'utilisateur)
- Télécommande « Standard Remote » ([MakerWorld](https://makerworld.com/fr/models/1395991-cyberbrick-official-standard-remote)) :
  carte cœur ESP32-C3 sous MicroPython + shield émetteur X12.
- Entrées de ce kit (config Bambu `Standard_Remote_Template`, version 1.6.22, région « US ») : 2 joysticks (2 axes chacun),
  1 curseur/gâchette à axe unique, 1 interrupteur 3 positions, 1 bouton.
- Valeurs analogiques : ADC 12 bits (0 à 4095), milieu 2048, zone morte 200 à 300 dans la config Bambu.

## Brochage du shield émetteur X12 (relevé communautaire, pas officiel : à vérifier au multimètre)
| Connecteur | GPIO | Usage sur ce kit |
|---|---|---|
| L1 | 0 | interrupteur 3 positions |
| L2 / L3 | 1 / 2 | joystick gauche X / Y |
| R1 | 3 | curseur (axe unique) |
| R2 / R3 | 4 / 5 | joystick droit X / Y |
| K1 | 6 | bouton (actif à l'état bas, pull-up 18 kΩ) |
| K2, K3, K4 | 7, 21, 20 | libres |

Autres : GPIO9 = bouton de la carte cœur ; GPIO10 = rôle maître/esclave ; GPIO8 = NeoPixel de la carte ;
GPIO12 à 17 = flash ; GPIO18/19 = USB. ADC : atténuation 11 dB, plage utile 0 à 2,5 V, résistance série 1 kΩ + condensateur
par entrée. Connecteurs SH1.0 3 broches : signal, 3,3 V, masse (ordre supposé).

## Radio et firmware
- Liaison émetteur/récepteur : **ESP-NOW v1** sur le Wi-Fi 2,4 GHz (confirmé pour le projet rotorman avec radios EdgeTX ;
  **non confirmé** pour la télécommande officielle, dont le format de trame n'est pas documenté).
- La couche radio officielle est dans un module figé (`rc_module`), non lisible. Un modérateur Bambu indique que le code
  personnalisé n'est pas officiellement supporté.
- Code officiel de l'application RC : GitHub `CyberBrick-Official/CyberBrick_Controller_Core` (`src/app_rc/`), licence non lue,
  dépôt non consulté en détail (accès automatique bloqué).
- Risque signalé : mises à jour du firmware avec outils tiers pouvant échouer au contrôle de sécurité de l'appareil.
  Procédure de restauration du firmware d'origine : **non vérifiée**.
- Projet communautaire [rotorman/CyberBrick_ESPNOW](https://github.com/rotorman/CyberBrick_ESPNOW) (GPL-3.0) : radios EdgeTX vers
  récepteur CyberBrick, scripts MicroPython `receiverPY`. Référence de lecture seulement.

## Décisions (accord de Jean-Christophe)
1. **Option retenue : repartir de zéro, minimal.** Script MicroPython sur la télécommande (lecture des entrées, trame ESP-NOW
   de quelques octets) + petit récepteur ESP-NOW sur l'ESP32-S3 qui envoie des événements à `noyau::Entrees` (`envoyer()`),
   comme la webapp. Écartés : code officiel (radio non lisible) et reprise du projet rotorman (GPL, autre sens de liaison).
2. **Organisation : sous-dossier `telecommande/` du dépôt actuel**, pas de nouveau dépôt ni de projet PlatformIO pour la
   télécommande (MicroPython, copie par USB avec Thonny ou `mpremote`). `platformio.ini` non modifié.
3. Côté S3 (plus tard) : décodage des trames dans `lib/` (testé en native), réception dans `lib/noyau`, éventuel
   `diag_espnow` dans `src/diagnostics/` (nouvel environnement), à valider avec l'utilisateur.

## Points d'attention pour l'ESP32-S3
- ESP-NOW et point d'accès Wi-Fi PixelLED doivent partager le **même canal** : il faudra fixer le canal du point d'accès.
- À revalider avec écran DMA, SD, audio et Wi-Fi actifs (validé jusqu'ici avec le Wi-Fi seul).
- Le téléphone reste prioritaire pour les réglages et le menu (BOOT difficile d'accès).

## Prochaine étape (non commencée)
Étape 1, à la main sur le Mac, **sans fichier dans le dépôt** : sauvegarder les fichiers d'origine de la télécommande par USB
(REPL), vérifier que `espnow` existe dans le MicroPython de Bambu (doc API non lue), lire les valeurs des joysticks.
Ensuite seulement : script dans `telecommande/`, format de trame, côté S3. Une étape à la fois, accord avant chaque étape.

## Sources
- [Forum Bambu : documentation pour développer](https://forum.bambulab.com/t/where-is-documentation-on-building-applications-for-cyberbrick/172330)
- [Forum Bambu : brochage des shields](https://forum.bambulab.com/t/what-are-the-cyberbrick-shield-pinouts-connections/163337)
- [Forum Bambu : pilotage depuis EdgeTX (ESP-NOW v1)](https://forum.bambulab.com/t/controlling-cyberbrick-models-from-edgetx-radio/182570)
- [Wiki rotorman : shield émetteur X12](https://github-wiki-see.page/m/rotorman/CyberBrick_ESPNOW/wiki/CyberBrick-Transmitter-Shield-(X12))
- [Wiki Bambu : liste des composants](https://wiki.bambulab.com/en/makerworld/cyberbrick/component-list)
- [Doc API CyberBrick](https://makerworld.com/en/cyberbrick/api-doc/)
- [CyberBrick_Controller_Core (GitHub officiel)](https://github.com/CyberBrick-Official/CyberBrick_Controller_Core)
