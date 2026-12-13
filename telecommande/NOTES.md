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

## Brochage du shield émetteur X12 (relevé communautaire, confirmé par les mesures du 2026-12-13)
| Connecteur | GPIO | Usage sur ce kit |
|---|---|---|
| L1 | 0 | interrupteur 3 positions à crans (gauche / centre / droite) |
| L2 / L3 | 1 / 2 | joystick gauche X / Y |
| R1 | 3 | levier à ressort (axe unique, revient au milieu) |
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
   télécommande (MicroPython, copie par USB avec Thonny ou `mpremote`). Seul ajout à `platformio.ini` (accordé) :
   l'environnement `diag_telecommande`.
3. Côté S3 (plus tard) : décodage des trames dans `lib/` (testé en native), réception dans `lib/noyau`, diagnostic
   `diag_telecommande` dans `src/diagnostics/` (fait à l'étape 2).
4. **2 télécommandes, comme des téléphones** : chacune prend une place de joueur J1 à J4. Télécommande « bête » : elle
   envoie l'état brut, la table interprète (flèches avec hystérésis et maintenus, bouton = Valider, valeurs analogiques
   pour les jeux qui les veulent). NeoPixel de la carte cœur à la couleur du joueur (plus tard).
5. **Pas de bouton en plus** : appui long de 2 s sur le bouton = Menu ; levier droit poussé vers le haut = Dé.
6. **Programme Bambu gardé** (modèles CyberBrick, outil de Bambu Lab, secours) : choisi à l'allumage par l'interrupteur.

## Points d'attention pour l'ESP32-S3
- ESP-NOW et point d'accès Wi-Fi PixelLED doivent partager le **même canal** : il faudra fixer le canal du point d'accès.
- À revalider avec écran DMA, SD, audio et Wi-Fi actifs (validé jusqu'ici avec le Wi-Fi seul).
- Le téléphone reste prioritaire pour les réglages et le menu (BOOT difficile d'accès).

## Étape 1 (faite le 2026-12-13) : accès, sauvegarde, mesures
- MicroPython 1.23 (préversion) sur ESP32-C3, **secure boot et flash chiffrée : ne jamais reflasher le firmware**.
  `import espnow` fonctionne.
- Accès : Thonny (bouton Stop) donne la console ; ensuite `mpremote connect <port> resume …` (installé avec pipx) :
  `resume` évite le redémarrage logiciel, `run fichier.py` exécute en mémoire sans rien écrire. **Ouvrir le port USB
  redémarre la carte** (ou arrête le programme en cours).
- Sauvegarde complète des 14 fichiers d'origine (boot.py, rc_config, app/, bbl/, log/) faite sur le Mac de l'utilisateur
  (`~/Documents/CyberBrick-sauvegarde/`), hors du dépôt.
- Programme d'origine : boot.py lance `app/rc_main.py` ; GPIO10 = 1 sur le shield émetteur (maître), 0 sur la carte seule.
- Mesures (ADC 11 dB, 0 à 4095) : interrupteur ~5 à gauche, ~2290 au centre, 4095 à droite ; joysticks et levier sur
  toute la course ; repos des joysticks différent des milieux de `rc_config` (on mesure le repos à l'allumage) ;
  GPIO 7, 9, 20, 21 sans activité.

## Étape 2 (faite le 2026-12-13) : programme de la télécommande et diagnostic de la table
- `boot.py` : sur le shield émetteur, interrupteur de gauche **à gauche** à l'allumage (GPIO 0 < 500) = programme Bambu
  d'origine ; au centre ou à droite = `pixelled.py`. En cas de doute (carte seule, fichier absent, erreur) : Bambu.
  Depuis la seconde télécommande, le programme Bambu est le boot.py d'origine de chaque télécommande, renommé
  `boot_bambu.py` sans le modifier (voir « Seconde télécommande »). Revenir à l'origine : recopier le boot.py sauvegardé.
- `pixelled.py` : LED bleue (blanc faible puis couleur du joueur depuis l'étape 4), mesure du repos des axes à l'allumage, trame de 17 octets diffusée en ESP-NOW 50 fois par
  seconde sur le canal 1 (format dans l'en-tête du fichier).
- Copie sur la télécommande : `mpremote connect <port> resume fs cp pixelled.py :pixelled.py` puis idem pour boot.py
  (ordre complet d'installation : « Seconde télécommande »).
  La télécommande et la table ont toutes deux un port `/dev/cu.usbmodem…` : vérifier lequel est la table (ESP32-S3)
  avant de téléverser (`pio device list`, numéro de série).
- Mesures avec `diag_telecommande` (cartes côte à côte) : 50 trames/s, **0 perdue**, -27 à -43 dBm ; GPIO 5 (ADC2) lit
  bien pendant que la radio émet.
- Sens des axes dans la trame, **identiques pour les deux joysticks** : haut = Y négatif (~-2000), bas = Y positif,
  **gauche = X positif** (~+2000), droite = X négatif (X à retourner pour l'écran). Levier droit : bas ~-1890, haut ~+2200.
  Le repos dérive jusqu'à ~60 après un mouvement : zone morte d'environ 150.

## Étape 3 (faite le 2026-12-13) : réception dans le programme principal
- `lib/telecommande` (C++ pur, 11 tests native) : lecture de la trame ; `Interprete` = flèches du joystick gauche
  (enfoncée au-delà de 1200, relâchée en deçà de 600, X retourné, diagonale = 2 flèches), bouton relâché avant 2 s =
  Valider, tenu 2 s = Menu tout de suite (pas de Valider ensuite), levier droit au-delà de +1500 = Dé une fois par
  poussée, trame en double ignorée, 0,5 s sans trame = tout relâché.
- `noyau::Reseau` : point d'accès fixé sur le canal 1 (`Reseau::CANAL`), ESP-NOW démarré juste après (pas fatal s'il
  échoue), minuterie de 100 ms pour le silence. Événements avec le **joueur 0** (comme la table) : la télécommande
  commande le menu et les écrans sans joueur (remplacé par une place de joueur à l'étape 4).
  Port série : « Telecommande : trames recues », trames reçues/perdues toutes les 2 s, « silence, tout relache ».
- Essais avec le programme `pixel` (écran, SD, audio, Wi-Fi, un téléphone en même temps) : menu, Labyrinthe, Reglages,
  Test (Dé), appui long = Menu, télécommande éteinte puis rallumée : tout fonctionne ; ~50 trames/s, au plus 1 perdue
  par 2 s ; menu toujours à 51 images/s sans téléphone.
- Vocabulaire de l'utilisateur : le levier droit (GPIO 3) est le « joystick droit à une position ».
- Une fois, juste après un téléversement, la table est restée bloquée (rien sur le port série, injoignable par USB)
  jusqu'à une coupure d'alimentation ; pas reproduit depuis.

## Étape 4 (faite le 2026-12-13) : place de joueur et couleur
- `noyau::Reseau` : chaque télécommande (`MAX_TELECOMMANDES` = 2) prend une place J1 à J4 avec les mêmes règles qu'un
  téléphone (`prendrePlace()`, commune) : sa place si elle revient, sinon une jamais prise, sinon une libérée. Jeton =
  « T » + adresse radio. Événements Connexion / Deconnexion avec son numéro, flèches maintenues lisibles
  (`Entrees::maintenus`). 0,5 s sans trame : tout relâché ; 3 s (`DELAI_ABSENCE_TELECOMMANDE_MS`) : Deconnexion (abandon
  dans Pixel Road ; un trou radio plus court ne fait rien perdre). Table pleine : commandes ignorées. Une 3e
  télécommande est ignorée.
- Retour vers la télécommande : la table lui envoyait en ESP-NOW direct, une fois par seconde, la couleur de son joueur
  (« PL ») ; remplacé par une trame diffusée « PC » (voir « Seconde télécommande »). Mêmes couleurs que data/index.html.
- `pixelled.py` : LED blanc faible (8, 8, 8) en attente de place, puis couleur du joueur ; retour au blanc si la table
  se tait 3 s. Couleur : courbe au carré, au plus `LUMINOSITE_LED` = 80, et composantes sous le quart de la plus forte
  mises à 0 : sur cette LED, même 5 de vert et de bleu à côté de 80 de rouge donnent du rose.
- Essais (une seule télécommande, un téléphone) : télécommande J1, téléphone J2 ; Labyrinthe à deux ; Pixel Road conduit
  au joystick gauche tenu (tour complet) ; éteinte plus de 3 s puis rallumée (deux fois) : Deconnexion puis retour en
  J1 ; LED rouge franc. 2 télécommandes : prévues dans le code, pas essayées.

## Étape 5 (faite le 2026-12-13) : commandes analogiques dans Pixel Road
- `lib/telecommande` : `normaliser()` (zone morte 150, pleine course 1900 -> -1..+1) et `analogique(trame)` dans le
  repère de l'écran (x > 0 = droite, y > 0 = bas, levier > 0 = haut ; X de la trame retourné). Tests native.
- `noyau::Entrees` : `analogique(joueur, axes)` pour les jeux (false si le joueur n'a pas de télécommande),
  `fixerAnalogique()` appelé par `Reseau` à chaque trame ; effacés par `relacherTout()` (silence de 0,5 s, déconnexion,
  téléphone qui prend la place).
- `lib/pixelroad` : `Commande::turbo` (0 à 1) : vitesse maxi et accélération x (1 + 0,4 x turbo), en marche avant
  seulement (test : 75 -> 105 px/s sur grande route).
- Pixel Road, mode « flèches » : un joueur à la télécommande conduit comme une voiture radiocommandée (choix B de
  l'utilisateur) : joystick gauche vertical = gaz (bas = frein puis marche arrière), joystick droit horizontal =
  volant, « joystick droit à une position » vers le haut = turbo progressif, illimité. Téléphones inchangés ; en mode
  inclinaison, tout le monde penche la table. Le levier envoie aussi Dé : ignoré pendant la course.
- Turbo illimité et réservé aux télécommandes (pas de bouton sur la page des téléphones) : accepté pour l'instant ;
  une réserve avec jauge pourra venir si le jeu devient trop facile.
- Essai : deux tours complets à la télécommande (gaz dosés de 45 à 75 px/s relevés), turbo ressenti par l'utilisateur
  (non capté par les relevés toutes les 2 s).

## Seconde télécommande (faite le 2026-12-13)
- Deux télécommandes du même modèle, une seule branchée en USB à la fois (même port `/dev/cu.usbmodem101`) : les
  reconnaître à leur numéro de série USB (= adresse radio). Télécommande 1 : `20:6E:F1:4A:05:48`, appli Bambu
  v01.00.00.20 ; télécommande 2 : `20:6E:F1:46:C2:C0`, appli Bambu v01.00.00.13 (pas de `rc_config` ni de
  `devices.mpy`). Les programmes Bambu diffèrent : chaque télécommande garde le sien.
- Installation (dans cet ordre, pour qu'un démarrage au milieu retombe toujours sur un programme complet) :
  1. sauvegarder tous les fichiers de la télécommande sur le Mac ;
  2. copier son boot.py d'origine sous le nom `boot_bambu.py`, sans le modifier (fins de ligne CRLF : comparer avec la
     sauvegarde par empreinte sha256, `diff` les signale à tort) ;
  3. copier `pixelled.py`, puis notre `boot.py` (il exécute `pixelled.py` ou `boot_bambu.py`).
- Couleurs vers les télécommandes : l'envoi direct « PL » restait sans accusé pendant de longues périodes, en
  alternance d'une télécommande à l'autre. Remplacé par une **trame diffusée** pour toutes :
  « PC » | version 1 | nombre n | n x (adresse 6 octets, joueur, rouge, vert, bleu). Chaque télécommande y cherche son
  adresse (`sta.config("mac")`) : absente = pas de place (blanc faible) ; plus de « PC » depuis 3 s = blanc faible.
- La diffusion doit partir de l'interface **station** de la table : Wi-Fi en `WIFI_AP_STA`, station jamais connectée
  (`WiFi.disconnect()`), pair FF:FF:FF:FF:FF:FF déclaré avec `ifidx = WIFI_IF_STA`. Depuis le point d'accès (ou avec
  `esp_now_send(nullptr, …)`), rien n'était reçu. Les téléphones fonctionnent toujours.
- **LED blanches en jeu** : la télécommande n'écoute qu'une partie du temps, selon un cycle régulier (en écoute seule,
  elle captait 1 trame sur 5 de l'autre télécommande ; la cause est dans son firmware : ni GPIO 5/ADC2, ni sa veille,
  ni l'économie d'énergie de la radio). Envoyées à intervalle fixe, les couleurs tombaient toutes au même moment de
  ce cycle, qui glisse lentement : ~50 s reçues, puis plus d'une minute sans rien, alors que la table émettait
  sans échec. Correction : couleurs envoyées à **intervalle tiré au hasard entre 150 et 250 ms** (minuterie
  séparée `surCouleurs`). Mesuré en écoute seule pendant 3 min : ~1 couleur sur 3 reçue, au moins une par 2 s.
- Course de minutage corrigée : la minuterie lisait `millis()` avant qu'une trame ne mette à jour l'heure de la
  dernière trame ; la différence non signée débordait (faux silences, fausses déconnexions). L'heure est lue sous
  le verrou et les écarts comparés en `int32_t` (aussi dans `Interprete::silence`, test native).
- Essai : deux télécommandes sur piles en jeu (Pixel Road), plus un téléphone : chacune sa place, LED à la couleur
  de son joueur sans retour au blanc.

## Suite possible
Les 5 étapes prévues sont faites, deux télécommandes en même temps aussi. Idée discutée : réserve de turbo avec jauge.
Accord avant chaque étape.

## Sources
- [Forum Bambu : documentation pour développer](https://forum.bambulab.com/t/where-is-documentation-on-building-applications-for-cyberbrick/172330)
- [Forum Bambu : brochage des shields](https://forum.bambulab.com/t/what-are-the-cyberbrick-shield-pinouts-connections/163337)
- [Forum Bambu : pilotage depuis EdgeTX (ESP-NOW v1)](https://forum.bambulab.com/t/controlling-cyberbrick-models-from-edgetx-radio/182570)
- [Wiki rotorman : shield émetteur X12](https://github-wiki-see.page/m/rotorman/CyberBrick_ESPNOW/wiki/CyberBrick-Transmitter-Shield-(X12))
- [Wiki Bambu : liste des composants](https://wiki.bambulab.com/en/makerworld/cyberbrick/component-list)
- [Doc API CyberBrick](https://makerworld.com/en/cyberbrick/api-doc/)
- [CyberBrick_Controller_Core (GitHub officiel)](https://github.com/CyberBrick-Official/CyberBrick_Controller_Core)
