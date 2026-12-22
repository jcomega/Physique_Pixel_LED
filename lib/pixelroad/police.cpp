// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "police.h"

#include <cmath>

#include "bruit.h"
#include "trafic.h"  // chevauchent()

namespace pixelroad {

namespace {
constexpr uint32_t SEL_POLICE = 0x9011CE;
constexpr float VITESSES_POLICE[] = {60, 50, 38};  // px/s : grande route, route, chemin (~80 % du joueur)
constexpr float ACCELERATION_POLICE = 70;          // px/s²
constexpr float INFINI = 1e6f;
constexpr float ECART_PATROUILLES = 24;            // px : pas d'apparition près d'une autre patrouille

// Tas binaire (coût, nœud) pour le plus court chemin
struct Tas {
  static constexpr int TAILLE = 15 * 15 * 4;
  float cout[TAILLE];
  int16_t noeud[TAILLE];
  int n = 0;
  void ajouter(float c, int16_t k) {
    if (n >= TAILLE) return;
    int i = n++;
    while (i > 0) {
      const int p = (i - 1) / 2;
      if (cout[p] <= c) break;
      cout[i] = cout[p];
      noeud[i] = noeud[p];
      i = p;
    }
    cout[i] = c;
    noeud[i] = k;
  }
  void retirer(float& c, int16_t& k) {
    c = cout[0];
    k = noeud[0];
    const float dc = cout[--n];
    const int16_t dk = noeud[n];
    int i = 0;
    for (;;) {
      int f = 2 * i + 1;
      if (f >= n) break;
      if (f + 1 < n && cout[f + 1] < cout[f]) f++;
      if (cout[f] >= dc) break;
      cout[i] = cout[f];
      noeud[i] = noeud[f];
      i = f;
    }
    cout[i] = dc;
    noeud[i] = dk;
  }
};
}  // namespace

float Police::temps(const Route& r) const { return CASE / VITESSES_POLICE[(int)r.type]; }

void Police::deplacerFenetre(int32_t ci, int32_t cj) {
  if (fenetrePlacee_ && ci == ci_ && cj == cj_) return;
  static uint8_t ancienne[COTE * COTE][2];
  for (int k = 0; k < COTE * COTE; k++) ancienne[k][0] = ancienne[k][1] = 0;
  if (fenetrePlacee_)
    for (int k = 0; k < COTE * COTE; k++) {
      const int32_t a = ci_ + k % COTE - ci, b = cj_ + k / COTE - cj;
      if (a >= 0 && b >= 0 && a < COTE && b < COTE) {
        ancienne[b * COTE + a][0] = carte_[k][0];
        ancienne[b * COTE + a][1] = carte_[k][1];
      }
    }
  for (int k = 0; k < COTE * COTE; k++) {
    carte_[k][0] = ancienne[k][0];
    carte_[k][1] = ancienne[k][1];
  }
  ci_ = ci;
  cj_ = cj;
  fenetrePlacee_ = true;
}

void Police::completerCarte() {
  // Nœuds de la fenêtre par distance croissante au centre (calculé une fois)
  static int16_t ordre[COTE * COTE];
  static bool ordreFait = false;
  if (!ordreFait) {
    int n = 0;
    for (int d = 0; d <= RAYON_CHEMINS; d++)
      for (int k = 0; k < COTE * COTE; k++) {
        const int a = k % COTE - RAYON_CHEMINS, b = k / COTE - RAYON_CHEMINS;
        if ((a < 0 ? -a : a) > d || (b < 0 ? -b : b) > d) continue;
        if ((a < 0 ? -a : a) == d || (b < 0 ? -b : b) == d) ordre[n++] = (int16_t)k;
      }
    ordreFait = true;
  }
  int budget = BUDGET_ROUTES_POLICE;
  for (int o = 0; o < COTE * COTE && budget > 0; o++) {
    const int k = ordre[o];
    for (int axe = 0; axe < 2 && budget > 0; axe++) {
      if (carte_[k][axe]) continue;
      Route r;
      carte_[k][axe] = monde_->route(ci_ + k % COTE, cj_ + k / COTE, (Axe)axe, r) ? (uint8_t)(2 + (int)r.type) : 1;
      budget--;
    }
  }
}

float Police::vitesseVisee(const Patrouille& p) const {
  float vitesse = VITESSES_POLICE[(int)p.route.type];
  if (p.route.forme == Forme::SERREE) vitesse *= 0.78f;
  if (p.carrefour) vitesse *= 0.62f;
  return vitesse;
}

int Police::nombre() const {
  int n = 0;
  for (const Patrouille& p : patrouilles_) n += p.active;
  return n;
}

float Police::plusProche(float x, float y) const {
  float d = 1e9f;
  for (const Patrouille& p : patrouilles_)
    if (p.active) d = fminf(d, hypotf(p.x - x, p.y - y));
  return d;
}

float volumeSirene(float d) {
  constexpr float LOIN = 200, PRES = 30, MIN = 0.03f, MAX = 0.5f;  // px : presque muette, la plus forte
  const float proche = fmaxf(0, fminf(1, (LOIN - d) / (LOIN - PRES)));
  return MIN + (MAX - MIN) * proche * proche;
}

void Police::abandonner() {
  for (Patrouille& p : patrouilles_) p.partie = p.active;
}

void Police::commencer(const Monde& monde) {
  monde_ = &monde;
  versJoueur_.police = this;
  fenetrePlacee_ = false;
  for (Patrouille& p : patrouilles_) p.active = false;
  compteur_ = 0;
  attente_ = 0;
  cheminsValides_ = false;
  horlogeChemins_ = 0;
  rangee_ = -1;
}

void Police::calculerChemins(const Voiture& joueur) {
  const Monde& m = *monde_;
  // Route la plus proche du joueur (celles qui bordent sa case et les cases voisines), et u dessus
  const int32_t jci = (int32_t)floorf(joueur.x / CASE), jcj = (int32_t)floorf(joueur.y / CASE);
  float meilleure = 1e18f;
  joueurSurRoute_ = false;
  auto essayer = [&](int32_t i, int32_t j, Axe axe) {
    Route r;
    if (!m.route(i, j, axe, r)) return;
    for (int s = 0; s <= 16; s++) {
      float x, y;
      Monde::point(r, s / 16.0f, x, y);
      const float d = (x - joueur.x) * (x - joueur.x) + (y - joueur.y) * (y - joueur.y);
      if (d < meilleure) {
        meilleure = d;
        routeJoueur_ = r;
        uJoueur_ = s / 16.0f;
        joueurSurRoute_ = true;
      }
    }
  };
  for (int32_t j = jcj; j <= jcj + 1; j++)
    for (int32_t i = jci - 1; i <= jci + 1; i++) essayer(i, j, HORIZONTALE);
  for (int32_t j = jcj - 1; j <= jcj + 1; j++)
    for (int32_t i = jci; i <= jci + 1; i++) essayer(i, j, VERTICALE);

  // Plus court chemin (en temps) de chaque nœud de la fenêtre jusqu'au joueur, sur les routes
  // connues de la carte
  deplacerFenetre((int32_t)lroundf(joueur.x / CASE) - RAYON_CHEMINS, (int32_t)lroundf(joueur.y / CASE) - RAYON_CHEMINS);
  for (float& t : temps_) t = INFINI;
  static Tas tas;
  tas.n = 0;
  auto indice = [&](int32_t i, int32_t j) -> int {
    const int32_t a = i - ci_, b = j - cj_;
    return a < 0 || b < 0 || a >= COTE || b >= COTE ? -1 : (int)(b * COTE + a);
  };
  auto semer = [&](int32_t i, int32_t j, float c) {
    const int k = indice(i, j);
    if (k >= 0 && c < temps_[k]) {
      temps_[k] = c;
      tas.ajouter(c, (int16_t)k);
    }
  };
  if (joueurSurRoute_) {
    int32_t bi, bj;
    noeudVise(routeJoueur_, 1, bi, bj);
    semer(routeJoueur_.i, routeJoueur_.j, uJoueur_ * temps(routeJoueur_));
    semer(bi, bj, (1 - uJoueur_) * temps(routeJoueur_));
  }
  while (tas.n > 0) {
    float c;
    int16_t k;
    tas.retirer(c, k);
    if (c > temps_[k]) continue;
    const int32_t i = ci_ + k % COTE, j = cj_ + k / COTE;
    auto suivre = [&](int kn, int axe, int32_t ai, int32_t aj) {
      if (kn < 0 || carte_[kn][axe] < 2) return;
      semer(ai, aj, c + CASE / VITESSES_POLICE[carte_[kn][axe] - 2]);
    };
    suivre(k, 0, i + 1, j);
    suivre(indice(i - 1, j), 0, i - 1, j);
    suivre(k, 1, i, j + 1);
    suivre(indice(i, j - 1), 1, i, j - 1);
  }
  cheminsValides_ = joueurSurRoute_;
}

float Police::cout(const Route& r, int8_t sens) const {
  // Sur la route du joueur : le temps jusqu'à lui le long de la route
  if (memeRoute(r, routeJoueur_)) return fabsf(uJoueur_ - (sens > 0 ? 0.0f : 1.0f)) * temps(r);
  int32_t ai, aj;
  noeudVise(r, sens, ai, aj);
  const int32_t a = ai - ci_, b = aj - cj_;
  if (a >= 0 && b >= 0 && a < COTE && b < COTE && temps_[b * COTE + a] < INFINI) return temps(r) + temps_[b * COTE + a];
  // Hors de la fenêtre ou sans chemin : loin, départagé par la distance à vol d'oiseau
  return INFINI + hypotf((float)(ai - (ci_ + RAYON_CHEMINS)), (float)(aj - (cj_ + RAYON_CHEMINS)));
}

int Police::VersJoueur::choisir(const SurRoute& v, int32_t, int32_t, const Route* routes, const int8_t* sens, int n) {
  const Patrouille& p = static_cast<const Patrouille&>(v);
  const Police& police = *this->police;
  if (!police.cheminsValides_) return (int)(hacher(police.monde_->graine() ^ SEL_POLICE, p.id, p.sauts, 3) % (uint32_t)n);
  // Vers le joueur (en répit : le plus loin possible, sans demi-tour si on peut l'éviter)
  int k = 0;
  float meilleur = 0;
  for (int c = 0; c < n; c++) {
    float t = police.cout(routes[c], sens[c]);
    if (p.partie) t = memeRoute(routes[c], p.route) ? -1 : -t;
    if (c == 0 || t < meilleur) {
      meilleur = t;
      k = c;
    }
  }
  return k;
}

bool Police::placer(Patrouille& p, const Route& r, int8_t sens, const Voiture& joueur) {
  float x, y, fx, fy;
  pointVoie(r, 0.5f, sens, x, y, fx, fy);
  for (const Patrouille& o : patrouilles_)
    if (o.active && hypotf(o.x - x, o.y - y) < ECART_PATROUILLES) return false;
  p = Patrouille();
  p.active = true;
  placerSurRoute(*monde_, p, r, 0.5f, sens);
  p.x = x;
  p.y = y;
  p.angle = angleDe(fx, fy);
  p.id = (uint16_t)compteur_;
  p.v = vitesseVisee(p);
  (void)joueur;
  return true;
}

void Police::actualiser(float dt, const Voiture& joueur, float course) {
  if (!monde_) return;
  const Monde& m = *monde_;
  // Carte des routes autour du joueur, puis plus courts chemins vers lui
  if (fenetrePlacee_) completerCarte();
  horlogeChemins_ -= dt;
  if (horlogeChemins_ <= 0 || !cheminsValides_) {
    horlogeChemins_ = PERIODE_CHEMINS_S;
    calculerChemins(joueur);
  }
  // Trop loin : disparaît (réapparaîtra plus près) ; partie après une capture : disparaît hors de
  // l'écran, et la suivante attendra DELAI_RETOUR_POLICE_S
  attente_ -= dt;
  for (Patrouille& p : patrouilles_) {
    if (!p.active) continue;
    const float dx = p.x - joueur.x, dy = p.y - joueur.y;
    if (p.partie && p.repit <= 0 && fmaxf(fabsf(dx), fabsf(dy)) > HORS_ECRAN_POLICE) {
      p.active = false;
      attente_ = DELAI_RETOUR_POLICE_S;
    } else if (dx * dx + dy * dy > POLICE_TROP_LOIN * POLICE_TROP_LOIN) {
      p.active = false;
      if (p.partie) attente_ = DELAI_RETOUR_POLICE_S;
    }
  }
  // Apparition : une route hors de l'écran, cherchée une rangée de cases par image
  const int voulues = course >= SECONDE_PATROUILLE_S ? MAX_POLICE : course >= PREMIERE_PATROUILLE_S ? 1 : 0;
  if (rangee_ < 0 && nombre() < voulues && attente_ <= 0) {
    rangee_ = 0;
    nbCandidates_ = 0;
    ri_ = (int32_t)floorf(joueur.x / CASE);
    rj_ = (int32_t)floorf(joueur.y / CASE);
  }
  if (rangee_ >= 0) {
    const int32_t j = rj_ - RAYON_RECHERCHE_POLICE + rangee_;
    for (int32_t i = ri_ - RAYON_RECHERCHE_POLICE; i <= ri_ + RAYON_RECHERCHE_POLICE; i++)
      for (int axe = 0; axe < 2 && nbCandidates_ < 48; axe++) {
        Route r;
        if (!m.route(i, j, (Axe)axe, r)) continue;
        float mx, my;
        Monde::point(r, 0.5f, mx, my);
        const float dx = mx - joueur.x, dy = my - joueur.y;
        if (fmaxf(fabsf(dx), fabsf(dy)) <= POLICE_APPARITION_MIN) continue;
        if (dx * dx + dy * dy >= POLICE_APPARITION_MAX * POLICE_APPARITION_MAX) continue;
        candidates_[nbCandidates_++] = r;
      }
    if (++rangee_ > 2 * RAYON_RECHERCHE_POLICE) {
      rangee_ = -1;
      Patrouille* libre = nullptr;
      for (Patrouille& p : patrouilles_)
        if (!p.active) { libre = &p; break; }
      const int n = nbCandidates_;
      if (libre && n > 0 && nombre() < voulues) {
        const uint32_t h = hacher(m.graine() ^ SEL_POLICE, (int32_t)compteur_, 0, 1);
        for (int k = 0; k < n && k < 8; k++) {
          const Route& r = candidates_[(h + k) % n];
          // Dans le sens qui rapproche du joueur
          compteur_++;
          float x0, y0, x1, y1;
          Monde::point(r, 0, x0, y0);
          Monde::point(r, 1, x1, y1);
          const int8_t sens =
              hypotf(x1 - joueur.x, y1 - joueur.y) < hypotf(x0 - joueur.x, y0 - joueur.y) ? 1 : -1;
          if (placer(*libre, r, sens, joueur)) break;
        }
      }
    }
  }
  // Déplacement (le trafic ne la gêne pas)
  for (Patrouille& p : patrouilles_) {
    if (!p.active) continue;
    if (p.repit > 0) p.repit -= dt;
    const float vise = vitesseVisee(p);
    p.v += fmaxf(-ACCELERATION_POLICE * dt, fminf(ACCELERATION_POLICE * dt, vise - p.v));
    if (p.v <= 0) continue;
    avancerSurRoute(m, p, p.v * dt, versJoueur_);
    poserSurRoute(p, p.x, p.y, p.angle);
  }
}

bool Police::capture(const Voiture& joueur) {
  for (Patrouille& p : patrouilles_) {
    if (!p.active || p.partie) continue;
    if (!chevauchent(joueur.x, joueur.y, joueur.angle, DEMI_LONGUEUR, DEMI_LARGEUR, p.x, p.y, p.angle, POLICE_DEMI_L,
                     POLICE_DEMI_W, MARGE_CAPTURE))
      continue;
    p.repit = REPIT_POLICE_S;
    p.partie = true;
    demiTour(*monde_, p);  // s'éloigne (dans un carrefour : en choisissant la route la plus loin)
    p.v *= 0.5f;
    return true;
  }
  return false;
}

}  // namespace pixelroad
