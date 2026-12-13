#include "jeu_pixelroad.h"

#include <math.h>
#include <string.h>

#include "sons.h"

using namespace pixelroad;

namespace {
const char* const SON_PIECE = "/sons/coin01.wav";
// Inclinaison : angle (degrés) pour les gaz à fond, zone morte autour de la position à plat
constexpr float ANGLE_MAX = 15.0f, ZONE_MORTE = 2.0f;
// Conduite absolue : écart (radians) entre la voiture et la direction voulue pour braquer à fond
constexpr float ECART_BRAQUAGE = 0.5f;
constexpr float PI_F = 3.14159265f;
// Préparation des tuiles en avance : temps donné à chaque image, point visé devant la voiture
constexpr uint32_t BUDGET_TUILES_US = 4000;
constexpr float AVANCE_S = 0.8f;
constexpr uint32_t PERIODE_JOURNAL_MS = 2000;
constexpr uint32_t DUREE_FIN_TOUR_MS = 3000;  // score du tour affiché avant le joueur suivant

constexpr int16_t L = noyau::Ecran::LARGEUR, H = noyau::Ecran::HAUTEUR;
constexpr uint16_t NOIR = 0, BLANC = rgb565(255, 255, 255), JAUNE = rgb565(255, 210, 40),
                   ROUGE = rgb565(255, 60, 60), ORANGE = rgb565(255, 150, 40), GRIS = rgb565(150, 150, 150),
                   FOND_CADRE = rgb565(16, 20, 28);

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = sans téléphone (rouge)
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {230, 40, 40}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};

// Couleur du joueur, assombrie (facteur < 1) ou éclaircie (part de blanc)
uint16_t couleurJoueur(uint8_t joueur, float facteur = 1, float blanc = 0) {
  const uint8_t* c = COULEURS[joueur <= noyau::Reseau::MAX_JOUEURS ? joueur : 0];
  auto canal = [&](uint8_t v) { return (uint8_t)((v * facteur) * (1 - blanc) + 255 * blanc); };
  return rgb565(canal(c[0]), canal(c[1]), canal(c[2]));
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
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_PIECE, sonPiece_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::FLECHE, sonFleche_);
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
  tuiles_.vider();
  // Les 3 x 3 tuiles autour du départ, d'un coup (mesure)
  const Voiture& v = tour_.voiture();
  const int32_t ci = caseDe((int32_t)floorf(v.x)), cj = caseDe((int32_t)floorf(v.y));
  tuiles_.fenetre(ci, cj);
  const uint32_t t0 = micros();
  for (int32_t j = cj - 1; j <= cj + 1; j++)
    for (int32_t i = ci - 1; i <= ci + 1; i++) tuiles_.exiger(i, j);
  const uint32_t duree = micros() - t0;
  finiesAvant_ = tuiles_.nbFinies();
  Serial.printf("[pixelroad] monde %lu : 9 tuiles en %.1f ms (%.1f ms par tuile)\n", (unsigned long)graine,
                duree / 1000.0f, duree / 9000.0f);
}

void JeuPixelRoad::annoncerChoix() {
  c_->reseau->texteTous(parInclinaison_
                            ? "Pixel Road : commandes = inclinaison de la table (◀ ▶ changer, Valider = jouer)"
                            : "Pixel Road : commandes = flèches du téléphone (◀ ▶ changer, Valider = jouer)");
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
  finDepannage_ = -1;
  secondesAnnoncees_ = 0;
  const uint8_t j = joueurDuTour();
  char texte[96];
  snprintf(texte, sizeof(texte), "Tour de J%u (%d/%d)", j, indiceTour_ + 1, nbParticipants_);
  c_->reseau->texteTous(texte);
  if (j)
    c_->reseau->texte(j, parInclinaison_ ? "À toi ! Penche la table vers l'avant pour partir. Valider = dépannage (-2 s)"
                                         : "À toi ! Garde ▲ enfoncé pour partir. Valider = dépannage (-2 s)");
}

void JeuPixelRoad::terminerTour(bool abandon) {
  points_[indiceTour_] = abandon ? 0 : tour_.points();
  distances_[indiceTour_] = abandon ? 0 : tour_.distance();
  abandons_[indiceTour_] = abandon;
  phase_ = Phase::FinTour;
  finPhase_ = millis() + DUREE_FIN_TOUR_MS;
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
      } else if (valider) {
        nouvelleManche();
      }
      break;
    case Phase::Course: {
      // Dépannage : Valider du joueur du tour (ou BOOT, ou n'importe qui sans téléphone),
      // ou une tape sur le plateau (secousse), pratique quand on a les mains sur la table
      const bool secousse = e.type == TypeEvenement::Secousse;
      const bool sienne = joueurDuTour() == 0 || e.joueur == joueurDuTour() || e.type == TypeEvenement::Bouton;
      if (((valider && sienne) || secousse) && tour_.depanner()) {
        finDepannage_ = temps_ + 1.5f;
        const Voiture& v = tour_.voiture();
        Serial.printf("[pixelroad] depannage (%s) : x %.0f y %.0f, %.1f s restantes\n",
                      secousse ? "secousse" : "Valider", v.x, v.y, tour_.temps());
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
      tour_.actualiser(dt, lireCommande());
      if (tour_.evenements() & (EVT_PIECE | EVT_TRIPLE | EVT_CHRONO)) noyau::sons::jouer(*c_->audio, sonPiece_);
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
  preparerTuiles();
  journal();
}

// Tuiles visibles finies tout de suite (urgence), puis préparation en avance dans le temps donné
void JeuPixelRoad::preparerTuiles() {
  const Voiture& v = tour_.voiture();
  const int32_t cx = (int32_t)floorf(v.x), cy = (int32_t)floorf(v.y);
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
  const float vx = v.x + v.vx * AVANCE_S, vy = v.y + v.vy * AVANCE_S;
  while (micros() - t1 < BUDGET_TUILES_US && tuiles_.avancer(vx, vy)) {
  }
  usTuiles_ += micros() - t0;
}

void JeuPixelRoad::dessiner() {
  if (!image_) return;
  const Voiture& v = tour_.voiture();
  const int32_t ox = (int32_t)floorf(v.x) - L / 2, oy = (int32_t)floorf(v.y) - H / 2;
  const uint32_t t0 = micros();
  assembler(ox, oy);
  dessinerPieces(ox, oy);
  dessinerVoiture(ox, oy);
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
  for (int16_t y = 0; y < H; y++) {
    const int32_t wy = oy + y, tj = caseDe(wy), ly = wy - tj * CASE;
    uint16_t* ligne = image_ + y * L;
    int16_t x = 0;
    while (x < L) {
      const int32_t wx = ox + x, ti = caseDe(wx), lx = wx - ti * CASE;
      int16_t n = (int16_t)(CASE - lx);
      if (n > L - x) n = L - x;
      const uint16_t* tuile = tuiles_.pixels(ti, tj);
      if (tuile) memcpy(ligne + x, tuile + ly * CASE + lx, n * sizeof(uint16_t));
      else memset(ligne + x, 0, n * sizeof(uint16_t));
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
  for (int32_t j = caseDe(oy) - 1; j <= caseDe(oy + H - 1); j++)
    for (int32_t i = caseDe(ox) - 1; i <= caseDe(ox + L - 1); i++) {
      const int n = monde_.pieces(i, j, p);
      for (int k = 0; k < n; k++) {
        if (tour_.prise(p[k].cle)) continue;
        const float r = p[k].type == TypePiece::NORMALE ? 2.6f : 3.4f;
        const float cx = p[k].x - ox, cy = p[k].y - oy;
        if (cx < -r || cy < -r || cx > L + r || cy > H + r) continue;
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
void JeuPixelRoad::dessinerVoiture(int32_t ox, int32_t oy) {
  const Voiture& v = tour_.voiture();
  const float cx = v.x - ox, cy = v.y - oy;
  const float fx = sinf(v.angle), fy = -cosf(v.angle);  // vers l'avant
  const float rx = cosf(v.angle), ry = sinf(v.angle);   // vers la droite
  const uint8_t j = phase_ == Phase::Course || phase_ == Phase::FinTour ? joueurDuTour() : 0;
  const uint16_t carrosserie = couleurJoueur(j, 0.9f), cote = couleurJoueur(j, 0.55f), toit = couleurJoueur(j, 1, 0.3f);
  const uint16_t vitre = rgb565(40, 50, 75), phare = rgb565(255, 250, 200), feu = rgb565(120, 0, 0);
  for (int py = (int)floorf(cy - 7); py <= (int)ceilf(cy + 7); py++)
    for (int px = (int)floorf(cx - 7); px <= (int)ceilf(cx + 7); px++) {
      if (px < 0 || py < 0 || px >= L || py >= H) continue;
      const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
      const float u = dx * fx + dy * fy, s = dx * rx + dy * ry;  // u : avant/arrière, s : côté
      if (fabsf(u) > DEMI_LONGUEUR || fabsf(s) > DEMI_LARGEUR) continue;
      uint16_t c = carrosserie;
      if (u > 4.2f) c = fabsf(s) > 1.0f ? phare : carrosserie;
      else if (u < -4.2f) c = fabsf(s) > 1.0f ? feu : cote;
      else if (u > 1.2f && u < 2.8f) c = vitre;     // pare-brise
      else if (u < -2.4f && u > -3.8f) c = vitre;   // lunette arrière
      else if (u >= -2.4f && u <= 1.2f) c = fabsf(s) > 1.8f ? cote : toit;
      else if (fabsf(s) > 1.9f) c = cote;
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
  cadre(28, 72);
  toile_.setTextSize(2);
  texteCentre(36, "PIXEL", JAUNE);
  texteCentre(54, "ROAD", JAUNE);
  toile_.setTextSize(1);
  texteCentre(74, parInclinaison_ ? "< Inclinaison >" : "< Fleches >", BLANC);
  texteCentre(88, "Valider : jouer", GRIS);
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
  if (temps_ < finDepannage_) toile_.texteContour(2, 12, "-2 s", ROUGE, NOIR);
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
      "[pixelroad] tuiles : %lu faites, %.1f ms chacune, %.1f ms/image dont urgences %lu (%.1f ms) | "
      "assemblage %.2f ms, envoi %.1f ms | x %.0f y %.0f, %.0f px/s, %s\n",
      (unsigned long)finies, finies ? usTuiles_ / 1000.0f / finies : 0.0f, usTuiles_ / 1000.0f / nbImages_,
      (unsigned long)nbUrgences_, usUrgence_ / 1000.0f, usAssemblage_ / 1000.0f / nbImages_,
      usEnvoi_ / 1000.0f / nbImages_, v.x, v.y, sqrtf(v.vx * v.vx + v.vy * v.vy), NOMS_SOL[(int)tour_.sol()]);
  debutMesure_ = maintenant;
  finiesAvant_ = tuiles_.nbFinies();
  nbImages_ = usTuiles_ = usUrgence_ = nbUrgences_ = usAssemblage_ = usEnvoi_ = 0;
}
