// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "voiture.h"

#include <cmath>

namespace pixelroad {

namespace {
constexpr float ACCELERATION = 90;     // px/s² (comme le jeu d'origine)
constexpr float FREINAGE = 110;        // px/s²
constexpr float MARCHE_ARRIERE = 0.35f;  // vitesse maxi en arrière / vitesse maxi
constexpr float FROTTEMENT = 1.5f;     // par seconde, sans gaz
constexpr float RALENTISSEMENT = 140;  // px/s² quand on dépasse la vitesse maxi du sol
constexpr float BRAQUAGE = 4.1f;       // rad/s
constexpr float ZONE_MORTE = 0.05f;
}  // namespace

const Adherence& adherence(Sol sol) {
  static const Adherence TABLE[] = {
      {75, 1.0f, 30},   // GRANDE_ROUTE
      {62, 1.0f, 30},   // ROUTE
      {48, 0.9f, 12},   // CHEMIN : glisse un peu
      {62, 1.0f, 30},   // PONT
      {45, 0.9f, 25},   // BETON
      {28, 0.7f, 10},   // HERBE : ralentit
      {26, 0.7f, 9},    // CHAMP
      {40, 0.8f, 8},    // TERRE : glisse
      {18, 0.6f, 7},    // SABLE : ralentit fort
      {32, 0.7f, 4},    // NEIGE : dérape
      {50, 0.5f, 1.2f}, // GLACE : dérape beaucoup
      {0, 0, 30},       // EAU (infranchissable, voir Tour)
  };
  return TABLE[(int)sol];
}

float Voiture::vitesseAvant() const { return vx * sinf(angle) - vy * cosf(angle); }
float Voiture::vitesseTravers() const { return vx * cosf(angle) + vy * sinf(angle); }

void conduire(Voiture& v, const Commande& c, Sol sol, float dt) { conduire(v, c, adherence(sol), dt); }

void conduire(Voiture& v, const Commande& c, const Adherence& a, float dt) {
  float avant = v.vitesseAvant();

  // 1) Direction : braquage réduit à basse vitesse et à très haute vitesse (jeu d'origine)
  const float vitesse = fabsf(avant);
  const float efficacite = (vitesse / 13 < 1 ? vitesse / 13 : 1) * (1 - vitesse / 150);
  v.angle += c.volant * BRAQUAGE * dt * efficacite * (avant >= 0 ? 1 : -1);

  // 2) Vitesse vue dans la nouvelle direction : ce qui n'est pas dans l'axe dérape
  avant = v.vitesseAvant();
  float travers = v.vitesseTravers();

  // 3) Gaz, frein, marche arrière, frottement (turbo : seulement en marche avant)
  const float turbo = c.turbo < 0 ? 0 : c.turbo > 1 ? 1 : c.turbo;
  const float renfort = 1 + TURBO_MAX * turbo;
  if (c.gaz > ZONE_MORTE) {
    avant += ACCELERATION * a.acceleration * renfort * c.gaz * dt;
  } else if (c.gaz < -ZONE_MORTE) {
    avant += (avant > 0 ? FREINAGE : ACCELERATION * a.acceleration) * c.gaz * dt;
  } else {
    avant *= 1 - FROTTEMENT * dt;
  }
  // Au-delà de la vitesse maxi du sol : ralentissement progressif (pas d'arrêt net en
  // quittant la route)
  const float maxi = a.vitesseMax * renfort, mini = -a.vitesseMax * MARCHE_ARRIERE;
  if (avant > maxi) {
    avant -= RALENTISSEMENT * dt;
    if (avant < maxi) avant = maxi;
  } else if (avant < mini) {
    avant += RALENTISSEMENT * dt;
    if (avant > mini) avant = mini;
  }

  // 4) Dérapage amorti selon l'accroche du sol
  float amorti = 1 - a.accroche * dt;
  if (amorti < 0) amorti = 0;
  travers *= amorti;

  // 5) Retour en vitesse du monde
  const float s = sinf(v.angle), co = cosf(v.angle);
  v.vx = avant * s + travers * co;
  v.vy = -avant * co + travers * s;
}

}  // namespace pixelroad
