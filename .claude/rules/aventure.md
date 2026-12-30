---
paths:
  - "src/jeux/aventure/**"
  - "lib/aventure/**"
  - "test/test_aventure/**"
  - "test/test_{boutique,butin,magasins,ruines}/**"
  - "tools/sons_{arbre,boss,volcan}.py"
---
# AVENTURE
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
