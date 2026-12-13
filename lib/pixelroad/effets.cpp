// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "effets.h"

#include <cmath>
#include <cstring>

namespace pixelroad {

Roues rouesArriere(const Voiture& v) {
  const float fx = sinf(v.angle), fy = -cosf(v.angle);  // vers l'avant
  const float rx = cosf(v.angle), ry = sinf(v.angle);   // vers la droite
  const float cx = v.x - fx * ROUE_ARRIERE, cy = v.y - fy * ROUE_ARRIERE;
  return {cx - rx * ECART_ROUES, cy - ry * ECART_ROUES, cx + rx * ECART_ROUES, cy + ry * ECART_ROUES};
}

bool derape(const Voiture& v, const Commande& c, Sol sol) {
  const float seuil = estRoute(sol) || sol == Sol::BETON ? DERAPAGE_ROUTE : DERAPAGE_TRACE;
  return fabsf(v.vitesseTravers()) > seuil || (c.gaz < -0.3f && v.vitesseAvant() > FREINAGE_TRACE);
}

GenreTrace trace(const Voiture& v, const Commande& c, Sol sol) {
  if (sol == Sol::EAU || sol == Sol::PONT) return GenreTrace::AUCUNE;
  const float vitesse = sqrtf(v.vx * v.vx + v.vy * v.vy);
  if (vitesse < 2) return GenreTrace::AUCUNE;
  const bool glisse = derape(v, c, sol);
  switch (sol) {
    case Sol::NEIGE:
    case Sol::SABLE:
    case Sol::TERRE:
    case Sol::CHEMIN:
    case Sol::CHAMP:  // sols meubles : toujours, plus marqué en dérapant
      return glisse ? GenreTrace::GOMME : GenreTrace::LEGERE;
    default:
      if (!glisse) return GenreTrace::AUCUNE;
      return estRoute(sol) || sol == Sol::BETON ? GenreTrace::GOMME : GenreTrace::LEGERE;
  }
}

void Traces::avancer(const Voiture& v, const Commande& c, Sol sol, Tuiles& tuiles) {
  const Roues r = rouesArriere(v);
  const GenreTrace g = trace(v, c, sol);
  if (g != GenreTrace::AUCUNE && valide_) {
    // Trait depuis la position précédente, par pas d'un demi-pixel (au plus 8 px : saut = rien)
    const float ex = r.gx - avant_.gx, ey = r.gy - avant_.gy;
    const float d = sqrtf(ex * ex + ey * ey);
    if (d < 8) {
      const int pas = 1 + (int)(d * 2);
      for (int k = 1; k <= pas; k++) {
        const float t = (float)k / pas;
        tuiles.marquer(avant_.gx + ex * t, avant_.gy + ey * t, g);
        tuiles.marquer(avant_.dx + (r.dx - avant_.dx) * t, avant_.dy + (r.dy - avant_.dy) * t, g);
      }
    }
  }
  avant_ = r;
  valide_ = true;
}

float Poussiere::hasard() {
  hasard_ = hasard_ * 1664525u + 1013904223u;
  return (hasard_ >> 8) * (1.0f / 16777216.0f);
}

void Poussiere::ajouter(float x, float y, float vx, float vy, float duree, uint16_t couleur) {
  if (n_ == MAX) {  // plein : la plus vieille laisse sa place
    int vieille = 0;
    for (int k = 1; k < n_; k++)
      if (p_[k].age / p_[k].duree > p_[vieille].age / p_[vieille].duree) vieille = k;
    p_[vieille] = p_[--n_];
  }
  p_[n_++] = {x, y, vx, vy, 0, duree, couleur};
}

void Poussiere::emettre(const Voiture& v, Sol sol, bool derapage, float dt) {
  const float vitesse = sqrtf(v.vx * v.vx + v.vy * v.vy);
  // Particules par seconde et couleur selon le sol
  float debit = 0;
  uint16_t couleurs[2] = {0, 0};
  switch (sol) {
    case Sol::CHEMIN:
    case Sol::TERRE:
      debit = vitesse > 15 ? vitesse * 0.6f : 0;
      couleurs[0] = rgb565(196, 164, 116);
      couleurs[1] = rgb565(170, 140, 98);
      break;
    case Sol::SABLE:
      debit = vitesse > 15 ? vitesse * 0.7f : 0;
      couleurs[0] = rgb565(238, 222, 170);
      couleurs[1] = rgb565(214, 194, 140);
      break;
    case Sol::CHAMP:
      debit = vitesse > 15 ? vitesse * 0.4f : 0;
      couleurs[0] = rgb565(210, 190, 110);
      couleurs[1] = rgb565(180, 160, 84);
      break;
    case Sol::NEIGE:
      debit = vitesse > 10 ? vitesse * 0.8f : 0;
      couleurs[0] = rgb565(255, 255, 255);
      couleurs[1] = rgb565(220, 230, 245);
      break;
    case Sol::HERBE:
      debit = vitesse > 25 ? vitesse * 0.08f : 0;
      couleurs[0] = rgb565(120, 170, 90);
      couleurs[1] = rgb565(90, 140, 70);
      break;
    default:
      if (derapage && (estRoute(sol) || sol == Sol::BETON) && vitesse > 15) {  // fumée de gomme
        debit = 30;
        couleurs[0] = rgb565(200, 200, 205);
        couleurs[1] = rgb565(160, 160, 168);
      }
      break;
  }
  if (debit <= 0) {
    reste_ = 0;
    return;
  }
  reste_ += debit * dt;
  const Roues r = rouesArriere(v);
  while (reste_ >= 1) {
    reste_ -= 1;
    const bool gauche = hasard() < 0.5f;
    const float x = (gauche ? r.gx : r.dx) + (hasard() - 0.5f) * 2, y = (gauche ? r.gy : r.dy) + (hasard() - 0.5f) * 2;
    // Repart lentement vers l'arrière, un peu de côté
    const float vx = -v.vx * 0.15f + (hasard() - 0.5f) * 16, vy = -v.vy * 0.15f + (hasard() - 0.5f) * 16;
    ajouter(x, y, vx, vy, 0.35f + hasard() * 0.35f, couleurs[hasard() < 0.5f ? 0 : 1]);
  }
}

void Annonces::ajouter(float x, float y, const char* texte, uint16_t couleur) {
  if (n_ == MAX) {  // la plus vieille (en tête) laisse sa place
    for (int k = 1; k < MAX; k++) a_[k - 1] = a_[k];
    n_--;
  }
  Annonce& a = a_[n_++];
  a.x = x;
  a.y = y;
  a.age = 0;
  a.couleur = couleur;
  strncpy(a.texte, texte, sizeof(a.texte) - 1);
  a.texte[sizeof(a.texte) - 1] = '\0';
}

void Annonces::actualiser(float dt) {
  int garde = 0;  // dans l'ordre d'arrivée
  for (int k = 0; k < n_; k++) {
    Annonce a = a_[k];
    a.age += dt;
    if (a.age >= DUREE_ANNONCE_S) continue;
    a.y -= MONTEE_ANNONCE / DUREE_ANNONCE_S * dt;
    a_[garde++] = a;
  }
  n_ = garde;
}

void Poussiere::actualiser(float dt) {
  const float frein = 1 - 3 * dt > 0 ? 1 - 3 * dt : 0;
  for (int k = 0; k < n_;) {
    Particule& p = p_[k];
    p.age += dt;
    if (p.age >= p.duree) {
      p = p_[--n_];
      continue;
    }
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.vx *= frein;
    p.vy *= frein;
    k++;
  }
}

}  // namespace pixelroad
