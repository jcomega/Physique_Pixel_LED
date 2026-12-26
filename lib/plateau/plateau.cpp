#include "plateau.h"

namespace plateau {

namespace {
const int8_t VOISINS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
}

uint32_t Carte::hasard(uint32_t n) {
  etat_ ^= etat_ << 13;
  etat_ ^= etat_ >> 17;
  etat_ ^= etat_ << 5;
  return etat_ % n;
}

Case Carte::etape(int k) const {
  if (k < 0) k = 0;
  if (k > derniere()) k = derniere();
  return chemin_[k];
}

int Carte::avancer(int position, int pas) const {
  const int p = position + pas;
  return p < 0 ? 0 : p > derniere() ? derniere() : p;
}

bool Carte::brulee(int position) const { return terrain(etape(position)) == Terrain::LAVE; }

int Carte::reculer(int position) const {
  while (position > 0 && brulee(position)) position--;  // le départ ne brûle jamais
  return position;
}

// Chemin construit de la rangée 0 à la rangée 13, puis tourné au hasard : il alterne un trajet de
// côté et une montée d'au moins 2 rangées, donc deux parties du chemin ne se touchent jamais
void Carte::tracerChemin() {
  do {
    longueur_ = 0;
    int x = hasard(COTE), y = 0;
    auto poser = [&] {
      if (longueur_ < CHEMIN_MAX) chemin_[longueur_] = Case{(int8_t)x, (int8_t)y};
      longueur_++;
    };
    poser();
    while (y < COTE - 1) {
      int montee = 2 + hasard(2);
      if (y + montee > COTE - 2) montee = COTE - 1 - y;  // jusqu'à l'arrivée
      for (int k = 0; k < montee; k++) {
        y++;
        poser();
      }
      if (y == COTE - 1) break;
      const int cote = 2 + hasard(7);
      int sens = hasard(2) ? 1 : -1;
      if (x + sens * cote < 0 || x + sens * cote >= COTE) sens = -sens;
      for (int k = 0; k < cote && x + sens >= 0 && x + sens < COTE; k++) {
        x += sens;
        poser();
      }
    }
  } while (longueur_ < CHEMIN_MIN || longueur_ > CHEMIN_MAX);
  const uint32_t tour = hasard(4);  // bord de départ
  for (int k = 0; k < longueur_; k++) {
    const Case c = chemin_[k];
    const int8_t f = COTE - 1 - c.y;
    chemin_[k] = tour == 0 ? c : tour == 1 ? Case{c.x, f} : tour == 2 ? Case{c.y, c.x} : Case{f, c.x};
  }
}

// Zone d'un seul tenant d'environ taille cases, sur l'herbe seulement
void Carte::poserZone(Terrain t, int taille) {
  int i;
  do i = hasard(NB_CASES);
  while (cases_[i] != Terrain::HERBE);
  cases_[i] = t;
  Case zone[NB_CASES];
  int n = 0;
  zone[n++] = Case{(int8_t)(i % COTE), (int8_t)(i / COTE)};
  for (int essais = 0; n < taille && essais < taille * 12; essais++) {
    const Case c = zone[hasard(n)];
    const int8_t* v = VOISINS[hasard(4)];
    if (!dansPlateau(c.x + v[0], c.y + v[1])) continue;
    const Case s{(int8_t)(c.x + v[0]), (int8_t)(c.y + v[1])};
    if (cases_[indice(s)] != Terrain::HERBE) continue;
    cases_[indice(s)] = t;
    zone[n++] = s;
  }
}

void Carte::generer(uint32_t graine) {
  etat_ = graine * 2654435769u ^ 0x5bd1e995u;
  if (etat_ == 0) etat_ = 1;
  nbLave_ = nbAnnoncees_ = nbFoyers_ = tours_ = 0;
  for (int i = 0; i < NB_CASES; i++) {
    cases_[i] = Terrain::HERBE;
    annonces_[i] = false;
  }
  tracerChemin();
  for (int k = 0; k < longueur_; k++) cases_[indice(chemin_[k])] = Terrain::CHEMIN;
  // Une case bonus dans chaque quart du chemin, jamais tout près du départ ni de l'arrivée
  const int debut = 3, utile = longueur_ - 6;
  for (int b = 0; b < NB_BONUS; b++) {
    const int a = debut + utile * b / NB_BONUS, z = debut + utile * (b + 1) / NB_BONUS;
    cases_[indice(chemin_[a + hasard(z - a)])] = Terrain::BONUS;
  }
  for (int k = 0; k < 3; k++) {
    poserZone(Terrain::EAU, 9 + hasard(7));
    poserZone(Terrain::TERRE, 9 + hasard(7));
  }
}

// La case i, prise par la lave, en laisserait-elle trop de suite sur le chemin ?
bool Carte::couperaitLeChemin(int i) const {
  int k = 0;
  while (k < longueur_ && indice(chemin_[k]) != i) k++;
  if (k == longueur_) return false;  // pas sur le chemin
  auto prise = [&](int p) { return brulee(p) || annoncee(chemin_[p]); };
  int suite = 1;
  for (int p = k - 1; p >= 0 && prise(p); p--) suite++;
  for (int p = k + 1; p < longueur_ && prise(p); p++) suite++;
  return suite > LAVE_DE_SUITE;
}

bool Carte::annoncer(int i) {
  if (nbLave_ + nbAnnoncees_ >= LAVE_MAX || annonces_[i] || cases_[i] == Terrain::LAVE) return false;
  if (i == indice(chemin_[0]) || i == indice(chemin_[derniere()])) return false;
  if (couperaitLeChemin(i)) return false;
  annonces_[i] = true;
  nbAnnoncees_++;
  return true;
}

void Carte::tourDeLave() {
  for (int i = 0; i < NB_CASES; i++)
    if (annonces_[i]) {
      annonces_[i] = false;
      cases_[i] = Terrain::LAVE;
      nbLave_++;
    }
  nbAnnoncees_ = 0;
  // Nouveaux foyers
  const int nouveaux = tours_ == 0 ? 2 : tours_ % TOURS_PAR_FOYER == 0 ? 1 : 0;
  for (int k = 0; k < nouveaux && nbFoyers_ < MAX_FOYERS; k++)
    for (int essais = 0; essais < 50; essais++)
      if (annoncer(hasard(NB_CASES))) {
        nbFoyers_++;
        break;
      }
  tours_++;
  // Extension dans toutes les directions ; parcours depuis une case au hasard (au plafond, sinon,
  // toujours les mêmes côtés)
  const int debut = hasard(NB_CASES);
  for (int k = 0; k < NB_CASES; k++) {
    const int i = (debut + k) % NB_CASES;
    if (cases_[i] != Terrain::LAVE) continue;
    for (const auto& v : VOISINS) {
      const int x = i % COTE + v[0], y = i / COTE + v[1];
      if (dansPlateau(x, y) && hasard(100) < (uint32_t)AVANCE_LAVE) annoncer(y * COTE + x);
    }
  }
}

}  // namespace plateau
