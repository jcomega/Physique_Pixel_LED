// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_lave.h"

#include <cmath>
#include <cstring>

#include "aventure_cratere.h"
#include "aventure_montagne.h"
#include "aventure_parcours.h"

namespace aventure {

namespace {
// Du réveil à la force maximale
constexpr float FOYER_S0 = 0.9f, FOYER_S1 = 0.3f;        // secondes entre deux foyers
constexpr float AVANCE0 = 4, AVANCE1 = 40;              // % de chance par pas de gagner une voisine
constexpr float ANNONCE_S0 = 0.8f, ANNONCE_S1 = 0.4f;    // durée de l'annonce d'une case voisine
constexpr float ANNONCE_FOYER_S = 0.9f;
constexpr float REPIT_S = 0.5f;                          // après la prise du cristal, avant le premier foyer
constexpr uint32_t REFROIDIT = 12;                       // % des cases qui s'éteignent à chaque pas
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
  fixe_ = false;
  cratere_ = nullptr;
  mode_ = ModeLave::CALME;
  parcours_ = nullptr;
  for (auto& jet : jets_) jet.actif = false;
  avantJet_ = ENTRE_JETS_S;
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
  if (cratere_) return !cratere_->dur((i + 0.5f) * TAILLE_LAVE, (j + 0.5f) * TAILLE_LAVE);
  // Forteresse : jamais sur la pierre ni dans le couloir (la sortie reste possible), jamais hors de l'enceinte
  if (parcours_ && parcours_->forteresse && mode_ != ModeLave::CALME)
    return parcours_->enceinte(i, j) && !parcours_->pierreCase(i, j) && !parcours_->caseDans(parcours_->couloir, i, j);
  static const float POINTS[5][2] = {{0.5f, 0.5f}, {0.25f, 0.25f}, {0.75f, 0.25f}, {0.25f, 0.75f}, {0.75f, 0.75f}};
  for (const auto& p : POINTS)
    if (monde.sol((i + p[0]) * TAILLE_LAVE, (j + p[1]) * TAILLE_LAVE) != pixelroad::Sol::EAU) return true;
  cases_[place(i, j)] = EAU;  // retenu : pas testée de nouveau
  return false;
}

bool Lave::annoncer(const pixelroad::Monde& monde, int32_t i, int32_t j, int pas) {
  if (!dedans(i, j) || cases_[place(i, j)] != RIEN || !dansZone(i, j) || !terreFerme(monde, i, j)) return false;
  cases_[place(i, j)] = ANNONCEE;
  delais_[place(i, j)] = pas < 1 ? 1 : pas;
  return true;
}

bool Lave::dansZone(int32_t i, int32_t j) const {
  return hypotf((i + 0.5f) * TAILLE_LAVE - sx_, (j + 0.5f) * TAILLE_LAVE - sy_) < RAYON_ZONE;
}

void Lave::garder(float sx, float sy, const Parcours& parcours, bool pontLeve) {
  memset(cases_, RIEN, sizeof(cases_));
  mode_ = ModeLave::GARDE;
  for (auto& jet : jets_) jet.actif = false;
  sx_ = sx;
  sy_ = sy;
  parcours_ = &parcours;
  pontLeve_ = pontLeve;
  poserMurs();
}

void Lave::eveiller() {
  mode_ = ModeLave::EVEILLEE;
  eveil_ = reste_ = 0;
  avantFoyer_ = REPIT_S;
}

void Lave::eteindre() { mode_ = ModeLave::ETEINTE; }

// Ceux qui sont dans la fenêtre
void Lave::poserMurs() {
  for (int j = 0; j < PARCOURS_N; j++)
    for (int i = 0; i < PARCOURS_N; i++)
      if ((parcours_->murs[j] | (pontLeve_ ? parcours_->pont[j] : 0)) >> i & 1) poser(parcours_->i0 + i, parcours_->j0 + j, BRULANTE);
}

void Lave::baisserPont() {
  pontLeve_ = false;
  for (int j = 0; parcours_ && j < PARCOURS_N; j++)
    for (int i = 0; i < PARCOURS_N; i++)
      if (parcours_->pont[j] >> i & 1) poser(parcours_->i0 + i, parcours_->j0 + j, RIEN);
}

void Lave::refroidir() {
  int reste = 0;
  for (uint8_t& c : cases_) {
    if (c == ANNONCEE || (c == BRULANTE && hasard(100) < REFROIDIT)) c = RIEN;
    reste += c == BRULANTE;
  }
  if (reste == 0) mode_ = ModeLave::CALME;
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

namespace {
constexpr int CROIX[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
}

void Lave::jaillir(float dt, const pixelroad::Monde& monde, float x, float y, float vx, float vy, bool volcan) {
  if ((avantJet_ -= dt) > 0) return;
  Jet* jet = nullptr;
  for (auto& j : jets_)
    if (!j.actif) jet = &j;
  if (!jet) return;
  // Une fois sur deux à moins de 60° de la route du tank, comme les foyers
  float a = hasard(6283) / 1000.0f;
  if (hasard(2) && vx * vx + vy * vy > 100) a = atan2f(vy, vx) + ((int)hasard(2001) - 1000) / 1000.0f;
  const float d = JET_MIN + hasard((uint32_t)(JET_MAX - JET_MIN)), jx = x + d * cosf(a), jy = y + d * sinf(a);
  if (volcan) {
    if (hypotf(jx - sx_, jy - sy_) < 3 * TAILLE_LAVE || solIle(jx - sx_, jy - sy_) == SolIle::EAU || surMontagne(jx - sx_, jy - sy_)) return;
  } else if (!cratere_) {
    if (monde.region(jx, jy) != pixelroad::Region::DESERT) return;
    if (mode_ != ModeLave::CALME && hypotf(jx - sx_, jy - sy_) < RAYON_ZONE + 2 * TAILLE_LAVE) return;
  }
  *jet = {caseDe(jx), caseDe(jy), 0, 0, true, false};
  for (int k = 0; k < 5; k++) {
    const int32_t i = jet->i + CROIX[k][0], j = jet->j + CROIX[k][1];
    if (!dedans(i, j) || cases_[place(i, j)] != RIEN) continue;
    const SolIle ile = volcan ? solIle((i + 0.5f) * TAILLE_LAVE - sx_, (j + 0.5f) * TAILLE_LAVE - sy_) : SolIle::DEHORS;
    if (ile == SolIle::EAU || (ile == SolIle::DEHORS && !terreFerme(monde, i, j))) continue;
    cases_[place(i, j)] = ANNONCEE;
    delais_[place(i, j)] = 255;  // c'est vieillirJets() qui l'allume
    jet->siennes |= 1 << k;
  }
  avantJet_ = ENTRE_JETS_S;
}

void Lave::monter(float dt, float rayon) {
  if (!cratere_ || (reste_ += dt) < PAS_LAVE_S) return;
  reste_ = 0;
  for (int32_t j = 0; j < CASES_CRATERE; j++)
    for (int32_t i = 0; i < CASES_CRATERE; i++) {
      const int p = place(i, j);
      const float x = (i + 0.5f) * TAILLE_LAVE, y = (j + 0.5f) * TAILLE_LAVE, dx = x - CENTRE_CRATERE, dy = y - CENTRE_CRATERE;
      if (cases_[p] == ANNONCEE) {
        if (delais_[p] != 255 && --delais_[p] == 0) cases_[p] = BRULANTE;  // 255 : une boule de feu
      } else if (cases_[p] == RIEN && dx * dx + dy * dy > rayon * rayon && !cratere_->dur(x, y)) {
        cases_[p] = ANNONCEE;
        delais_[p] = (uint8_t)(ANNONCE_MONTEE_S / PAS_LAVE_S);
      }
    }
}

void Lave::vieillirJets(float dt) {
  for (auto& jet : jets_) {
    if (!jet.actif) continue;
    jet.age += dt;
    const bool allume = !jet.brule && jet.age >= ANNONCE_JET_S, eteint = jet.age >= ANNONCE_JET_S + DUREE_JET_S;
    if (!allume && !eteint) continue;
    for (int k = 0; k < 5; k++)
      if (jet.siennes >> k & 1) {
        const int32_t i = jet.i + CROIX[k][0], j = jet.j + CROIX[k][1];
        if (etat(i, j) == (eteint ? BRULANTE : ANNONCEE)) poser(i, j, eteint ? RIEN : BRULANTE);
      }
    jet.brule = true;
    jet.actif = !eteint;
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

void Lave::actualiser(float dt, const pixelroad::Monde& monde, float x, float y, float vx, float vy) {
  const int32_t i0 = i0_, j0 = j0_;
  if (!fixe_) deplacer(caseDe(x) - N / 2, caseDe(y) - N / 2);
  vieillirJets(dt);
  if (mode_ == ModeLave::CALME) return;
  if (mode_ == ModeLave::GARDE) {
    if (i0 != i0_ || j0 != j0_) poserMurs();
    return;
  }
  const float t = eveil_ < DUREE_MONTEE_S ? eveil_ / DUREE_MONTEE_S : 1;
  if (mode_ == ModeLave::EVEILLEE) {
    eveil_ += dt;
    avantFoyer_ -= dt;
    if (avantFoyer_ <= 0) {
      foyer(monde, x, y, vx, vy);
      avantFoyer_ = entre(FOYER_S0, FOYER_S1, t);
    }
  }
  reste_ += dt;
  if (reste_ < PAS_LAVE_S) return;
  reste_ -= PAS_LAVE_S;  // un seul pas par image
  if (reste_ > PAS_LAVE_S) reste_ = 0;
  mode_ == ModeLave::EVEILLEE ? pas(monde, t) : refroidir();
}

}  // namespace aventure
