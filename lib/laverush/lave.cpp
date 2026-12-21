// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "lave.h"

#include <cmath>
#include <cstring>

namespace laverush {

namespace {
// Du début à la difficulté maximale
constexpr float FOYER_S0 = 5, FOYER_S1 = 1.1f;           // secondes entre deux foyers
constexpr float AVANCE0 = 9, AVANCE1 = 45;               // % de chance par pas de gagner une voisine
constexpr float ANNONCE_S0 = 1.2f, ANNONCE_S1 = 0.4f;    // durée de l'annonce d'une case voisine
constexpr float ANNONCE_FOYER_S = 1.5f;
// Coulées désactivées (2026-12-20) : à régler après l'essai des ennemis. Réglages essayés en simulation :
// 4 / 25 (doux, survie des robots 38 à 45 s au lieu de 60 à 69), 25 / 130 (fort, 29 à 35 s)
constexpr bool COULEES = false;
constexpr float COULEES_VOULUES0 = 4, COULEES_VOULUES1 = 25;  // cases en feu voulues devant le tank
float entre(float a, float b, float t) { return a + (b - a) * t; }
}  // namespace

uint32_t Lave::hasard(uint32_t n) {
  etat_ ^= etat_ << 13;
  etat_ ^= etat_ >> 17;
  etat_ ^= etat_ << 5;
  return etat_ % n;
}

int32_t Lave::caseDe(float v) { return (int32_t)floorf(v / TAILLE_LAVE); }

void Lave::commencer(uint32_t graine, float x, float y) {
  etat_ = graine * 2654435769u ^ 0x1b873593u;
  if (etat_ == 0) etat_ = 1;
  memset(cases_, RIEN, sizeof(cases_));
  i0_ = caseDe(x) - N / 2;
  j0_ = caseDe(y) - N / 2;
  reste_ = 0;
  avantFoyer_ = 1;
  avantCoulee_ = 0;
}

Lave::Etat Lave::etat(int32_t i, int32_t j) const { return dedans(i, j) ? (Etat)cases_[place(i, j)] : RIEN; }

void Lave::poser(int32_t i, int32_t j, Etat e) {
  if (dedans(i, j)) cases_[place(i, j)] = e;
}

int Lave::nbBrulantes() const {
  int n = 0;
  for (uint8_t c : cases_) n += c == BRULANTE;
  return n;
}

float Lave::distance(float x, float y, Etat e, int rayon) const {
  const int32_t ci = caseDe(x), cj = caseDe(y);
  float meilleure = -1;
  for (int32_t j = cj - rayon; j <= cj + rayon; j++)
    for (int32_t i = ci - rayon; i <= ci + rayon; i++) {
      if (etat(i, j) != e) continue;
      const float x0 = (float)(i * TAILLE_LAVE), y0 = (float)(j * TAILLE_LAVE);
      const float dx = fmaxf(0, fmaxf(x0 - x, x - (x0 + TAILLE_LAVE)));
      const float dy = fmaxf(0, fmaxf(y0 - y, y - (y0 + TAILLE_LAVE)));
      const float d = sqrtf(dx * dx + dy * dy);
      if (meilleure < 0 || d < meilleure) meilleure = d;
    }
  return meilleure;
}

// La fenêtre suit le tank : les colonnes et rangées qui y entrent sont vides
void Lave::deplacer(int32_t i0, int32_t j0) {
  const int32_t di = i0 - i0_, dj = j0 - j0_;
  if (di >= N || di <= -N || dj >= N || dj <= -N) memset(cases_, RIEN, sizeof(cases_));
  else {
    for (int32_t k = 0; k < (di < 0 ? -di : di); k++) {
      const int i = (di > 0 ? i0_ + N + k : i0_ - 1 - k) & (N - 1);
      for (int j = 0; j < N; j++) cases_[j * N + i] = RIEN;
    }
    for (int32_t k = 0; k < (dj < 0 ? -dj : dj); k++)
      memset(cases_ + ((dj > 0 ? j0_ + N + k : j0_ - 1 - k) & (N - 1)) * N, RIEN, N);
  }
  i0_ = i0;
  j0_ = j0;
}

// La lave peut prendre la case (i, j) de la fenêtre, encore vide. Elle n'est arrêtée que par une case toute
// en eau (centre et 4 quarts) : sinon un pont étroit, en travers des cases, restait un abri
bool Lave::terreFerme(const pixelroad::Monde& monde, int32_t i, int32_t j) {
  static const float POINTS[5][2] = {{0.5f, 0.5f}, {0.25f, 0.25f}, {0.75f, 0.25f}, {0.25f, 0.75f}, {0.75f, 0.75f}};
  for (const auto& p : POINTS)
    if (monde.sol((i + p[0]) * TAILLE_LAVE, (j + p[1]) * TAILLE_LAVE) != pixelroad::Sol::EAU) return true;
  cases_[place(i, j)] = EAU;  // retenu : pas testée de nouveau
  return false;
}

bool Lave::annoncer(const pixelroad::Monde& monde, int32_t i, int32_t j, int pas) {
  if (!dedans(i, j) || cases_[place(i, j)] != RIEN || !terreFerme(monde, i, j)) return false;
  cases_[place(i, j)] = ANNONCEE;
  delais_[place(i, j)] = pas < 1 ? 1 : pas;
  return true;
}

// Coulée hors de l'écran, du côté où va le tank (n'importe où s'il est arrêté), s'il y a peu de lave là-bas
void Lave::coulee(const pixelroad::Monde& monde, float x, float y, float vx, float vy, float t) {
  const bool roule = vx * vx + vy * vy > 100;
  float a = roule ? atan2f(vy, vx) : hasard(6283) / 1000.0f;
  // Lave déjà présente de ce côté, au-delà de l'écran
  const float ux = cosf(a), uy = sinf(a);
  const int32_t ci = caseDe(x), cj = caseDe(y), portee = (int32_t)(COULEE_MAX / TAILLE_LAVE);
  int deja = 0;
  for (int32_t j = -portee; j <= portee; j++)
    for (int32_t i = -portee; i <= portee; i++)
      deja += i * ux + j * uy > 8 && etat(ci + i, cj + j) == BRULANTE;
  if (deja >= entre(COULEES_VOULUES0, COULEES_VOULUES1, t)) return;
  a += ((int)hasard(1801) - 900) / 1000.0f;  // à 50° près
  const float d = COULEE_MIN + hasard((uint32_t)(COULEE_MAX - COULEE_MIN));
  const int32_t oi = caseDe(x + d * cosf(a)), oj = caseDe(y + d * sinf(a));
  const int r2 = 2 + hasard(4 + (uint32_t)(5 * t));  // rayon au carré : 1,4 à 3 cases
  for (int32_t j = -3; j <= 3; j++)
    for (int32_t i = -3; i <= 3; i++) {
      if (i * i + j * j > r2 || !dedans(oi + i, oj + j)) continue;
      uint8_t& c = cases_[place(oi + i, oj + j)];
      if (c != EAU && c != BRULANTE && terreFerme(monde, oi + i, oj + j)) c = BRULANTE;
    }
}

// Nouveau foyer : une direction sur deux à moins de 60° de la route du tank
void Lave::foyer(const pixelroad::Monde& monde, float x, float y, float vx, float vy) {
  for (int essais = 0; essais < 8; essais++) {
    float a = hasard(6283) / 1000.0f;
    if (hasard(2) && vx * vx + vy * vy > 100) a = atan2f(vy, vx) + ((int)hasard(2001) - 1000) / 1000.0f;
    const float d = FOYER_MIN + hasard((uint32_t)(FOYER_MAX - FOYER_MIN));
    if (annoncer(monde, caseDe(x + d * cosf(a)), caseDe(y + d * sinf(a)), (int)(ANNONCE_FOYER_S / PAS_LAVE_S))) return;
  }
}

void Lave::pas(const pixelroad::Monde& monde, float t) {
  const uint32_t chance = (uint32_t)entre(AVANCE0, AVANCE1, t);
  const int annonce = (int)(entre(ANNONCE_S0, ANNONCE_S1, t) / PAS_LAVE_S + 0.5f);
  for (int32_t j = j0_; j < j0_ + N; j++)
    for (int32_t i = i0_; i < i0_ + N; i++) {
      const int p = place(i, j);
      if (cases_[p] == ANNONCEE) {
        if (--delais_[p] == 0) cases_[p] = BRULANTE;
      } else if (cases_[p] == BRULANTE) {
        const uint32_t h = hasard(400);
        if (h >= chance * 4) continue;
        const int cote = h & 3;
        annoncer(monde, i + (cote == 0) - (cote == 1), j + (cote == 2) - (cote == 3), annonce);
      }
    }
}

void Lave::actualiser(float dt, const pixelroad::Monde& monde, float x, float y, float vx, float vy, float ecoule) {
  deplacer(caseDe(x) - N / 2, caseDe(y) - N / 2);
  const float t = ecoule < DUREE_MONTEE_S ? ecoule / DUREE_MONTEE_S : 1;
  avantFoyer_ -= dt;
  if (avantFoyer_ <= 0) {
    foyer(monde, x, y, vx, vy);
    avantFoyer_ = entre(FOYER_S0, FOYER_S1, t);
  }
  avantCoulee_ -= dt;
  if (COULEES && avantCoulee_ <= 0) {
    coulee(monde, x, y, vx, vy, t);
    avantCoulee_ = PERIODE_COULEES_S;
  }
  reste_ += dt;
  if (reste_ < PAS_LAVE_S) return;
  reste_ -= PAS_LAVE_S;  // un seul pas par image
  if (reste_ > PAS_LAVE_S) reste_ = 0;
  pas(monde, t);
}

}  // namespace laverush
