#include "jeu_pixelroad.h"

#include <math.h>
#include <string.h>

#include "sons.h"

using namespace pixelroad;

namespace {
const char* const SON_PIECE = "/sons/coin01.wav";
const char* const SON_MOTEUR = "/sons/moteur.wav";        // en boucle, plus aigu avec la vitesse
const char* const SON_COLLISION = "/sons/collision.wav";  // choc qui coûte du temps
const char* const SON_DEPANNAGE = "/sons/test.wav";
const char* const SON_SIRENE = "/sons/sirene.wav";        // en boucle tant qu'une patrouille est là
// Voix du mélangeur (la voix 0 garde les sons d'avant : pièce, applaudissements, laser)
constexpr uint8_t VOIX_MOTEUR = 1, VOIX_EFFET = 2, VOIX_SIRENE = 3;
// Police : couleurs (carrosserie bleu nuit, toit blanc), volume de la sirène selon la distance
const uint8_t COULEUR_POLICE[3] = {30, 46, 120}, TOIT_POLICE[3] = {235, 235, 240};
// (au carré : presque rien au loin, le quart du maximum vers 120 px, fort tout près)
constexpr float SIRENE_LOIN = 200, SIRENE_PRES = 30;  // px : presque muette, la plus forte
constexpr float SIRENE_MIN = 0.03f, SIRENE_MAX = 0.5f;
constexpr float REGIME_PX_S = 70;  // vitesse du moteur à fond (comme Pixel Road 192)
// Inclinaison : angle (degrés) pour les gaz à fond, zone morte autour de la position à plat
constexpr float ANGLE_MAX = 15.0f, ZONE_MORTE = 2.0f;
// Conduite absolue : écart (radians) entre la voiture et la direction voulue pour braquer à fond
constexpr float ECART_BRAQUAGE = 0.5f;
constexpr float PI_F = 3.14159265f;
// Préparation des tuiles en avance : temps donné à chaque image, point visé devant la voiture
constexpr uint32_t BUDGET_TUILES_US = 6000;  // 4 ms : trop juste à fond en ligne droite (urgences) depuis la peinture en morceaux
constexpr float AVANCE_S = 0.8f;
constexpr uint32_t PERIODE_JOURNAL_MS = 2000;
constexpr int RAYON_RECHERCHE = 4;          // cases de 64 px autour de la voiture
constexpr uint32_t DUREE_FIN_TOUR_MS = 3000;  // score du tour affiché avant le joueur suivant

constexpr int16_t L = noyau::Ecran::LARGEUR, H = noyau::Ecran::HAUTEUR;
constexpr uint16_t NOIR = 0, BLANC = rgb565(255, 255, 255), JAUNE = rgb565(255, 210, 40),
                   ROUGE = rgb565(255, 60, 60), ORANGE = rgb565(255, 150, 40), GRIS = rgb565(150, 150, 150),
                   FOND_CADRE = rgb565(16, 20, 28),
                   VIOLET = rgb565(230, 100, 255), CYAN = rgb565(60, 220, 255);  // pièces triple et chrono

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = sans téléphone (rouge)
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {230, 40, 40}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};

// Couleur (r, g, b) assombrie (facteur < 1) ou éclaircie (part de blanc)
uint16_t teinte(const uint8_t* c, float facteur = 1, float blanc = 0) {
  auto canal = [&](uint8_t v) { return (uint8_t)((v * facteur) * (1 - blanc) + 255 * blanc); };
  return rgb565(canal(c[0]), canal(c[1]), canal(c[2]));
}

const uint8_t* rgbJoueur(uint8_t joueur) { return COULEURS[joueur <= noyau::Reseau::MAX_JOUEURS ? joueur : 0]; }

// Couleur du joueur, assombrie (facteur < 1) ou éclaircie (part de blanc)
uint16_t couleurJoueur(uint8_t joueur, float facteur = 1, float blanc = 0) {
  return teinte(rgbJoueur(joueur), facteur, blanc);
}

const char* const NOMS_SOL[] = {"grande route", "route", "chemin", "pont", "beton", "herbe",
                                "champ", "terre", "sable", "neige", "glace", "eau"};

// Case de la grille qui contient la coordonnée v (px du monde, entier)
int32_t caseDe(int32_t v) { return v >= 0 ? v / CASE : -((-v + CASE - 1) / CASE); }

float zoneMorte(float angle) {
  if (fabsf(angle) < ZONE_MORTE) return 0;
  const float a = (fabsf(angle) - ZONE_MORTE) / (ANGLE_MAX - ZONE_MORTE);
  return copysignf(a > 1 ? 1 : a, angle);
}
}  // namespace

void JeuPixelRoad::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  image_ = c_->arene->allouer<uint16_t>((size_t)L * H);
  void* memoireTuiles = c_->arene->allouer(Tuiles::tailleMemoire(), 4);
  if (!image_ || !memoireTuiles) {
    Serial.println("[pixelroad] arene pleine : retour au menu");
    quitter();
    return;
  }
  toile_.attacher(image_);
  tuiles_.initialiser(&monde_, memoireTuiles);
  tour_.trafic(&trafic_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_PIECE, sonPiece_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::FLECHE, sonFleche_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MOTEUR, sonMoteur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_COLLISION, sonCollision_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_DEPANNAGE, sonDepannage_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_SIRENE, sonSirene_);
  Serial.printf("[pixelroad] memoire : image %u Ko, tuiles %u Ko\n", (unsigned)(L * H * 2 / 1024),
                (unsigned)(Tuiles::tailleMemoire() / 1024));
  nouveauMonde();
  phase_ = Phase::Choix;
  annoncerChoix();
  debutMesure_ = millis();
}

void JeuPixelRoad::fin() {
  c_->audio->arreter();  // les sons viennent de l'arène
}

// ---------- Déroulement ----------
void JeuPixelRoad::nouveauMonde() {
  const uint32_t graine = esp_random();
  monde_.initialiser(graine);
  tour_.commencer(monde_);
  trafic_.commencer(monde_, tour_.voiture().x, tour_.voiture().y);
  police_.commencer(monde_);
  tuiles_.vider();
  Serial.printf("[pixelroad] monde %lu\n", (unsigned long)graine);
  preparerDepart();
}

// Tuiles autour du départ, d'un coup (écran fixe à ce moment : choix, score du tour) : 3 de large
// x 4 de haut. Le départ est sur la limite entre deux rangées : la voiture qui monte a besoin tout
// de suite de la rangée du dessus. Au tour suivant, celles du départ ont pu être remplacées
void JeuPixelRoad::preparerDepart() {
  const Voiture& v = tour_.voiture();
  camera_.centrer(v);  // caméra sur la voiture au départ
  const int32_t ci = caseDe((int32_t)floorf(v.x)), cj = caseDe((int32_t)floorf(v.y));
  tuiles_.fenetre(ci, cj);
  const uint32_t avant = tuiles_.nbFinies(), t0 = micros();
  for (int32_t j = cj - 2; j <= cj + 1; j++)
    for (int32_t i = ci - 1; i <= ci + 1; i++) tuiles_.exiger(i, j);
  const uint32_t duree = micros() - t0, faites = tuiles_.nbFinies() - avant;
  finiesAvant_ = tuiles_.nbFinies();
  Serial.printf("[pixelroad] depart : %lu tuile(s) a faire sur 12, %.1f ms\n", (unsigned long)faites, duree / 1000.0f);
}

void JeuPixelRoad::annoncerChoix() {
  char texte[128];
  snprintf(texte, sizeof(texte), "Pixel Road : commandes = %s, %s (◀ ▶ commandes, dé jour/nuit, Valider = jouer)",
           parInclinaison_ ? "inclinaison de la table" : "flèches du téléphone", nuit_ ? "de nuit" : "de jour");
  c_->reseau->texteTous(texte);
}

void JeuPixelRoad::nouvelleManche() {
  // Participants : les téléphones connectés maintenant, dans l'ordre J1 -> J4
  nbParticipants_ = 0;
  for (uint8_t j = 1; j <= MAX_JOUEURS; j++)
    if (c_->reseau->connecte(j)) participants_[nbParticipants_++] = j;
  if (nbParticipants_ == 0) {
    participants_[nbParticipants_++] = 0;  // sans téléphone : un tour, à l'inclinaison
    parInclinaison_ = true;
  }
  for (int k = 0; k < MAX_JOUEURS; k++) {
    points_[k] = 0;
    distances_[k] = 0;
    abandons_[k] = false;
  }
  indiceTour_ = 0;
  Serial.printf("[pixelroad] manche : %d joueur(s), %s\n", nbParticipants_, parInclinaison_ ? "inclinaison" : "fleches");
  commencerTour();
}

void JeuPixelRoad::commencerTour() {
  phase_ = Phase::Course;
  tour_.commencer(monde_);  // même monde pour tous : retour au départ, chrono plein
  trafic_.commencer(monde_, tour_.voiture().x, tour_.voiture().y);  // même trafic au départ
  police_.commencer(monde_);
  preparerDepart();
  traces_.oublier();
  poussiere_.vider();
  annonces_.vider();
  cibleValide_ = false;
  recherche_ = RecherchePiece();
  finDepannage_ = -1;
  secondesAnnoncees_ = 0;
  if (sonMoteur_.donnees) c_->audio->jouer(sonMoteur_, VOIX_MOTEUR, 0.34f, true);  // ralenti
  const uint8_t j = joueurDuTour();
  char texte[96];
  snprintf(texte, sizeof(texte), "Tour de J%u (%d/%d)", j, indiceTour_ + 1, nbParticipants_);
  c_->reseau->texteTous(texte);
  if (j)
    c_->reseau->texte(j, parInclinaison_ ? "À toi ! Penche la table vers où tu veux aller. Coincé : tape sur le plateau ou Valider"
                                         : "À toi ! Garde ▲ enfoncé pour partir. Coincé : Valider ou tape sur le plateau");
}

void JeuPixelRoad::terminerTour(bool abandon) {
  points_[indiceTour_] = abandon ? 0 : tour_.points();
  distances_[indiceTour_] = abandon ? 0 : tour_.distance();
  abandons_[indiceTour_] = abandon;
  phase_ = Phase::FinTour;
  finPhase_ = millis() + DUREE_FIN_TOUR_MS;
  c_->audio->arreterVoix(VOIX_MOTEUR);  // les applaudissements s'entendent seuls
  c_->audio->arreterVoix(VOIX_SIRENE);
  sirene_ = false;
  char texte[64];
  if (abandon) snprintf(texte, sizeof(texte), "J%u : abandon", joueurDuTour());
  else snprintf(texte, sizeof(texte), "J%u : %d points (%d pièces)", joueurDuTour(), tour_.points(), tour_.pieces());
  c_->reseau->texteTous(texte);
  Serial.printf("[pixelroad] fin du tour de J%u : %d points, %d pieces, meilleur combo %d, %.0f px%s\n", joueurDuTour(),
                tour_.points(), tour_.pieces(), tour_.meilleurCombo(), tour_.distance(), abandon ? " (abandon)" : "");
  if (!abandon) noyau::sons::jouer(*c_->audio, sonVictoire_);
}

// Ordre du classement : points décroissants, puis distance décroissante (4 joueurs au plus)
void JeuPixelRoad::trierClassement(int ordre[]) const {
  auto avant = [&](int a, int b) {
    return points_[a] != points_[b] ? points_[a] > points_[b] : distances_[a] > distances_[b];
  };
  for (int i = 0; i < nbParticipants_; i++) {
    int k = i;
    while (k > 0 && avant(i, ordre[k - 1])) {
      ordre[k] = ordre[k - 1];
      k--;
    }
    ordre[k] = i;
  }
}

void JeuPixelRoad::annoncerClassement() {
  phase_ = Phase::Classement;
  int ordre[MAX_JOUEURS];
  trierClassement(ordre);
  char texte[160] = "Classement :";
  for (int r = 0; r < nbParticipants_; r++) {
    char ligne[40];
    snprintf(ligne, sizeof(ligne), " %d. J%u %d pts ;", r + 1, participants_[ordre[r]], points_[ordre[r]]);
    strlcat(texte, ligne, sizeof(texte));
  }
  strlcat(texte, " Valider = rejouer, dé = commandes", sizeof(texte));
  c_->reseau->texteTous(texte);
  Serial.printf("[pixelroad] %s\n", texte);
  noyau::sons::jouer(*c_->audio, sonVictoire_);  // pour le gagnant
}

void JeuPixelRoad::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  const bool valider = e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton;
  switch (phase_) {
    case Phase::Choix:
      if (e.type == TypeEvenement::Gauche || e.type == TypeEvenement::Droite) {
        parInclinaison_ = !parInclinaison_;
        noyau::sons::jouer(*c_->audio, sonFleche_);
        annoncerChoix();
      } else if (e.type == TypeEvenement::De) {
        // Jour / nuit pour toute la manche : tuiles repeintes (écran fixe, ~0,6 s)
        nuit_ = !nuit_;
        tuiles_.nuit(nuit_);
        noyau::sons::jouer(*c_->audio, sonFleche_);
        preparerDepart();
        annoncerChoix();
      } else if (valider) {
        nouvelleManche();
      }
      break;
    case Phase::Course: {
      // Dépannage : Valider du joueur du tour (ou BOOT, ou n'importe qui sans téléphone),
      // ou une tape sur le plateau (secousse), pratique quand on a les mains sur la table
      const bool secousse = e.type == TypeEvenement::Secousse;
      const bool sienne = joueurDuTour() == 0 || e.joueur == joueurDuTour() || e.type == TypeEvenement::Bouton;
      if (!((valider && sienne) || secousse) || tour_.etat() != Etat::COURSE) break;
      const char* source = secousse ? "secousse" : "Valider";
      if (tour_.depanner()) {
        traces_.oublier();  // pas de trait jusqu'au point de dépannage
        finDepannage_ = temps_ + 1.5f;
        if (sonDepannage_.donnees) c_->audio->jouer(sonDepannage_, VOIX_EFFET, 1.0f);
        const Voiture& v = tour_.voiture();
        camera_.centrer(v);
        Serial.printf("[pixelroad] depannage (%s) : x %.0f y %.0f, %.1f s restantes\n", source, v.x, v.y,
                      tour_.temps());
      } else {
        // Refusé : pas de choc récent, et loin du dernier choc (tape involontaire en roulant)
        Serial.printf("[pixelroad] depannage refuse (%s) : pas de choc depuis %.0f s ni a moins de %.0f px\n",
                      source, DEPANNAGE_APRES_CONTACT_S, DEPANNAGE_PRES_DU_CHOC);
      }
      break;
    }
    case Phase::FinTour:
      if (valider) finPhase_ = millis();  // passer tout de suite au joueur suivant
      break;
    case Phase::Classement:
      if (valider) {
        nouveauMonde();
        nouvelleManche();
      } else if (e.type == TypeEvenement::De) {
        nouveauMonde();
        phase_ = Phase::Choix;
        annoncerChoix();
      }
      break;
  }
}

Commande JeuPixelRoad::lireCommande() const {
  Commande c;
  if (parInclinaison_) {
    // Conduite absolue, dans le repère de l'écran (comme la bille) : la voiture va vers le côté le plus bas,
    // d'autant plus vite que la table penche ; jamais de marche arrière (demi-tour en avançant)
    const noyau::Inclinaison incl = c_->entrees->inclinaison();
    if (!incl.valide) return c;
    const float s = c_->reglages->sensibilite();
    c.gaz = zoneMorte(hypotf(incl.roulis, incl.tangage) * s);
    if (c.gaz <= 0) return c;
    // Direction voulue (0 = vers le haut, pi/2 = vers la droite, comme Voiture::angle), écart ramené à ]-pi, pi]
    const float voulu = atan2f(incl.roulis, -incl.tangage);
    float ecart = fmodf(voulu - tour_.voiture().angle, 2 * PI_F);
    if (ecart > PI_F) ecart -= 2 * PI_F;
    if (ecart <= -PI_F) ecart += 2 * PI_F;
    const float v = ecart / ECART_BRAQUAGE;
    c.volant = v > 1 ? 1 : v < -1 ? -1 : v;
  } else if (telecommande::Analogique a; c_->entrees->analogique(joueurDuTour(), a)) {
    // Télécommande, comme une voiture radiocommandée : joystick gauche vertical = gaz (bas = frein
    // puis marche arrière), joystick droit horizontal = volant, levier vers le haut = turbo
    c.gaz = -a.gy;
    c.volant = a.dx;
    c.turbo = a.levier > 0 ? a.levier : 0;
  } else {
    const uint8_t m = c_->entrees->maintenus(joueurDuTour());  // seulement le joueur du tour
    c.gaz = (m & noyau::Entrees::MAINTENU_HAUT) ? 1.0f : (m & noyau::Entrees::MAINTENU_BAS) ? -1.0f : 0.0f;
    c.volant = ((m & noyau::Entrees::MAINTENU_DROITE) ? 1.0f : 0.0f) -
               ((m & noyau::Entrees::MAINTENU_GAUCHE) ? 1.0f : 0.0f);
  }
  return c;
}

void JeuPixelRoad::actualiser(uint32_t dtMs) {
  if (!image_) return;
  const float dt = dtMs / 1000.0f;
  temps_ += dt;
  const uint32_t maintenant = millis();
  switch (phase_) {
    case Phase::Course: {
      // Téléphone du joueur déconnecté pendant son tour : abandon, au suivant
      if (joueurDuTour() != 0 && !c_->reseau->connecte(joueurDuTour())) {
        terminerTour(true);
        break;
      }
      const Commande commande = lireCommande();
      const int pointsAvant = tour_.points();
      tour_.actualiser(dt, commande);
      // Traces de pneus (dans les tuiles) et poussière selon le sol sous la voiture
      const Voiture& v = tour_.voiture();
      // Trafic : arrêté jusqu'à la première accélération (le même pour tous les joueurs)
      if (tour_.etat() == Etat::COURSE) {
        const uint32_t t0 = micros();
        trafic_.actualiser(dt, v);
        const uint32_t us = micros() - t0;
        usTrafic_ += us;
        if (us > usTraficMax_) usTraficMax_ = us;
        if (tuiles_.nuit()) actualiserPolice(dt);
      }
      traces_.avancer(v, commande, tour_.sol(), tuiles_);
      poussiere_.emettre(v, tour_.sol(), derape(v, commande, tour_.sol()), dt);
      if (tour_.evenements() & (EVT_PIECE | EVT_TRIPLE | EVT_CHRONO)) noyau::sons::jouer(*c_->audio, sonPiece_);
      if (tour_.evenements() & EVT_COLLISION) {
        camera_.secouer();
        if (sonCollision_.donnees) c_->audio->jouer(sonCollision_, VOIX_EFFET, 1.0f);
      }
      // Moteur : régime selon la vitesse, plus fort et plus aigu en accélérant (Pixel Road 192)
      {
        const float gaz = commande.gaz > 0 ? commande.gaz : 0;
        const float regime = fminf(1.0f, sqrtf(v.vx * v.vx + v.vy * v.vy) / REGIME_PX_S);
        c_->audio->regler(VOIX_MOTEUR, fminf(0.78f, 0.34f + 0.27f * regime + 0.12f * gaz),
                          0.69f + 0.95f * regime + 0.08f * gaz);
      }
      // Bonus affichés au-dessus de la voiture : temps et points gagnés, temps perdu au choc
      const uint8_t evt = tour_.evenements();
      if (evt & EVT_PIECE) {
        char texte[12];
        const bool chrono = evt & EVT_CHRONO;
        snprintf(texte, sizeof(texte), "+%ds +%d", (int)(chrono ? BONUS_CHRONO_S : BONUS_PIECE_S),
                 tour_.points() - pointsAvant);
        annonces_.ajouter(v.x, v.y - 10, texte, chrono ? CYAN : (evt & EVT_TRIPLE) ? VIOLET : JAUNE);
      }
      if (evt & EVT_COLLISION) {
        char texte[12];
        snprintf(texte, sizeof(texte), "-%ds", (int)PENALITE_S);
        annonces_.ajouter(v.x, v.y - 10, texte, ROUGE);
      }
      if (evt & EVT_POLICE) {
        char texte[16];
        snprintf(texte, sizeof(texte), "POLICE -%ds", (int)PENALITE_POLICE_S);
        annonces_.ajouter(v.x, v.y - 10, texte, CYAN);
        camera_.secouer();
        if (sonCollision_.donnees) c_->audio->jouer(sonCollision_, VOIX_EFFET, 1.0f);
        snprintf(texte, sizeof(texte), "J%u", joueurDuTour());
        char message[64];
        snprintf(message, sizeof(message), "%s : arrêté par la police (-%d s)", texte, (int)PENALITE_POLICE_S);
        c_->reseau->texteTous(message);
        Serial.printf("[pixelroad] capture par la police : %.1f s restantes\n", tour_.temps());
      }
      chercherPiece();
      if (tour_.etat() == Etat::FINI) {
        terminerTour(false);
      } else if (tour_.etat() == Etat::COURSE) {
        const uint32_t ecoule = (uint32_t)(DUREE_TOUR_S - tour_.temps());
        if (ecoule != secondesAnnoncees_) {  // chrono et points sur les téléphones
          secondesAnnoncees_ = ecoule;
          char texte[48];
          snprintf(texte, sizeof(texte), "J%u : %d s, %d points", joueurDuTour(), (int)ceilf(tour_.temps()),
                   tour_.points());
          c_->reseau->texteTous(texte);
        }
      }
      break;
    }
    case Phase::FinTour:
      if ((int32_t)(maintenant - finPhase_) >= 0) {
        if (++indiceTour_ < nbParticipants_) commencerTour();
        else annoncerClassement();
      }
      break;
    default:
      break;
  }
  camera_.suivre(tour_.voiture(), dt);
  annonces_.actualiser(dt);  // avance selon la vitesse, secousse après un choc
  poussiere_.actualiser(dt);  // aussi après la course : les dernières particules retombent
  preparerTuiles();
  journal();
}

// Tuiles visibles finies tout de suite (urgence), puis préparation en avance dans le temps donné
void JeuPixelRoad::preparerTuiles() {
  const Voiture& v = tour_.voiture();
  // Fenêtre et tuiles visibles autour de la caméra (en avance sur la voiture)
  const int32_t cx = (int32_t)floorf(camera_.x()), cy = (int32_t)floorf(camera_.y());
  tuiles_.fenetre(caseDe(cx), caseDe(cy));
  const int32_t ox = cx - L / 2, oy = cy - H / 2;
  const uint32_t t0 = micros();
  for (int32_t j = caseDe(oy); j <= caseDe(oy + H - 1); j++)
    for (int32_t i = caseDe(ox); i <= caseDe(ox + L - 1); i++) {
      if (tuiles_.pixels(i, j)) continue;
      tuiles_.exiger(i, j);
      nbUrgences_++;
    }
  const uint32_t t1 = micros();
  usUrgence_ += t1 - t0;
  const float vx = camera_.x() + v.vx * AVANCE_S, vy = camera_.y() + v.vy * AVANCE_S;
  while (micros() - t1 < BUDGET_TUILES_US && tuiles_.avancer(vx, vy)) {
  }
  const uint32_t us = micros() - t0;
  usTuiles_ += us;
  if (us > usTuilesMax_) usTuilesMax_ = us;
}

void JeuPixelRoad::dessiner() {
  if (!image_) return;
  const int32_t ox = (int32_t)floorf(camera_.x()) - L / 2, oy = (int32_t)floorf(camera_.y()) - H / 2;
  const uint32_t t0 = micros();
  assembler(ox, oy);
  dessinerPieces(ox, oy);
  dessinerPoussiere(ox, oy);
  if (tuiles_.nuit()) dessinerPhares(ox, oy);
  dessinerTrafic(ox, oy);
  dessinerPolice(ox, oy);
  {
    const Voiture& v = tour_.voiture();
    const uint8_t j = phase_ == Phase::Course || phase_ == Phase::FinTour ? joueurDuTour() : 0;
    dessinerVoiture(ox, oy, v.x, v.y, v.angle, 1, rgbJoueur(j));
  }
  dessinerAnnonces(ox, oy);
  if (phase_ == Phase::Course) dessinerFleche(ox, oy);
  switch (phase_) {
    case Phase::Choix: dessinerChoix(); break;
    case Phase::Classement: dessinerClassement(); break;
    default: dessinerCourse(); break;
  }
  const uint32_t t1 = micros();
  c_->ecran->envoyerImage(image_);
  usEnvoi_ += micros() - t1;
  usAssemblage_ += t1 - t0;
  nbImages_++;
}

// Copie des tuiles visibles dans l'image (ligne par ligne, par morceaux de tuile)
void JeuPixelRoad::assembler(int32_t ox, int32_t oy) {
  // Eau animée : nuances des 4 repères pour cette image ; les tuiles sans eau sont copiées d'un bloc
  uint16_t eau[4];
  couleursEau(temps_, eau);
  if (tuiles_.nuit())
    for (uint16_t& c : eau) c = enNuit(c);
  for (int16_t y = 0; y < H; y++) {
    const int32_t wy = oy + y, tj = caseDe(wy), ly = wy - tj * CASE;
    uint16_t* ligne = image_ + y * L;
    int16_t x = 0;
    while (x < L) {
      const int32_t wx = ox + x, ti = caseDe(wx), lx = wx - ti * CASE;
      int16_t n = (int16_t)(CASE - lx);
      if (n > L - x) n = L - x;
      bool avecEau = false;
      const uint16_t* tuile = tuiles_.pixels(ti, tj, &avecEau);
      if (!tuile) memset(ligne + x, 0, n * sizeof(uint16_t));
      else if (avecEau) copierAvecEau(ligne + x, tuile + ly * CASE + lx, n, eau);
      else memcpy(ligne + x, tuile + ly * CASE + lx, n * sizeof(uint16_t));
      x += n;
    }
  }
}

// Pièces pas encore ramassées : disques qui tournent sur eux-mêmes (ellipse qui s'aplatit)
void JeuPixelRoad::dessinerPieces(int32_t ox, int32_t oy) {
  static const uint16_t COULEURS[3][3] = {  // contour, pièce, reflet
      {rgb565(140, 90, 0), rgb565(255, 200, 40), rgb565(255, 250, 190)},   // normale
      {rgb565(110, 30, 140), rgb565(230, 100, 255), rgb565(255, 220, 255)},  // triple
      {rgb565(0, 90, 130), rgb565(60, 220, 255), rgb565(230, 255, 255)},  // chrono +10 s
  };
  Piece p[2];
  piecesVisibles_ = 0;
  for (int32_t j = caseDe(oy) - 1; j <= caseDe(oy + H - 1); j++)
    for (int32_t i = caseDe(ox) - 1; i <= caseDe(ox + L - 1); i++) {
      const int n = monde_.pieces(i, j, p);
      for (int k = 0; k < n; k++) {
        if (tour_.prise(p[k].cle)) continue;
        const float r = p[k].type == TypePiece::NORMALE ? 2.6f : 3.4f;
        const float cx = p[k].x - ox, cy = p[k].y - oy;
        if (cx < -r || cy < -r || cx > L + r || cy > H + r) continue;
        if (cx >= 0 && cy >= 0 && cx < L && cy < H) piecesVisibles_++;
        float rx = r * fabsf(cosf(temps_ * 3 + (p[k].cle & 63) * 0.1f));
        if (rx < 0.7f) rx = 0.7f;
        const uint16_t* c = COULEURS[(int)p[k].type];
        for (int py = (int)floorf(cy - r - 1); py <= (int)ceilf(cy + r + 1); py++)
          for (int px = (int)floorf(cx - rx - 1); px <= (int)ceilf(cx + rx + 1); px++) {
            if (px < 0 || py < 0 || px >= L || py >= H) continue;
            const float dx = (px + 0.5f - cx) / (rx + 0.8f), dy = (py + 0.5f - cy) / (r + 0.8f);
            const float d = dx * dx + dy * dy;
            if (d > 1) continue;
            const float ex = (px + 0.5f - cx) / rx, ey = (py + 0.5f - cy) / r;
            const float e = ex * ex + ey * ey;
            uint16_t couleur = c[0];
            if (e <= 1) couleur = (ex < -0.1f && ey < -0.1f && e > 0.15f) ? c[2] : c[1];
            image_[py * L + px] = couleur;
          }
      }
    }
}

// Voiture vue de dessus (10 x 5 px tournée), à la couleur du joueur du tour : capot, pare-brise,
// toit, lunette, phares
// Pièce la plus proche : une rangée de cases par image, flèche mise à jour à chaque passage complet
void JeuPixelRoad::chercherPiece() {
  const uint32_t t0 = micros();
  if (recherche_.avancer(tour_, monde_, RAYON_RECHERCHE)) {
    cibleValide_ = recherche_.trouvee();
    if (cibleValide_) cible_ = recherche_.piece();
  }
  const uint32_t us = micros() - t0;
  if (us > usRechercheMax_) usRechercheMax_ = us;
}

// Textes des bonus : centrés sur leur point, contour sombre
void JeuPixelRoad::dessinerAnnonces(int32_t ox, int32_t oy) {
  toile_.setTextSize(1);
  for (int k = 0; k < annonces_.nombre(); k++) {
    const Annonce& a = annonces_.annonce(k);
    const int16_t x = (int16_t)lroundf(a.x - ox) - toile_.largeurTexte(a.texte) / 2;
    const int16_t y = (int16_t)lroundf(a.y - oy) - 4;
    toile_.texteContour(x, y, a.texte, a.couleur, NOIR);
  }
}

// Flèche au bord de l'écran vers la pièce la plus proche, à sa couleur, quand aucune n'est visible
void JeuPixelRoad::dessinerFleche(int32_t ox, int32_t oy) {
  if (!cibleValide_ || piecesVisibles_ > 0 || tour_.prise(cible_.cle)) return;
  const float cx = L / 2.0f, cy = H / 2.0f;
  float dx = cible_.x - ox - cx, dy = cible_.y - oy - cy;
  const float n = sqrtf(dx * dx + dy * dy);
  if (n < 1) return;
  dx /= n;
  dy /= n;
  constexpr float MARGE = 7;  // px du bord
  const float tx = fabsf(dx) > 0.001f ? (cx - MARGE) / fabsf(dx) : 1e6f;
  const float ty = fabsf(dy) > 0.001f ? (cy - MARGE) / fabsf(dy) : 1e6f;
  const float t = tx < ty ? tx : ty;
  const float px = cx + dx * t, py = cy + dy * t;
  const float nx = -dy, ny = dx;  // perpendiculaire
  auto triangle = [&](float pointe, float arriere, float demi, uint16_t couleur) {
    toile_.fillTriangle((int16_t)lroundf(px + dx * pointe), (int16_t)lroundf(py + dy * pointe),
                        (int16_t)lroundf(px - dx * arriere + nx * demi), (int16_t)lroundf(py - dy * arriere + ny * demi),
                        (int16_t)lroundf(px - dx * arriere - nx * demi), (int16_t)lroundf(py - dy * arriere - ny * demi),
                        couleur);
  };
  static const uint16_t COULEURS[3] = {JAUNE, VIOLET, CYAN};
  triangle(5.5f, 4.5f, 5, NOIR);  // contour
  triangle(4, 3, 3.5f, COULEURS[(int)cible_.type]);
}

// Particules de poussière (sous la voiture) : 2 x 2 px quand elles sont jeunes, puis 1 px
void JeuPixelRoad::dessinerPoussiere(int32_t ox, int32_t oy) {
  for (int k = 0; k < poussiere_.nombre(); k++) {
    const Particule& p = poussiere_.particule(k);
    const int px = (int)floorf(p.x) - ox, py = (int)floorf(p.y) - oy;
    const int taille = p.age < p.duree * 0.4f ? 2 : 1;
    for (int a = 0; a < taille; a++)
      for (int b = 0; b < taille; b++)
        if (px + b >= 0 && py + a >= 0 && px + b < L && py + a < H) image_[(py + a) * L + px + b] = p.couleur;
  }
}

// Police (la nuit) : patrouilles, capture (-5 s : Tour::capturer()), sirène selon la distance
void JeuPixelRoad::actualiserPolice(float dt) {
  const Voiture& v = tour_.voiture();
  const uint32_t t0 = micros();
  police_.actualiser(dt, v, tour_.ecoule());
  if (police_.capture(v)) tour_.capturer();
  const uint32_t us = micros() - t0;
  usPolice_ += us;
  if (us > usPoliceMax_) usPoliceMax_ = us;
  if (!sonSirene_.donnees) return;
  if (police_.nombre() == 0) {
    if (sirene_) c_->audio->arreterVoix(VOIX_SIRENE);
    sirene_ = false;
    return;
  }
  const float d = police_.plusProche(v.x, v.y);
  const float proche = fmaxf(0, fminf(1, (SIRENE_LOIN - d) / (SIRENE_LOIN - SIRENE_PRES)));
  const float volume = SIRENE_MIN + (SIRENE_MAX - SIRENE_MIN) * proche * proche;
  if (!sirene_) sirene_ = c_->audio->jouer(sonSirene_, VOIX_SIRENE, volume, true);
  else c_->audio->regler(VOIX_SIRENE, volume, 1.0f);
}

// Patrouilles : halo rouge ou bleu au sol (la nuit), voiture bleu nuit à toit blanc, gyrophare de
// 2 pixels sur le toit qui alterne rouge et bleu 4 fois par seconde
void JeuPixelRoad::dessinerPolice(int32_t ox, int32_t oy) {
  const bool rougeAGauche = (int)(temps_ * 8) & 1;
  for (int k = 0; k < MAX_POLICE; k++) {
    const Patrouille& p = police_.patrouille(k);
    if (!p.active || p.x < ox - 10 || p.y < oy - 10 || p.x > ox + L + 10 || p.y > oy + H + 10) continue;
    const float cx = p.x - ox, cy = p.y - oy;
    if (tuiles_.nuit()) {
      // Halo : la couleur allumée ajoutée au sol, plus forte près de la voiture (en entiers)
      constexpr int R = 5;
      const int px = (int)floorf(cx), py = (int)floorf(cy);
      for (int y = py - R; y <= py + R; y++)
        for (int x = px - R; x <= px + R; x++) {
          if (x < 0 || y < 0 || x >= L || y >= H) continue;
          const int d2 = (x - px) * (x - px) + (y - py) * (y - py);
          if (d2 >= R * R) continue;
          const uint32_t f = (uint32_t)(16 * (R * R - d2) / (R * R));  // jusqu'à +16 (sur 31)
          uint16_t& c = image_[y * L + x];
          uint32_t r = (c >> 11) & 31, b = c & 31;
          if (rougeAGauche) r = r + f > 31 ? 31 : r + f;
          else b = b + f > 31 ? 31 : b + f;
          c = (uint16_t)((r << 11) | (c & 0x07E0) | b);
        }
    }
    dessinerVoiture(ox, oy, p.x, p.y, p.angle, 1, COULEUR_POLICE, TOIT_POLICE);
    // Gyrophare : au milieu du toit, un feu de 2 pixels (dans la longueur) de chaque côté, rouge à
    // gauche et bleu à droite ; le feu allumé très vif, l'autre sombre (il clignote)
    const float fx = sinf(p.angle), fy = -cosf(p.angle), rx = cosf(p.angle), ry = sinf(p.angle);
    const uint16_t rougeVif = rgb565(255, 90, 80), rougeEteint = rgb565(120, 0, 0);
    const uint16_t bleuVif = rgb565(110, 170, 255), bleuEteint = rgb565(0, 20, 120);
    for (int cote = -1; cote <= 1; cote += 2)
      for (float u : {-1.0f, 0.0f}) {
        const int x = (int)floorf(cx + cote * rx + u * fx), y = (int)floorf(cy + cote * ry + u * fy);
        if (x < 0 || y < 0 || x >= L || y >= H) continue;
        const bool rouge = cote < 0;
        const bool allume = rouge == rougeAGauche;
        image_[y * L + x] = rouge ? (allume ? rougeVif : rougeEteint) : (allume ? bleuVif : bleuEteint);
      }
  }
}

// Voitures du trafic : même dessin que celle du joueur, en 10 x 5 (collision 9 x 4), à leurs couleurs
void JeuPixelRoad::dessinerTrafic(int32_t ox, int32_t oy) {
  for (int k = 0; k < MAX_TRAFIC; k++) {
    const VoitureTrafic& t = trafic_.voiture(k);
    if (!t.active || t.x < ox - 8 || t.y < oy - 8 || t.x > ox + L + 8 || t.y > oy + H + 8) continue;
    dessinerVoiture(ox, oy, t.x, t.y, t.angle, 5.0f / 6, COULEURS_TRAFIC[t.couleur]);
  }
}

// Nuit : cônes de lumière devant chaque voiture, sur le sol (avant de dessiner les voitures)
void JeuPixelRoad::dessinerPhares(int32_t ox, int32_t oy) {
  for (int k = 0; k < MAX_TRAFIC; k++) {
    const VoitureTrafic& t = trafic_.voiture(k);
    if (!t.active || t.x < ox - 30 || t.y < oy - 30 || t.x > ox + L + 30 || t.y > oy + H + 30) continue;
    eclairerPhares(image_, L, H, t.x - ox + sinf(t.angle) * 4.5f, t.y - oy - cosf(t.angle) * 4.5f, t.angle,
                   PORTEE_PHARES_TRAFIC);
  }
  for (int k = 0; k < MAX_POLICE; k++) {
    const Patrouille& p = police_.patrouille(k);
    if (!p.active || p.x < ox - 36 || p.y < oy - 36 || p.x > ox + L + 36 || p.y > oy + H + 36) continue;
    eclairerPhares(image_, L, H, p.x - ox + sinf(p.angle) * 5.5f, p.y - oy - cosf(p.angle) * 5.5f, p.angle,
                   PORTEE_PHARES_POLICE);
  }
  const Voiture& v = tour_.voiture();
  eclairerPhares(image_, L, H, v.x - ox + sinf(v.angle) * 5.5f, v.y - oy - cosf(v.angle) * 5.5f, v.angle,
                 PORTEE_PHARES);
}

void JeuPixelRoad::dessinerVoiture(int32_t ox, int32_t oy, float x, float y, float angle, float e,
                                   const uint8_t* couleur, const uint8_t* toitCouleur) {
  // Dessinée plus grande que sa boîte de collision (joueur : 12 x 6 px au lieu de 10 x 5) pour être bien
  // visible, avec un contour sombre, des vitres claires et une ombre portée vers le bas à droite ;
  // e : échelle des longueurs (1 = voiture du joueur)
  constexpr float CONTOUR = 0.8f, OMBRE = 1.5f;
  const float DEMI_L = 6 * e, DEMI_LARG = 3 * e;
  const float cx = x - ox, cy = y - oy;
  const float fx = sinf(angle), fy = -cosf(angle);  // vers l'avant
  const float rx = cosf(angle), ry = sinf(angle);   // vers la droite
  // La nuit : carrosserie et vitres plus sombres, phares et feux bien visibles
  const bool nuit = tuiles_.nuit();
  const float f = nuit ? 0.6f : 1;
  const uint16_t carrosserie = teinte(couleur, 0.9f * f), cote = teinte(couleur, 0.55f * f),
                 toit = toitCouleur ? teinte(toitCouleur, 0.9f * f) : teinte(couleur, f, 0.3f * f);
  const uint16_t vitre = nuit ? rgb565(60, 84, 110) : rgb565(150, 210, 255),
                 reflet = nuit ? rgb565(90, 110, 130) : rgb565(220, 240, 255),
                 lunette = nuit ? rgb565(44, 68, 90) : rgb565(110, 170, 225), phare = rgb565(255, 250, 200),
                 feu = nuit ? rgb565(255, 40, 40) : rgb565(200, 20, 20), contour = rgb565(20, 20, 28);
  const int x0 = (int)floorf(cx - DEMI_L - CONTOUR), x1 = (int)ceilf(cx + DEMI_L + CONTOUR + OMBRE);
  const int y0 = (int)floorf(cy - DEMI_L - CONTOUR), y1 = (int)ceilf(cy + DEMI_L + CONTOUR + OMBRE);
  // Ombre : le sol assombri sous la voiture décalée
  for (int py = y0; py <= y1; py++)
    for (int px = x0; px <= x1; px++) {
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      const float dx = px + 0.5f - cx - OMBRE, dy = py + 0.5f - cy - OMBRE;
      const float u = dx * fx + dy * fy, s = dx * rx + dy * ry;
      if (fabsf(u) > DEMI_L + 0.3f || fabsf(s) > DEMI_LARG + 0.3f) continue;
      const uint16_t c = image_[py * L + px];  // r, g, b x 0,45
      image_[py * L + px] = (uint16_t)(((((c >> 11) & 31) * 29 / 64) << 11) | ((((c >> 5) & 63) * 29 / 64) << 5) |
                                       ((c & 31) * 29 / 64));
    }
  for (int py = y0; py <= y1; py++)
    for (int px = x0; px <= x1; px++) {
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
      const float u = dx * fx + dy * fy, s = dx * rx + dy * ry;  // u : avant/arrière, s : côté (> 0 à droite)
      if (fabsf(u) > DEMI_L + CONTOUR || fabsf(s) > DEMI_LARG + CONTOUR) continue;
      uint16_t c;
      if (fabsf(u) > DEMI_L || fabsf(s) > DEMI_LARG) c = contour;
      else if (u > 5.0f * e) c = fabsf(s) > 1.4f * e ? phare : carrosserie;
      else if (u < -5.0f * e) c = fabsf(s) > 1.4f * e ? feu : cote;
      else if (u > 1.0f * e && u < 2.8f * e) c = fabsf(s) > 2.2f * e ? cote : (s < -0.5f * e ? reflet : vitre);  // pare-brise
      else if (u < -2.6f * e && u > -4.2f * e) c = fabsf(s) > 2.2f * e ? cote : lunette;  // lunette arrière
      else if (u >= -2.6f * e && u <= 1.0f * e) c = fabsf(s) > 2.0f * e ? cote : toit;
      else c = fabsf(s) > 2.2f * e ? cote : carrosserie;
      image_[py * L + px] = c;
    }
}

// Cadre sombre sur presque toute la largeur (texte lisible au-dessus de la carte)
void JeuPixelRoad::cadre(int16_t y, int16_t hauteur) {
  toile_.fillRect(6, y, L - 12, hauteur, FOND_CADRE);
  toile_.drawRect(6, y, L - 12, hauteur, GRIS);
}

void JeuPixelRoad::texteCentre(int16_t y, const char* texte, uint16_t couleur) {
  toile_.texteContour((L - toile_.largeurTexte(texte)) / 2, y, texte, couleur, NOIR);
}

void JeuPixelRoad::dessinerChoix() {
  cadre(24, 82);
  toile_.setTextSize(2);
  texteCentre(31, "PIXEL", JAUNE);
  texteCentre(49, "ROAD", JAUNE);
  toile_.setTextSize(1);
  texteCentre(69, parInclinaison_ ? "< Inclinaison >" : "< Fleches >", BLANC);
  texteCentre(81, nuit_ ? "De : nuit" : "De : jour", nuit_ ? CYAN : JAUNE);
  texteCentre(93, "Valider : jouer", GRIS);
}

void JeuPixelRoad::dessinerClassement() {
  int ordre[MAX_JOUEURS];
  trierClassement(ordre);
  toile_.setTextSize(1);
  const int16_t hauteur = 30 + 12 * nbParticipants_;
  const int16_t y0 = (H - hauteur) / 2;
  cadre(y0, hauteur);
  texteCentre(y0 + 5, "CLASSEMENT", JAUNE);
  char texte[24];
  for (int r = 0; r < nbParticipants_; r++) {
    const int k = ordre[r];
    if (abandons_[k]) snprintf(texte, sizeof(texte), "%d. J%u  abandon", r + 1, participants_[k]);
    else snprintf(texte, sizeof(texte), "%d. J%u  %d pts", r + 1, participants_[k], points_[k]);
    texteCentre(y0 + 18 + 12 * r, texte, couleurJoueur(participants_[k]));
  }
  texteCentre(y0 + hauteur - 11, "Valider : rejouer", GRIS);
}

void JeuPixelRoad::dessinerCourse() {
  char texte[24];
  toile_.setTextSize(1);
  // Chrono en haut à gauche (rouge sous 10 s)
  const float t = tour_.temps();
  if (t >= 10) snprintf(texte, sizeof(texte), "%d", (int)ceilf(t));
  else snprintf(texte, sizeof(texte), "%.1f", t);
  toile_.texteContour(2, 2, texte, t < 10 ? ROUGE : BLANC, NOIR);
  if (temps_ < finDepannage_) toile_.texteContour(2, 12, "Depannage", ORANGE, NOIR);
  // Points en haut à droite, combo dessous
  snprintf(texte, sizeof(texte), "%d", tour_.points());
  toile_.texteContour(L - 2 - toile_.largeurTexte(texte), 2, texte, JAUNE, NOIR);
  if (tour_.multiplicateur() > 1) {
    snprintf(texte, sizeof(texte), "x%d", tour_.multiplicateur());
    toile_.texteContour(L - 2 - toile_.largeurTexte(texte), 12, texte, ORANGE, NOIR);
  }
  // Joueur du tour en bas à gauche, à sa couleur
  const uint8_t j = joueurDuTour();
  if (j) {
    snprintf(texte, sizeof(texte), "J%u", j);
    toile_.texteContour(2, H - 10, texte, couleurJoueur(j), NOIR);
  }
  if (phase_ == Phase::FinTour) {
    toile_.setTextSize(2);
    texteCentre(40, "FIN", BLANC);
    toile_.setTextSize(1);
    if (abandons_[indiceTour_]) snprintf(texte, sizeof(texte), "abandon");
    else snprintf(texte, sizeof(texte), "%d points", points_[indiceTour_]);
    texteCentre(62, texte, couleurJoueur(j));
  } else if (tour_.etat() == Etat::ATTENTE) {
    if (j) {
      snprintf(texte, sizeof(texte), "J%u : a toi !", j);
      texteCentre(88, texte, couleurJoueur(j));
    }
    texteCentre(100, "Accelerez !", BLANC);
  }
}

void JeuPixelRoad::journal() {
  const uint32_t maintenant = millis();
  if (maintenant - debutMesure_ < PERIODE_JOURNAL_MS || nbImages_ == 0) return;
  const uint32_t finies = tuiles_.nbFinies() - finiesAvant_;
  const Voiture& v = tour_.voiture();
  Serial.printf(
      "[pixelroad] tuiles : %lu faites, %.1f ms chacune, %.1f ms/image (max %.1f) dont urgences %lu (%.1f ms) | "
      "assemblage %.2f ms, envoi %.1f ms, fleche %.2f ms max | trafic %d voitures, %.2f ms/image (max %.1f) | "
      "police %d, %.2f ms/image (max %.1f) | "
      "x %.0f y %.0f, %.0f px/s, %s\n",
      (unsigned long)finies, finies ? usTuiles_ / 1000.0f / finies : 0.0f, usTuiles_ / 1000.0f / nbImages_,
      usTuilesMax_ / 1000.0f,
      (unsigned long)nbUrgences_, usUrgence_ / 1000.0f, usAssemblage_ / 1000.0f / nbImages_,
      usEnvoi_ / 1000.0f / nbImages_, usRechercheMax_ / 1000.0f, trafic_.nombre(), usTrafic_ / 1000.0f / nbImages_,
      usTraficMax_ / 1000.0f, police_.nombre(), usPolice_ / 1000.0f / nbImages_, usPoliceMax_ / 1000.0f, v.x, v.y, sqrtf(v.vx * v.vx + v.vy * v.vy), NOMS_SOL[(int)tour_.sol()]);
  debutMesure_ = maintenant;
  finiesAvant_ = tuiles_.nbFinies();
  nbImages_ = usTuiles_ = usUrgence_ = nbUrgences_ = usAssemblage_ = usEnvoi_ = usRechercheMax_ = usTuilesMax_ = usTrafic_ =
      usTraficMax_ = usPolice_ = usPoliceMax_ = 0;
}
