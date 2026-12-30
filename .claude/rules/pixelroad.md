---
paths:
  - "src/jeux/pixelroad/**"
  - "lib/pixelroad/**"
  - "test/test_pixelroad/**"
---
# Pixel Road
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
