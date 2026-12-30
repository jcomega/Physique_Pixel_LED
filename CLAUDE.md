# Projet Pixel LED
## Règles de travail (à suivre en priorité)
- Travailler en français, étape par étape.
- Avant tout code ou toute modification : poser des questions, proposer un plan court, puis attendre l'accord explicite de l'utilisateur.
- Une seule étape à la fois.
- Réutiliser le code existant et ne rien ajouter de non demandé.

### Qui lit quoi
- Lire plusieurs pages web, datasheets ou longs documents : déléguer à haiku-collecte, plusieurs en parallèle si besoin.
- Suivre du code à travers plusieurs fichiers ou croiser des sources : déléguer à sonnet-verif.
- Réfléchir, décider, écrire le code et répondre : ne pas déléguer. Question courte ou un seul petit fichier : ne rien déléguer.
- Ne pas relire en entier ce qu'un assistant a déjà lu, SAUF : toujours lire soi-même le code exact avant de le modifier,
  et revérifier à la source les broches, tensions, courants et registres.

Jeu de société de table, écran 128x128 = 2 panneaux HUB75 128x64 (1/32 scan) chaînés.
Animations pilotées par accéléromètre, boutons, micros.

## Matériel
- Waveshare ESP32-S3-RGB-Matrix (ESP32-S3-N32R16 : flash octale 32 Mo, PSRAM octale 16 Mo)
- I2C partagé SDA 47 / SCL 48 : QMI8658 (0x6B), SHTC3 (0x70), RTC PCF85063 (0x51),
  codec HP ES8311 (0x18), ADC micros ES7210 (0x40)
- Audio I2S : MCLK 12, BCLK 43, WS 38, DIN 39 (micros), DOUT 21 (HP), ampli PA = GPIO 11
- Bouton BOOT = GPIO 0. Broches libres sur le connecteur d'extension : IO45, IO46 (strapping, prudence)
- Toutes les broches sont dans include/board_pins.h : toujours utiliser ces #define
- Écran : panneau 1 (relié à la carte) en bas, panneau 2 au-dessus, dans le même sens (retourné à 180° jusqu'au 2026-12-26)
  → VirtualMatrixPanel_T<CHAIN_BOTTOM_RIGHT_UP_ZZ>, 2 rangées x 1 colonne, driver FM6126A
- Alim Mean Well LRS-100-5 (5V 20A) : panneaux alimentés en direct, luminosité limitée en logiciel
- GPIO 33-37 réservés (mémoire octale) : ne jamais les utiliser
- La carte TF fonctionne pendant l'affichage DMA (validé 2026-12-06, ~67 images/s, accès SD ≈ 20 ms) à condition de la monter
  (SD_MMC 1 bit, broches de board_pins.h) AVANT dma->begin() ; l'ordre inverse n'a pas été testé.
  Ressources fixes possibles aussi en LittleFS (dossier data/)
- Débit SD avec écran + Wi-Fi (diag_sd_debit, 2026-12-06) : lecture ≈ 3,1 Mo/s directement en PSRAM (1 Mo en 320 ms),
  flux WAV tenu jusqu'à 192 Ko/s depuis le cœur 0 sans saccade ; écriture d'un gros fichier lente (0,18 Mo/s).
  Avec les tampons de l'écran en PSRAM : ≈ 2,9 Mo/s, flux WAV toujours tenu
- Wi-Fi (point d'accès + webapp WebSocket) validé avec écran et SD (2026-12-06, diag_wifi / diag_wifi_psram)

### Configuration de l'écran retenue (2026-12-06) et replis
- **Retenue : tampons DMA en PSRAM (`-DSPIRAM_DMA_BUFFER` dans build_flags) + couleur 8 bits**
  (`cfg.setPixelColorDepthBits(8)`) : meilleurs dégradés, ~240 Ko de mémoire interne libre avec Wi-Fi.
  La lib bride l'horloge de l'écran (~13 MHz) ; rafraîchissement 120 Hz, aucun défaut visible ni relance du DMA
- Repli n° 2 : tampons en PSRAM + couleur 6 bits (dessin ~20 % plus rapide, même mémoire libre)
- Repli n° 1 : sans `-DSPIRAM_DMA_BUFFER`, couleur 6 bits obligatoire (en 8 bits, les tampons prennent 262 Ko de mémoire
  interne et le Wi-Fi ne démarre pas : ESP_ERR_NO_MEM, écran noir) ; il ne reste que ~30 Ko de mémoire interne
- Le dessin pixel par pixel est lent dans toutes les configs (PSRAM 8 bits : 2,3 µs/pixel, écran complet 38 ms ;
  mémoire interne 6 bits : 1,6 µs/pixel), y compris fillRect via l'écran virtuel ; seuls clearScreen / fillScreen sont
  rapides (1 à 5 ms). Ne redessiner que ce qui change. Mesures : diag_couleurs / diag_couleurs_interne
- Écran entièrement redessiné à chaque image (jeu à défilement) : image 128x128 RGB565 préparée en mémoire puis
  Ecran::envoyerImage() (~7 ms, travail partagé avec une tâche d'aide sur le cœur 0, priorité 1) et Jeu::pleinEcran()
  = true (pas d'effacement) ; mesuré le 2026-12-12 : ~50 images/s en plein écran (18,5 pixel par pixel). Ce qui limitait :
  le calcul des bits de couleur, pas la PSRAM (octale 80 MHz). afficher() prend ~7 ms (vidage du cache ~1 ms + attente
  de la fin de l'image affichée, jusqu'à 8,3 ms à 120 Hz : on ne peut pas la supprimer, seulement l'occuper)

## Build (PlatformIO + pioarduino 55.03.37 = Arduino core 3.3.7)
- Environnements : pixel_ota (pixel envoyé par le Wi-Fi), diag_capteurs, diag_ecran, diag_ecran_128, diag_audio, diag_sd, diag_sd_debit, diag_sd_debit_psram, diag_wifi, diag_wifi_psram, diag_couleurs, diag_couleurs_interne, diag_telecommande, pixel (projet principal), native (tests unitaires sur le Mac)
- Compiler : `pio run -e <env>`
- Téléverser : `pio run -e <env> -t upload` (toujours demander avant)
- Par le Wi-Fi (étape 15-2, validé 2026-12-21) : `pio run -e pixel_ota -t upload` (ArduinoOTA vers pixelled.local, ~22 s
  d'envoi pour 1,6 Mo ; à lancer hors du bac à sable ; carte reliée à la box). Mot de passe dans secrets.ini (hors de git,
  modèle secrets.ini.exemple ; sans lui, pixel et pixel_ota ne compilent pas). Le câble reste le secours : un programme qui
  plante au démarrage ou sans MiseAJour ne se remplace plus par le Wi-Fi. La date de compilation est au démarrage du journal
- Fichiers LittleFS (data/) : `uploadfs` ÉCHOUE sur cette carte (image presque vide trop compressée, l'USB décroche).
  Utiliser buildfs + effacement + écriture sans compression de la partie utile : commandes dans README.md (validé 2026-12-06)
- Diagnostics matériel dans src/diagnostics/ (sélectionnés via build_src_filter) ; tests unitaires Unity dans test/ (`pio test -e native`), logique testable dans lib/
- Ne pas modifier platformio.ini ni partitions_32MB.csv sans me demander

## Code
- C++17, 2 espaces, commentaires en français
- Pas d'allocation dynamique dans la boucle de rendu
- Gros buffers en PSRAM (ps_malloc / heap_caps_malloc MALLOC_CAP_SPIRAM)
- Rendu sur le cœur 1, capteurs/audio sur le cœur 0 (FreeRTOS)
- Lib HUB75 : mrcodetastic/ESP32 HUB75 LED MATRIX PANEL DMA Display v3.1.3, clkphase = false. COPIE MODIFIÉE dans
  lib/ESP32-HUB75-MatrixPanel-DMA (retirée de lib_deps) : ajout de writeRowPair565() et preparerTablesLignes(), marqués
  « Ajout PixelLED » (voir son LISEZMOI.md) ; à reporter si on change de version

## Multi-jeux
Architecture, organisation de la microSD et étapes : voir PLAN.md
- Noyau dans lib/noyau (namespace noyau). Écran : noyau::Ecran (lib/noyau/ecran.h), à utiliser dans le programme
  principal plutôt que de recopier la config. Les libs de lib/ ne voient pas include/ : le programme leur passe
  les broches de board_pins.h
- Carte SD : noyau::Stockage (lib/noyau/stockage.h), monter() avant Ecran::demarrer(). Carte absente = pas fatal
  (les lignes « E (…) sdmmc … 0x107 » au démarrage sont alors normales)
- Mémoire des jeux : noyau::Arene (lib/arene, C++ pur testé en native). 8 Mo réservés une fois en PSRAM au démarrage ;
  allouer seulement au chargement d'un jeu, depuis un seul cœur ; vider() à la sortie du jeu ; pas remise à zéro
- Entrées : noyau::Entrees (lib/noyau/entrees.h), tâche sur le cœur 0 à 50 Hz (accéléromètre + BOOT) ; le jeu lit
  prochain(evenement) et inclinaison(), ne touche jamais à l'I2C ni au réseau ; la webapp ajoutera ses commandes avec
  envoyer(). Inclinaison dans le repère de l'écran, zéro = position au démarrage (capteur monté à l'envers géré) :
  roulis > 0 = bord droit plus bas, tangage > 0 = bord bas plus bas (une bille fait x += roulis, y += tangage).
  Secousse : écart > 0,3 g par défaut (Entrees::seuilSecousse(), réglable), une par 500 ms. Logique pure (secousse, référence) dans lib/calculs, testée en native
  Position à plat : 0,5 s ignorée après la mise en route du capteur (il oscille jusqu'à 2,5 g), puis moyenne de 25 mesures
  stables à 0,02 g près (calculs::MoyenneStable). recalibrer() la reprend sans redémarrer (bouton de la page web)
- Audio : noyau::Audio (lib/noyau/audio.h), tâche sur le cœur 0, démarrée après Entrees (Wire). Le jeu envoie des ordres
  sans attente : jouer(chemin) en flux depuis la SD, jouer(son) depuis la mémoire (chargerSon() dans l'arène),
  arreter(), volume(), ecouter() (niveaux des 2 micros, reprend seule après un son). Mélangeur de 4 voix pour les
  sons en mémoire (lib/formats/melangeur.h, testé en native) : jouer(son) = voix 0, jouer(son, voix, volume, boucle),
  regler(voix, volume, vitesse) à chaque image (valeurs partagées, pas la file), arreterVoix() ; un fichier en flux
  joue seul (arrête les voix, une voix l'arrête). HP et micros jamais en même temps. WAV PCM 16 bits, mono/stéréo, 8 à 48 kHz (lib/formats, testée en native),
  convertis en 48 kHz stéréo. Pas de MP3. Le codec du haut-parleur a déjà perdu ses réglages en plein jeu (2026-12-19, plus
  aucun son, cause inconnue) : ES8311::surveiller() les vérifie chaque seconde pendant les sons, écrit « ES8311 : … »
  sur le port série et les réécrit (~35 ms). Les WAV exportés sur Mac ont un bloc de remplissage (FLLR) de ~4 Ko : géré
- Réseau : noyau::Reseau (lib/noyau/reseau.h), démarré après l'écran et Entrees. Point d'accès PixelLED / pixelled123,
  page data/index.html servie depuis LittleFS, WebSocket /ws. 4 joueurs ; jeton gardé dans le navigateur = même numéro
  après reconnexion. Commandes -> événements Entrees (joueur 1 à 4), CAL -> recalibrer(). Flèches envoyées dès l'appui
  (H, B, G, D -> événement) puis au relâchement (H-…) : flèches gardées enfoncées lues par Entrees::maintenus(joueur)
  (bits MAINTENU_*), tout relâché à la connexion, à la déconnexion, après 6 s sans nouvelles et quand la page passe en
  arrière-plan (validé 2026-12-12, téléphone verrouillé compris). Vers les téléphones : texte(),
  texteTous(), deTous(). Présence « P » toutes les 2 s ; muet 6 s -> déconnecté (téléphone verrouillé). Couleurs des
  joueurs identiques dans data/index.html et src/main.cpp. Appeler entretien() environ 1 fois par seconde
- Wi-Fi de la maison (étape 15-1, validé 2026-12-21) : noyau::ConnexionMaison (lib/noyau/connexion_maison.h), dans
  Reseau, en plus du point d'accès. Page http://192.168.4.1/wifi (dans le programme, pas dans LittleFS) : recherche des
  réseaux, nom et mot de passe en NVS (espace « wifimaison »), état ; reliée : http://pixelled.local (mDNS). La box
  de la maison est réglée sur le canal 1 = Reseau::CANAL (télécommandes) ; box sur un autre canal : quittée
  aussitôt, plus d'essai. Essais espacés de 5 s à 2 min (liaison tenue 30 s = repart de 5 s), logique dans lib/wifimaison
  (testée en native). Hors liaison, le point d'accès revient sur le canal 1 par esp_wifi_set_config (esp_wifi_set_channel
  refusé avec le point d'accès actif). La recherche fait décrocher les télécommandes ~2 s. La box refuse parfois les
  premiers essais (code 2) et la puce réessaie seule : coupure PUIS association au même entretien, traitées dans
  l'ordre d'arrivée (Suivi::traiter ; les lire à l'envers relançait une connexion qui cassait la vraie, code 8). ESPAsyncWebServer : « /wifi » capte aussi
  « /wifi/… », déclarer la page après ses sous-adresses. Depuis le Mac, curl vers la carte demande de sortir du bac à sable
- Journal (étape 15-1b, validé 2026-12-21) : noyau::journal (lib/noyau/journal.h) À LA PLACE DE Serial pour tous les
  messages (journal.printf / println ; noyau::journal hors du noyau ; ES8311::sortie() pour le codec). Écrit sur le port
  série et garde 64 Ko en PSRAM, lignes numérotées « #n » ; lecture par le Wi-Fi : nc pixelled.local 23 (2 lecteurs,
  historique envoyé à la connexion, « #journal <id> » change à chaque démarrage). Messages ESP-IDF (ESP_LOG) inclus ;
  lignes [I][…] d'Arduino et démarrage de la puce : port série seulement. Pas d'écriture en interruption ni sous
  portENTER_CRITICAL. Mesuré : rien de plus en images/s, aucune ligne perdue par rapport à l'USB
- Fichiers par le Wi-Fi (étape 15-3, validé 2026-12-21) : `python3 tools/envoi_fichiers.py [--essai] [--zone sd|page]`
  (hors du bac à sable) envoie les fichiers de sdcard/ (zone sd) et data/ (zone page = LittleFS, remplace la
  manip esptool) qui diffèrent de la carte ; rien n'est supprimé sans --supprimer (la SD a des sons hors du dépôt :
  /sons/bibliotheque). Carte : noyau::EnvoiFichiers (lib/noyau/envoi_fichiers.h, dans Reseau), adresses /fichiers/…,
  en-tête X-Mot-De-Passe = ota_mdp de secrets.ini ; refusé pendant une partie (autoriser() dans main.cpp). Empreintes
  MD5 calculées par la carte, cache /.empreintes (taille, date, MD5 ; logique pure lib/fichiers, testée en native) ;
  envoi écrit en .tmp, vérifié puis renommé. SD parcourue avec FatFs f_readdir (openNextFile d'Arduino : 16 s
  pour 376 fichiers, contre 0,4 s) ; listes et cache en PSRAM (en petits morceaux, la mémoire interne tombait à 4 Ko
  et la SD plantait)
- Icône Wi-Fi du menu (validée 2026-12-21) : en haut à droite (x 117-125, y 2-8), Reseau::etatMaison() : verte = reliée,
  orange = connexion ou essai prévu, rouge = box sur un autre canal, rien sans réseau enregistré ; menu seulement
- Menu : vitesse selon le jeu affiché (icône agrandie dessinée case par case, ou carré plein sans icône) : 34 à 50
  images/s, constaté le 2026-12-21, pas encore amélioré
- Jeux : interface noyau::Jeu + Contexte (lib/noyau/jeu.h), jeu construit DANS l'arène par sa fabrique (arène vidée avant
  et après ; destructeur appelé à la main). Registre src/jeux/registre.cpp, un dossier par jeu src/jeux/<id>/. Le
  programme principal lit les événements et les passe au jeu (Menu = retour au menu, intercepté). Menu (lib/noyau/menu.h) :
  un jeu à la fois, nom/icône lus dans /jeux/<id>/jeu.ini et icone.raw, dernier jeu en NVS ; tous les joueurs commandent.
  Jeux actuels : Labyrinthe, Plateau, Evasion, Pixel Road (en cours), Arene Combat, COURT-CIRCUIT, LAVE RUSH, AVENTURE, ASSISTANT, QUIZ, Balles, Test (ancienne démo), Reglages (écran de réglages rangé comme un jeu). Modèle de la SD dans sdcard/, icônes PNG -> .raw avec tools/png2raw.py
- Télécommande CyberBrick (telecommande/NOTES.md, étapes 1 à 5 faites, 2 télécommandes validées) : télécommande « bête » (telecommande/pixelled.py,
  MicroPython, état brut en ESP-NOW 50 fois/s, canal 1), interprétée dans lib/telecommande (namespace telecommande,
  testée en native : flèches du joystick gauche avec hystérésis 1200/600 et X retourné, bouton = Valider au relâchement,
  tenu 2 s = Menu, levier droit > 1500 = Dé, doublons ignorés, 0,5 s sans trame = tout relâché ; Poussees = levier lu
  par les jeux, une action par poussée même s'il ne revient pas au milieu : fin quand il recule d'un quart de course,
  la suivante quand il repart d'un quart). Reçue dans Reseau
  (point d'accès fixé sur Reseau::CANAL = 1, minuterie de 100 ms pour le silence) ; étape 4 : chaque
  télécommande (2 au plus) prend une place J1-J4 comme un téléphone (Reseau::prendrePlace commun, jeton « T » + adresse
  radio : elle retrouve sa place), Connexion/Deconnexion, flèches maintenues ; 3 s sans trame = Deconnexion ; table
  pleine = ignorée. Couleurs : une trame diffusée « PC » pour toutes les télécommandes (chacune y cherche son adresse),
  depuis l'interface station (Wi-Fi en AP_STA, station jamais connectée : depuis le point d'accès, rien n'arrive), à
  intervalle tiré au hasard entre 150 et 250 ms (la télécommande n'écoute qu'une partie d'un cycle régulier : à
  intervalle fixe, plus d'une minute sans couleur) ; LED blanc faible en attente ou après 3 s sans « PC »,
  puis couleur du joueur (courbe au carré, composantes sous le quart de la plus forte à 0, sinon le rouge paraît rose).
  Étape 5 : axes analogiques (telecommande::analogique, -1..+1 repère écran, zone morte 150, pleine course 1900) lus
  par le jeu avec Entrees::analogique(joueur, axes) (false = pas de télécommande ; effacés par relacherTout, au silence
  et à la déconnexion). Pixel Road en mode flèches : télécommande = voiture radiocommandée (joystick gauche vertical =
  gaz, droit horizontal = volant, levier vers le haut = turbo : Commande::turbo, +40 % vitesse maxi et accélération
  en marche avant, TURBO_MAX dans lib/pixelroad/voiture.h) ; téléphones inchangés. Sur chaque télécommande :
  son boot.py d'origine renommé boot_bambu.py (programme Bambu propre à chacune), puis pixelled.py, puis notre boot.py.
  Une seule en USB à la fois (même port) : la reconnaître à son numéro de série. Ne jamais ouvrir le port USB de la télécommande
  pendant un essai (la redémarre) ni téléverser dessus (flash chiffrée) : vérifier le port de la table avant d'envoyer
- BOOT est difficile d'accès : toute commande utile doit passer par les téléphones (BOOT seulement en secours)
- Réglages (étape 9) : logique pure dans lib/reglages (namespace reglages, testée en native) : luminosité 16-255
  (pas 16, défaut 200), volume 40-90 % (pas 5, défaut 70), sensibilité 50-200 % (défaut 100), secousse 0,15-0,60 g
  (défaut 0,30) ; valeur hors bornes -> défaut. Gardés dans la NVS (lib/noyau/memoire_reglages.h, espace « pixel »,
  clés lum/vol/sens/sec) : lus au démarrage par main.cpp et appliqués (écran, audio, Entrees), écrits en quittant
  l'écran Réglages. Les jeux y accèdent par Contexte::reglages (gravité des billes x sensibilite()).
  Noms affichés à l'écran sans accent (la police n'en a pas)
- Sons : base de données sdcard/sons/catalogue.csv, mise à jour par tools/catalogue_sons.py (après tout ajout ou
  changement de son) ; usage des fichiers de /sons dans PLAN.md § 2 ; chemins communs (laser, dé, victoire) et aides
  dans lib/noyau/sons.h : sons::charger() (dans l'arène, rien sans SD), sons::jouer(audio, son, dureeMs) (dureeMs > 0 :
  seulement le début, voix 0). Micros muets pendant un son : Evasion écoute entre deux sons (coups de
  cœur de 0,35 s plus ou moins rapprochés, ronflement de 1 s) et garde la dernière mesure de bruit pendant un son. Le menu joue le laser depuis l'arène :
  audio.arreter() avant de vider l'arène au lancement d'un jeu
- Toile (lib/noyau/toile.h) : Adafruit GFX sur une image RGB565 en mémoire (texte, formes) pour les jeux plein
  écran avant envoyerImage() ; texteContour() = texte lisible sur n'importe quel fond ;
  flecheBord() = flèche au bord de l'écran (Pixel Road ; LAVE RUSH, désactivée)
- Formats (lib/formats, namespace formats, C++ pur sans allocation, testé en native) : wav.h, melangeur.h, ini.h (LecteurIni,
  clé=valeur), niveau.h (Niveau : commentaires, en-tête largeur=… hauteur=…, puis grille texte), raw.h (images RGB565
  avec en-tête de 4 octets largeur/hauteur). Les textes sont découpés sur place : les lire avec un '\0' final

### Fiches des jeux
Une fiche par jeu dans .claude/rules/. AVANT de travailler sur un jeu, ou sur une lib qu'il partage : lire sa fiche si elle
n'est pas déjà chargée. Y noter aussi les nouveautés du jeu (pas ici). Règles d'un jeu et étapes : PLAN.md
- Labyrinthe (.claude/rules/labyrinthe.md) : course de billes chacun son tour ; lib/labyrinthe sert aussi à Evasion
- Plateau (.claude/rules/plateau.md) : course de vrais pions sur une grille transparente ; dessin_carte.h sert aussi à LAVE RUSH et AVENTURE
- Evasion (.claude/rules/evasion.md) : bille et ennemis réveillés par le bruit ; réutilise lib/labyrinthe
- Pixel Road (.claude/rules/pixelroad.md) : voiture dans un monde généré ; lib/pixelroad sert aussi à Arène Combat, LAVE RUSH et AVENTURE :
  un test vérifie par une empreinte que le monde de Pixel Road ne change pas
- Arène Combat (.claude/rules/arenecombat.md) : duel de tanks ; dessin_armes.h sert aussi à LAVE RUSH et AVENTURE. Équilibre (vitesses, munitions,
  bonus, décor) validé en jeu : ne pas le changer sans demander
- COURT-CIRCUIT (.claude/rules/courtcircuit.md) : pièces bicolores, 1 ou 2 joueurs ; synthese.h sert aussi à Arène Combat, LAVE RUSH et AVENTURE
- LAVE RUSH (.claude/rules/laverush.md) : survie en tank face à la lave. Difficulté validée en jeu : ne pas la changer sans demander
- AVENTURE (.claude/rules/aventure.md) : exploration en tank ; lib/aventure sert aussi à LAVE RUSH (jour et nuit) et Arène Combat (tanks). Difficulté et volcan validés en jeu :
  ne pas les changer sans demander ; augmenter VERSION_LIEUX si le monde ou les lieux changent
- ASSISTANT (.claude/rules/assistant.md) : assistant vocal Mistral ; mistral.h et dessin_led.h servent aussi au QUIZ. Clé Mistral : jamais dans git,
  jamais dans le journal
- QUIZ (.claude/rules/quiz.md) : quiz parlé, questions de l'IA ; joueurs.txt (prénoms) reste hors de git
