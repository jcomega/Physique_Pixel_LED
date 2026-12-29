# Plan : plateforme multi-jeux Pixel LED

Objectif : sur l'écran 128 × 128, plusieurs mini-jeux de société interactifs. Les joueurs
déplacent eux-mêmes des pions en plastique posés sur l'écran, vers les emplacements que
le jeu leur indique. Au démarrage, on choisit le jeu. Chaque jeu est un module séparé,
bâti sur les pilotes existants. Sons, images et niveaux sont sur la carte microSD,
modifiables sans recompiler.

Ce plan **réutilise** l'existant (`board_pins.h`, `lib/codecs`, `lib/rtc`, `lib/calculs`,
la config HUB75 validée dans `diag_ecran_128`, le montage SD validé dans `diag_sd`).

## Décisions prises

| Date | Sujet | Décision |
|---|---|---|
| 2026-12-06 | Détection des pions | **Aucune.** Le jeu ne voit pas les pions : il affiche où les poser (case en surbrillance, flèche, texte) et les joueurs les déplacent à la main |
| 2026-12-06 | Carte microSD | Sons et fichiers sont lus sur la SD. Les fichiers volumineux peuvent être copiés en PSRAM au chargement du jeu |
| 2026-12-06 | Audio | Micros et haut-parleur ne servent **jamais en même temps** : c'est l'un ou l'autre |
| 2026-12-06 | SD et affichage | La SD fonctionne pendant l'affichage DMA si elle est montée **avant** `dma->begin()` (validé, voir § 2) |
| 2026-12-06 | Commandes du joueur | **Webapp en Wi-Fi** sur téléphone ou PC (option B du § 3), validée par `diag_wifi` et `diag_wifi_psram` |
| 2026-12-06 | Écran | Tampons DMA en **PSRAM** et couleur **8 bits** ; replis 6 bits documentés (§ 4) |
| 2026-12-06 | Premier jeu | **Labyrinthe aléatoire**, cases de 8, 9 ou 10 px au choix, départ au centre ; fait après le noyau (§ 4, étape 8) |
| 2026-12-06 | Luminosité | **200** par défaut dans le programme principal |

## 1. Architecture

### Un seul firmware, un menu, des jeux en modules

Un seul programme (environnement `pixel`) contient le menu et tous les jeux. Le menu
lance le jeu choisi ; une action « retour » ramène au menu. Choix retenu plutôt qu'un
firmware par jeu (téléversement + redémarrage à chaque changement de jeu, et seulement
2 partitions OTA). Comme `pixel` compile déjà tout `src/` sauf `diagnostics/`, ajouter un
jeu ne demande aucune modification de `platformio.ini`.

```
boot → montage SD → init écran (HUB75, double tampon) → scan /jeux → MENU
MENU → (choix) → jeu->init() → boucle jeu → retour → jeu->fin() → MENU
```

L'ordre « SD puis écran » est obligatoire (validé le 2026-12-06).

### Interface commune d'un jeu

```cpp
// lib/noyau/jeu.h
struct Contexte {             // fourni par le noyau, valable pendant tout le jeu
  Ecran*  ecran;              // VirtualMatrixPanel 128x128 (config de diag_ecran_128)
  Entrees entrees;            // commandes du joueur (voir § 3), accéléromètre, niveau micros
  Audio*  audio;              // mode haut-parleur OU mode micros (jamais les deux)
  Stockage* sd;               // ouvrir("/jeux/<id>/...") ; chemins relatifs au dossier du jeu
  Arene*  memoire;            // arène PSRAM remise à zéro à chaque sortie de jeu
};

class Jeu {
 public:
  virtual ~Jeu() = default;
  virtual void init(Contexte& c) = 0;          // charge niveaux/sons depuis la SD
  virtual void actualiser(uint32_t dt_ms) = 0; // logique (cœur 1)
  virtual void dessiner() = 0;                 // dessine dans le tampon, sans allocation
  virtual void fin() {}                        // libère, coupe le son
};
```

- Chaque jeu s'enregistre dans **une table statique** (`src/jeux/registre.cpp`, une ligne
  par jeu : identifiant + fabrique). Pas d'allocation dynamique dans la boucle de rendu ;
  les gros tampons (images, niveaux, sons longs) viennent de l'arène PSRAM, remise à zéro
  à la sortie.
- Cœur 1 : rendu et logique du jeu. Cœur 0 : tâche FreeRTOS qui lit l'IMU et les
  commandes du joueur et remplit `Entrees` (copie protégée par un mutex ou une file,
  jamais d'I2C depuis le cœur 1), et tâche audio.
- La logique pure (grilles, déplacements autorisés, scores, dés, analyse des fichiers de
  niveau) va dans `lib/calculs/` ou une lib à part, **sans Arduino**, pour être testée
  avec `pio test -e native`.

### Pions : le jeu guide, les joueurs déplacent

Le jeu ne détecte pas les pions. Il doit donc :
- dessiner le **plateau** avec des cases bien visibles à la taille des pions ;
- **indiquer** où poser ou déplacer un pion (case qui clignote, flèche, couleur du joueur) ;
- **attendre une confirmation** du joueur (« pion posé ») avant de continuer, puisqu'il
  ne peut pas le vérifier lui-même.

La taille des cases dépend des pions (à mesurer) : sur 128 × 128, une case de 16 px
donne un plateau de 8 × 8, une case de 8 px un plateau de 16 × 16.

### Audio : un mode à la fois

Haut-parleur (ES8311) et micros (ES7210) partagent le même bus I2S. Comme ils ne servent
jamais en même temps, le module `Audio` a deux modes exclusifs :
- `jouer(fichier)` : ampli allumé, lecture d'un WAV ;
- `ecouter()` : ampli coupé, mesure du niveau des micros (comme `diag_audio`).

Passer d'un mode à l'autre coupe le précédent. Une seule tâche audio, sur le cœur 0.

### Menu de démarrage

- Liste construite en lisant `/jeux/*/jeu.ini` sur la SD (nom, icône) : ajouter un jeu
  = copier un dossier, le menu l'affiche sans recompiler.
- Navigation et validation avec les commandes du joueur (§ 3).
- Le dernier jeu joué est mémorisé dans la NVS et présélectionné.
- Sans SD ou sans `/jeux`, le menu affiche les jeux compilés avec leur nom par défaut.

### Organisation des dossiers du dépôt

```
include/board_pins.h        inchangé
lib/
  codecs/ rtc/ calculs/     existants
  noyau/                    Contexte, Jeu, Entrees (cœur 0), Audio, Stockage (SD), Arene, Menu
  formats/                  analyse WAV / BMP / niveaux texte (pur C++, testé en native)
src/
  main.cpp                  init matériel + menu (remplace le test flash/PSRAM)
  jeux/
    registre.cpp            table des jeux
    <jeu1>/<jeu1>.cpp .h    un dossier par jeu, dépend de lib/noyau uniquement
  diagnostics/              inchangé
sdcard/                     modèle du contenu de la SD, copié tel quel sur la carte
test/test_formats/ ...      tests Unity des formats
```

Le dossier `sdcard/` du dépôt sert de référence versionnée (sons et niveaux d'exemple) ;
on le copie sur la microSD à la main. `data/` (LittleFS) ne garde que le strict minimum
de secours (police, icône d'erreur).

## 2. La carte microSD

### Ce qui est validé (2026-12-06)

- Montage `SD_MMC` en 1 bit (CLK 1, CMD 44, D0 17), carte SDHC 16 Go en FAT32 (`diag_sd`).
- **Fonctionne pendant l'affichage DMA** si montée avant `dma->begin()` (`diag_ecran_128`) :
  écriture + relecture d'un petit fichier toutes les 2 s, 100 % de réussite.
- Un accès prend **≈ 20 ms** (pire cas mesuré 47 ms). L'animation reste à **≈ 67 images/s**,
  mais l'image pendant laquelle on accède à la SD est retardée d'autant.
- **Débit** (`diag_sd_debit`, écran et Wi-Fi allumés, lectures depuis une tâche du cœur 0) :
  lecture **≈ 3,1 Mo/s** quelle que soit la taille des blocs (4 à 64 Ko), directement en PSRAM ;
  1 Mo chargé en PSRAM en **320 ms**. Lecture au rythme d'un WAV tenue à 32 Ko/s et 192 Ko/s
  (bloc de 4 Ko lu en 3 ms au pire). L'écran reste à ~61 images/s, sans saccade.
  Écriture d'un nouveau gros fichier lente : **0,18 Mo/s**.

### Stratégie de lecture

1. **Petits fichiers** (`.ini`, niveaux, scores) : lus directement sur la SD, au chargement
   du jeu ou entre deux tours.
2. **Gros fichiers** (images, sons longs) : copiés en PSRAM (16 Mo) au chargement du jeu,
   puis utilisés depuis la mémoire pendant la partie.
3. **Sons en flux** (musique trop longue pour la PSRAM) : lus par morceaux depuis la tâche
   audio sur le cœur 0, pour ne pas bloquer le rendu. Débit validé : même un WAV 48 kHz
   stéréo n'utilise que ~6 % du débit de la carte.
4. **Écritures** (scores) : en mémoire pendant la partie, écrites sur la SD au retour au menu.
   Pas de grosse écriture pendant une partie (0,18 Mo/s).

### Organisation de la carte

Formatée en FAT32.

```
/sons/*.wav                  sons communs à tous les jeux (liste ci-dessous)
/jeux/<id>/                  un dossier par jeu, <id> = nom court sans espace
  jeu.ini                    nom=Labyrinthe  version=1  icone=icone.raw
  icone.raw                  32x32, RGB565 brut + en-tête de 4 octets (2052 octets)
  niveaux/01.txt 02.txt ...  niveaux / plateaux
  sons/*.wav                 effets et musiques
  images/*.raw               sprites et fonds
  scores.txt                 meilleurs scores (écrit par le jeu)
```

Réglages généraux (luminosité, volume…) : dans la mémoire NVS de la carte, pas sur la SD
(écran Réglages, étape 9). Dernier jeu lancé : NVS aussi.

#### Sons communs (`/sons`, inventaire du 2026-12-07, sons de Pixel Road ajoutés le 2026-12-13)

Tous en WAV PCM 16 bits mono 22 050 Hz. Chemins des sons partagés dans `lib/noyau/sons.h`.
Sons en mémoire : mélangeur de 4 voix (`jouer(son)` = voix 0, un son y remplace le précédent) ;
un fichier lu en continu depuis la SD joue seul. Les micros se taisent pendant un son et
reprennent après.

| Fichier | Durée | Usage |
|---|---|---|
| `laser1.wav` | 0,4 s | libre depuis le 2026-12-18 (ancien son des flèches) ; jeu Test |
| `dice1.wav` | 4,1 s | lancer de dé : Test, le début (1,5 s) ; Plateau, le dé qui tombe (à partir de 2,55 s) |
| `applause.wav` | 4,9 s | victoire : classement (Labyrinthe, Evasion, Pixel Road), partie gagnée (Plateau) |
| `heartbeats1.wav` | 8,2 s | Evasion : ennemi lent, un coup (0,35 s) toutes les 1,5 s, écoute entre deux |
| `heartbeats2.wav` | 7,1 s | Evasion : ennemi à vitesse moyenne, un coup toutes les 0,9 s |
| `heartbeats3.wav` | 4,0 s | Evasion : ennemi rapide, un coup toutes les 0,5 s |
| `snoring.wav` | 3,7 s | Evasion : ennemi à moins de 30 px de la bille, à la place du battement (1 s, puis 1 s d'écoute) |
| `hungry.wav` | 1,3 s | Evasion : bille attrapée |
| `correct_answer1.wav` | 1,5 s | libre (ancien son de victoire) ; jeu Test (Valider = son suivant) |
| `correct_answer3.wav` | 2,5 s | libre ; jeu Test |
| `blip01.wav` | 0,5 s | libre ; jeu Test |
| `coin01.wav` | 0,4 s | Pixel Road : pièce ramassée ; LAVE RUSH : caisse ; jeu Test |
| `moteur.wav` | 0,75 s | Pixel Road : moteur en boucle (voix 1), plus aigu avec la vitesse ; jeu Test : ▲ |
| `collision.wav` | 0,34 s | Pixel Road : choc qui coûte du temps (voix 2) |
| `test.wav` | 0,37 s | Pixel Road : dépannage (voix 2) |
| `sirene.wav` | 2,0 s | Pixel Road, la nuit : police (voix 3) |
| `lave_grondement.wav` | 3,0 s | LAVE RUSH : grondement de la lave en boucle (voix 3), plus fort près de la lave |
| `brulure.wav`, `vapeur.wav` | 1,1 s, 0,8 s | LAVE RUSH : cœur perdu dans la lave (voix 2 et 0) |
| `perdu.wav` | 1,8 s | LAVE RUSH : fin du tour (dernière vie perdue) |
| `arbre.wav` | 1,1 s | AVENTURE, LAVE RUSH, Arène Combat : un arbre tombe sous un tank |
| `boule_feu.wav`, `chef_detruit.wav` | 1,6 s, 2,0 s | AVENTURE, au volcan : boule de feu qui tombe, tank chef détruit (voix 2) |
| `monde_sauve.wav` | 3,6 s | AVENTURE : victoire au volcan |
| `boss_arrivee`, `boss_eventail`, `boss_visee`, `boss_canon`, `boss_couronne`, `boss_lave`, `boss_choc` (.wav) | 0,6 à 3 s | AVENTURE, boss final (voix 2), choisis à l'écoute le 2026-12-29 |

AVENTURE reprend aussi les sons de LAVE RUSH (lave, moteur, armes, caisses) et la sirène de Pixel Road.

**Base de données des sons** : `sdcard/sons/catalogue.csv` (s'ouvre dans un tableur) : catégorie, durée,
niveau sur petit haut-parleur, jeux qui l'utilisent, présence dans le projet et sur la microSD, source,
licence, note. Après tout ajout ou changement : `python3 tools/catalogue_sons.py /Volumes/DATA/sons`
(microSD dans le Mac ; sans argument : projet seulement), puis compléter à la main catégorie, source,
licence et note. Niveau sous -25 dB : sans doute trop faible sur la table.
`/sons/bibliotheque/` (microSD seulement) : 291 sons CC0 en réserve, au format de la table ; pour en
utiliser un, le copier dans `sdcard/sons/`. Dépôt public : n'y mettre que des sons libres de droits.

Ajoutés le 2026-12-18 (CC0 ou calculés) :

| Fichier | Usage |
|---|---|
| `menu_7_harpe.wav` | flèches : menu, écrans de choix, Réglages (`sons::FLECHE`) ; `menu_1` à `menu_6` = variantes, pas utilisées |
| `valider.wav` | jeu lancé depuis le menu (`sons::VALIDER`, lu en flux depuis la SD) |
| `jingle_nes.wav` | tour fini : Labyrinthe, Evasion, Pixel Road (`sons::ARRIVEE`) |
| `bille_roule.wav`, `bille_mur.wav`, `menu_b.wav` | Labyrinthe : bille (boucle de 2,1 s, voix 1, selon la vitesse), choc (voix 2), 10 dernières secondes |
| `pion_b.wav` | Plateau : pion posé |
| `balles.wav` | Balles : balle contre le bord |
| `ennemi.wav` | Evasion : ennemi ajouté |
| `temps.wav` | Pixel Road : bonus de temps |
| `barriere.wav` | Arène Combat : entrée qui se ferme (chocs : `collision.wav` ; moteurs : `moteur.wav`, voix 1 et 3) |
| `canon_a`, `touche_a`, `mine_posee`, `mine_a` | Arène Combat et LAVE RUSH : tir, obus qui touche (moins fort sur le décor), mine posée, mine qui explose (aussi le méga-obus) |
| `mur.wav`, `detruite.wav` | Arène Combat et LAVE RUSH : obus contre le décor, voiture ou tank détruit |
| `canon_b.wav` | LAVE RUSH : tir ennemi |
| `canon_c.wav`, `touche_b.wav`, `mine_b.wav`, `vide.wav` | variantes pour Arène Combat, pas utilisées (`vide.wav` trop faible : son calculé à la place) |
| `bonus.wav` | Plateau : case bonus ; LAVE RUSH : cœur ramassé ; Arène Combat : bonus ramassé (remise sur la route : `test.wav`, comme Pixel Road) |
| `menu_a`, `pion_a`, `choc`, `tic` | trop faibles sur le petit haut-parleur de la table (essai du 2026-12-18) : pas utilisés |
| `jingle_hit`, `jingle_sax`, `jingle_steel` | variantes, pas utilisées |

Formats volontairement simples, lisibles sans bibliothèque supplémentaire :

| Contenu | Format | Détail |
|---|---|---|
| Réglages (`.ini`) | texte `clé=valeur`, une par ligne, `#` = commentaire | analyseur maison dans `lib/formats` |
| Niveaux / plateaux | grille ASCII, un caractère = une case | légende définie en tête de fichier ; modifiable dans n'importe quel éditeur de texte |
| Sons | WAV PCM 16 bits, mono ou stéréo, 8 à 48 kHz (convertis en 48 kHz stéréo) | depuis l'arène en PSRAM (`chargerSon`) ou en flux depuis la SD, vers l'ES8311 |
| Images | RGB565 brut (`.raw`) avec 4 octets d'en-tête largeur/hauteur (16 bits petit-boutistes) | décidé le 2026-12-06 : `.raw` seul, pas de BMP |

Exemple de niveau (`niveaux/01.txt`) :

```
# légende: # mur, . vide, S départ, E arrivée, o pièce
largeur=16 hauteur=16 case=8
################
#S.....#.......#
...
```

## 3. Commandes du joueur (décidé : webapp Wi-Fi)

Besoins : déplacer un curseur ou choisir une case, valider une action, naviguer dans le
menu ; idéalement aussi une interface pour le joueur (texte d'indication, lancer de dé,
choix multiples).

| Option | Pour | Contre |
|---|---|---|
| **A. Boutons sur IO45 / IO46** | Simple, sans téléphone | IO45 et IO46 ne sont **pas analogiques** sur l'ESP32-S3 (l'ADC n'existe que sur GPIO 1 à 20) : pas de joystick analogique direct. Ce sont des broches de démarrage (*strapping*) : un joystick ou une résistance de tirage vers le 3,3 V peut empêcher la carte de démarrer. Seulement 2 boutons tout-ou-rien |
| **B. Webapp en Wi-Fi** | Interface riche sur téléphone ou PC (texte, dé, menus, un écran par joueur), aucun matériel à ajouter, marche sur iPhone et Android | Il faut un téléphone ; coexistence Wi-Fi + écran DMA + SD à valider (mémoire interne) |
| C. Bluetooth (Web Bluetooth) | Pas de réseau Wi-Fi | Ne fonctionne pas dans Safari sur iPhone |

Décision (2026-12-06) : **B**, avec le bouton BOOT (et éventuellement 2 boutons sur IO45 / IO46,
câblés vers la masse) comme secours sans téléphone. Validé par `diag_wifi` (étape 1).

Flèches gardées enfoncées (2026-12-12, pour conduire dans Pixel Road) : la page envoie la
flèche dès l'appui (`H`, `B`, `G`, `D` : événement habituel) puis `H-`… au relâchement ; le jeu
lit `Entrees::maintenus(joueur)`. Tout est relâché si le téléphone se déconnecte, se tait 6 s
ou passe en arrière-plan.

## 4. Étapes d'implémentation

Chaque étape se termine par un programme qui compile (`pio run -e …`) et qu'on valide sur
la carte avant la suivante. On demande avant tout téléversement et toute modification de
`platformio.ini`.

1. **Diagnostics restants**
   - ✅ SD seule (`diag_sd`) et SD pendant l'affichage (`diag_ecran_128`), 2026-12-06.
   - ✅ Débit de lecture de la SD avec écran et Wi-Fi allumés (`diag_sd_debit`), 2026-12-06 :
     ≈ 3,1 Mo/s, flux WAV tenu jusqu'à 192 Ko/s, aucune saccade (détails au § 2).
   - ✅ Commandes : diagnostic Wi-Fi (`diag_wifi`), 2026-12-06. Point d'accès `PixelLED`,
     page web en WebSocket (flèches, Valider, dé), curseur et dé à l'écran, SD testée en
     même temps : ~60 images/s, SD 100 % OK. Avec les tampons de l'écran en mémoire
     interne, couleur réduite à 6 bits obligatoire.
   - ✅ Deux téléphones en même temps (`diag_wifi_psram`), 2026-12-06 : commandes, couleurs
     par téléphone, dé et textes reçus sur les deux, reconnexion après mise en veille.
     Aucune erreur ; ~3 Ko de mémoire interne par connexion (minimum 223 Ko libres à deux).
   - ✅ Tampons de l'écran en PSRAM (`diag_wifi_psram`, `diag_sd_debit_psram`,
     `diag_couleurs`), 2026-12-06 : **configuration retenue = PSRAM + 8 bits** (voir
     ci-dessous). Essai de 4 min avec un téléphone : aucun défaut, aucune relance du DMA.
2. **Noyau** (`lib/noyau`) : `Ecran` (config 128×128 factorisée depuis `diag_ecran_128`,
   avec **un seul réglage** pour passer de la configuration retenue aux replis 6 bits),
   montage SD avant l'écran, `Arene` PSRAM, `Entrees` (tâche cœur 0), `Stockage`.
   Le rendu ne redessine que ce qui change (voir ci-dessous).
   - ✅ `Ecran` (`lib/noyau/ecran.h`), 2026-12-06 : validé sur la carte par la démo de
     `src/main.cpp` (PSRAM 8 bits, luminosité 200, ~51 images/s, 335 Ko de mémoire interne libre).
   - ✅ `Stockage` (`lib/noyau/stockage.h`), 2026-12-06 : montage avant l'écran, chemins
     relatifs au dossier du jeu, lire / écrire / lister sans allocation. Validé avec la
     carte (écriture + relecture, liste de la racine) et sans carte (le programme continue).
   - ✅ `Arene` (`lib/arene/arene.h`, à part pour être testée en `native`), 2026-12-06 :
     8 Mo réservés en PSRAM au démarrage, 9 tests unitaires ; validée sur la carte
     (4 Mo chargés depuis la SD en 1,3 s, `vider()`, demande trop grande refusée).
   - ✅ `Entrees` (`lib/noyau/entrees.h`), 2026-12-06 : tâche sur le cœur 0 à 50 Hz,
     file d'événements (bouton BOOT, secousse ; types des téléphones déjà prévus),
     inclinaison relative à la position au démarrage, dans le repère de l'écran (réglée
     à l'essai : la bille roule vers le côté le plus bas), secousse à 0,3 g. Validé sur
     la carte. **Étape 2 terminée.**
3. **Formats** (`lib/formats`) : analyseurs `.ini`, niveaux texte, en-tête WAV, `.raw` ;
   tests Unity en `native`.
   - ✅ 2026-12-06, C++ pur sans allocation, 19 tests en `native` (avec le WAV de l'étape 4) :
     `LecteurIni` (`ini.h` : clé=valeur, commentaires # ou ;, entier / booléen avec valeur
     par défaut, 32 clés au plus), `Niveau` (`niveau.h` : commentaires puis en-tête
     `largeur=… hauteur=…` puis la grille, 128 × 128 cases au plus, « = » interdit dans la
     grille), `analyserRaw` (`raw.h` : en-tête de 4 octets, taille exacte vérifiée ;
     icône 32 × 32 = 2052 octets). Décidé : niveaux en grille texte (pas de JSON), images
     en `.raw` seulement (pas de BMP). À brancher sur la carte avec le menu (étape 6).
4. **Audio** : lecture WAV depuis la PSRAM ou en flux depuis la SD via l'ES8311, et mode
   micros, exclusifs (à partir de `diag_audio`).
   - ✅ `Audio` (`lib/noyau/audio.h`), 2026-12-06 : tâche sur le cœur 0, ordres sans
     attente depuis le jeu ; `jouer(chemin)` en flux depuis la SD, `jouer(son)` depuis la
     mémoire (`chargerSon()` dans l'arène), `ecouter()` (niveau des 2 micros, reprend
     seule après un son), volume 70 par défaut, ampli allumé seulement pendant les sons.
     WAV PCM 16 bits, mono ou stéréo, 8 à 48 kHz, convertis en 48 kHz stéréo
     (`lib/formats/wav.h`, 11 tests en `native` ; l'en-tête WAV de l'étape 3 est donc fait).
     Validé sur la carte : 6 sons de la SD (exportés sur Mac, bloc de remplissage de 4 Ko
     avant les échantillons) joués propres, ~41 à 49 images/s pendant la lecture,
     289 Ko de mémoire interne libre.
5. **Commandes du joueur** : webapp Wi-Fi (§ 3), branchée sur `Entrees::envoyer()`.
   Prévoir une commande « recalibrer » pour reprendre la position « à plat » de
   l'inclinaison sans redémarrer (aujourd'hui elle est prise au démarrage seulement).
   - ✅ `Reseau` (`lib/noyau/reseau.h`), 2026-12-06 : point d'accès `PixelLED`, page
     `data/index.html` en LittleFS, 4 joueurs avec une couleur chacun, numéro gardé après
     une reconnexion (jeton dans le navigateur), commandes -> événements de `Entrees`,
     messages et dé vers les téléphones, signal de présence (téléphone verrouillé vu
     absent après 6 à 8 s). Validé avec un téléphone : commandes, dé, 5 verrouillages /
     retours, ~40 images/s, ~190 Ko de mémoire interne libre.
   - ✅ « Recalibrer » (`Entrees::recalibrer()`, bouton de la page), validé.
   - ✅ Décalage de ~8° de l'inclinaison au repos corrigé : le capteur oscille ~0,4 s après
     sa mise en route ; ces mesures sont ignorées et la position à plat exige 0,5 s de
     mesures stables (`calculs::MoyenneStable`, 3 tests). **Étape 5 terminée.**
   - `uploadfs` échoue sur cette carte : envoi de `data/` à la main (commandes dans le README).
6. **Interface `Jeu` + registre + menu** dans `pixel`, avec un jeu d'essai (balles
   rebondissantes tiré de `diag_ecran_128`) pour valider le cycle menu → jeu → menu.
   - ✅ 2026-12-06 : `lib/noyau/jeu.h` (`Contexte`, `Jeu`, fabrique dans l'arène),
     `src/jeux/registre.cpp`, menu (`lib/noyau/menu.h` : un jeu à la fois en grand, icône
     et nom lus sur la SD, dernier jeu en NVS, tous les joueurs commandent). Retour au menu
     par le bouton « ⌂ Retour au menu » des téléphones, avec confirmation (BOOT est
     difficile d'accès : pas utilisé). Jeux **Balles** (inclinaison) et **Test** (ancienne
     démonstration). Icônes 32 × 32 de Test, Balles et Labyrinthe dans `sdcard/jeux/`,
     outil `tools/png2raw.py`. Validé sur la carte : menu ~52 images/s, Balles ~60,
     Test ~38, arène vidée à chaque changement. **Étape 6 terminée.**
7. **Plateau et pions** : affichage d'un plateau, indication des cases où poser un pion,
   confirmation par le joueur.
   - Décidé le 2026-12-06 : taille des cases réglable, 8, 9 ou 10 px (16, 14 ou 12 cases,
     même géométrie que le labyrinthe) ; la case où poser le pion clignote à la couleur du
     joueur ; confirmation par Valider sur le téléphone du joueur ; module réutilisable +
     jeu de démonstration avec sa propre icône.
   - ✅ 2026-12-06 : `lib/plateau` (parcours en serpentin, avance bornée à la dernière case,
     case sous un pixel ; 4 tests native), `lib/noyau/dessin_plateau.h` (grille, case
     remplie, clignotement 2 fois par seconde) et jeu **Plateau** (course de pions : dé du
     joueur du tour, case d'arrivée qui clignote, Valider ; dépasser la dernière case
     suffit pour gagner). Validé sur la carte : ~51 images/s, arène 68 Ko (son compris),
     ~190 Ko de mémoire interne libre. **Étape 7 terminée.**
8. **Premier vrai jeu : labyrinthe aléatoire** (décidé le 2026-12-06), après le noyau.
   Le pion part du centre ; le but est de trouver la sortie. **Taille des cases choisie
   avant chaque génération** pour régler la difficulté : 8 px (16 cases de large),
   9 px (14 cases) ou 10 px (12 cases). Génération dans une lib pure C++ testée en
   `native`.
   - Décidé le 2026-12-06 : le pion est une **bille qu'on fait rouler en penchant la
     table** ; murs fins (1 px) ; labyrinthe visible en entier ; départ tiré au hasard
     parmi les 4 cases du centre ; **course contre la montre chacun son tour** (joueurs
     connectés au début de la manche, Valider sur son téléphone lance le chrono, 2 min au
     plus) ; à l'arrivée, temps affiché et son `/sons/correct_answer1.wav` ; classement des temps,
     Valider = nouvelle manche, dé = changer de taille.
   - ✅ 2026-12-06 : `lib/labyrinthe` (génération, géométrie, physique de la bille ;
     8 tests native : labyrinthe parfait, une seule sortie, la bille ne traverse jamais un
     mur…) et `src/jeux/labyrinthe/`. Validé sur la carte : ~60 à 68 images/s, arène
     68 Ko (son compris), ~190 Ko de mémoire interne libre ; rebond réglé à 0,5 après
     essai. **Étape 8 terminée.**
9. **Jeux suivants**, un dossier chacun ; ajustements : luminosité max, scores, volume.
   - ✅ 2026-12-06 : **menu Réglages** (décidé : entrée du menu, tous les joueurs, effet
     immédiat, mémoire NVS de la carte, fonctionne sans SD). Luminosité 16 à 255 (affichée
     en %), volume 40 à 90 % par pas de 5, sensibilité de l'inclinaison 50 à 200 % (vitesse
     des billes de Balles et Labyrinthe), seuil de secousse 0,15 à 0,60 g, Recalibrer.
     Logique pure `lib/reglages` (5 tests native), `lib/noyau/memoire_reglages.h`, écran
     `src/jeux/reglages/`. Réglages lus au démarrage, enregistrés en quittant l'écran ;
     validé sur la carte (relus après RESET et après un téléversement).
   - ✅ 2026-12-07 : jeu **Evasion** (décidé : terrain sans murs, bille au centre, sortie au
     hasard sur un bord comme le labyrinthe ; un ennemi apparaît à côté de la sortie et
     réagit au bruit de la pièce : immobile sous un seuil choisi avant chaque partie, de plus
     en plus rapide au-dessus ; chacun son tour avec chrono ; bille attrapée = partie perdue
     pour ce joueur). Logique pure `lib/evasion` (8 tests native), jeu `src/jeux/evasion/`
     (vu-mètre des micros pour régler le seuil, ennemi violet qui rougit en accélérant).
     Validé sur la carte : ~68 images/s, arène 68 Ko (son compris), ~190 Ko de mémoire
     interne libre.
   - ✅ 2026-12-07 : **murs dans Evasion** (décidé : labyrinthe allégé, quantité choisie
     avant chaque partie, l'ennemi contourne les murs, nouveau terrain à chaque manche,
     murs fins bleus). Grille de 8 × 8 cases de 16 px : un vrai labyrinthe dont on garde
     20, 35 ou 50 % des murs intérieurs (Peu, Moyen, Beaucoup), donc sortie toujours
     atteignable ; centre dégagé. Physique libre par rectangles de 1 px (bille et ennemi) ;
     ennemi par le plus court chemin de case en case. 10 tests native. Validé sur la carte.
   - ✅ 2026-12-07 : **sons** (inventaire de `/sons` au § 2) : laser sur les flèches partout,
     début de `dice1.wav` aux lancers de dé, applaudissements à la victoire dans tous les
     jeux ; Evasion : battements de cœur de plus en plus rapprochés quand l'ennemi accélère
     (un coup de 0,35 s toutes les 1,5 / 0,9 / 0,5 s, écoute entre deux) ou ronflement s'il
     est à moins de 30 px (pendant un son, l'ennemi garde la vitesse mesurée avant) ;
     « hungry » quand la bille est attrapée.
   - ✅ 2026-12-07 : **ennemis ajoutés avec le dé** dans Evasion : n'importe quel joueur,
     avant le départ ou pendant la course, 4 ennemis au plus (son du dé), placés autour de la
     sortie (`placerEnnemi(rang)`) ; tous à la même vitesse, ils ne se gênent pas ; chaque
     tour repart avec un seul ennemi. Validé sur la carte avec les sons (~67 images/s, arène
     1,5 Mo avec tous les sons).
10. **Aventure** : portage de *Pixel Road 192*, jeu de voiture vue de dessus fait par
    l'utilisateur avec Perplexity (carte procédurale infinie, routes, décor, pièces +3 s,
    chrono de 60 s, collisions, trafic, nuit et police). Étapes envisagées, une PR chacune :
    0) affichage plein écran rapide ; 1) carte procédurale en tuiles (décor cuit une fois en
    PSRAM, générée en avance), voiture, pièces, chrono, collisions, puis bascule de l'écran
    en tâche de fond si la mesure le justifie ; 2) trafic (voitures tournées précalculées) ;
    3) mélangeur audio dans le noyau (plusieurs voix, boucles, vitesse de lecture pour le
    moteur) ; 4) nuit, police et sirène. Questions en attente : nom, commandes, joueurs,
    échelle, activation de la nuit, sons, graphismes.
    - Décidé le 2026-12-12 : nom **Pixel Road** dans le menu ; commandes au choix sur l'écran
      avant la manche (inclinaison : gauche / droite tournent la voiture par rapport à sa
      direction, avant / arrière accélèrent et freinent ; ou flèches du téléphone gardées
      enfoncées) ; chacun son tour avec classement au nombre de pièces (égalité : distance),
      même carte pour tous les joueurs d'une manche, nouvelle carte à la manche suivante ;
      1 unité du jeu d'origine = 1 pixel ; dé = nuit (étape 4), sans effet avant ; sons pour
      l'instant `coin01` (pièce) et `applause` (fin) ; transparences et dégradés remplacés par
      des couleurs pleines. Étape 1 découpée : 1a boutons maintenus, 1b logique du jeu dans
      `lib/pixelroad` (testée en native), 1c le jeu à l'écran.
    - ✅ 2026-12-12 : **étape 0, affichage plein écran rapide**. Mesures avec un jeu
      temporaire de défilement plein écran (retiré ensuite, dans l'historique git) :
      pixel par pixel 18,5 images/s (envoi 35,7 ms) → ligne par ligne 22,6 → paires de
      lignes (y et y + 32 partagent les mêmes cases du tampon) 25,4 → tables de couleurs
      précalculées 40,7 (envoi 10,4 ms : c'était le calcul qui limitait, pas la PSRAM
      octale à 80 MHz) → partage sur les 2 cœurs **50,8 images/s** (envoi 7,2 ms).
      `afficher()` prend ~7 ms : vidage du cache 1,1 ms et attente de la fin de l'image
      affichée (jusqu'à 8,3 ms à 120 Hz, impossible à supprimer). Bibliothèque HUB75
      copiée dans `lib/` (retirée de `lib_deps`) avec `writeRowPair565()` ;
      `noyau::Ecran::envoyerImage()` (tâche d'aide sur le cœur 0, priorité 1) ;
      `Jeu::pleinEcran()` (pas d'effacement) ; durée de la bascule dans le journal série.
    - ✅ 2026-12-12 : **étape 1a, flèches gardées enfoncées** sur les téléphones (§ 3) :
      `Entrees::maintenus()`, page web mise à jour. Validé sur la carte : 85 appuis, 85
      relâchements, appuis longs suivis, rien de bloqué après un verrouillage du téléphone ;
      les flèches réagissent maintenant dès l'appui dans tous les jeux.
    - Décidé le 2026-12-12 pour la suite : pas de copie fidèle, un monde procédural qui
      se construit quand la voiture avance, avec de gros ajouts : 6 régions (campagne,
      forêt, ville, lacs et rivières, désert, neige), bonus +10 s et pièce triple, combo,
      flèche vers la pièce la plus proche, conduite selon le sol, ronds-points, ponts,
      faux relief ; chrono lancé à la première accélération ; tour de 60 s. Découpage :
      1b logique, 1c jeu jouable sur la carte, 1d effets (relief, ombres, eau animée,
      traces de pneus, poussière, caméra en avance, secousses, affichage des bonus).
    - ✅ 2026-12-12 : **étape 1b, logique du monde** dans `lib/pixelroad` (namespace
      `pixelroad`, 15 tests en native) : bruit déterministe (même graine = même monde),
      régions, routes sur une grille de cases de 64 px (grandes routes ondulées, routes et
      chemins en S, rues droites en ville, ronds-points), rivières, lacs, ponts, glace et
      oasis, décor par case (jamais sur la route ni dans l'eau), pièces sur les routes ;
      voiture (vitesse et accroche selon le sol, la glace glisse, l'eau bloque) ; règles
      d'un tour (`Tour` : pièces, combo ×2 / ×3, bonus, collisions -2 s). Sur le Mac : sol
      d'une case 64×64 en 4 ms, décor 0,12 ms (à mesurer sur l'ESP32 en 1c).
    - ✅ 2026-12-12 : **étape 1c-1, le monde qui défile et la voiture qu'on conduit** :
      jeu `src/jeux/pixelroad/` (caméra centrée, carte fixe nord en haut, pièces qui
      tournent, voiture avec pare-brise et phares, chrono et points écrits avec contour
      noir via `noyau::Toile`), tuiles de 64 × 64 px peintes (sol, bords des routes et de
      l'eau, planches des ponts, sillons, décor vu de dessus) et préparées en avance
      (`lib/pixelroad/tuiles.h`). Une tuile prenait **240 ms** sur l'ESP32 (60 fois le
      Mac) : freezes jusqu'à 0,9 s et 2 s au lancement d'un monde. Optimisations
      mesurées : bruits sur une maille de 8 px en cache, courbes sans `sinf`, rejet des
      routes lointaines, -O2 → 65 ms ; sol calculé par tuile (`ZoneSol`, identique à
      `sol()`) → **~35 ms**. Résultat : aucune tuile en urgence même à 75 px/s, lancement
      0,3 s, 40 à 49 images/s en roulant (4 ms de préparation par image), 50,9 à l'arrêt.
      Blocages trouvés en jouant (voiture immobile 10 à 20 s) : reproduits sur le Mac
      avec la graine du journal série, c'était l'eau au bord des ponts et des lacs. La
      voiture glisse maintenant le long des obstacles et pivote sur place si bloquée ;
      reste un cas rare (en travers d'un pont étroit) : Valider = dépannage (route la plus
      proche, -2 s), validé sur la carte. Reste pour 1c-2 : écran de choix des commandes
      (inclinaison pas encore essayée), tour de chaque joueur, classement, sons.
    - ✅ 2026-12-13 : **étape 1c-2, la partie complète** : écran de choix des commandes
      (flèches ou inclinaison, un choix pour la manche), chacun son tour dans le même
      monde, téléphone déconnecté = abandon (0 point), score du tour affiché 3 s, classement
      aux points (égalité : distance), applaudissements à la fin de chaque tour et au
      classement, Valider = rejouer dans un nouveau monde, dé = changer de commandes ;
      voiture à la couleur du joueur ; les téléphones reçoivent « J2 : 34 s, 12 points »
      chaque seconde. Inclinaison essayée sur la carte : tourner par rapport à la voiture
      était perturbant (gauche / droite inversées quand elle descend) → **conduite
      absolue** : on penche vers où on veut aller, la voiture s'y oriente et accélère
      selon l'inclinaison, demi-tour en avançant, pas de marche arrière. Mains sur le
      plateau → **une tape** (secousse) dépanne aussi, aux flèches comme à l'inclinaison
      (aucune secousse involontaire relevée en conduisant, jusqu'à 38° d'inclinaison).
      Le dépannage posait parfois la voiture dans un coin serré entre l'eau et un pont,
      où elle restait coincée (0 à 4 px en 5 s, dépannages répétés au même endroit) :
      il cherche maintenant un point **dégagé** (la voiture tient dans les 8 directions,
      ici et à 6 px autour). Rejoué sur le Mac aux deux endroits relevés, 16 orientations
      de départ : 31 cas sur 32 repartent (21 à 165 px), le dernier avec une 2e tape.
      Mesures : 40 à 51 images/s en course, pas d'à-coup au dépannage, lancement d'un
      monde 0,26 à 0,29 s. Pas encore essayé avec 2 téléphones (tours successifs,
      Valider de l'autre joueur ignoré). Remarqués, pas encore étudiés : menu à ~34
      images/s au lieu de ~50 ; port série parfois muet après un téléversement jusqu'à RESET.
    - ✅ 2026-12-13 : **étape 1d, effets (1d-1 à 1d-4)**, chaque sous-étape montrée d'abord en
      aperçu sur le Mac (images agrandies) puis validée sur la carte :
      1d-1 voiture dessinée en 12 × 6 (collision toujours 10 × 5), contour sombre, vitres bleu
      clair (elles se confondaient avec la route), ombre portée ; 1d-2 ombres portées vers le
      bas à droite selon la hauteur des objets (aussi celles des cases voisines) et façades des
      bâtiments : tuile 35 → 45 ms, 0 urgence ; 1d-3 eau animée par rotation de 4 couleurs
      repères à l'assemblage (vagues en biais, un cycle par seconde), test : aucun repère hors
      de l'eau. Les assemblages lents (8 à 11 ms) existaient déjà avant l'eau : 1re image après
      le lancement, voiture immobile (fin de tour, classement) ; cause pas étudiée (piste :
      envoi de l'image sur l'autre cœur en même temps). 1d-4 traces de pneus peintes dans les
      tuiles et poussière (32 particules) : d'abord invisibles, le seuil de dérapage (12 px/s)
      n'était jamais atteint (mesuré avec `conduire()` : 3,8 px/s sur la route, 8 à 14 sur
      l'herbe et les chemins, ~50 sur la glace) → traces toujours sur les sols meubles, en
      virage serré ailleurs, couleurs plus foncées, test avec la vraie physique.
      En route : dépannage **gratuit**, seulement après un choc (3 s, ou tant que la voiture
      reste à moins de 12 px du choc : bloquée sans pousser, 25 Valider refusés avant cette
      règle) ; 12 tuiles préparées au départ de chaque monde et de chaque tour (le départ est
      sur la limite de deux rangées : 3 urgences à chaque départ vers le haut). Record relevé :
      24 points, 17 pièces, 3070 px.
    - ✅ 2026-12-13 : **étape 1d, effets (1d-5 et 1d-6)**, essayées directement sur la carte :
      1d-5 caméra (`camera.h`) qui regarde devant la voiture (vitesse x 0,25 s, au plus 16 px,
      suivi en ~1,5 s) et secousse de l'image aux chocs (1 px, 0,2 s, direction changée toutes
      les 50 ms) ; les premiers réglages (32 px, suivi en 0,5 s, secousse de 3 px) étaient trop
      forts. Les tuiles sont préparées autour de la caméra : 0 urgence. 1d-6 flèche au bord de
      l'écran vers la pièce non ramassée la plus proche (4 cases autour), à la couleur de la
      pièce, seulement quand aucune pièce n'est visible ; textes des bonus qui montent au-dessus
      de la voiture (« +3s +1 », « +10s +1 », « -2s »). La recherche de la pièce d'un coup
      (81 cases) prenait 8 ms sur l'ESP32 (micro-saccades) : étalée sur une rangée par image
      (`RecherchePiece`, ~1,3 ms). ~41 images/s, inchangé.
    - ✅ 2026-12-13 : **étape 3, sons** (avancée avant le trafic) : icône copiée sur la SD ;
      sons du jeu d'origine (moteur, collision, sirène, test) dans `/sons`. 3b mélangeur de
      4 voix (`lib/formats/melangeur.h`, testé en native : volume, boucle, vitesse de lecture,
      somme bornée) dans `noyau::Audio` : `jouer(son, voix, volume, boucle)`,
      `regler(voix, volume, vitesse)` à chaque image (sans la file d'ordres), `arreterVoix()` ;
      essayé dans le jeu Test (▲ = moteur, secousse et dé par-dessus). 3c Pixel Road : moteur
      au ralenti dès le départ du tour, volume et vitesse de lecture selon le régime et les gaz
      (formules de Pixel Road 192), coupé à la fin du tour ; collision aux chocs qui coûtent du
      temps, test.wav au dépannage. Dessin et envoi de l'image inchangés (~38 à 40 images/s
      en course).
    - ✅ 2026-12-13 : **petites améliorations** (avant le trafic), essayées sur la carte :
      choc à moins de 25 px/s (`VITESSE_CHOC_MIN`) sans pénalité ni son (on touchait le
      garde-corps des ponts en manœuvrant ; le même contact n'est pas pénalisé ensuite en
      accélérant) ; sur l'eau, les routes plus étroites que 18 px (`LARGEUR_PONT_MIN`, 14 avant le 2026-12-23, surtout
      les chemins de 8 px) font des ponts de 18 px : la voiture peut y faire demi-tour. Au
      point de dépannage relevé près d'un pont, 2 orientations sur 16 au lieu de 1 demandent
      une 2e tape (point déplacé de 2 px vers l'eau).
    - ✅ 2026-12-17 : **fluidité en course** (avant le trafic). Mesures ajoutées sur le port
      série : image la plus longue et images de plus de 33 ms (toutes les 2 s, main.cpp),
      calcul du jeu moyen et maximal, préparation des tuiles la plus longue sur une image.
      Relevé à la télécommande : ~38 images/s mais 5 à 13 images lentes (40 à 60 ms) par 2 s
      en roulant, aucune à l'arrêt (moteur allumé : le son n'y est pour rien). Cause : la
      peinture d'une tuile, faite d'un coup (15 à 30 ms ; surtout les ombres portées). Elle
      est maintenant découpée en petits morceaux (`PeintureTuile`, même résultat pixel pour
      pixel, test native). Avec le budget de 4 ms, la préparation suivait moins bien (le
      débordement de l'ancienne peinture lui donnait du temps) : urgences à fond en ligne
      droite ; simulation sur le Mac à 62 et 75 px/s, puis budget passé à 6 ms. Résultat sur
      la carte : 2 urgences (au lieu de 134), image la plus longue de chaque période de 2 s
      sous 45 ms dans 90 % des cas (pire 68 ms, au lieu de 108 et 187), ~36 images/s ; plus
      fluide à l'œil. Reste : un morceau de 8 à 16 ms par tuile (sans doute la préparation des
      routes de la tuile, `ZoneSol::preparer`, ou l'ombre d'un grand bâtiment).
    - Étape 2, **trafic**, décidée le 2026-12-17 : jusqu'à 6 voitures, même densité partout,
      à droite dans leur voie, vitesse selon la route (plus lentes que le joueur), freinage
      derrière le joueur ou une autre voiture, route au hasard à chaque carrefour, tour de
      l'anneau aux ronds-points ; choc = comme un obstacle (-2 s, son, secousse, rien sous
      25 px/s) et la voiture heurtée s'arrête 1 s ; dessinées comme la voiture du joueur, en
      10 x 5, couleurs différentes de celles des joueurs ; même trafic au départ de chaque tour.
      - 2026-12-17 : **2a, logique** (`lib/pixelroad/trafic.h`, testée en native, pas encore
        dans le jeu). Voie décalée de max(largeur / 4 ; 2,2) px ; carrefour = courbe de Bézier,
        rond-point = tour de l'anneau (rayon changé au début et à la fin, angle au milieu :
        aucune sortie de route depuis les chemins étroits). Apparition hors de l'écran (76 à
        139 px, toutes les 0,85 s), disparition au-delà de 165 px ; recherche d'une route
        étalée sur 7 images (d'un coup : ~15 ms sur l'ESP32). Aperçu sur le Mac : bouchons au
        bout des culs-de-sac et face à face bloqué sur un chemin (les deux voies à 4,4 px :
        chacune freinait pour l'autre, au ralenti sans fin) ; corrigés (routes vers un
        cul-de-sac évitées, voitures d'en face ignorées pour le freinage, moins de 1 px/s =
        bloquée, passe à travers au bout de 3 s). Simulation de 3 mondes : 0 sortie de route,
        0 chevauchement, arrêt à 10 px derrière le joueur ; ~1 µs par image sur le Mac
        (pire 24 µs, soit environ 0,2 ms et 5 ms sur l'ESP32). Reste 2b : dessin, chocs,
        mesure sur la carte.
      - 2026-12-17 : **2b, dans le jeu**. Le Tour reçoit le trafic (`Tour::trafic()`) : une
        voiture du trafic est un obstacle comme les autres (glisser, pivoter, -2 s au-dessus de
        25 px/s), la voiture touchée s'arrête 1 s ; le dépannage l'ignore. Trafic remis en
        place à chaque monde et au départ de chaque tour, arrêté jusqu'à la première
        accélération (le même pour tous). `dessinerVoiture` généralisée (position, angle,
        échelle, couleur) : trafic en 10 x 5 sous la voiture du joueur. Mesure sur la carte
        (5 min à la télécommande) : 5,2 voitures en moyenne, trafic 0,26 ms par image (pire
        2 ms), ~36 images/s, image la plus longue de chaque période sous 47 ms dans 90 % des
        cas (pire 61 ms), aucune urgence : aussi fluide qu'avant.
    - Étape 4, **nuit et police**, décidée le 2026-12-17 : nuit choisie au dé sur l'écran de
      choix, pour toute la manche ; police seulement la nuit (1 patrouille, 2 après 30 s de
      course) qui rejoint le joueur par les routes et traverse le trafic ; capture -5 s,
      « Police », 3 s de répit pendant lesquels elle recule ; sirène (voix 3) plus forte quand
      elle approche. Découpage : 4a nuit, 4b logique de la police, 4c police dans le jeu.
      - 2026-12-17 : **4a, nuit** (`lib/pixelroad/nuit.h`, testée en native). Tuiles peintes
        directement en version nuit (étape NUIT de `PeintureTuile`, `Tuiles::nuit()` : repeint
        tout, ~0,5 s au départ, écran fixe) : couleurs assombries et bleutées (`enNuit`), eau
        animée assombrie à l'assemblage, 65 % des fenêtres allumées en jaune chaud. Phares à
        chaque image (`eclairerPhares`, cône éclairci devant chaque voiture : 50 px pour le
        joueur, 24 px pour le trafic, première portée de 38 / 20 px jugée trop faible) ;
        voitures plus sombres, phares et feux vifs. Écran de choix : « De : jour / nuit ».
        Mesure sur la carte : assemblage 6,8 ms au lieu de ~4,5 ms (phares ~2,3 ms), ~34
        images/s, image la plus longue de chaque période sous 49 ms dans 90 % des cas.
        Corrigé en même temps (trafic, 2b) : une voiture du trafic poussée par le joueur
        était arrêtée de nouveau à chaque instant de contact et bloquait tout (le dépannage,
        qui ignore le trafic, laissait le joueur sur place) ; arrêtée seulement au début du
        choc maintenant (test native).
      - 2026-12-17 : **4b, logique de la police** (`lib/pixelroad/police.h`, testée en native,
        pas encore dans le jeu). La conduite sur les routes (voie, carrefours, ronds-points) est
        sortie du trafic dans `routes.h` (`SurRoute`, `Aiguillage` qui choisit la route à chaque
        nœud) : trafic identique (mêmes mesures). Patrouilles : la 1re après 5 s de course (sinon
        capturé 2 s après le départ en restant arrêté), la 2e après 30 s ; apparition hors de
        l'écran (90 à 140 px) ; plus court chemin en temps vers le joueur sur 15 x 15 nœuds,
        recalculé toutes les 0,5 s, demi-tour permis ; 60 / 50 / 38 px/s ; traversent le trafic,
        jamais hors de la route ; capture (contact à 1,5 px près) -> `Tour::capturer()` -5 s,
        `EVT_POLICE`, demi-tour et 3 s de répit. Première version : ~9 ms par image sur l'ESP32
        (cache des routes du Monde trop petit, 128 pour 450 : tout était recalculé) ; la police
        garde sa propre carte des routes de la fenêtre, remplie 8 routes par image au plus :
        ~1,3 µs en moyenne sur le Mac en roulant (pire 21 µs, ~4 ms sur l'ESP32). Aperçu sur le
        Mac : patrouille qui rattrape le joueur par derrière, dans sa voie.
      - 2026-12-17 : **4c, police dans le jeu** (la nuit seulement). Patrouille dessinée en
        12 x 6, bleu nuit à toit blanc, gyrophare de 2 feux de 2 pixels (l'un vif, l'autre
        sombre, 4 fois par seconde), halo rouge ou bleu au sol, phares de 30 px. Capture :
        -5 s (`Tour::capturer()`, temps de course par `Tour::ecoule()`), « POLICE -5s »,
        secousse, son de collision, message aux téléphones. Sirène en boucle sur la voix 3,
        volume selon la distance de la plus proche. Après le premier essai (5 captures par
        manche, sirène trop forte et qui variait peu, gyrophares sombres, halo coûteux :
        assemblage 10,4 ms) : 1re patrouille après 15 s, 2e après 40 s ; après une capture la
        patrouille s'en va (au moins 3 s) et disparaît hors de l'écran, la suivante 15 s plus
        tard ; sirène de 0,03 à 0,5, au carré entre 200 et 30 px ; halo de 5 px en entiers ;
        feux plus vifs. Second essai : 3 captures (dont 2 par les deux patrouilles à moins
        d'1 s d'écart), assemblage 7,3 ms, police 0,17 ms par image, ~34 images/s, image la
        plus longue de chaque période sous 45 ms.
11. **Arène Combat** (décidé le 2026-12-17 ; repris le 2026-12-19, étapes a à e faites) : 2 joueurs en même temps, chacun avec une
    télécommande CyberBrick, se combattent en voiture dans des arènes fixes tirées du monde de
    Pixel Road. Nom dans le menu : **ARENE COMBAT**.
    - Chaque arène a une entrée et une sortie ; les deux joueurs commencent dans la même. Le
      joueur qui sort disparaît (caché, invulnérable, sans se soigner) ; quand l'autre le suit,
      l'arène suivante se charge : le fuyard réapparaît à l'entrée ~30 px devant, le poursuivant
      juste derrière. Si le poursuivant ne suit pas en 10 s, l'arène suivante se charge quand
      même, poursuivant à l'entrée. Arènes à sens unique, chacune avec ses bonus.
    - 3 points de vie (obus = 1, mine = 1) ; à 0 l'adversaire gagne la manche ; manche suivante
      dans une nouvelle arène, vie pleine ; le premier à 3 manches gagne.
    - Commandes : comme la voiture radiocommandée de Pixel Road, sans turbo ; le levier droit
      (revient seul au milieu) tire : vers le haut = canon, vers le bas = mine ; bouton tenu 2 s
      = Menu. Munitions par manche : 5 obus et 3 mines. Au téléphone : Valider =
      canon, dé = mine.
    - Étapes (une PR et un aperçu sur le Mac chacune) : a) arènes ; b) jeu : 2 voitures qui
      roulent et se heurtent, passage d'une arène à l'autre, entrée du menu et icône ; c) vie,
      manches, score ; d1) canon, mines ; d2) bonus ; e) sons, effets, essai à 2 télécommandes.
      - 2026-12-17 : **a, arènes** (`lib/arenecombat`, namespace `arenecombat`, testée en
        native ; `lib/arene` est déjà la mémoire des jeux). Arène = 128 x 128 px = 2 x 2 cases
        du Monde ; la suivante est collée à la sortie de la précédente (son entrée = la même
        ouverture de 20 px) ; jamais de sortie à gauche ni de demi-tour vertical sans passer
        à droite : on ne revient jamais dans une arène traversée. Grille de 64 x 64 cellules
        de 2 px (eau, objets bloquants, mur de 4 px) ; parcours en largeur de l'entrée à la
        sortie pour une voiture (2 cellules libres autour) ; jusqu'à 9 sorties essayées
        (bords permis x 3 positions, ordre tiré de la graine) ; sinon piste de terre de 14 px
        entrée -> centre -> sortie (planches et garde-corps sur l'eau). 2 places de départ
        côte à côte devant l'entrée, cherchées dans la partie atteinte depuis l'entrée, sinon
        clairière de terre. `peindreArene()` peint mur et piste sur les tuiles. Sur 3 graines
        x 200 arènes : passage toujours, 14 à 18 % avec piste ou clairière, préparation
        0,4-0,5 ms sur le Mac (1 ms au pire : ~100 à 200 ms sur l'ESP32) : l'arène suivante
        sera préparée en morceaux pendant la partie (étape b). Ouvertures peu visibles : à
        marquer à l'étape b.
      - 2026-12-17 : **b, jeu** (`src/jeux/arenecombat/`, entrée du menu « ARENE COMBAT » et
        icône dans `sdcard/jeux/arenecombat/`). Écran d'attente (J1 vs J2 = les 2 premiers
        connectés, Valider = jouer) ; conduite de Pixel Road (télécommande sans turbo, ou
        flèches du téléphone) ; `lib/arenecombat/duel.h` (testé en native) : glissement le long
        du décor, pivot sur place, rebond entre les voitures (vitesse le long du choc partagée,
        restitution 0,6), sortie = voiture cachée, changement quand l'autre suit ou 10 s plus
        tard ; fuyard réapparu à ~30 px de l'entrée, poursuivant 16 px derrière
        (`Arene::arrivees`). Entrée fermée par une barrière rayée, sortie marquée par 3 chevrons
        jaunes animés ; l'image glisse en 0,5 s vers l'arène suivante. Arène préparée en
        morceaux (`PreparationArene` : rangées de sol, cases de décor, une sortie essayée par
        morceau ; recherche du passage par érosion séparable), puis ses 4 tuiles (Tuiles) et
        son fond peint (128 x 128, mur et piste), 4 ms par image au plus ; chaque image = fond
        avec l'eau animée + chevrons + voitures. Dessin de la voiture sorti de Pixel Road dans
        `lib/pixelroad/dessin_voiture.h` (commun aux deux jeux, identique). Mesures sur la
        carte (6 sorties, 3 suivies, 2 au bout de 10 s, chocs) : 50,9 images/s, assemblage 2,7
        à 3,8 ms, duel 0,2 à 0,4 ms ; arène suivante prête en 1,3 à 1,8 s (270 à 330 ms de
        calcul en ~55 images, morceau le plus long 13 ms), jamais finie d'un coup ; première
        arène 0,3 s.
      - 2026-12-19 : **c, vie, manches, score** (`lib/arenecombat/match.h`, testé en native) :
        3 vies (carrés) et manches gagnées (points jaunes) dans les coins du haut. Éperonnage, en
        attendant le canon et les mines (retiré à l'étape d1) : rapprochement d'au moins
        32 px/s et 8 px/s de plus que l'autre = la voiture percutée perd 1 vie, puis clignote,
        intouchable, 4 s ; choc frontal à vitesses proches = rien. Décompte de 3 s avec un bip par
        chiffre et un long au départ (calculés, rien sur la SD). Manche perdue : score 3 s, puis
        arène suivante, déjà prête. Match gagné (3 manches) : score 6 s, puis retour au menu
        (Valider : tout de suite). Match joué sur la table : chocs de 24 à 74 px/s, manches de 15
        à 37 s, 51 images/s ; seuil jugé bon par l'utilisateur (65 proposé, refusé).
      - 2026-12-19 : **d1, canon et mines** (`lib/arenecombat/armes.h`, testé en native). Un obus
        par poussée du levier, 0,5 s au moins entre deux ; 155 px/s, tout droit, arrêté par le
        décor, passe au-dessus de l'eau. Mine posée derrière la voiture, active au bout d'1 s,
        0,5 s au moins entre deux ; elle touche aussi celui qui l'a posée. Voiture intouchable :
        arrête l'obus, la mine attend. Munitions gardées d'une arène à l'autre, affichées sous les
        vies ; plus rien chez personne = recharge pour les deux, en attendant les bonus. Se
        heurter n'enlève plus de vie. Arènes allégées (demande de l'utilisateur, réglage jugé
        parfait) : moitié moins de décor tiré au sort et lacs plus petits, par une option du
        Monde que Pixel Road n'utilise pas ; sur 600 arènes, plus de 25 % d'eau : 10 % -> 1 %,
        obstacles des arènes chargées : 16 -> 11. Traces d'explosion : sol, mur et décor
        noircis dans le fond peint (rayon 5 px obus, 10 px mine, jamais l'eau), jusqu'au
        changement d'arène. Mesures sur la carte (2 manches, 7 obus, 5 mines) : 51 images/s
        pendant les explosions, 40 à 45 aux changements d'arène et au score (comme avant).
      - 2026-12-19 : **d2, bonus** (`lib/arenecombat/bonus.h`, testé en native ; fusionnée, #52) : munitions (+3 obus, +1 mine, au plus 5 et 3), réparation
        (+1 vie, 3 au plus), bouclier (arrête un coup, 10 s au plus, la bulle clignote les 3
        dernières secondes) ; 2 par arène, toujours atteignables, remplacés ailleurs 10 s après
        avoir été pris ; plus de munitions chez personne = bonus munitions tout de suite (à la
        place de la recharge automatique). Remise sur la route (demande de l'utilisateur, ponts
        trop durs) : bouton de la télécommande quand la voiture est bloquée, 3 s d'attente entre
        deux. Essai des bonus sur la carte : ~50 images/s ; une manche de 3 min 45 (4 réparations
        sur 9 bonus, ponts) : si elles restent longues, rendre la réparation plus rare.
      - 2026-12-19 : **e, sons et effets**. Hors route, les voitures ralentissent bien moins que
        dans Pixel Road (`adherenceCombat()` : herbe 50 px/s au lieu de 28, neige 48, sable 44,
        route 62). Traces de pneus, fumée et poussière de Pixel Road, peintes dans le fond de
        l'arène jusqu'au changement. Sons : clic-clac sans munitions (calculé), obus contre le
        décor (`mur.wav`), voiture détruite (`detruite.wav`, explosions pendant 1 s avant le
        score). Match complet sur la carte (2 télécommandes, 5 manches de 25 s à 1 min 30, 3 à 2,
        retour au menu) : ~50 images/s, aucune erreur ; 12 obus sur 40 ont touché, 13 bonus pris,
        2 coups arrêtés par le bouclier. Équilibre jugé bon : ne plus y toucher. La remise sur la
        route n'a pas servi pendant ce match : à essayer.
      - Reste à faire, dans Pixel Road, sur une autre branche :
        moins d'eau : abandonné le 2026-12-25 (décision de l'utilisateur). Voiture coincée
        entre deux voitures du trafic : corrigé le 2026-12-19 (demi-tour des voitures arrêtées 2 s
        par le joueur, dépannage qui retire celles à moins de 30 px ; à confirmer en jeu).
        Dépannage corrigé le 2026-12-19 : il gardait l'ancien angle de la voiture, qui repartait
        face à l'eau au bout d'un pont. Maintenant posée au milieu de la route, dans son sens, du
        côté libre (un pont compte comme pas libre) ; redemandé dans les 10 s au même endroit :
        au moins 24 puis 48 px plus loin. Plus rapide aussi (décor voisin déjà connu gardé).
        Sur la carte : 11 dépannages dans un tour, tous à des endroits différents, 20 ms en
        moyenne, 46 au plus.
        Armes dans Pixel Road : écartées pour l'instant.
      - 2026-12-23, demandé par l'utilisateur et validé sur la table : des **tanks** à la place des voitures
        (dessin et moteur d'AVENTURE), qui pivotent sur place, aux mêmes vitesses ; **arbres, cactus et buissons
        écrasables** (un arbre freine 0,6 s avec son bruit ; debout il arrête les obus, écrasé ils passent).
12. **COURT-CIRCUIT** (décidé le 2026-12-18) : jeu original de pièces bicolores qui tombent, 1 ou
    2 joueurs (téléphones ou télécommandes). Des paires de LED tombent sur un circuit imprimé ;
    aligner 4 cases ou plus d'une couleur grille les LED et les bugs électroniques.
    - Règles : grille de 9 x 17, 3 couleurs (cyan, magenta, ambre ; 4 couleurs essayées :
      injouable aux niveaux hauts) ; les LED sans appui retombent (chaînes), les bugs jamais.
      Niveaux 1 à 20 (6 + 3 x (niveau - 1) bugs), 3 vitesses (0,85 / 0,6 / 0,4 s par rangée,
      x 0,94 toutes les 10 pièces). Condensateur : 24 cases grillées = une pièce « éclair »
      (grille le carré de 3 x 3 autour de chaque moitié, ne recharge pas).
    - Duel : grilles côte à côte, niveau propre à chaque joueur ; 2 alignements ou plus avec
      une pièce = autant de résistances grises chez l'autre (4 au plus), grillées à côté d'une
      case de couleur grillée ; le premier à 3 manches gagne. Joueur déconnecté = pause.
    - Descente au joystick (2026-12-19) : à partir de 75 % de la course, de 5 à 15 rangées par
      seconde selon la poussée, pièce posée encore déplaçable 0,3 s ; flèche du téléphone
      inchangée (25 rangées par seconde).
    - Commandes : ◀ ▶ déplacer, ▼ descendre vite, ▲ ou Valider tourner, dé ou levier vers le
      haut = chute directe, joystick droit = tourner dans un sens ou l'autre. À la télécommande (2026-12-22), le joystick
      gauche vers le haut ne tourne plus la pièce (▲ : téléphones seulement) : on la tournait en visant.
    - Sons calculés en mémoire au lancement : rien à copier sur la SD, sauf
      `sdcard/jeux/courtcircuit/` pour l'icône.
    - Musiques (2026-12-19, 3 morceaux originaux de 57 à 65 s) : au début de la manche, Rétro
      joyeux ou Néon mystérieux (au hasard), en boucle ; puis Course finale, en boucle jusqu'au
      bout, à la mesure suivante quand la fin approche pour un joueur (un tiers des bugs du départ ou moins, ou LED posées dans la moitié haute de la place libre au-dessus des bugs : 4 à 2
      rangées selon le niveau). Calculées petit à petit (4 ms par
      image) dès l'écran de choix, ~28 s par morceau, jouables dès 2 mesures calculées ; les trois restent en mémoire (6 Mo de l'arène).
    - Mesures sur la carte (duel joué par un robot, 45 s, avec le premier fond) : 50,9 images/s,
      image la plus longue 21 ms, sons et images prêts en 334 ms, 152 Ko de mémoire interne
      libre. Fond de circuit renforcé ensuite (pistes, pastilles, puces), très atténué dans
      les grilles et derrière les textes.
13. **Plateau : carte au hasard et lave** (décidé le 2026-12-20), remplace le jeu de
    démonstration de l'étape 7 (tailles de case au choix, parcours en serpentin).
    - Demande : grille en plastique transparent de 14 x 14 cases de 9 px posée sur l'écran,
      pièces et pions translucides éclairés par les cases ; décor et chemin différents à chaque
      partie, d'un bord au bord opposé ; eau et lave animées ; la lave clignote un tour avant
      d'arriver, naît en plusieurs endroits, s'étend dans tous les sens à chaque tour et peut
      recouvrir le chemin, au plus un tiers du plateau ; cases bonus (relancer le dé).
    - Choisi en codant : la lave avance quand tous les joueurs ont joué ; elle épargne le départ
      et l'arrivée ; elle efface les bonus ; bonus en violet (l'herbe est déjà verte).
    - ✅ 2026-12-20, essai sur la carte : ~50 images/s, aucune erreur, 11 tours à 2 joueurs en
      3 min, lave à 57 cases sur 65. On ne savait pas qui devait jouer ni quoi faire : bord de
      l'écran à la couleur du joueur, positions toujours visibles, dé aussi sur le bouton, son du
      dé plus fort. Ces retouches sont sur la carte, pas encore essayées en partie.
    - Effet de la lave sur les pions (décidé le 2026-12-25, codé, validé sur la table le 2026-12-26) : le pion touché **recule**
      jusqu'à la dernière case sans lave derrière lui (au pire, le départ). Écartés : retour au
      départ (parties trop longues), tour passé (on attend sans rien faire).
      - Touché = il s'arrête sur la lave après le dé, ou elle arrive sous lui à la fin du tour
        complet. Passer par-dessus ne fait rien.
      - La case où reculer clignote à la couleur du joueur, son de brûlure (`brulure.wav`) ; il
        déplace son pion puis Valider. Plusieurs pions touchés : l'un après l'autre. Joueur
        déconnecté : recul sans confirmation.
      - Reculer sur une case bonus ne fait pas relancer.
      - Jamais plus de 3 cases de lave (annoncées comprises) de suite sur le chemin : on peut
        toujours passer avec un dé à 6 faces.
14. **LAVE RUSH** (règles décidées le 2026-12-20) : survie en tank dans le monde de Pixel Road,
    envahi par la lave.
    - Règles : chacun son tour dans le même monde, pas de limite de temps, 5 vies ; score = secondes
      de survie + 10 par ennemi détruit. Se heurter au décor ou à un tank n'enlève rien. La lave
      naît autour du tank et gagne du terrain de plus en plus vite (pleine vitesse à 2 min 30).
    - Étape 1 (tank et lave) ✅ essayée. Il suffisait de rouler pour échapper à la lave : des coulées
      hors de l'écran sont codées mais désactivées (décision : la laisser telle quelle, les ennemis
      occupent le joueur).
    - Étape 2 (armes et ennemis) ✅ : obus et mines d'Arène Combat, munitions qui reviennent seules ;
      jusqu'à 4 tanks qui arrivent devant le joueur, lui coupent la route, tirent, posent des mines
      et évitent la lave ; tank coincé remis ailleurs. Premiers réglages trop durs (6 et 8 coups
      reçus en 51 et 71 s), adoucis puis validés : **ne plus changer la difficulté sans demander**.
    - Étape 3 (caisses surprises, à la place des trésors et des magasins prévus) ✅ : contenu
      découvert en roulant dessus, surtout ce qui manque ; méga-obus et mitraillette seulement dans
      les caisses ; méchants voleurs (verts) et chasseurs de caisses ; caisse dorée « super bonus »
      en détruisant un voleur. Idée écartée : un grappin.
    - 2026-12-20, dernier essai : 233, 199 et 251 points en 104 à 142 s, 37 caisses dont 5 dorées,
      ~35 images/s, aucune erreur.
    - Icône et `jeu.ini` ✅ 2026-12-21 (`sdcard/jeux/laverush/`) : tank rouge du joueur 1 qui tire sur un
      ennemi violet, coulée de lave en bas ; validée au menu par l'utilisateur.
    - Étape 4a ✅ 2026-12-21 (validée sur la table) : traces de chenilles peintes dans les tuiles
      (comme Pixel Road), traces noires des explosions (obus 5 px, mine 10 px, tank détruit 7 px),
      cactus écrasés par les tanks (galette verte peinte dans les tuiles, les obus passent au-dessus ;
      un cactus debout bloque encore caisses et ennemis), tuiles remises à neuf à chaque tour.
      Sons de la lave calculés par `tools/sons_lave.py` : grondement en boucle (voix 3), plus fort près
      de la lave ; brûlure + jet de vapeur à chaque cœur perdu dans la lave ; « perdu » en fin de tour.
      Mesuré : ~34 images/s, logique au plus 12 ms.
    - Étape 4b ✅ 2026-12-21 (validée sur la table) : meilleur score, un seul, sans nom (score et durée),
      gardé dans la NVS (espace « laverush ») : « Record … » sur l'écran d'accueil, « NOUVEAU RECORD ! » et
      applaudissements à la fin d'un tour qui le bat (égalité et abandon ne comptent pas), pas de remise à zéro.
    - 2026-12-21 : en début de partie, une caisse ne donnait souvent que 5 points (tout déjà plein). Essayé :
      une arme spéciale à la place (trop de super bonus, annulé). Retenu : pas de nouvelle caisse tant que
      rien ne manque (obus, mines, vies). Flèche vers la caisse la plus proche désactivée (aide trop facile,
      FLECHE_CAISSE dans jeu_laverush.cpp).
    - 2026-12-21 : mines qui ne se posaient plus qu'après un tir. Cause relevée dans le journal : le levier de
      la télécommande s'arrête entre 30 et 60 % vers le bas après une poussée, et le jeu attendait un retour
      sous 30 %. Corrigé dans LAVE RUSH et Arène Combat (telecommande::Poussees) : 11 mines en 72 s ensuite.
    - 2026-12-23 : **arbres et buissons écrasables** comme dans AVENTURE (cactus déjà écrasables), ennemis et
      joueur freinés par les arbres, son /sons/arbre.wav. Demandé et validé sur la table.

    - **Reprises d'AVENTURE** (demandées et faites le 2026-12-29) : maisons en ruines, jour et nuit (à partir de 45 s),
      ennemis variés (éclaireur 45 s, kamikaze 75 s, tireur 105 s, blindé 135 s, gros tank 165 s), grandes régions.
      Essayé sur la table : deux parties (184 et 316 points), 33 images/s de jour, 26 de nuit, sans saccade visible.
      Vus : éclaireur, kamikaze, tireur ; blindé et gros tank pas encore vus. Un blocage d'environ 1 s relevé une fois
      au journal (cause inconnue).

15. **Carte reliée à Internet** (décidé le 2026-12-21) : mises à jour sans câble, puis plus tard
    un assistant vocal (micros + haut-parleur) qui utilise Claude. La carte garde son point
    d'accès PixelLED (téléphones) et ESP-NOW (télécommandes) sur le canal 1 ; solution retenue :
    la box est réglée sur le canal 1 et la carte y reste reliée en permanence.
    - Étape 1 (Wi-Fi de la maison) ✅ 2026-12-21 : page de configuration `/wifi`, mot de passe en
      NVS, `pixelled.local`, box sur un autre canal refusée, essais espacés. Mesures : reliée dès
      le premier essai au démarrage, écran toujours à 50 images/s, 139 Ko de mémoire interne libre,
      télécommande sans pertes en plus (sauf ~2 s pendant une recherche de réseaux).
    - Étape 1b (journal par le Wi-Fi) ✅ 2026-12-21 : `noyau::journal` remplace `Serial`, historique
      de 64 Ko, lu avec `nc pixelled.local 23`. Essai : mêmes lignes qu'en USB, aucune perdue, même
      pendant une liaison à la box hésitante ; LAVE RUSH ~35 images/s, télécommande 0,35 % de pertes.
      Constaté au passage : la carte semblait refusée par la box (codes 2 et 8) : corrigé à l'étape 2 ;
      le menu ralentit selon l'icône du jeu affiché (34 à 50 images/s).
    - Étape 2 (programme par le Wi-Fi) ✅ 2026-12-21 : ArduinoOTA (`lib/noyau/mise_a_jour.h`),
      environnement `pixel_ota`, mot de passe dans `secrets.ini` (hors de git). Essai : 1,58 Mo
      envoyés en 22 s, redémarrage sur la nouvelle version, reliée à la box du premier coup.
      Corrigé au passage : les refus de la box venaient de l'ordre de lecture des messages Wi-Fi.
    - Icône Wi-Fi du menu (idée de l'utilisateur) ✅ 2026-12-21 : en haut à droite, verte = reliée,
      orange = connexion en cours, rouge = box sur un autre canal. Envoyée par le Wi-Fi (37 s).
    - Étape 3 (fichiers de la SD et page des téléphones par le Wi-Fi) ✅ 2026-12-21 :
      `tools/envoi_fichiers.py` compare les empreintes MD5 du Mac (`sdcard/`, `data/`) et de la carte
      (`lib/noyau/envoi_fichiers.h`, cache `/.empreintes`) et n'envoie que ce qui a changé ; au menu
      seulement ; rien n'est supprimé sans `--supprimer`. Essai : liste de 376 fichiers en 0,4 s
      (16 s avec le parcours d'Arduino, qui relit le dossier 3 fois par fichier : FatFs `f_readdir`),
      42 Ko reçus en 0,26 s, fichier ajouté / modifié / supprimé envoyé seul. Corrigé pendant l'essai :
      le cache relu en petits morceaux vidait la mémoire interne (4 Ko libres, la SD plantait) :
      tout en PSRAM, mémoire interne inchangée pendant la liste.
    - Étape 4 (mises à jour par Internet, GitHub) : écartée le 2026-12-21 par l'utilisateur, projet
      personnel avec un seul utilisateur : les mises à jour en local (programme par le Wi-Fi, fichiers
      avec `tools/envoi_fichiers.py`) suffisent.
    - Assistant vocal : voir l'étape 16.

16. **Assistant vocal** (fait le 2026-12-21, essayé sur la table) : écran **ASSISTANT** du menu. On
    pose une question (Valider ou BOOT ; l'enregistrement s'arrête 1,5 s après qu'on se tait, 10 s au
    plus), la table dit la réponse sur son haut-parleur, avec une LED animée à l'écran.
    - La table appelle elle-même Mistral (`lib/noyau/mistral`) : transcription (Voxtral), réponse
      (Mistral Small, 1 ou 2 phrases pour toute la famille), voix (Voxtral, « Marie ») lue au fil de
      l'eau. Une première version passait par un programme Python sur le Mac (PR #67) ; l'utilisateur
      a voulu s'en passer.
    - Choix de Mistral : un seul compte pour les trois services, peu de réglages. L'API Claude ne
      prend ni ne rend de son ; elle pourrait remplacer l'étape « réponse ».
    - Mémoire de la conversation (10 derniers échanges) tant que l'écran reste ouvert. Ni Internet ni
      l'heure pour le modèle : il dit qu'il ne sait pas (météo, nouvelles, programme télé).
    - Mesuré : texte en ~1,5 s (3 s pour la première question), voix aussitôt après, 62 Ko de mémoire
      interne libre au plus bas, aucune coupure.
    - Icône du menu, nom « PixelLED » dans la consigne, voix joyeuse (fr_marie_happy) choisie à l'écoute (PR #70).
    - Écran LED (fait le 2026-12-21) : une LED à visage sur un circuit animé, prototypée en page HTML puis
      reprise telle quelle ; elle respire en attente, ouvre grand les yeux et montre le volume des micros à
      l'écoute, réfléchit pendant la demande, parle la bouche synchronisée sur la voix jouée (position du
      mélangeur, volume sur 40 ms, 4 ouvertures), devient triste en cas d'erreur. Le texte de la réponse
      n'est plus affiché, seulement une bande de consignes en bas. Mesuré : 50 images/s au repos, 44 à 48
      pendant la voix ; une image lente (64 à 152 ms) à l'envoi de chaque question, pas corrigée.
    - Pas fait : réduction de bruit (la table entend aussi les autres voix de la pièce), date et
      météo, recherche sur Internet, mot de réveil.

17. **QUIZ** (fait le 2026-12-22, essayé sur la table à 1 et 2 joueurs) : quiz parlé pour des enfants de
    différents âges, questions générées par l'IA.
    - Règles : jusqu'à 4 joueurs (les téléphones et télécommandes connectés). Chacun, l'un après l'autre,
      choisit sa thématique (FRANCAIS, MATHS, ANIMAUX) puis son niveau (5 ANS, 9 ANS, ADULTE) avec les flèches
      et Valider. 5 questions par joueur, une à la fois chacun son tour. La question est dite, l'écoute
      démarre seule, la réponse parlée est jugée par l'IA et le verdict dit. Rien entendu (silence ou
      transcription vide) : la question est redite une fois, puis compte fausse (la bonne réponse est dite).
      Fin : classement (ex aequo au même rang) avec applaudissements, Valider = rejouer, mêmes choix,
      nouvelles questions (celles de la partie d'avant ne sont pas reposées).
    - Logique pure dans `lib/quiz` (testée en native : choix, tours, rang, rien entendu, lecture des JSON,
      consignes). Jeu dans `src/jeux/quiz/` : même LED que l'assistant (`../assistant/dessin_led.h`), écran
      de choix et de classement dessinés sur la Toile. Appels à Mistral par `noyau::mistral::Demande`
      (consigne propre, texte écrit ou voix, réponse en JSON, champ dit à voix haute, température, texte dit
      tel quel sans IA). Une seule demande à la fois ; réessai de 1 s sur « 429 ».
    - Questions : l'IA en propose 10 (température 0,9), un second appel (température 0) répond lui-même à
      chacune et rejette les douteuses, on garde les 5 premières acceptées ; préparées pendant les choix des
      autres joueurs. Questions courtes, fermées, une seule réponse possible. Mistral Small suffit (essais
      sur le Mac : juge fiable à température 0,2) ; questions adultes volontairement simples.
    - Juge : indulgent sur la forme, strict sur le fond ; la transcription est souvent fautive, un mot proche
      par le son compte juste ; un verdict faux contient toujours la bonne réponse ; jamais « presque » ni
      « essaie encore ».
    - Mesuré sur la table : verdict 1,5 à 2 s après la réponse, 40 à 44 images/s, 63 Ko de mémoire interne
      libre au plus bas. Pas corrigé : transcriptions fausses de mots courts (« fou » pour « faux »), deux
      enregistrements allés jusqu'aux 10 s sans que le silence soit détecté.
    - Prénoms (fait le 2026-12-22) : liste dans `joueurs.txt` du dossier du quiz sur la carte SD (un prénom par
      ligne, 16 au plus, jamais dans git ; modèle `joueurs.exemple.txt`). Étape « QUI ES-TU ? » avant la thématique et
      le niveau (flèches ; un prénom pris par un autre n'est plus proposé ; « INVITE » = « Joueur bleu »). La voix dit
      « Alice, à toi ! », le juge reçoit le prénom (il part donc chez Mistral avec la voix). À l'écran : sans accent,
      en majuscules.
    - Juge (réglé à l'essai) : verdict dit en premier (« Bravo ! », « Félicitations ! » ou « Bonne réponse ! » ;
      « Faux ! » avant la bonne réponse, aussi pour une bêtise ou « je ne sais pas »), toujours bienveillant ; une
      bêtise ou un mot grossier reçoit une remarque calme sans répéter le mot ; une réponse qui répète toute la phrase
      de la question est fausse. Tolérant aux mots proches par le son (la transcription se trompe sur les mots courts).
    - Contenu : 9 ans et adulte reçoivent des au moins deux multiplications difficiles par série (les deux nombres entre 6 et 9, jusqu'à 9 fois 9 ; validé sur la table le 2026-12-26) en maths et des
      questions de grammaire (sujet, verbe, complément ; la phrase et la question dans le même texte) en français.
      Une proposition sans « ? » est écartée par le programme ; la vérification rejette ce qui n'est pas une vraie
      question.
    - Mémoire des questions : un fichier `historique_<thème>_<âge>.txt` par choix sur la carte SD (60 questions les
      plus récentes, hors git) ; donné à l'IA comme « à ne pas reposer », et le programme écarte lui-même les
      questions déjà posées (casse, accents et ponctuation ignorés). Fin de partie : Valider = retour à l'accueil.
    - Idées suivantes : sujets tirés au hasard par la table (les questions suivent toujours les mêmes modèles :
      double de, moitié de, multiplié par) ; indice de transcription avec la réponse attendue (écarté pour l'instant).
18. **AVENTURE** (idée retenue et plan validé le 2026-12-22) : explorer un monde en tank et sauver ce monde
    d'un volcan. Nouveau jeu fait à partir d'une copie de LAVE RUSH, qui reste tel quel (record et difficulté).
    - **Histoire** : un volcan menace le monde. Un cristal est caché dans chacune des six zones (campagne,
      forêt, ville, lacs, désert, neige). Les six réunis éteignent le volcan.
    - **Règles** :
      - Un seul tank, une seule aventure à la fois ; conduit par le joueur qui a appuyé sur Valider. Mêmes
        commandes que LAVE RUSH, 5 vies. Pas de chrono ni de score.
      - Zones dans l'ordre qu'on veut. Flèche au bord de l'écran vers le cristal manquant le plus proche, à la
        couleur de sa zone ; nom de la zone affiché en y entrant ; six points en haut = cristaux trouvés.
      - **Mission** (décidée le 2026-12-22, après l'essai de l'étape B) : partir de sa base, un petit château au départ,
        atteindre le cristal (difficile), puis le ramener à la base, où il est gagné et s'allume dans un des six
        emplacements. À la base : pas d'ennemi, tank intouchable, vies et munitions rechargées.
      - Zone du cristal : 200 px de large au moins, dans un seul biome (un biome différent par cristal). Un petit
        parcours entre deux murs de lave aux ouvertures décalées mène au cristal, gardé par 2 à 6 tanks gardiens (2 au
        premier cristal, de plus en plus ensuite) : ils patrouillent, attaquent quand on approche, retournent à
        leur poste ; détruits, ils ne reviennent pas avant un retour à la base. Couleur à eux. Pas d'autre ennemi
        dans la zone.
      - Prendre le cristal réveille la lave et les gardiens encore vivants : il faut s'enfuir.
      - Plus de vies : retour à la base, 5 vies, cristaux gagnés gardés. Un cristal porté tombe là où le tank a été
        détruit (à aller rechercher) ; dans la zone de lave, il revient à sa place.
      - Ailleurs, pas de lave (sauf le désert). Tanks ennemis et caisses comme dans LAVE RUSH, mais le nombre
        d'ennemis dépend de la zone et des cristaux gagnés (4 au plus), plus du temps qui passe.
      - Les six cristaux gagnés, la flèche mène au volcan : traverser sa lave et atteindre le cratère = victoire.
    - **Zones** (valeurs de départ, à régler en jouant) :

      | Zone | Danger | Son cristal améliore le tank |
      |---|---|---|
      | Campagne | aucun en plus : on apprend | une vie de plus (6) |
      | Forêt | embuscade : 3 tanks arrivent ensemble | 2 obus de plus |
      | Ville | plus de tanks | obus qui reviennent plus vite |
      | Lacs | mines ennemies près des ponts | 2 mines de plus |
      | Désert | la lave jaillit au hasard, comme dans LAVE RUSH | la lave brûle moins vite |
      | Neige | le tank glisse | tank plus rapide |

    - **Sauvegarde** : une seule, dans la NVS (espace « aventure ») : graine du monde, cristaux gagnés,
      aventure finie ou non. Écrite seulement quand un cristal est gagné et à la victoire. Accueil : CONTINUER (si une
      aventure est en cours) ou NOUVELLE AVENTURE (demande confirmation, elle efface l'autre).
    - **Mesuré avant d'écrire ce plan** (simulation sur le Mac, 200 mondes) : les six zones existent à moins de
      2000 px du départ dans tous les mondes ; plus de 99 % de la terre ferme est reliée au départ
      (20 mondes, sans compter le décor). Mais la zone la plus proche de chaque type est souvent
      à 260-540 px, soit 5 à 10 s de route : trop court pour une aventure. Les cristaux seront donc placés
      à 500 px au moins du départ et à 500 px au moins les uns des autres (vérifié en simulation).
    - **Technique** :
      - `src/jeux/laverush/` copié en `src/jeux/aventure/`, `lib/laverush/` en `lib/aventure/` (namespace aventure),
        sans le record. Fichiers renommés `aventure_….h/.cpp` : deux `lave.h` dans deux bibliothèques se
        confondraient à la compilation. Le reste (monde, tuiles, armes) est partagé, pas copié, et pas modifié.
      - Nouveau dans `lib/aventure`, testé en native : lieux des cristaux et du volcan calculés à partir de la
        graine (rien d'autre à sauvegarder), lave autour d'un lieu au lieu du tank, quête (cristaux, refuge, fin).
      - La lave oublie déjà ce qui sort de sa fenêtre de 512 px : le terrain est propre quand on revient.
      - Calcul des lieux long (recherche dans le monde) : fait sur l'écran d'accueil, par petits morceaux.
    - **Étapes** (une à la fois : tests, essai sur la table, accord, puis la suivante) :
      - A. La copie : « AVENTURE » au menu, joue exactement comme LAVE RUSH ; icône provisoire. Vérifier que LAVE
        RUSH n'a pas changé et que son record est intact. ✅ 2026-12-22, essayée sur la table : une partie de
        ~40 s, 31 à 44 images/s, aucune erreur (record de LAVE RUSH pas encore revérifié à l'écran).
      - B. Le premier cristal (campagne) : lieu, flèche, lave qui garde puis poursuit, fuite, retour au refuge.
        Plus de chrono, de score, de tours ni de classement. **C'est l'étape qui dit si le jeu est amusant.** Test :
        cristal toujours atteignable, décor compris, sur 200 mondes.
        Codée le 2026-12-22, pas encore essayée sur la table. Cristal au milieu d'une petite route de la campagne (547 px
        du départ en médiane, 1081 au plus) ; l'anneau de lave épargne les routes = le passage. Zone de lave de
        200 px. Simulation de la fuite sur 200 mondes : un robot prudent réussit 183 fois (4,7 s), un robot qui fonce
        tout droit 70 fois, immobile jamais. Pilote déconnecté = pause.
        ✅ essayée sur la table : cristal pris à 14,7 s, sorti de la lave à 26,3 s avec 3 vies.
      - B2. Le château et le retour du cristal à la base. ✅ 2026-12-22, essayé sur la table : cristal pris à 32 s, sorti de
        la lave à 40 s avec 2 vies, déposé à 80 s ; 28 à 49 images/s. Château placé par le programme près du départ (208 px
        en médiane, 624 au plus, toujours une place sur 200 mondes, parvis agrandi à l'étape B3).
      - B3. La zone de 200 px, le parcours de lave et les gardiens (2 pour ce premier cristal). ✅ 2026-12-22, essayé
        sur la table : 1er essai perdu dans la lave (cristal pris à 71 s, 4 brûlures de suite), 2e réussi (pris à 109 s,
        sorti à 117 s avec 2 vies, déposé à 190 s) ; 36 images/s en médiane. Zone : 6 points sur 48 d'un autre biome tolérés (sans tolérance, pas de forêt dans
        53 mondes sur 200). Parcours (aventure_parcours.h) : deux murs ronds ou carrés à 38 et 88 px du cristal, une
        ouverture chacun presque à l'opposé, une cloison qui oblige à faire le tour ; environ 400 px à rouler. Gardiens
        couleur acier : ronde, attaque à 72 px, retour à leur poste. Demandé en plus par l'utilisateur : la lave reste
        réveillée dans la zone jusqu'au dépôt du cristal (elle s'éteignait dès la sortie).
        Simulé sur 200 mondes : base et cristal toujours reliés. Fuite d'un robot parfait parti avec 5 vies, sans
        tirer : 188 réussites avec 2 gardiens (6,5 s, 1 à 2 vies perdues), 169 avec 6. Une recherche
        de cristal a pris 1,2 s d'un coup au lancement.
      - C. Les six cristaux, les améliorations, la sauvegarde, l'accueil. Essayé sur la table le 2026-12-22 : six
        cristaux placés à 520-1395 px, un cristal gagné (ville, déposé en 32 s, sauvegarde écrite) pour trois défaites,
        toutes dans les secondes qui suivent la prise du cristal ; 35 images/s en médiane. Reste à vérifier : couper le
        courant et reprendre. Cristaux à 500 px au moins de la base et les uns des autres, à
        2300 px au plus dans chaque axe ; un monde sur six n'a pas les six régions à cette portée : le jeu en tire un
        autre. Recherche étalée derrière un écran « EXPLORATION... » (estimée à 2 à 5 s sur la carte, plus si le monde
        est écarté). Un seul lieu actif à la fois (murs, lave, gardiens). Chemin cherché de 4 en 4 px (forêt dense).
        Gardiens : 2, 3, 3, 4, 5, 6. Après 3 cristaux, un ennemi de plus. Sauvegarde écrite seulement quand un cristal est
        gagné : une nouvelle aventure n'efface l'ancienne qu'à ce moment. Les six gagnés : le volcan (étape E).
      - D. Les dangers des zones, une ou deux zones par essai. Neige et désert ✅ 2026-12-22, essayés sur la table
        (partie finie, voir D bis). Neige : le tank glisse (moins sur les routes), sauf dans la zone du cristal (en glissant aussi dans le
        parcours, le robot perdait 52 fuites sur 200 au lieu de 4). Désert : croix de 5 cases de lave à 34-80 px du
        tank, annoncées 1,2 s, brûlantes 3 s, une au plus toutes les 1,3 s, jamais dans la zone du cristal ni près de la
        base. Danger écrit sous le nom de la région. Forêt, ville et lacs codés
        ensuite, pas encore essayés sur la table. Forêt : trois tanks arrivent ensemble (détruits d'un seul obus), 5 s
        après l'entrée puis toutes les 30 s au plus tôt. Ville : la police de Pixel Road
        (demandée par l'utilisateur) arrive par les rues après 5 s, une 2e patrouille 25 s plus tard ; la toucher coûte
        une vie, puis elle s'en va ; un obus ou une mine la détruit ; la suivante attend 15 s ; elle abandonne hors de la
        ville. Les buissons s'écrasent comme les cactus (AVENTURE seulement). Lacs : mines ennemies aux entrées des ponts,
        hors de l'écran quand elles sont posées, 4 au plus, d'un seul côté de la route. Les six zones sont faites.
      - D bis (demandé par l'utilisateur). ✅ 2026-12-22, essayé sur la table avec la neige et le désert : les six
        cristaux gagnés en 698 s de jeu, avec 4 retours forcés à la base ; 30 à 45 images/s, logique 14 ms au plus. Grandes régions : environ
        700 px chacune, d'un seul tenant (Monde::initialiser(graine, false, true), AVENTURE seulement ; les autres jeux
        gardent leur monde), le sable reste au bord de l'eau ; l'ancienne sauvegarde ne sert plus. Postes de contrôle
        (aventure_postes.h) : sur les grandes routes, à la frontière de deux régions, à 400 px au moins les uns des
        autres (47 par monde en moyenne, 5 à 6 à moins de 1000 px de la base), une barrière rouge et blanche et un tank
        immobile qui tire. Tank détruit : la barrière s'ouvre. Barrière détruite (2 obus) : le tank quitte son poste et
        poursuit le joueur. Contourner reste possible. Simulé sur 400 mondes : base et six cristaux toujours placés.
      - D ter (demandé par l'utilisateur). Codé le 2026-12-22, pas encore essayé sur la table. Cycle jour / nuit
        (aventure_jour.h) : 2 min de jour, 30 s de dégradé, 2 min de nuit, 30 s de dégradé (cycle de 5 min), selon la
        durée de jeu. L'image assemblée est assombrie à chaque image par trois petites tables (couleurs de enNuit()), rien
        n'est repeint dans les tuiles. Phares du joueur, des ennemis, des gardiens et de la police, lumière aux postes de contrôle,
        allumés peu à peu ; tanks, lave, cristaux et textes gardent leurs couleurs. Coût estimé à 3 ou 4 ms par image, à
        mesurer (journal : « nuit … % … ms »). Pas de fenêtres allumées en ville.
      - Reprise plus rapide (2026-12-22, codée, à essayer) : les lieux des cristaux, leurs parcours et les postes de
        contrôle sont gardés avec la sauvegarde (aventure_gardes.h, ~3 Ko en NVS). Avant : ~11 s d'attente après
        CONTINUER. VERSION_LIEUX à augmenter si le monde ou les lieux changent.
      - Arbres écrasables (demandé le 2026-12-22, codé, à essayer) : arbres et sapins tombent sous les tanks, restent
        couchés (tronc et feuillage aplati) et ne retiennent plus les obus ; le tank du joueur est ralenti (0,6 s à 30 %)
        avec un son (/sons/arbre.wav, variante B de tools/sons_arbre.py). Ennemis ralentis de même (demandé ensuite), sans son.
        Écran de chargement : « AVENTURE », « CHARGEMENT... » (points animés) et les cristaux.
      - E. Le volcan et la fin. Codé le 2026-12-23. Le sixième cristal posé, la flèche
        mène au volcan, à 800 px de la base au moins (816 dans le monde d'essai) et à 500 px des cristaux, calculé à partir
        de la graine (rien de plus dans la sauvegarde). Deux murs de lave et 6 gardiens comme pour un cristal, plus un
        **gros tank chef** au cratère (demandé par l'utilisateur) : 8 vies (barre au-dessus), une mine ou un méga-obus lui
        en enlève 3, trois obus en éventail, plus lent, la lave ne le brûle pas. Boules de feu : des jets de lave annoncés
        autour du tank, avec la boule qui tombe. Essayé sur la table le 2026-12-23 : boules de feu et difficulté du chef validées. Le cratère reste fermé tant que le
        chef est en vie (demandé après l'essai) ; ensuite, cratère atteint = victoire : les six
        cristaux plongent, « MONDE SAUVE ! », puis accueil. Détruit avant : retour à la base avec les six cristaux, gardiens
        et chef revenus. La sauvegarde n'est marquée « finie » qu'à la victoire.
        Essayé et validé sur la table le 2026-12-23. Sur l'accueil, **ESSAI VOLCAN** (gardé ensuite, à la demande de l'utilisateur, pour s'entraîner) : les six cristaux d'emblée, dans le
        monde de la partie sauvegardée s'il y en a une, sans rien écrire dans la mémoire.
      - F. Icône, sons, documentation. ✅ 2026-12-23. Icône : volcan, cristal et tank. Trois sons au volcan, choisis à
        l'écoute (tools/sons_volcan.py) : boule de feu (boule_feu.wav), chef détruit (chef_detruit.wav), monde sauvé
        (monde_sauve.wav, à la place des applaudissements). Essayés sur la table.
    - **Pas prévu** : jouer à deux, personnages, plusieurs sauvegardes, énigmes du quiz (magasins : ajoutés ensuite, voir plus bas).
    - **La forteresse** (demandée et plan validé le 2026-12-23) : remplace les deux murs de lave autour des six
      cristaux ; le volcan ne change pas.
      - Environ 240 px de côté ; 3 plans dessinés à l'avance, retournés selon le monde ; pierre à la couleur de la
        région. Douves de lave à l'extérieur des murs, un seul pont-levis, des murs et des bâtiments à l'intérieur,
        le cristal au cœur.
      - **2 tours au maximum** (au-delà les munitions manqueraient). Elles tirent à travers les douves ; 3 obus pour
        en détruire une. Le pont-levis s'abaisse quand toutes les tours sont détruites.
      - Des tanks gardiens à l'intérieur. Prendre le cristal réveille la défense : la lave jaillit dans la cour, il
        faut ressortir par le pont. Tours détruites : le restent jusqu'au retour à la base.
      - Une aventure en cours garde ses cristaux gagnés ; ceux qui restent peuvent changer de place.
      - Étapes (essai sur la table après chacune) : 1. une forteresse (murs, douves, bâtiments) ; 2. tours et
        pont-levis ; 3. gardiens et fuite ; 4. les deux autres plans et les six régions.
      - Étape 1 ✅ 2026-12-23, essayée sur la table (20 à 37 images/s, plus lent près de la forteresse) : un plan de 31 x 31 cases de 8 px
        (aventure_forteresse.h), dans les quatre sens, pour les six cristaux ; pont toujours baissé, gardiens d'avant
        à l'intérieur. Simulé sur 200 mondes : on peut toujours en sortir.
      - Étape 2 ✅ 2026-12-23, essayée sur la table (25 à 40 images/s) : les deux tours de la porte tirent (3 obus chacune,
        portée 72 px), pont-levis abaissé quand elles sont détruites. Demandés après l'essai : passages de 32 px au
        moins (16 avant), porte et pont de 40 px ; la lave réveillée reste dans l'enceinte et laisse toujours libre un
        couloir du cristal au pont. Forteresse dessinée une fois en mémoire puis recopiée (123 Ko dans l'arène).
      - Étape 3 ✅ 2026-12-23, essayée sur la table. À l'essai de l'étape 2, la fuite était trop calme
        (13 s, aucun ennemi). Gardiens (2 à 6 comme avant) à des places du plan : devant le donjon, derrière la porte,
        près des bâtiments. Cristal pris : des renforts sortent des bâtiments, toutes les 1,5 s (1, 1, 2, 2, 3, 3 selon
        les cristaux gagnés). Robot qui fuit sans tirer, 60 mondes : tous les gardiens détruits avant, 57 à 60 réussites ;
        aucun détruit, 59 au premier cristal, 11 aux derniers. Lieux gardés en 2,2 Ko environ (6,6 Ko
        ne tenaient plus dans la NVS) : la forteresse est refaite à partir du plan.
      - Étape 4 ✅ 2026-12-23, essayée sur la table (21 à 40 images/s, médiane 30) : trois plans, deux régions
        chacun selon la graine : donjon (l'entrée à l'opposé de la porte), serpentin (le plus long, ~345 px du cristal
        au pont), village (une place au milieu, ~250 px). Pierre, cour et toits aux couleurs de la région. Tours, porte,
        pont, nombre de gardiens et de renforts inchangés. Corrigé : la lave réveillée pouvait boucher le couloir de
        sortie (15 mondes sur 120 avant la correction, 0 après). Demandé : jamais d'eau devant le pont-levis, sur toute sa
        largeur et ~48 px (avant : 127 forteresses sur 720 en avaient à moins de 40 px).
    - **Ponts sur l'eau** (demandé le 2026-12-23) : 18 px de large au moins (14 avant), d'abord dans AVENTURE, puis dans les
      trois autres jeux du même monde (Pixel Road, LAVE RUSH, Arène Combat ; essayés sur la table) ; 24 px
      essayés sur images, trop larges. ✅ validé par l'utilisateur le 2026-12-23.
    - **Magasins, pièces et trésors** (règles validées le 2026-12-26) :
      - Pièces : aucune sur les routes (demandé à l'essai), quelques-unes laissées par les tanks ennemis détruits, beaucoup dans les
        trésors. Gardées d'une partie à l'autre (voir l'essai du 2026-12-26).
      - Trésors : coffres dorés cachés loin des routes, ouverts en roulant dessus, différents des caisses surprises (qui
        ne changent pas). Un trésor ouvert reste vide jusqu'à la fin de la partie.
      - Après essai (2026-12-26) : moins de magasins et bien écartés (un bloc de 256 px sur deux, en damier : jamais à
        moins de 170 px l'un de l'autre ; validé sur la table).
      - Magasins : beaucoup de petites boutiques au bord des routes, plusieurs par région, jamais près des
        forteresses ni du volcan. Multicolores, et reconnaissables au premier coup d'œil comme des magasins (demandé) : auvent rayé, vitrine, porte, enseigne.
      - Modèle choisi le 2026-12-26 sur image : le n° 3, « grand magasin » (façade de 38 x 34 px, enseigne
        MAGASIN, guirlande et auvent arc-en-ciel, deux vitrines ; couleurs des murs, du toit et de la porte différentes
        d'un magasin à l'autre).
      - Zone d'activation devant la porte, dessinée au sol comme le point de dépôt du château (demandé) : le
        tank roule dessus, le jeu se met en pause et le magasin s'ouvre ; joystick ou flèches, puis Valider. Après
        « Sortir », il faut quitter la zone puis y revenir pour rouvrir.
      - À vendre (prix de départ, à régler en jouant) : un cœur 5 (rend une vie perdue, sans dépasser le maximum), obus
        et mines 3, méga-obus 8, bouclier 8. Les améliorations pour toujours restent réservées aux cristaux.
      - Bouclier : cercle bleu autour du tank, un seul à la fois, sans limite de temps ; il arrête un coup (police, obus
        ou mine) puis éclate. Il ne protège pas de la lave.
      - Les magasins rendent le jeu plus facile : difficulté à revalider sur la table.
      - Étapes proposées (essai et accord après chacune) : 1. les boutiques (dessin validé sur une image, puis places
        dans le monde) ; 2. pièces et trésors ; 3. les achats, dont le bouclier ; 4. sauvegarde et réglage des prix.
      - Étape 1 codée le 2026-12-26 (aventure_magasins.h) : un magasin au plus par bloc de 256 px, au-dessus d'une route
        ou à côté d'une route qui monte, à 150 px au moins de la base, 250 px des cristaux ou du volcan et 60 px des
        postes. Comme le château, la façade recouvre arbres et rochers, pas les maisons. Cherchés par petits bouts autour
        du joueur, rien à sauvegarder. La façade arrête les tanks et les obus. Premier essai sur la table : magasin
        trouvé et aimé, mais bien trop rares ; densifiés ensuite (environ 12 à moins de 600 px de la base, contre 5).
    - **Maisons en ruines** (demandé le 2026-12-26, codé, validé sur la table) : deux obus du joueur font tomber une
      maison, une ferme ou un immeuble ; un méga-obus ou une mine, d'un coup. Gravats sur lesquels tanks et obus passent.
      Pas les magasins, la base ni les forteresses. Pas sauvegardé : tout est debout dans un nouveau monde.
    - **Pièces et coffres** (étape 2, codée le 2026-12-26, validée sur la table, pièces gardées comprises) : aucune pièce sur les routes,
      une par tank détruit, coffres de 8 pièces à plus de 30 px des routes ; compteur sous les cristaux. Pas encore
      sauvegardées (étape 4).
    - **Achats** (plan validé le 2026-12-26) : avec une **boîte mystère à 4 pièces** en plus des articles ci-dessus.
    - **Boutique** (étape 3, codée le 2026-12-26, essayée et validée sur la table avec la boîte mystère et le grand
      compteur) : elle s'ouvre en roulant sur la zone devant la
      porte, le jeu en pause ; flèches pour choisir une icône, prix dessous, Valider pour acheter ; SORTIR ou BOOT pour
      repartir. La boîte mystère donne cœur, recharge, méga-obus, bouclier ou 2 à 8 pièces.
    - **Essai du 2026-12-26, demandé et codé :** les pièces restent d'une partie à l'autre (NVS « aventure », clé
      pieces, écrite en quittant la boutique, à la défaite, au cristal et en quittant le jeu ; pas en ESSAI VOLCAN) ;
      un obus du joueur qui traverse un arbre le couche (arbres abattus validés sur la table).
    - **Coffres et argent** (décidé le 2026-12-28, après les essais) : assez de coffres, fréquence inchangée ; l'argent venait
      trop vite : 5 pièces par coffre au lieu de 8, prix inchangés. À essayer sur la table.
      Prix doublés (demandé le même jour, 205 pièces en caisse à 5 cristaux) : cœur 10, munitions 6, méga-obus 16, bouclier 16, mystère 8.
    - **Ennemis variés** (demandés le 2026-12-28, codés et testés en native, à essayer sur la table) : dans tous les biomes,
      un genre de plus à chaque cristal gagné (aucun avant le premier), un seul de chaque à la fois, environ 6 arrivées
      sur 10 ; nom affiché la première fois qu'on le voit. Le tank violet reste partout ; embuscades, gardiens et postes
      ne changent pas.
      - 1 cristal, **éclaireur** (petit, jaune) : 1 obus, rapide, tourne autour du joueur et tire peu.
      - 2 cristaux, **blindé** (gros, gris foncé, plaque bleu clair à l'avant) : lent ; les obus ricochent sur l'avant
        (50° de chaque côté) ; 2 obus de côté ou de dos ; mine ou méga-obus : d'un coup ; 2 pièces.
        Une fois sur deux avec un **champ de force** (idée d'un joueur, 2026-12-28) : une bulle bleue absorbe deux obus de n'importe
        quel côté avant d'éclater ; mine ou méga-obus : elle éclate, le blindé reste. À essayer.
      - 3 cristaux, **kamikaze** (rouge clignotant) : 1 obus, fonce et explose à 16 px : une vie, et les ennemis proches.
      - 4 cristaux, **tireur** (vert foncé) : 2 obus, reste loin ; un trait rouge suit le joueur 0,7 s, se fige 0,4 s,
        puis l'obus part, deux fois plus vite que les autres.
      - 5 cristaux, **gros tank** (demandé le 2026-12-28) : le chef du volcan sur les routes, rose violacé, trois obus en
        éventail ; 4 obus au lieu de 8, mine ou méga-obus : 3 vies. Pas parmi les gardiens. À essayer.
    - **Le boss final** (demandé le 2026-12-28 : un joueur trouve la fin trop facile ; plan proposé, à valider avant de coder) :
      - **Décidé par l'utilisateur** : une montagne avec une grotte, gardée par le chef actuel ; lui battu, le joueur entre et
        arrive sur une carte à part, immense cratère de désert, de lave et de rochers, avec pour seul ennemi un boss géant
        à plusieurs zones à détruire.
      - **La montagne** (remplace le petit volcan, même endroit) : vue de face, 117 x 76 px, arrête tanks et obus ; grotte en
        bas, fermée par une grille tant que le chef vit. Trop large pour le mur de lave intérieur (38 px) : il
        disparaît, le mur extérieur (88 px), les 6 gardiens, les boules de feu et le chef (8 vies) restent.
        Dessin validé le 2026-12-28. **Jamais d'eau sous la montagne ni devant la grotte** (demandé) : avec le choix de lieu
        actuel, il y en aurait dans 109 mondes sur 170 ; en écartant ces lieux (ni eau ni pont dans 120 x 136 px), une
        place existe dans les 170 mondes, à 934 px de la base en médiane au lieu de 881 (1382 au plus au lieu de 1158).
        **Étape 1 codée le 2026-12-28, à essayer sur la table** (aventure_montagne.h) : montagne de 66 px de haut au lieu de 76,
        pour voir le cratère depuis la grotte ; ni eau, ni lac gelé, ni pont, ni maison autour, pas de rocher devant
        la grotte ; mur de lave ouvert derrière la montagne, d'un côté ou de l'autre : on la contourne. Mesuré sur 170 mondes : toujours une place,
        à 1007 px de la base en médiane, 1563 au plus. Le chef détruit,
        la grille s'ouvre (« GROTTE OUVERTE ! ») ; en attendant le cratère, y entrer termine le jeu comme avant.
        **Île codée le 2026-12-28, à essayer sur la table** (demandée : pas de bug de collision, une seule entrée) : la montagne
        est sur une île de cendre, de l'eau tout autour et derrière, un seul pont en bois face à la grotte. Elle remplace le mur
        de lave et cache tout ce que le monde a dessous. 6 gardiens : deux devant le pont, quatre sur l'île ; les boules
        de feu ne tombent pas dans l'eau. Mesuré sur 170 mondes : toujours une place, à 890 px du château (médiane, 1270 au plus).
        La rive clairsemée fait le dégradé avec le biome (demandé le 2026-12-28) ; les routes s'arrêtent au bord de l'eau.
        **Gardiens variés codés le 2026-12-28, à essayer** (demandés) : un gardien varié par château au 1er cristal gagné, puis
        deux : le dernier genre débloqué et un autre selon le château ; le nombre de gardiens ne change pas. Sur l'île : un tireur
        et un kamikaze.
        Couleurs fausses de la montagne vues sur la table le 2026-12-28, corrigé : tables d'Obscurite vides avant la première nuit.
        Fluidité relevée ce jour-là (avant l'île) : 28 à 41 images/s près du volcan, 28 à 39 ailleurs.
      - **L'arrivée** : l'écran s'assombrit, vies et munitions pleines, l'entrée s'effondre, le boss sort du fond du cratère.
      - **Le cratère** : 384 x 384 px (3 x 3 écrans), fermé par des parois ; rivières de lave avec passages, rochers qui
        arrêtent les obus des deux camps ; le boss les écrase en roulant.
      - **Caisses et coffres qui apparaissent** (coffres demandés le 2026-12-28, détails proposés) : une caisse de munitions
        toutes les 12 s environ s'il en manque, 2 au plus, à l'écart du boss et de la lave, qui clignote avant de disparaître.
        Un coffre à chaque zone détruite (3 en tout) : un cœur et les munitions pleines, plus un bouclier (1er), un
        méga-obus (2e), les deux (3e). Pas de pièces : perdre et recommencer en ferait gagner sans fin.
      - **Le boss** : forteresse roulante de 92 x 84 px. Quatre zones dans l'ordre ; seule celle qui clignote est
        vulnérable, ailleurs les obus ricochent. Mine ou méga-obus : 3 coups, sur la zone vulnérable seulement.
        Barre de vie en quatre couleurs. Environ 42 obus en tout, 2 à 3 min visées.

        | Zone | Vies | Ses attaques | Une fois détruite |
        |---|---|---|---|
        | 1. Les deux chenilles | 5 chacune | roule vers le joueur (contact = 1 vie), 3 obus en éventail | il ne roule plus, il tourne |
        | 2. Les deux canons latéraux | 5 chacun | tirs visés, un canon puis l'autre, trait rouge avant | plus de tirs visés |
        | 3. La tourelle | 10 | couronne de 8 obus avec des trous où passer, boules de feu | elle saute, le cœur apparaît |
        | 4. Le cœur | 12 | s'ouvre 4 s, se ferme 3 s ; la lave monte des bords, annoncée | grande explosion, « MONDE SAUVE ! » |

      - **Défaite** : retour à l'entrée du cratère, boss entier, sans refaire le chef. En quittant le jeu, on garde les six
        cristaux et on repart de la base (la sauvegarde ne change pas).
      - **ESSAI BOSS** sur l'accueil, comme ESSAI VOLCAN : tout de suite dans le cratère, rien n'est écrit.
      - **Étape 2 codée le 2026-12-28, à essayer** (aventure_cratere.h) : le cratère, la descente (écran qui s'assombrit), les deux
        essais. Rivière de lave en anneau à trois passages, 15 rochers, centre libre de 70 px ; caisses comme dans le monde.
        ESSAI VOLCAN y mène par la grotte, ESSAI BOSS tout de suite ; une vraie partie se termine encore à la grotte, tant que
        le boss n'est pas fait. On en sort par le menu.
      - **Étape 3 codée le 2026-12-28, à essayer** (aventure_boss.h) : le boss sort du fond en 3 s (invulnérable), roule vers le
        joueur (20 px/s, 11 avec une seule chenille), à 75 px du centre au plus (104 au premier essai : trop près du bord), passe sur la lave, écrase les rochers (revenus si on recommence), puis
        tourne sur place sans chenilles. S'il touche le tank : un cœur (ou le bouclier), le tank est repoussé, puis protégé
        2,5 s (demandé après l'essai). 1 s de répit entre deux
        zones, un coffre à chacune ; on peut faire le tour du cratère sans toucher la lave (demandé au premier essai) ; barre de vie en bas de l'écran, flèche au bord quand il est loin. À la fin : explosions,
        les cristaux plongent, « MONDE SAUVE ! », puis l'accueil. Environ 41 images/s sur la table (2026-12-28).
        Une vraie partie descend maintenant au cratère par la grotte (demandé ce jour-là, elle finissait à l'entrée) ; la
        victoire est écrite quand le boss est détruit.
      - **Étape 4 codée le 2026-12-28, à essayer** : une attaque par zone à détruire. Chenilles : trois obus en éventail devant
        lui toutes les 5 s (3,5 au premier essai). Canons : l'un puis l'autre, trait rouge 0,9 s (figé les 0,35 dernières), puis un obus rapide.
        Tourelle : couronne de 8 obus toutes les 3,2 s, décalée une fois sur deux, et les boules de feu du volcan. Cœur : la
        lave monte des bords (3 px/s, cases annoncées 1,5 s) jusqu'à 122 px du centre ; le 3e coffre reste au centre.
        Demandé à l'essai : tant que les chenilles tiennent, un coffre au bouclier de temps en temps (après 10 s, puis 20 s
        après l'avoir ramassé, si le joueur n'en a plus).
        Rotation ralentie d'un tiers après essai (2026-12-29) : 0,30 rad/s, 0,20 sans chenilles (demi-tour en 10 et 16 s).
        Portée : éventail 125 px, tir visé 138 (125 au premier essai). Boss détruit : une pluie de bruits d'explosion.
        Sons du boss (2026-12-29) : tools/sons_boss.py, choisis par l'utilisateur parmi trois versions de chacun. Réglages en tête de aventure_boss.h.
      - **Technique** : module à part (aventure_cratere.h, aventure_boss.h, C++ pur testé en native) plutôt qu'un nouveau
        biome dans le Monde, partagé avec Pixel Road, Arène Combat et LAVE RUSH, qui risquerait de les changer.
        Fond peint une fois (~290 Ko de l'arène), conduite, tank, obus et explosions existants réutilisés. À mesurer : le
        dessin du boss tourné à chaque image, objectif au moins 30 images/s.
      - **Étapes** (accord après chacune) : 1. la montagne et la grotte ; 2. le cratère, l'arrivée et ESSAI BOSS ;
        3. le boss et ses zones, sans attaque ; 4. ses attaques ; 5. la fin, les sons, la difficulté avec les joueurs.

### Configuration de l'écran (décidée le 2026-12-06)

| Config | Comment | Mémoire interne libre (Wi-Fi actif) | Dessin d'un écran complet | Animation `diag_wifi` | SD |
|---|---|---|---|---|---|
| **Retenue : PSRAM, 8 bits** | `-DSPIRAM_DMA_BUFFER` + `setPixelColorDepthBits(8)` | ~235 Ko | 38 ms (2,3 µs/pixel) | ~40 images/s | 2,9 Mo/s |
| Repli n° 2 : PSRAM, 6 bits | `-DSPIRAM_DMA_BUFFER` + 6 bits | ~235 Ko | 31 ms (1,9 µs/pixel) | ~46 images/s | — |
| Repli n° 1 : mémoire interne, 6 bits | sans l'option + 6 bits | ~30 à 39 Ko | 26 ms (1,6 µs/pixel) | ~60 images/s | 3,1 Mo/s |
| Mémoire interne, 8 bits | sans l'option | Wi-Fi impossible | 29 ms | — | — |

- Choix fait sur les dégradés (`diag_couleurs`) : nettement meilleurs en 8 bits.
- **Dessiner pixel par pixel est lent dans toutes les configurations**, rectangles pleins
  compris (l'écran virtuel 128×128 traite chaque pixel). Effacer ou remplir l'écran
  d'une couleur est rapide (1 à 5 ms). Donc : fond effacé d'un coup, puis ne redessiner
  que les éléments qui bougent ; un écran entièrement redessiné à chaque image limite
  l'animation à ~26 images/s. Une méthode de dessin plus rapide (par lignes) pourra être
  étudiée dans le noyau, avec ces mesures comme référence.
- ✅ 2026-12-12 : **envoi rapide d'une image entière** (`Ecran::envoyerImage()`, voir
  l'étape 10) : ~50 images/s en plein écran au lieu de 18,5.

## 5. Questions ouvertes

1. **Jeux envisagés** : le premier, le labyrinthe (étape 8), est fait ; quels sont les suivants ?
2. ~~**Pions**~~ : réglé le 2026-12-06 (étape 7) : taille des cases réglable (8, 9 ou
   10 px) ; 4 joueurs au plus (étape 5).
3. ~~**Formats**~~ : décidé le 2026-12-06 : niveaux en grille texte, images `.raw` seules,
   WAV PCM 16 bits de 8 à 48 kHz.
4. ~~**Reconnaître un joueur**~~ : réglé le 2026-12-06 (étape 5) : identifiant gardé dans
   le navigateur, le joueur retrouve son numéro et sa couleur ; 4 joueurs au plus.
