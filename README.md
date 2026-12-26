# Pixel LED

Jeu de société de table sur un écran LED de **128 × 128 pixels**, fait de deux panneaux
HUB75 128 × 64 (1/32 scan) chaînés. Les animations réagissent à l'accéléromètre, aux
boutons et aux micros de la carte.

> **État actuel :** phase de mise en route du matériel. Les environnements de test
> (capteurs, écran) fonctionnent ; l'environnement `pixel` n'affiche pour l'instant que
> les infos flash / PSRAM sur le port série.

---

## Matériel

| Élément | Référence |
|---|---|
| Carte | Waveshare **ESP32-S3-RGB-Matrix** (ESP32-S3-N32R16 : flash octale 32 Mo, PSRAM octale 16 Mo) |
| Écran | 2 × panneau HUB75 128 × 64, 1/32 scan, chaînés → 128 × 128 |
| Alimentation | Mean Well **LRS-100-5** (5 V / 20 A) |
| Capteurs embarqués | IMU QMI8658, temp./humidité SHTC3, RTC PCF85063 |
| Audio embarqué | Codec HP ES8311 + ampli, ADC micros ES7210 (2 micros) |

### Câblage de l'alimentation

- Les panneaux sont alimentés **directement** par la LRS-100-5, pas par la carte.
- **Masse commune** obligatoire entre l'alim, les panneaux et la carte.
- La luminosité est limitée dans le logiciel (`setBrightness8`) pour ne pas dépasser
  ce que l'alim peut fournir : à pleine puissance en blanc, deux panneaux peuvent
  tirer plus de 20 A.

### Brochage

Toutes les broches sont définies dans [include/board_pins.h](include/board_pins.h).
**Toujours utiliser ces `#define`**, jamais de numéros de broche en dur.

| Fonction | Broches |
|---|---|
| HUB75 | R1 4, G1 5, B1 6, R2 7, G2 15, B2 16, A 18, B 8, C 3, D 42, E 9, LAT 40, OE 2, CLK 41 |
| I2C partagé | SDA 47, SCL 48 |
| I2S audio | MCLK 12, BCLK 43, WS 38, DIN 39 (micros), DOUT 21 (HP) |
| Ampli HP (PA) | GPIO 11 (LOW = coupé) |
| Bouton BOOT | GPIO 0 (appuyé = LOW) |
| Carte TF (SD_MMC 1 bit) | CLK 1, CMD 44, D0 17 |
| Libres (extension) | IO45, IO46 (broches de *strapping* : prudence) |

Adresses I2C : ES8311 `0x18`, ES7210 `0x40`, PCF85063 `0x51`, QMI8658 `0x6B`, SHTC3 `0x70`.

### Pièges connus

- **GPIO 33 à 37 sont réservés** à la flash/PSRAM octale : ne jamais les utiliser.
- **Carte muette après un téléversement ?** Elle est sans doute restée en mode
  téléchargement. `platformio.ini` utilise un redémarrage par watchdog
  (`board_upload.after_reset = watchdog_reset`) pour l'éviter ; sinon, appuyer sur RESET.
- **« Could not exclusively lock port »** : un autre moniteur série a déjà le port.
  Fermer les autres moniteurs, et n'avoir qu'**une** extension PlatformIO active
  dans VS Code (pioarduino IDE).
- **La carte TF (microSD) fonctionne pendant l'affichage DMA**, à condition de la monter
  (`SD_MMC`, mode 1 bit) **avant** `dma->begin()` : testé avec 40 balles à ~67 images/s,
  un accès (écriture + relecture) prend environ 20 ms. L'ordre inverse n'a pas été testé.
  Les ressources fixes peuvent aussi aller dans **LittleFS**, dossier [data/](data/).
- Le panneau doit être configuré avec `clkphase = false` et
  `driver = HUB75_I2S_CFG::FM6126A`, comme dans les exemples Waveshare.
- Image noire ou parasites ? Essayer `SHIFTREG`, `ICN2038S`, `FM6124` ou `MBI5124`
  (voir [src/diagnostics/diag_ecran.cpp](src/diagnostics/diag_ecran.cpp)).

### Exemples officiels Waveshare (référence)

Le dépôt [waveshareteam/ESP32-S3-RGB-Matrix](https://github.com/waveshareteam/ESP32-S3-RGB-Matrix)
contient des exemples testés sur cette carte. Ils servent de **référence** : en cas de
doute sur une broche, un réglage ou un pilote, on fait comme eux.

| Exemple (`example/arduino_v3.3.7/`) | Utile pour |
|---|---|
| `01_SimpleTestShapes`, `03_DoubleBuffer` | Config HUB75 de base, double tampon |
| `04_OtherShiftDriverPanel` | Choix du pilote de panneau (FM6126A, ICN2038S…) |
| `05_AnimatedGIFPanel_SD`, `06_BitmapIcons` | GIF animés depuis la carte TF, icônes bitmap |
| `07_Pixel_Mapping_Test` | Panneaux à câblage de pixels non standard |
| `08_Sensor_Test` | QMI8658 + SHTC3 affichés sur le panneau |
| `09_Music_Player` | Codec ES8311, ampli, lecture audio depuis la carte TF, gestion du bouton |
| `10_Chinese_Font` | Polices bitmap |

La version ESP-IDF (`example/idf_v5.5.2/`) contient en plus un BSP complet, notamment
les micros ES7210, la RTC et le Wi-Fi.

Points à retenir :
- Les exemples sont écrits pour des panneaux de 64 × 32 ou 64 × 64 et un seul panneau :
  il faut adapter les tailles (`128, 64, 2` ici).
- Ils embarquent une **copie plus ancienne** de la bibliothèque HUB75. Ce projet utilise
  sa propre copie de la version 3.1.3, légèrement modifiée, dans `lib/` : ne pas recopier
  leurs fichiers `ESP32-HUB75-*.cpp/.h`.
- La QMI8658 peut répondre en `0x6B` ou en `0x6A` : l'exemple 08 teste les deux
  adresses (registre WHO_AM_I = `0x05`).

---

## Installation

1. Installer [VS Code](https://code.visualstudio.com/) et l'extension **PlatformIO IDE**
   (ou la CLI `pio`).
2. Ouvrir ce dossier. Au premier build, PlatformIO télécharge automatiquement la
   plateforme **pioarduino 55.03.37** (Arduino core 3.3.7) et les bibliothèques :
   - `lewisxhe/SensorLib` (QMI8658)
   - `adafruit/Adafruit SHTC3 Library`
   - `adafruit/Adafruit GFX Library`
   - la bibliothèque d'affichage HUB75 n'est **pas** téléchargée : une copie modifiée
     (v3.1.3 + écriture rapide d'une image entière) est dans `lib/ESP32-HUB75-MatrixPanel-DMA`
     (voir son `LISEZMOI.md`)
3. Brancher la carte en USB-C.

## Compiler et téléverser

Le projet a trois environnements pour la carte, plus `native` pour les
[tests unitaires](#tests-unitaires) sur le Mac :

| Environnement | Fichier compilé | Rôle |
|---|---|---|
| `diag_capteurs` *(par défaut)* | [src/diagnostics/diag_capteurs.cpp](src/diagnostics/diag_capteurs.cpp) | Scan I2C, IMU, SHTC3, RTC, bouton BOOT — sans panneau |
| `diag_ecran` | [src/diagnostics/diag_ecran.cpp](src/diagnostics/diag_ecran.cpp) | Mire sur **un seul** panneau 128 × 64 |
| `diag_ecran_128` | [src/diagnostics/diag_ecran_128.cpp](src/diagnostics/diag_ecran_128.cpp) | Mire sur l'écran complet 128 × 128 (2 panneaux chaînés) |
| `diag_audio` | [src/diagnostics/diag_audio.cpp](src/diagnostics/diag_audio.cpp) | Haut-parleur (ES8311) et 2 micros (ES7210) |
| `diag_sd` | [src/diagnostics/diag_sd.cpp](src/diagnostics/diag_sd.cpp) | Carte microSD : montage, liste des fichiers, écriture / relecture |
| `diag_sd_debit` | [src/diagnostics/diag_sd_debit.cpp](src/diagnostics/diag_sd_debit.cpp) | Débit de la carte microSD (écriture, copie en PSRAM, lecture au rythme d'un WAV) avec écran et Wi-Fi allumés |
| `diag_sd_debit_psram` | même fichier | Idem, tampons de l'écran en PSRAM, couleur 8 bits (configuration retenue) |
| `diag_wifi` | [src/diagnostics/diag_wifi.cpp](src/diagnostics/diag_wifi.cpp) | Manette web sur téléphone (Wi-Fi) + écran 128 × 128 + carte microSD en même temps |
| `diag_wifi_psram` | même fichier | Idem, tampons de l'écran en PSRAM, couleur 8 bits (configuration retenue) |
| `diag_couleurs` | [src/diagnostics/diag_couleurs.cpp](src/diagnostics/diag_couleurs.cpp) | Dégradés pour comparer 6 et 8 bits + mesure du temps de dessin, tampons en PSRAM |
| `diag_couleurs_interne` | même fichier | Idem, tampons de l'écran en mémoire interne |
| `diag_telecommande` | [src/diagnostics/diag_telecommande.cpp](src/diagnostics/diag_telecommande.cpp) | Réception des trames ESP-NOW de la télécommande CyberBrick ([telecommande/](telecommande/)) — sans écran |
| `pixel` | [src/main.cpp](src/main.cpp) + tout `src/` sauf `diagnostics/` | Projet principal : **menu puis jeux**. Démarre SD, écran, arène, entrées, audio et Wi-Fi, puis affiche le menu : un jeu à la fois (icône agrandie, nom), ◀ ▶ et Valider sur les téléphones (Wi-Fi `PixelLED`, mot de passe `pixelled123`, puis `http://192.168.4.1` ; les flèches réagissent dès l'appui et la carte sait quand elles restent enfoncées) ; « ⌂ Retour au menu » sur un téléphone (avec confirmation) quitte le jeu pour tous. La télécommande CyberBrick (allumée avec l'interrupteur de gauche au centre, voir [telecommande/NOTES.md](telecommande/NOTES.md)) commande aussi le menu et les écrans : joystick gauche = flèches, bouton = Valider, bouton tenu 2 s = retour au menu, levier droit vers le haut = dé. Elle prend une place de joueur comme un téléphone (sa LED passe du blanc faible à la couleur du joueur), retrouve sa place si on l'éteint, et peut conduire dans Pixel Road en mode flèches comme une voiture radiocommandée (joystick gauche vertical = gaz, joystick droit horizontal = volant, « joystick droit à une position » vers le haut = turbo) ; 2 télécommandes au plus. Jeux : **Labyrinthe** (course contre la montre chacun son tour : taille des cases 8, 9 ou 10 px choisie avec ◀ ▶, le joueur du tour appuie sur Valider puis penche la table pour amener la bille du centre à la sortie verte, 2 min au plus ; classement des temps, Valider = nouvelle manche, dé = changer de taille ; applaudissements à l'arrivée), **Plateau** (démonstration avec de vrais pions : taille des cases 8, 9 ou 10 px, chacun son tour le joueur lance le dé sur son téléphone, la case d'arrivée clignote à sa couleur, il y pose son pion puis Valider ; le premier qui atteint la dernière case gagne), **Evasion** (chacun son tour, sortir sa bille par l'ouverture d'un bord en penchant la table, entre quelques murs ; un ennemi qui garde la sortie rejoint la bille en contournant les murs quand la pièce est bruyante, d'autant plus vite que le bruit est fort, et ne bouge plus sous le seuil ; avant chaque partie : seuil de bruit avec un vu-mètre et quantité de murs, peu, moyen ou beaucoup ; bouton dé = un ennemi de plus, jusqu'à 4, pendant le tour ; bille attrapée = partie perdue ; battements de cœur selon la vitesse de l'ennemi, ronflement quand il est tout près ; classement des temps), **Pixel Road** (en cours d'écriture : voiture vue de dessus dans un monde infini qui se construit en roulant, régions, routes, ponts, décor ; avant la manche, ◀ ▶ choisissent les commandes et Valider lance : flèches gardées enfoncées sur le téléphone du joueur, ▲ accélère, ▼ freine puis recule, ◀ ▶ tournent, ou inclinaison de la table, on penche vers où on veut aller et la voiture s'y dirige, d'autant plus vite que la table penche ; chacun son tour dans le même monde, ramasser des pièces avant la fin du chrono de 60 s, lancé à la première accélération ; décor avec ombres, façades, eau animée, traces de pneus et poussière ; la vue regarde devant la voiture et tremble aux chocs, une flèche au bord de l'écran montre la pièce la plus proche quand aucune n'est visible, les bonus gagnés s'affichent au-dessus de la voiture ; bruit du moteur qui monte avec la vitesse, son aux chocs et au dépannage ; coincé contre un obstacle : Valider ou une tape sur le plateau = dépannage gratuit sur une route dégagée proche ; téléphone déconnecté = abandon ; classement aux points, Valider = rejouer dans un nouveau monde, dé = changer de commandes ; copier `sdcard/jeux/pixelroad/` sur la carte SD pour l'icône), **COURT-CIRCUIT** (1 joueur, ou 2 joueurs côte à côte : des paires de LED tombent sur un circuit imprimé, aligner 4 cases d'une couleur pour griller les bugs ; ◀ ▶ déplacer, ▼ descendre vite, ▲ ou Valider tourner, dé = chute directe ; à 2, plusieurs alignements d'un coup envoient des résistances à l'autre, le premier à 3 manches gagne ; sons et musique intégrés, copier `sdcard/jeux/courtcircuit/` sur la carte SD pour l'icône), **Balles** (les balles roulent selon l'inclinaison de la table ; Valider = +1 balle, dé = 5 balles, secousse = coup) **Test** (vérification du matériel : Valider ou BOOT = son suivant de `/sons`, secousse = bip, dé, ▲ = moteur en boucle plus aigu en penchant la table (essai du mélangeur : bip et dé par-dessus), vu-mètres des micros, joueurs, inclinaison) et **Reglages** (▲ ▼ choisir, ◀ ▶ changer, effet immédiat : luminosité, volume 40 à 90 %, sensibilité de l'inclinaison, seuil de secousse, Recalibrer ; gardés dans la mémoire de la carte en quittant l'écran, relus au démarrage). Sons communs dans `/sons` sur la carte SD (liste et usage : PLAN.md § 2) : laser sur les flèches, dé, applaudissements. Le dernier jeu lancé est présélectionné. ~50 images/s au menu, ~190 Ko de mémoire interne libre avec un téléphone. **Poser la carte à plat au démarrage** (zéro de l'inclinaison ; « Recalibrer » sur la page sinon) |

```sh
pio run -e <env>                  # compiler
pio run -e <env> -t upload        # téléverser
pio device monitor                # moniteur série (115200 bauds)
```

**Envoyer le dossier [data/](data/) dans LittleFS** (page web des manettes) :
`pio run -e pixel -t uploadfs` **échoue sur cette carte** (« The chip stopped responding ») :
l'image de 19,4 Mo, presque vide, se compresse en quelques Ko et la liaison USB de
l'ESP32-S3 décroche pendant la décompression. À la place (validé le 2026-12-06) : construire
l'image, effacer la partition, puis écrire seulement la partie utile, sans compression :

```sh
pio run -e pixel -t buildfs        # construit .pio/build/pixel/littlefs.bin depuis data/
python3 -c "d=open('.pio/build/pixel/littlefs.bin','rb').read();n=(len(d.rstrip(b'\xff'))+4095)//4096*4096;open('.pio/build/pixel/littlefs_debut.bin','wb').write(d[:n])"
~/.platformio/penv/bin/python ~/.platformio/packages/tool-esptoolpy/esptool.py --chip esp32s3 --after no-reset erase-region 0xC90000 0x1360000   # ~75 s
~/.platformio/penv/bin/python ~/.platformio/packages/tool-esptoolpy/esptool.py --chip esp32s3 --after watchdog-reset write-flash --no-compress 0xC90000 .pio/build/pixel/littlefs_debut.bin   # ~60 s
```

À refaire seulement quand la page change. **Plus simple, par le Wi-Fi** (carte reliée à la box, au
menu) : `python3 tools/envoi_fichiers.py --zone page` (voir ci-dessous).

**Envoyer les fichiers de la carte SD et la page par le Wi-Fi** (sans retirer la carte) :
`tools/envoi_fichiers.py` compare [sdcard/](sdcard/) et [data/](data/) avec la carte et n'envoie que les
fichiers nouveaux ou modifiés. Il faut `secrets.ini` (même mot de passe que les mises à jour par le
Wi-Fi) et la carte au menu, pas en partie.

```sh
python3 tools/envoi_fichiers.py --essai        # montre ce qui changerait, n'envoie rien
python3 tools/envoi_fichiers.py                # envoie la SD puis la page
python3 tools/envoi_fichiers.py --zone sd      # seulement la carte SD (--zone page : seulement la page)
```

Les fichiers présents seulement sur la carte sont signalés mais gardés ; `--supprimer` les efface
(attention : la SD contient des sons qui ne sont pas dans le dépôt). `--verifier` fait relire tous
les fichiers par la carte au lieu de son cache d'empreintes.

Recharger ensuite la page sur les téléphones. Juste après
un téléversement, attendre quelques secondes avant ces commandes (le port USB revient).

Le moniteur série décode automatiquement les plantages (`esp32_exception_decoder`) et
horodate chaque ligne.

### Ce que les diagnostics doivent afficher

**`diag_capteurs`** : le scan I2C doit trouver `0x18 0x40 0x51 0x6B 0x70`, puis
`QMI8658 : OK` et `SHTC3 : OK`. Ensuite : accélération, gyroscope et inclinaison
5 fois par seconde, température / humidité et date / heure RTC toutes les 2 s, et un
message quand on appuie sur BOOT.
Pour **régler l'horloge**, taper dans le moniteur série `T AAAA-MM-JJ HH:MM:SS` (heure
locale, par exemple `T 2026-11-28 20:45:00`) puis Entrée. Si la RTC affiche
`HEURE PERDUE`, c'est que l'horloge s'est arrêtée depuis le dernier réglage.

**`diag_audio`** : `ES8311 : OK` et `ES7210 : OK`, puis trois bips dans le haut-parleur.
Chaque micro doit afficher `OK` (son du haut-parleur au moins 10 dB au-dessus du bruit
de la pièce). Ensuite, vu-mètre des deux micros ; BOOT rejoue les bips.

**`diag_ecran`** : un cadre blanc sur les bords, trois carrés rouge / vert / bleu (dans
cet ordre), le texte « Pixel LED » en jaune dans la moitié basse et un point cyan qui
défile au milieu. Si une moitié reste noire, vérifier la ligne E (GPIO 9) ; si les
couleurs sont inversées, vérifier R/G/B.

**`diag_sd`** (carte microSD FAT32 insérée) : type et taille de la carte, liste de la
racine, puis écriture et relecture de `/test.txt`. BOOT recommence le test.

**`diag_sd_debit`** (carte microSD avec 4 Mo libres) : la première fois, crée `/debit.bin`
(4 Mo, ~20 s), gardé ensuite sur la carte. Puis lecture du fichier en PSRAM avec plusieurs
tailles de blocs (≈ 3,1 Mo/s attendus, contenu `OK`) et lecture au rythme d'un WAV à
32 Ko/s puis 192 Ko/s (`rythme tenu`, 0 bloc en retard), 10 s chacun. L'écran montre des
balles, l'étape en cours puis les résultats (vert = OK) ; le port série affiche un bilan
avec les images/s pendant chaque test (~61 attendues). Durée ~35 s ; BOOT relance.
Avec `diag_sd_debit_psram` : ≈ 2,9 Mo/s et ~50 images/s attendus.

**`diag_ecran_128`** (une carte microSD insérée teste aussi la carte pendant l'affichage :
texte vert « SD OK n » à l'écran, `SD : … OK en 20 ms` sur le port série) : une seule
image sur les deux panneaux. Cadre blanc continu, coins
rouge (haut gauche), vert (haut droit), bleu (bas gauche), jaune (bas droit), gros « 2 »
en haut et « 1 » en bas avec des flèches vers le haut, ligne grise fine à la jonction, et
un point magenta qui descend sans sauter sur toute la hauteur. BOOT essaie un autre type
de chaînage (nom affiché en vert).

**`diag_wifi`** : sur le téléphone ou le PC, se connecter au Wi-Fi `PixelLED` (mot de passe
`pixelled123`, pas d'accès Internet : rester connecté), puis ouvrir `http://192.168.4.1`.
L'écran montre un plateau 8 × 8, un curseur clignotant, 10 balles blanches et
`TEL n SD OK` en haut. Les flèches déplacent le curseur, « Valider » colore la case à la
couleur du téléphone (1 rouge, 2 bleu, 3 vert, 4 jaune ; valider à nouveau l'efface),
« Lancer le dé » affiche le résultat 2 s à l'écran et sur tous les téléphones. Port série,
chaque seconde : ~60 images/s, téléphones connectés, mémoire interne libre (≈ 36 Ko avec un
téléphone), PSRAM libre et bilan du test SD. La couleur est réduite à 6 bits pour laisser
assez de mémoire interne au Wi-Fi.
Avec `diag_wifi_psram` (tampons en PSRAM, 8 bits) : ≈ 235 Ko de mémoire interne libre,
~40 images/s qui baissent quand on colore beaucoup de cases (le dessin pixel par pixel
est plus lent ; c'est attendu).

**`diag_couleurs`** / **`diag_couleurs_interne`** : en haut `8 BITS  PSRAM` (ou `6 BITS`,
`INTERNE`), puis un arc-en-ciel, le même arc-en-ciel qui s'assombrit jusqu'au noir, et
quatre rampes du noir au maximum (gris, rouge, vert, bleu). Les dégradés doivent être
continus, sans marches marquées. BOOT bascule entre 6 et 8 bits (la carte redémarre ;
le choix est gardé). Au démarrage, le port série affiche les temps de dessin d'un écran
complet (PSRAM 8 bits : ~38 ms ; mémoire interne 6 bits : ~22 à 26 ms).

**`diag_telecommande`** : télécommande allumée avec l'interrupteur de gauche au centre
(voir [telecommande/NOTES.md](telecommande/NOTES.md) ; ce diagnostic ne renvoie pas de couleur : la LED reste blanc faible). Port série, chaque seconde :
trames reçues (50 attendues), trames perdues, signal en dBm, adresse de la télécommande, puis
le minimum et le maximum de la seconde pour chaque commande (joysticks centrés sur 0, de -2000
à +2000 environ ; interrupteur brut 0 / ~2290 / 4095) et `bouton 1` s'il a été appuyé.
Ne pas ouvrir le port de la télécommande pendant l'essai : cela la redémarre ou arrête son programme.

**Montage de l'écran :** le panneau 1 (relié à la carte) est **en bas**, le panneau 2 est
**au-dessus, dans le même sens** (nappe OUT du 1 vers IN du 2). Dans le code :
`VirtualMatrixPanel_T<CHAIN_BOTTOM_RIGHT_UP_ZZ>` avec 2 rangées × 1 colonne de 128 × 64,
pilote `FM6126A`, `clkphase = false`.

### Tests unitaires

Les tests unitaires (framework Unity) vérifient la **logique** sans regarder l'écran.
Ils testent le code de [lib/calculs/](lib/calculs/), [lib/arene/](lib/arene/) et
[lib/formats/](lib/formats/), qui ne dépend pas d'Arduino.

```sh
pio test -e native          # sur le Mac, sans carte (quelques secondes)
pio test -e diag_capteurs   # les mêmes tests, exécutés sur la carte
```

Pour ajouter un test : écrire une fonction `void test_xxx()` dans
[test/test_calculs/test_main.cpp](test/test_calculs/test_main.cpp) et l'ajouter à
`lancerTests()` avec `RUN_TEST(test_xxx)`. Pour une nouvelle série de tests, créer un
dossier `test/test_yyy/`.

---

## Assistant vocal

L'écran **ASSISTANT** du menu répond à une question parlée (Valider ou BOOT, puis parler : l'envoi part
quand on se tait, 10 s au plus) : la réponse est dite sur le haut-parleur par une LED animée
dont la bouche suit la voix ; une ligne en bas de l'écran dit quoi faire. La carte doit être reliée au
Wi-Fi de la maison (page `/wifi`).

Il faut une clé d'API Mistral (payante à l'usage) dans `secrets.ini` (`mistral_cle`, hors de git,
modèle `secrets.ini.exemple`) : elle est intégrée au programme à la compilation, donc quelqu'un qui
a la carte en main peut l'extraire (fixer une limite de dépense sur le compte). La voix et le texte
des questions partent chez Mistral : refuser l'entraînement dans les réglages de confidentialité.

## Quiz

L'écran **QUIZ** du menu est un quiz parlé de 1 à 4 joueurs (les téléphones et télécommandes connectés) : chacun choisit
sa thématique (français, maths, animaux) et son niveau (5 ans, 9 ans, adulte), puis chacun son tour répond
à voix haute à 5 questions préparées par l'IA. La table dit la question, écoute, juge la réponse et dit le
verdict ; le classement s'affiche à la fin. À la fin, Valider ramène à l'accueil.

Pour appeler les joueurs par leur prénom, copier `sdcard/jeux/quiz/joueurs.exemple.txt` en `joueurs.txt` (un prénom par
ligne, hors de git) puis l'envoyer sur la carte (`python3 tools/envoi_fichiers.py --zone sd`) : chaque joueur choisit son
prénom au début ; il part chez Mistral avec la voix des questions. La table garde aussi, sur la carte, les questions déjà
posées (`historique_*.txt`, hors de git) pour ne pas les reposer. Mêmes exigences que l'assistant (Wi-Fi de la maison, clé Mistral dans
`secrets.ini`, les questions et les voix des réponses partent chez Mistral).

## Ajouter un jeu

1. Créer `src/jeux/<id>/` avec une classe dérivée de `noyau::Jeu`
   ([lib/noyau/jeu.h](lib/noyau/jeu.h)) : `init()`, `evenement()`, `actualiser()`,
   `dessiner()`, `fin()`. Tout ce qu'elle charge va dans l'arène (`contexte.arene`).
2. Ajouter une ligne dans [src/jeux/registre.cpp](src/jeux/registre.cpp) :
   `{"<id>", "Nom", noyau::fabriquer<MaClasse>}`.
3. Sur la carte SD, dossier `/jeux/<id>/` (modèle dans [sdcard/](sdcard/)) : `jeu.ini`
   (`nom=…`, `icone=icone.raw`) et l'icône 32 × 32, convertie depuis un PNG avec
   `python3 tools/png2raw.py icone.png` (copier la carte avec le Finder, puis
   `dot_clean -m /Volumes/<carte>` retire les fichiers « ._… » de macOS).

## Organisation du projet

```
PixelLED/
├── platformio.ini        Environnements de build (ne pas modifier sans concertation)
├── partitions_32MB.csv   Table de partitions de la flash 32 Mo
├── include/
│   └── board_pins.h      Brochage complet de la carte
├── src/
│   ├── main.cpp          Programme principal (environnement pixel) : menu -> jeu -> menu
│   ├── jeux/             Les jeux : registre.cpp (liste du menu), un dossier par jeu
│   └── diagnostics/      Programmes de diagnostic du matériel, un par environnement
├── sdcard/               Modèle du contenu de la carte microSD (à copier à la main)
│   └── jeux/<id>/        jeu.ini (nom, icône), icone.png (source) et icone.raw
├── tools/png2raw.py      Conversion d'une image PNG en .raw (icônes, images)
├── data/                 Ressources copiées dans LittleFS : index.html = page des manettes
├── lib/
│   ├── calculs/          Calculs purs (BCD, inclinaison…), sans Arduino
│   ├── arene/            Arène mémoire des jeux (noyau, C++ pur, testée sur le Mac)
│   ├── labyrinthe/       Génération du labyrinthe et bille qui roule dedans (C++ pur, testé sur le Mac)
│   ├── evasion/          Jeu Evasion : terrain avec murs, bille, ennemi sensible au bruit (C++ pur, testé sur le Mac)
│   ├── courtcircuit/     COURT-CIRCUIT : règles, robot d'essai, sons calculés, dessin
│   ├── pixelroad/        Pixel Road : monde procédural, voiture, règles d'un tour, tuiles, effets, caméra
│                         du décor (C++ pur, testé sur le Mac)
│   ├── plateau/          Plateau à cases : parcours, repérage (C++ pur, testé sur le Mac)
│   ├── reglages/         Réglages généraux : bornes, pas, défauts (C++ pur, testé sur le Mac)
│   ├── telecommande/     Télécommande CyberBrick : trames ESP-NOW, flèches, bouton, Dé (C++ pur, testé sur le Mac)
│   ├── formats/          Formats des fichiers : WAV, mélangeur audio, réglages .ini, niveaux texte, images .raw
│                         (C++ pur, testé sur le Mac)
│   └── noyau/            Noyau du jeu : Ecran (écran 128 × 128), Stockage (carte SD),
│                         Entrees (accéléromètre, bouton, commandes des joueurs),
│                         Audio (haut-parleur, micros), Reseau (Wi-Fi, manettes web, télécommande),
│                         dessin des plateaux, réglages en mémoire NVS, Toile (dessin dans
│                         une image en mémoire)
└── test/
    ├── test_calculs/     Tests unitaires de lib/calculs
    ├── test_arene/       Tests unitaires de lib/arene
    ├── test_formats/     Tests unitaires de lib/formats
    ├── test_labyrinthe/  Tests unitaires de lib/labyrinthe
    ├── test_evasion/     Tests unitaires de lib/evasion
    ├── test_pixelroad/   Tests unitaires de lib/pixelroad
    ├── test_plateau/     Tests unitaires de lib/plateau
    ├── test_reglages/    Tests unitaires de lib/reglages
    └── test_telecommande/ Tests unitaires de lib/telecommande
```

### Partitions (flash 32 Mo)

| Partition | Taille | Usage |
|---|---|---|
| `nvs` | 20 Ko | Réglages persistants |
| `otadata` | 8 Ko | Sélection de l'application OTA |
| `app0` / `app1` | 6,25 Mo chacune | Deux emplacements d'application (mise à jour OTA) |
| `spiffs` | ≈ 19,4 Mo | Système de fichiers **LittleFS** (ressources du jeu) |
| `coredump` | 64 Ko | Sauvegarde des plantages |

---

## Règles de code

- C++17, indentation de 2 espaces, **commentaires en français**.
- **Pas d'allocation dynamique dans la boucle de rendu** : tout allouer au démarrage.
- Gros buffers en **PSRAM** : `ps_malloc()` ou `heap_caps_malloc(…, MALLOC_CAP_SPIRAM)`.
- Répartition FreeRTOS : **rendu sur le cœur 1**, **capteurs et audio sur le cœur 0**.
- Bibliothèque d'affichage : *ESP32 HUB75 LED MATRIX PANEL DMA Display* (copie modifiée dans
  `lib/ESP32-HUB75-MatrixPanel-DMA`), avec `clkphase = false`.
- Écran redessiné en entier à chaque image (jeu à défilement) : préparer une image 128 × 128
  en mémoire et l'envoyer avec `Ecran::envoyerImage()` (~50 images/s en plein écran).
- Pour ajouter un diagnostic : créer `src/diagnostics/diag_xxx.cpp` et un environnement
  `[env:diag_xxx]` avec `extends = esp32` et `build_src_filter = -<*> +<diagnostics/diag_xxx.cpp>`.
