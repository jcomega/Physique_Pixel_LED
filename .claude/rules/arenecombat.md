---
paths:
  - "src/jeux/arenecombat/**"
  - "lib/arenecombat/**"
  - "test/test_arenecombat/**"
---
# Arène Combat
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
