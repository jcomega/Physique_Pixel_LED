# Projet Pixel LED
## Règles de travail (à suivre en priorité)
- Travailler en français, étape par étape.
- Avant tout code ou toute modification : poser des questions, proposer un plan court, puis attendre l'accord explicite de l'utilisateur.
- Une seule étape à la fois.
- Réutiliser le code existant et ne rien ajouter de non demandé.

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
- Labyrinthe : logique pure dans lib/labyrinthe (namespace labyrinthe, testée en native) : génération (parcours en
  profondeur, graine), géométrie (cases de 8/9/10 px -> 16/14/12 cases, murs fins de 1 px aux positions bord(k)), bille
  (petits pas de 0,5 px, ne traverse jamais un mur ni un poteau, coup de pouce de 1,5 px dans les virages, rebond 0,5).
  Jeu dans src/jeux/labyrinthe/ : course chacun son tour (joueurs connectés au début de la manche), chrono, classement
- Plateau (étape 13, remplace celui de l'étape 7) : course de vrais pions translucides sur une grille en plastique
  transparent posée sur l'écran. lib/plateau (namespace plateau, testée en native) : plateau.h (Carte : 14 x 14 cases de
  9 px sans traits, 1 px libre au bord ; chemin de 30 à 50 cases d'un bord au bord opposé qui ne se touche jamais, zones
  d'eau et de terre, 4 cases bonus = relancer ; tourDeLave() à chaque tour complet : cases annoncées -> lave, foyers (4 au
  plus), extension au hasard (AVANCE_LAVE %), au plus un tiers du plateau, jamais le départ ni l'arrivée ; pas encore
  d'effet sur les pions), dessin_carte.h (image RGB565 ; eau et lave animées ; dessinerPions, dessinerBord). Jeu
  src/jeux/plateau/ : bord à la couleur du joueur du tour (clignote = lancer le dé, fixe = poser le pion), case de chaque
  joueur toujours visible, Valider ou dé pour lancer, Valider ignoré 0,6 s après chaque action ; son du dé = fin de
  dice1.wav (le début est presque muet). Les pions ne sont pas détectés : le joueur confirme
- Evasion (étape 9) : logique pure dans lib/evasion (namespace evasion, testée en native), réutilise lib/labyrinthe :
  terrain = 8 x 8 cases de 16 px, labyrinthe généré dont on garde 20/35/50 % des murs intérieurs (Densite PEU, MOYEN,
  BEAUCOUP : sortie toujours atteignable), centre dégagé, sortie = ouverture d'une case du bord. Murs = rectangles de
  1 px (Terrain::murs, touche()) : physique libre (bille et ennemi glissent, coup de pouce au bout des murs), pas la
  physique « dans l'axe du couloir » du labyrinthe. Ennemi : case voisine de la sortie, plus court chemin de case en
  case (s'aligne sur le passage avant de le franchir), ne sort jamais ; vitesseEnnemi(bruit, seuil) : 0 sous le seuil,
  puis jusqu'à 1,6 px/image à seuil + 30 dB. Jeu src/jeux/evasion/ : avant chaque partie seuil -70 à -20 dBFS
  (vu-mètre) et murs ; bruit = le plus fort des 2 micros, lissé ; ecouter(true) à l'init, ecouter(false) en quittant.
  Même déroulement que le labyrinthe (attrapé = perdu), même terrain pour tous les joueurs d'une manche.
  Bouton dé (tout joueur, attente ou course) : un ennemi de plus, MAX_ENNEMIS = 4, placerEnnemi(e, terrain, rang)
  autour de la sortie ; 1 seul ennemi au début de chaque tour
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
- Pixel Road (étape 10, en cours) : logique pure dans lib/pixelroad (namespace pixelroad, testée en native) :
  monde.h (Monde : régions, sol, routes sur cases de 64 px, ronds-points, eau/ponts (18 px de large au moins, LARGEUR_PONT_MIN), objets(i,j), pieces(i,j) ;
  même graine = même monde ; un Monde par tâche, cache interne), voiture.h (conduire() à pas fixe de 1/120 s,
  adhérence selon le sol), tour.h (Tour : chrono 60 s dès la
  première accélération, pièces, combo, collisions, choc sous VITESSE_CHOC_MIN = 25 px/s sans pénalité ;
  la voiture glisse le long de l'eau et des objets, pivote sur place si bloquée ; depanner() = milieu de la route
  la plus proche où la voiture tient dans les 8 directions, ici et à MARGE_DEPANNAGE px autour (sinon dans le sens de la
  route), hors des ponts, tournée dans le sens de la route du côté libre (LIBRE_DEPANNAGE, un pont = pas libre) ;
  redemandé dans les 10 s au même endroit : 24 puis 48 px plus loin ; ~20 ms sur l'ESP32 ; gratuit,
  seulement 3 s après un choc ou à moins de 12 px de ce choc (bloquée sans pousser), un par choc).
  Champs de bruit calculés sur une maille de 8 px puis interpolés (cache) ; ZoneSol = sol d'une tuile d'un coup,
  identique à sol() (test). RecherchePiece (tour.h) : pièce non ramassée la plus proche (4 cases
  autour), une rangée de cases par image (d'un coup : 8 ms sur l'ESP32, saccades). Sur l'ESP32 : sol() ≈ 14 µs, tuile 64 x 64 ≈ 35 ms (2026-12-12). tuiles.h : 25 tuiles
  RGB565 (sol + décor peints) autour de la caméra, préparées en petits morceaux (6 ms par image, BUDGET_TUILES_US,
  vers où roule la voiture) : 2 lignes de sol à la fois, puis peinture en morceaux (PeintureTuile : sol par bandes
  de 16 lignes, ombres un objet à la fois, assombrissement, décor un objet à la fois ; identique à peindreTuile(),
  test ; une seule peinture en cours, finie avant la suivante). D'un coup, la peinture prenait 15 à 30 ms (saccades) ;
  avec 4 ms, urgences à fond en ligne droite. exiger() finit d'un coup une tuile visible pas prête (« urgence »). Décor peint dans les tuiles :
  ombres portées vers le bas à droite (longueur selon la hauteur, aussi celles des cases voisines), façades des
  bâtiments ; eau = 4 couleurs repères (EAU_REPERE + phase) remplacées à l'assemblage (copierAvecEau, tuiles avec
  eau seulement) : vagues sans refaire les tuiles. effets.h : traces de pneus peintes dans les tuiles
  (Tuiles::marquer, couleur fixe par sol, jamais sur le décor, l'eau ni les ponts ; toujours sur les sols meubles,
  en dérapant ailleurs : seuils mesurés avec conduire()) et poussière (32 particules au plus), Annonces (textes des bonus qui montent, 0,8 s). camera.h :
  regarde devant la voiture (vitesse x 0,25 s, au plus 16 px, suivi ~1,5 s), secousse de 1 px
  pendant 0,2 s aux chocs ; image et préparation des tuiles autour de la caméra. Au départ de chaque
  monde et de chaque tour : 3 x 4 tuiles prêtes d'un coup (départ sur la limite de deux rangées). Bibliothèque compilée en -O2
  (#pragma, seulement sur l'ESP32). Jeu src/jeux/pixelroad/ (1c-2) : choix des commandes sur l'écran avant la manche
  (flèches ou inclinaison, ◀ ▶ puis Valider), chacun son tour dans le même monde (joueurs connectés au début),
  téléphone déconnecté = abandon (0 point), score du tour 3 s, classement aux points (égalité : distance) ;
  Valider = rejouer dans un nouveau monde, dé = retour au choix. Flèches : seulement celles du joueur du tour.
  Inclinaison = conduite absolue (repère de l'écran, comme la bille) : la voiture va vers le côté le plus bas,
  d'autant plus vite que la table penche, demi-tour en avançant, pas de marche arrière. Dépannage : Valider du
  joueur du tour, BOOT ou une tape sur le plateau (secousse, flèches comme inclinaison). Voiture dessinée en 12 x 6
  (collision 10 x 5), contour sombre, vitres claires, ombre, à la couleur du joueur ; sons coin01 (pièce),
  applaudissements (fin du tour et classement), laser (choix) sur la voix 0 ; moteur en boucle (voix 1, volume et
  vitesse selon régime et gaz, coupé en fin de tour), collision aux chocs pénalisés et test.wav au dépannage (voix 2). Flèche au bord de l'écran vers la pièce
  la plus proche (à sa couleur) quand aucune pièce n'est visible ; « +3s +1 », « +10s +1 », « -2s ».
  Trafic (étape 2) : trafic.h (Trafic : 6 voitures au plus autour du joueur, à droite, route au hasard aux
  carrefours sans aller vers un cul-de-sac si possible, tour de l'anneau aux ronds-points, freinent derrière le
  joueur ou une voiture, pas pour celles d'en face ; bloquées 3 s = passent à travers ; arrêtées 2 s par le joueur = demi-tour (DEMI_TOUR_S, pas dans un carrefour),
  et le dépannage retire celles à moins de 30 px (Trafic::degager) ; touche(), heurtee() ;
  recherche d'apparition étalée sur 7 images ; COULEURS_TRAFIC). Dans le jeu : Tour::trafic() = obstacles du tour
  (même règle de choc, voiture touchée arrêtée 1 s, ignorées par le dépannage), trafic arrêté jusqu'à la première
  accélération et remis en place à chaque tour, dessiné en 10 x 5 (dessinerVoiture avec échelle et couleur) ;
  ~0,3 ms par image sur l'ESP32 ; voiture touchée arrêtée seulement au début du choc (sinon, poussée, elle bloquait tout).
  Nuit (étape 4a) : nuit.h (enNuit, fenetreDeNuit, eclairerPhares) ; dé sur l'écran de choix = jour / nuit pour la
  manche, Tuiles::nuit() repeint les tuiles en version nuit (étape NUIT de PeintureTuile, rien de plus par image),
  phares éclaircis à chaque image (~2,3 ms). Conduite sur les routes commune au trafic et à la police : routes.h
  (SurRoute, Aiguillage = choix de la route à chaque nœud, avancerSurRoute, demiTour). Police (4b) : police.h
  (Police : 1 patrouille après 5 s de course, 2 après 30 s, plus court chemin vers le joueur sur sa propre carte des
  routes remplie 8 routes par image — le cache du Monde, 128 routes, est trop petit —, jamais hors de la route,
  traverse le trafic ; capture() puis Tour::capturer() -5 s EVT_POLICE). Après une capture, la patrouille s'en va
  (3 s au moins) et disparaît hors de l'écran, la suivante 15 s plus tard ; 1re patrouille après 15 s de course, 2e
  après 40 s. Dans le jeu (4c, la nuit seulement) : bleu nuit à toit blanc, gyrophare clignotant, halo au sol (5 px, en
  entiers), « POLICE -5s » + secousse + son de collision ; sirène en boucle sur la voix 3, volume 0,03 à 0,5 au carré
  de la proximité (200 à 30 px)
- Arène Combat (étape 11 ; règles et étapes a à e dans PLAN.md, toutes faites) : 2 joueurs à la télécommande en tank (« voiture »
  dans le code et ci-dessous), canon et mines. Étape a : lib/arenecombat (namespace arenecombat, testée en native ; lib/arene = mémoire des jeux) :
  arènes de 128 x 128 px = 2 x 2 cases du Monde de Pixel Road, la suivante collée à la sortie (entrée = même ouverture
  de 20 px), à sens unique (jamais de sortie à gauche), grille de cellules de 2 px (EAU, OBJET, MUR de 4 px, PISTE),
  passage garanti pour une voiture (sinon piste de terre / pont par le centre), 2 places de départ devant l'entrée
  (sinon clairière), barrière à l'entrée, arrivées (fuyard ~30 px devant, poursuivant 16 px derrière) ;
  peindreArene() peint mur, barrière et piste sur les tuiles, dessinerSortie() les chevrons ; PreparationArene = en
  morceaux (~300 ms de calcul sur l'ESP32 étalés sur ~1,5 s). Étape b : duel.h (Duel : 2 voitures, conduire() de
  Pixel Road, glissement le long du décor, rebond entre voitures, sortie = cachée, changement quand l'autre suit
  ou DELAI_POURSUITE_S = 10 s). Jeu src/jeux/arenecombat/ : attente (2 premiers connectés, Valider), télécommande
  sans turbo ou flèches, fond de chaque arène peint une fois (128 x 128) + eau + chevrons + voitures, glissement de
  0,5 s vers la suivante, préparée pendant la partie (4 ms par image) ; 50,9 images/s sur la carte. Dessin de la
  voiture commun : lib/pixelroad/dessin_voiture.h. Étape c : match.h (Match : 3 vies, 3 manches, intouchable 4 s ;
  dessinerScore()), décompte avec bips
  (Effet::BIP et BIP_DEPART de lib/courtcircuit/synthese.h), fin du match = retour au menu.
  Étape d1 : armes.h (Armes : 5 obus et 3 mines par manche, RECHARGE_CANON_S et RECHARGE_MINE_S = 0,5 s, obus arrêté par
  le décor mais pas par l'eau, mine active après 1 s et dangereuse aussi pour celui qui l'a posée, aSec() =
  plus de munitions chez personne) ; levier lu dans le jeu (telecommande::Poussees, une action par poussée), au téléphone Valider / dé ; se heurter n'enlève pas de
  vie. noircirFond() peint les traces d'explosion dans le fond de l'arène (une fois, jamais sur l'eau). Monde::initialiser(graine, true)
  = monde allégé (moitié moins de décor, lacs plus petits) pour Arène Combat seulement ; un test vérifie par une
  empreinte que le monde de Pixel Road ne change pas
  Étape d2 : bonus.h (Bonus : 2 par arène sur les places Arene::bonus (4 à 12, atteignables, pas sous le score), +1
  munitions de secours si aSec() ; pris même inutile), bouclier et réparation dans match.h (DUREE_BOUCLIER_S = 10).
  Duel::depanner() = remise sur la route (bouton de la télécommande, seulement après un contact avec le décor, 3 s
  entre deux, hors des ponts, Arene::accessible())
  Étape e : adherenceCombat() (duel.h) = hors route bien moins lent que dans Pixel Road ; Traces et Poussiere de
  effets.h communes aux deux jeux (Traces::avancer avec une fonction marquer, marquerSol() dans tuiles.h), peintes dans
  le fond par marquerTrace() ; Armes::detruire() puis animer() = voiture détruite, DUREE_DESTRUCTION_S = 1 s avant le
  score ; Effet::VIDE = plus de munitions ; EVT_IMPACT = décor, EVT_PARE = voiture intouchable. Équilibre (vitesses,
  munitions, bonus, décor) validé en jeu par l'utilisateur : ne pas le changer sans demander
  Tanks et arbres (2026-12-23, demandés et validés) : dessin aventure::dessinerTank à l'échelle 0,85, pivot sur place
  (ROTATION_TANK ; Duel::pivoter() écarte le tank de 3,5 px au plus pour tourner contre le décor), vitesses d'avant.
  Cellule::ECRASABLE (arbre, sapin, cactus debout : un tank y roule, un obus s'y arrête), Arene::choses, sousLeTank()
  et ecraser() (buissons aussi) ; un arbre freine comme dans AVENTURE ; le jeu repeint ce coin du fond (repeindre())
- COURT-CIRCUIT (étape 12 ; règles dans PLAN.md) : pièces bicolores, 1 ou 2 joueurs. lib/courtcircuit (namespace
  courtcircuit, testée en native) : partie.h (Partie : grille 9 x 17, alignements, chutes, éclair, résistances, bits
  EVT_*), robot.h (joueur automatique pour les tests et les essais sur la carte, pas utilisé par le jeu), synthese.h
  (effets calculés en 16 kHz dans l'arène au lancement), musique.h (PreparationMusique : 3 morceaux originaux calculés
  par petits bouts, 4 ms par image (~28 s par morceau sur la carte : joué dès 2 mesures prêtes, pendant le calcul),
  6 Mo de l'arène ; Deroulement : RETRO ou NEON au hasard, en boucle, puis COURSE à la
  mesure suivante quand Partie::finProche()), dessin.h (circuit, cadres, cases, bugs ;
  assombrir() = circuit atténué derrière les grilles et les textes). Jeu src/jeux/courtcircuit/ : fond peint une fois par
  écran, voix 0 annonces, 1 pièce, 2 grillades, 3 musique
- LAVE RUSH (étape 14 ; règles et étapes dans PLAN.md, étapes toutes faites : icône, traces, sons, record) : survie en tank
  dans le Monde de Pixel Road. lib/laverush (namespace laverush, testée en native) : lave.h (Lave : grille de cases de
  8 px, fenêtre de 64 x 64 cases autour du tank, cases annoncées avant de brûler ; coulées hors de l'écran codées mais
  désactivées, COULEES dans lave.cpp ; distance() = distance à la lave pour le son), decor.h (Decor : objets des 5 x 5 cases du monde autour du joueur, une nouvelle
  case au plus par image car objets() prend ~5 ms ; libre(), arreteObus() ; cactus, arbres et buissons écrasés par les
  tanks : ecraser(), estEcrase(), un tank y roule, les obus passent au-dessus ; un arbre freine, joueur ou ennemi,
  comme dans AVENTURE, EVT_ARBRE et son /sons/arbre.wav, demandé et validé le 2026-12-23), combat.h (Combat : obus, mines, ennemis, cœurs, caisses,
  armes spéciales ; traces() = traces noires des explosions, peintes par Tuiles::noircir), survie.h (Survie : tank =
  disque, 5 vies, depanner(), score ; ecrases() = objets écrasés de l'image, repeints par Tuiles::ecraser, gardés 192 au
  plus et repeints quand une tuile revient), chenilles.h (TracesChenilles, peintes dans les tuiles), record.h (Record : meilleur score, un seul, sans nom ; égalité
  et abandon ne comptent pas), dessin_lave.h.
  Ennemis : un seul réfléchit par image, au plus 4, arrivent surtout devant un joueur qui roule ; violets, verts quand ils
  portent une caisse (chasseur = va la chercher exprès, un seul à la fois). Caisses : nouvelle caisse seulement s'il
  manque quelque chose au joueur (obus, mines ou vie) ; pas de flèche vers elles (FLECHE_CAISSE = false) ; contenu tiré dans
  tirerContenu() selon ce qui manque, adapté dans ouvrir() s'il ne sert à rien ; caisse dorée = lâchée par un voleur.
  Commandes : levier vers le haut = obus ou arme spéciale, vers le bas = mine (téléphone : Valider et dé) ; dépannage =
  bouton de la télécommande, tape sur le plateau ou BOOT, seulement après un contact. Jeu src/jeux/laverush/ : voix 0
  armes du joueur (et vapeur), 1 moteur, 2 effets (tir ennemi en dernier), 3 grondement de la lave (boucle, plus fort
  près de la lave) ; tuiles vidées à chaque tour. Sons de la lave (grondement, brûlure, vapeur, perdu) calculés par
  tools/sons_lave.py (même graine = mêmes fichiers). Record gardé dans la NVS, espace « laverush » (clés score, duree ;
  src/jeux/laverush/memoire_record.h), écrit seulement quand il est battu : accueil « Record … », fin de tour
  « NOUVEAU RECORD ! » + applaudissements. Dessin des mines, obus et explosions commun avec Arène Combat
  (lib/arenecombat/dessin_armes.h), lave animée commune avec Plateau (ligneLave() de dessin_carte.h).
  Difficulté validée en jeu par l'utilisateur : ne pas la changer sans demander
  Reprises d'AVENTURE (2026-12-29, essayées sur la table) : grandes régions (initialiser(graine, false, true)), maisons
  en ruines (2 obus, mine ou méga-obus), nuit à partir de 45 s (aventure::partDeNuit et Obscurite, phares), genres
  d'ennemis à 45 s (éclaireur), 75 (kamikaze), 105 (tireur), 135 (blindé), 165 (gros tank), niveauDe() dans combat.h,
  4 ennemis au plus. Environ 33 images/s de jour, 26 de nuit ; nuit jugée sans saccade
- AVENTURE (étape 18 ; règles, étapes et mesures dans PLAN.md) : exploration en tank, partie d'une copie de LAVE RUSH (qui
  reste tel quel). lib/aventure (namespace aventure, fichiers aventure_*, testée en native) : partie.h (Partie : un seul
  lieu actif à la fois ; 6 cristaux, un par région, à rapporter à la base ; puis viserVolcan() : gros tank chef
  VIES_CHEF = 8, boules de feu = Lave::jaillir(volcan), grille de la grotte fermée tant que le chef vit), montagne.h (île du
  volcan, montagne et grotte : images préparées une fois ; l'île cache le monde dessous (Decor::sol(), Decor::cache()), un seul
  pont face à la grotte, solIle() ; placeIle() = bout du pont sur la terre ferme), lieux.h (RechercheLieu :
  calculée par petits bouts depuis la graine, ~11 s pour les six sur la carte ; DISTANCE_VOLCAN = 800), parcours.h (accès
  à l'île du volcan, forteresse des cristaux), forteresse.h (3 plans dessinés de 31 x 31 cases de 8 px, tournés, deux
  régions chacun, couleurs de la région ; douves de lave, 2 tours au plus (3 obus chacune), pont-levis levé tant qu'une tour
  tient ; à la prise du cristal, renforts et lave dans la cour, jamais dans Parcours::couloir : on peut toujours sortir ;
  jamais d'eau devant le pont ; image gardée dans l'arène ; la NVS ne garde que le plan et le sens), combat.h (ennemis, gardiens, sentinelles, embuscades, caisses ; Genre = éclaireur, blindé, kamikaze, tireur, gros, un de plus
  par cristal gagné, valeurs dans REGLAGES de aventure_combat.cpp ; un ou deux gardiens variés par lieu, Partie::genreGardien()), postes.h (barrières sur les routes),
  base.h (château), quete.h (améliorations, sauvegarde), gardes.h (lieux et postes gardés en NVS pour une reprise rapide ;
  augmenter VERSION_LIEUX si le monde ou les lieux changent), cratere.h (carte à part
  du boss final : Partie::entrerCratere(), Decor et Lave y sont communs), boss.h (Boss : quatre zones dans l'ordre, une seule
  vulnérable, coffres dans Partie ; une attaque
  par zone, lancée par Partie::suivreBoss() ; le toucher coûte un cœur ; détruit = partie gagnée), jour.h (jour / nuit), lave.h, decor.h (cactus, buissons et
  arbres écrasés), chenilles.h. Monde en grandes régions : Monde::initialiser(graine, false, true), AVENTURE et LAVE RUSH.
  Jeu src/jeux/aventure/ : voix comme LAVE RUSH ; NVS, espace « aventure » (partie écrite à chaque cristal et à la
  victoire seulement). « ESSAI VOLCAN » sur l'accueil (gardé pour l'entraînement) : les six cristaux d'emblée, rien n'est écrit. Sons du
  volcan calculés par tools/sons_volcan.py, arbre par tools/sons_arbre.py. Difficulté et volcan validés en jeu par
  l'utilisateur : ne pas les changer sans demander
- Toile (lib/noyau/toile.h) : Adafruit GFX sur une image RGB565 en mémoire (texte, formes) pour les jeux plein
  écran avant envoyerImage() ; texteContour() = texte lisible sur n'importe quel fond ;
  flecheBord() = flèche au bord de l'écran (Pixel Road ; LAVE RUSH, désactivée)
- ASSISTANT (assistant vocal, étape 16 de PLAN.md) : jeu src/jeux/assistant/ + lib/noyau/mistral.h (namespace
  noyau::mistral) : la carte appelle Mistral en HTTPS (esp_http_client + esp_crt_bundle, connexion gardée ouverte entre
  les appels, ~60 Ko de mémoire interne) dans une tâche du cœur 0 : transcription, réponse (10 échanges en mémoire,
  oubliés au retour au menu), voix WAV 24 kHz en « stream » (événements base64 décodés au fil de l'eau,
  formats::FluxBase64 ; lue par Audio::jouerFlux / allongerFlux, le mélangeur attend la suite). Tampons en PSRAM
  propres au module (quitter pendant un appel est sans risque). Clé mistral_cle de secrets.ini intégrée à la compilation
  (-DMISTRAL_CLE, platformio.ini) : jamais dans git, jamais dans le journal. Micros : Audio::enregistrer (16 kHz mono,
  gain 37,5 dB le temps de l'enregistrement, 30 sinon) ; fin de la question par calculs::DetecteurParole (blocs de
  100 ms, seuil = bruit de fond + 8 dB, borné à -70..-55 ; 1,5 s de silence, 10 s au plus, rien après 5 s ; validé
  2026-12-21 en pièce calme, seuil ~-52 dBFS). Champs JSON, accents et lignes : lib/formats/texte.h.
  Assistant nommé PixelLED (CONSIGNE de mistral.cpp), voix fr_marie_happy. Écran (validé 2026-12-21) : LED à visage
  sur circuit animé (src/jeux/assistant/dessin_led.h, plein écran, reprise du prototype HTML validé), bande de texte
  en bas (consignes et erreurs seulement ; question et réponse dans le journal). Bouche : Audio::positionFlux()
  (Melangeur::position de la voix 0, recopiée après chaque bloc) - 40 ms (tampons I2S), calculs::volumeAutour
  (40 ms) puis calculs::Bouche (0 à 3, seuils -35/-26/-19 dBFS, ouverte d'un coup, refermée d'un cran par image).
  Mesuré : ~50 images/s au repos, 44-48 pendant la voix ; une image de 64 à 152 ms à l'envoi de chaque question
- QUIZ (assistant vocal, étape 17 de PLAN.md ; règles dans PLAN.md) : quiz parlé, 1 à 4 joueurs, questions de l'IA. Logique pure dans
  lib/quiz (namespace quiz, testée en native : Partie = choix thème/niveau, tours chacun son tour, rienEntendu, rang ; consignes
  de préparation, de vérification et de jugement ; lireProposees, lireVerdict). Jeu src/jeux/quiz/ : LED de l'assistant
  (src/jeux/assistant/dessin_led.h), appels Mistral par noyau::mistral::Demande (consigne propre, texte ou voix, json, champDit,
  repondre = false pour dire un texte tel quel, jetons, température ; tampons de texte en PSRAM, 429 réessayé 3 fois ; le mode
  de l'assistant garde sa conversation, pas les autres). Une demande à la fois : préparation (10 questions, température 0,9), vérification
  (température 0), question dite, jugement (voix -> JSON verdict + phrase dite, température 0,2). Rien entendu = silence du
  détecteur OU transcription vide de Mistral (« RIEN ENTENDU ») : question redite une fois (par un appel normal) puis fausse.
  Prénoms : liste joueurs.txt de /jeux/quiz sur la SD (hors git, modèle joueurs.exemple.txt ; quiz::Noms, quiz::lireNoms), étape
  « QUI ES-TU ? » (Partie::choixNom, nomJoueur ; nullptr = invité = « Joueur <couleur> ») ; la voix et le juge reçoivent le prénom
  (texteQuestion(appel, …) : « Alice, à toi ! »), l'écran le montre sans accent en majuscules ; le journal garde les couleurs.
  Mémoire des questions : quiz::Historique (60 au plus), fichier historique_<thème>_<âge>.txt par choix dans /jeux/quiz (SD, hors
  git), lu avant chaque préparation et écrit après chaque préparation réussie ; ecarterDejaPosees() retire les questions déjà vues
  (forme comparée : sans accent, minuscules, lettres et chiffres). Fin de partie : Valider = retour à l'accueil (plus de rejouer ;
  Partie::rejouer existe encore dans la logique, non utilisée par le jeu). Contenu (consignePreparation) : 9 ans et adulte =
  au moins deux multiplications par série, les deux nombres entre 6 et 9 (maths) et grammaire sujet/verbe/complément avec la phrase dans la question (français) ;
  lireProposees écarte une proposition sans « ? ». Consigne du juge : verdict en premier (Bravo / Félicitations / Bonne réponse ou
  Faux), bienveillance, bêtises et « je ne sais pas » traités, répéter toute la phrase = faux. Noms de couleur des joueurs : ROUGE, BLEU,
  VERT, JAUNE. Champs JSON à rang : formats/texte.h (champTexte, champBooleen,
  compterChamps). Les questions et verdicts sont dans le journal (« Quiz : … »). Icône dans sdcard/jeux/quiz/
- Formats (lib/formats, namespace formats, C++ pur sans allocation, testé en native) : wav.h, melangeur.h, ini.h (LecteurIni,
  clé=valeur), niveau.h (Niveau : commentaires, en-tête largeur=… hauteur=…, puis grille texte), raw.h (images RGB565
  avec en-tête de 4 octets largeur/hauteur). Les textes sont découpés sur place : les lire avec un '\0' final
