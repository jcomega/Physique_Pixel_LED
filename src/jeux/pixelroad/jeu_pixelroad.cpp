#include "jeu_pixelroad.h"

#include <math.h>
#include <string.h>

using namespace pixelroad;

namespace {
// Étape 1c-1 : false = flèches des téléphones, true = inclinaison de la table
constexpr bool COMMANDE_INCLINAISON = false;
// Inclinaison : angle (degrés) pour volant ou gaz à fond, zone morte autour de la position à plat
constexpr float ANGLE_MAX = 15.0f, ZONE_MORTE = 2.0f;
// Préparation des tuiles en avance : temps donné à chaque image, point visé devant la voiture
constexpr uint32_t BUDGET_TUILES_US = 4000;
constexpr float AVANCE_S = 0.8f;
constexpr uint32_t PERIODE_JOURNAL_MS = 2000;

constexpr int16_t L = noyau::Ecran::LARGEUR, H = noyau::Ecran::HAUTEUR;
constexpr uint16_t NOIR = 0, BLANC = rgb565(255, 255, 255), JAUNE = rgb565(255, 210, 40),
                   ROUGE = rgb565(255, 60, 60), ORANGE = rgb565(255, 150, 40);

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
  Serial.printf("[pixelroad] memoire : image %u Ko, tuiles %u Ko\n", (unsigned)(L * H * 2 / 1024),
                (unsigned)(Tuiles::tailleMemoire() / 1024));
  nouveauMonde();
  c_->reseau->texteTous(COMMANDE_INCLINAISON
                            ? "Pixel Road : penchez la table pour conduire ; Valider = depannage (-2 s)"
                            : "Pixel Road : fleches gardees enfoncees (haut = accelerer) ; Valider = depannage (-2 s)");
  debutMesure_ = millis();
}

void JeuPixelRoad::nouveauMonde() {
  const uint32_t graine = esp_random();
  monde_.initialiser(graine);
  tour_.commencer(monde_);
  tuiles_.vider();
  // Mesure : les 3 x 3 tuiles autour du départ, d'un coup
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

void JeuPixelRoad::evenement(const noyau::Evenement& e) {
  const bool valider = e.type == noyau::TypeEvenement::Valider || e.type == noyau::TypeEvenement::Bouton;
  if (!valider) return;
  if (tour_.etat() == Etat::FINI) {
    nouveauMonde();
  } else if (tour_.depanner()) {  // pendant la course : retour sur la route la plus proche
    finDepannage_ = temps_ + 1.5f;
    const Voiture& v = tour_.voiture();
    Serial.printf("[pixelroad] depannage : x %.0f y %.0f, %.1f s restantes\n", v.x, v.y, tour_.temps());
  }
}

Commande JeuPixelRoad::lireCommande() const {
  Commande c;
  if (COMMANDE_INCLINAISON) {
    // Avant (bord haut plus bas : tangage < 0) = accélérer ; droite plus basse = tourner à droite
    const noyau::Inclinaison incl = c_->entrees->inclinaison();
    if (!incl.valide) return c;
    const float s = c_->reglages->sensibilite();
    c.volant = zoneMorte(incl.roulis * s);
    c.gaz = zoneMorte(-incl.tangage * s);
  } else {
    uint8_t m = 0;  // flèches de tous les téléphones (étape 1c-1 : un seul conducteur)
    for (uint8_t j = 1; j <= noyau::Entrees::MAX_JOUEURS; j++) m |= c_->entrees->maintenus(j);
    c.gaz = (m & noyau::Entrees::MAINTENU_HAUT) ? 1.0f : (m & noyau::Entrees::MAINTENU_BAS) ? -1.0f : 0.0f;
    c.volant = ((m & noyau::Entrees::MAINTENU_DROITE) ? 1.0f : 0.0f) - ((m & noyau::Entrees::MAINTENU_GAUCHE) ? 1.0f : 0.0f);
  }
  return c;
}

void JeuPixelRoad::actualiser(uint32_t dtMs) {
  if (!image_) return;
  const float dt = dtMs / 1000.0f;
  temps_ += dt;
  const Etat avant = tour_.etat();
  tour_.actualiser(dt, lireCommande());
  if (avant != Etat::FINI && tour_.etat() == Etat::FINI)
    Serial.printf("[pixelroad] fin du tour : %d points, %d pieces, meilleur combo %d, %.0f px\n", tour_.points(),
                  tour_.pieces(), tour_.meilleurCombo(), tour_.distance());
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
  dessinerTextes();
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

// Voiture vue de dessus (10 x 5 px tournée) : capot, pare-brise, toit, lunette, phares
void JeuPixelRoad::dessinerVoiture(int32_t ox, int32_t oy) {
  const Voiture& v = tour_.voiture();
  const float cx = v.x - ox, cy = v.y - oy;
  const float fx = sinf(v.angle), fy = -cosf(v.angle);  // vers l'avant
  const float rx = cosf(v.angle), ry = sinf(v.angle);   // vers la droite
  const uint16_t carrosserie = rgb565(230, 40, 40), cote = rgb565(150, 20, 24), toit = rgb565(250, 90, 80);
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

void JeuPixelRoad::dessinerTextes() {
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
  if (tour_.etat() == Etat::ATTENTE) {
    const char* message = "Accelerez !";
    toile_.texteContour((L - toile_.largeurTexte(message)) / 2, 100, message, BLANC, NOIR);
  } else if (tour_.etat() == Etat::FINI) {
    toile_.setTextSize(2);
    toile_.texteContour((L - toile_.largeurTexte("FIN")) / 2, 40, "FIN", BLANC, NOIR);
    toile_.setTextSize(1);
    snprintf(texte, sizeof(texte), "%d pieces", tour_.pieces());
    toile_.texteContour((L - toile_.largeurTexte(texte)) / 2, 62, texte, JAUNE, NOIR);
    toile_.texteContour((L - toile_.largeurTexte("Valider : rejouer")) / 2, 100, "Valider : rejouer", BLANC, NOIR);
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
