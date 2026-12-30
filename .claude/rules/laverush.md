---
paths:
  - "src/jeux/laverush/**"
  - "lib/laverush/**"
  - "test/test_laverush/**"
  - "tools/sons_lave.py"
---
# LAVE RUSH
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
