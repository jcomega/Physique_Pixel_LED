// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "trafic.h"

#include <cmath>

#include "bruit.h"

namespace pixelroad {

namespace {
constexpr uint32_t SEL_TRAFIC = 0x7AF1C;
constexpr float VITESSES[] = {34, 27, 20};  // px/s : grande route, route, chemin (ordre de TypeRoute)
constexpr float ACCELERATION = 46, FREINAGE = 165;  // px/s²
constexpr float DISTANCE_SUIVI = 17;    // px : regarde devant jusqu'à 17 px
constexpr float ECART_ARRET = 10;       // px : arrêtée à 10 px de la voiture de devant
constexpr float COULOIR = 4.65f;        // px : demi-largeur du couloir regardé devant
constexpr float VITESSE_BLOQUEE = 1;    // px/s : plus lente à cause du trafic = bloquée (compte vers BLOQUEE_S)
constexpr float ECART_APPARITION = 17;  // px : pas d'apparition si une voiture est plus près
constexpr float ECART_JOUEUR = 23;      // px : ... ou le joueur

// Nombre de routes qui partent du nœud (i, j) (1 = cul-de-sac)
int routesDuNoeud(const Monde& m, int32_t i, int32_t j) {
  Route r;
  return (int)m.route(i, j, HORIZONTALE, r) + (int)m.route(i - 1, j, HORIZONTALE, r) + (int)m.route(i, j, VERTICALE, r) +
         (int)m.route(i, j - 1, VERTICALE, r);
}
}  // namespace

bool chevauchent(float x1, float y1, float a1, float l1, float w1, float x2, float y2, float a2, float l2,
                 float w2, float marge) {
  const float dx = x2 - x1, dy = y2 - y1;
  const float r = l1 + w1 + l2 + w2 + marge;
  if (dx * dx + dy * dy > r * r) return false;
  // Axes : avant et droite de chacun (y vers le bas, angle 0 = vers le haut)
  const float f1x = sinf(a1), f1y = -cosf(a1), f2x = sinf(a2), f2y = -cosf(a2);
  const float axes[4][2] = {{f1x, f1y}, {-f1y, f1x}, {f2x, f2y}, {-f2y, f2x}};
  for (const auto& a : axes) {
    const float d = fabsf(dx * a[0] + dy * a[1]);
    const float e1 = l1 * fabsf(f1x * a[0] + f1y * a[1]) + w1 * fabsf(-f1y * a[0] + f1x * a[1]);
    const float e2 = l2 * fabsf(f2x * a[0] + f2y * a[1]) + w2 * fabsf(-f2y * a[0] + f2x * a[1]);
    if (d >= e1 + e2 + marge) return false;
  }
  return true;
}

int Trafic::nombre() const {
  int n = 0;
  for (const VoitureTrafic& v : voitures_) n += v.active;
  return n;
}

float Trafic::vitesseVisee(const VoitureTrafic& v) const {
  float vitesse = VITESSES[(int)v.route.type];
  if (v.route.forme == Forme::SERREE) vitesse *= 0.78f;
  if (v.carrefour) vitesse *= 0.62f;
  return vitesse;
}

int Trafic::AuHasard::choisir(const SurRoute& v, int32_t, int32_t, const Route* routes, const int8_t* sens, int n) {
  // Routes qui mènent à un cul-de-sac évitées s'il y a un autre choix (sinon bouchons au bout)
  int sorties[4], nb = 0;
  for (int k = 0; k < n; k++) {
    int32_t ai, aj;
    noeudVise(routes[k], sens[k], ai, aj);
    if (routesDuNoeud(*monde, ai, aj) > 1) sorties[nb++] = k;
  }
  if (nb == 0) {
    for (int k = 0; k < n; k++) sorties[k] = k;
    nb = n;
  }
  const VoitureTrafic& t = static_cast<const VoitureTrafic&>(v);
  return sorties[hacher(monde->graine() ^ SEL_TRAFIC, t.id, t.sauts, 71) % (uint32_t)nb];
}

bool Trafic::ajouter(const Route& r, float u, int8_t sens, float jx, float jy) {
  VoitureTrafic* libre = nullptr;
  for (VoitureTrafic& v : voitures_)
    if (!v.active) { libre = &v; break; }
  if (!libre) return false;
  float x, y, fx, fy;
  pointVoie(r, u, sens, x, y, fx, fy);
  if ((x - jx) * (x - jx) + (y - jy) * (y - jy) < ECART_JOUEUR * ECART_JOUEUR) return false;
  for (const VoitureTrafic& o : voitures_)
    if (o.active && (x - o.x) * (x - o.x) + (y - o.y) * (y - o.y) < ECART_APPARITION * ECART_APPARITION) return false;
  VoitureTrafic& v = *libre;
  v = VoitureTrafic();
  v.active = true;
  placerSurRoute(*monde_, v, r, u, sens);
  v.id = (uint16_t)compteur_;
  v.couleur = (uint8_t)(compteur_ % NB_COULEURS_TRAFIC);
  v.x = x;
  v.y = y;
  v.angle = angleDe(fx, fy);
  v.v = vitesseVisee(v);
  return true;
}

void Trafic::commencer(const Monde& monde, float x, float y) {
  monde_ = &monde;
  auHasard_.monde = &monde;
  for (VoitureTrafic& v : voitures_) v.active = false;
  horloge_ = PERIODE_APPARITION_S;
  compteur_ = 0;
  rangee_ = -1;
  // Départ : quelques voitures sur les routes autour (visibles ou non), tirées de la graine
  const int32_t ci = (int32_t)floorf(x / CASE), cj = (int32_t)floorf(y / CASE);
  int places = 0;
  for (int32_t j = cj - 2; j <= cj + 2 && places < MAX_TRAFIC / 2; j++)
    for (int32_t i = ci - 2; i <= ci + 2 && places < MAX_TRAFIC / 2; i++)
      for (int axe = 0; axe < 2 && places < MAX_TRAFIC / 2; axe++) {
        Route r;
        if (!monde.route(i, j, (Axe)axe, r)) continue;
        if (hasard01(monde.graine() ^ SEL_TRAFIC, i, j, 10 + axe) > 0.3f) continue;
        const int8_t sens = hasard01(monde.graine() ^ SEL_TRAFIC, i, j, 20 + axe) < 0.5f ? 1 : -1;
        compteur_++;
        places += ajouter(r, 0.5f, sens, x, y);
      }
}

int Trafic::touche(float x, float y, float angle, float demiL, float demiW) const {
  for (int k = 0; k < MAX_TRAFIC; k++) {
    const VoitureTrafic& v = voitures_[k];
    if (v.active && chevauchent(x, y, angle, demiL, demiW, v.x, v.y, v.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W)) return k;
  }
  return -1;
}

void Trafic::heurtee(int k) {
  if (k < 0 || k >= MAX_TRAFIC) return;
  voitures_[k].arret = ARRET_CHOC_S;
  voitures_[k].v = 0;
}

void Trafic::degager(float x, float y, float rayon) {
  for (VoitureTrafic& v : voitures_)
    if (v.active && (v.x - x) * (v.x - x) + (v.y - y) * (v.y - y) < rayon * rayon) v.active = false;
}

void Trafic::actualiser(float dt, const Voiture& joueur) {
  if (!monde_) return;
  const Monde& m = *monde_;
  // Disparitions, puis recherche d'une route où apparaître (une rangée de cases par image)
  horloge_ -= dt;
  if (horloge_ <= 0 && rangee_ < 0) {
    horloge_ = PERIODE_APPARITION_S;
    for (VoitureTrafic& v : voitures_) {
      const float dx = v.x - joueur.x, dy = v.y - joueur.y;
      if (v.active && dx * dx + dy * dy > DISPARITION * DISPARITION) v.active = false;
    }
    if (nombre() < MAX_TRAFIC) {
      rangee_ = 0;
      nbCandidates_ = 0;
      ci_ = (int32_t)floorf(joueur.x / CASE);
      cj_ = (int32_t)floorf(joueur.y / CASE);
    }
  }
  if (rangee_ >= 0) {
    // Routes dont le milieu est hors de l'écran mais pas trop loin
    const int32_t j = cj_ - RAYON_RECHERCHE_TRAFIC + rangee_;
    for (int32_t i = ci_ - RAYON_RECHERCHE_TRAFIC; i <= ci_ + RAYON_RECHERCHE_TRAFIC; i++)
      for (int axe = 0; axe < 2 && nbCandidates_ < 64; axe++) {
        Route r;
        if (!m.route(i, j, (Axe)axe, r)) continue;
        float mx, my;
        Monde::point(r, 0.5f, mx, my);
        const float dx = mx - joueur.x, dy = my - joueur.y;
        if (fmaxf(fabsf(dx), fabsf(dy)) <= APPARITION_MIN) continue;
        if (dx * dx + dy * dy >= APPARITION_MAX * APPARITION_MAX) continue;
        candidates_[nbCandidates_++] = r;
      }
    if (++rangee_ > 2 * RAYON_RECHERCHE_TRAFIC) {
      rangee_ = -1;
      const int n = nbCandidates_;
      if (n > 0) {
        const uint32_t h = hacher(m.graine() ^ SEL_TRAFIC, (int32_t)compteur_, 0, 69);
        for (int k = 0; k < n && k < 12; k++) {
          const Route& r = candidates_[(h + k) % n];
          compteur_++;
          const int8_t sens = hacher(m.graine() ^ SEL_TRAFIC, (int32_t)compteur_, 1, 70) & 1 ? 1 : -1;
          if (ajouter(r, 0.49f, sens, joueur.x, joueur.y)) break;
        }
      }
    }
  }

  // Déplacement
  for (VoitureTrafic& v : voitures_) {
    if (!v.active) continue;
    if (v.arret > 0) {
      v.arret -= dt;
      v.v = 0;
      continue;
    }
    // Vitesse visée, réduite derrière le joueur ou une voiture (dans un couloir devant)
    float vise = vitesseVisee(v);
    const float fx = sinf(v.angle), fy = -cosf(v.angle);
    auto devant = [&](float ox, float oy, float& ecart) {
      const float dx = ox - v.x, dy = oy - v.y;
      const float l = dx * fx + dy * fy;
      if (l > 0 && l < DISTANCE_SUIVI && fabsf(dx * fy - dy * fx) < COULOIR && l < ecart) ecart = l;
    };
    float ecartJoueur = 1e9f, ecartTrafic = 1e9f;
    devant(joueur.x, joueur.y, ecartJoueur);
    // Voitures qui viennent en face ignorées : sur un chemin, l'autre voie est dans le couloir
    for (const VoitureTrafic& o : voitures_)
      if (&o != &v && o.active && sinf(o.angle) * fx - cosf(o.angle) * fy > -0.5f) devant(o.x, o.y, ecartTrafic);
    // Bloquée depuis BLOQUEE_S par d'autres voitures du trafic (face à face, cul-de-sac) : elle ne
    // les regarde plus et passe à travers jusqu'à être dégagée
    const bool passe = v.bloquee >= BLOQUEE_S;
    const float ecart = passe ? ecartJoueur : fminf(ecartJoueur, ecartTrafic);
    if (ecart < DISTANCE_SUIVI) vise *= fmaxf(0, fminf(1, (ecart - ECART_ARRET) / (DISTANCE_SUIVI - ECART_ARRET)));
    v.v += fmaxf(-FREINAGE * dt, fminf(ACCELERATION * dt, vise - v.v));
    // Presque arrêtée à cause du trafic (elle peut s'approcher au ralenti sans fin) : compte
    // Arrêtée à cause du joueur : demi-tour au bout de DEMI_TOUR_S, un peu plus loin de lui si l'autre
    // voie passe sous sa voiture (virage) ; gênée par une autre voiture : elle passe à travers, comme
    // après BLOQUEE_S
    const bool attendJoueur = v.v < VITESSE_BLOQUEE && ecartJoueur < DISTANCE_SUIVI;
    if (attendJoueur) v.attente += dt;
    if (v.attente >= DEMI_TOUR_S && !v.carrefour) {
      bool fait = false;
      for (int recul = 0; recul <= 9 && !fait; recul += 3) {
        VoitureTrafic essai = v;
        demiTour(m, essai);
        avancerSurRoute(m, essai, (float)recul, auHasard_);
        poserSurRoute(essai, essai.x, essai.y, essai.angle);
        if (chevauchent(essai.x, essai.y, essai.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W, joueur.x, joueur.y, joueur.angle,
                        DEMI_LONGUEUR, DEMI_LARGEUR, 0.1f))
          continue;
        essai.v = essai.attente = 0;
        essai.bloquee = BLOQUEE_S;
        v = essai;
        fait = true;
      }
      if (fait) continue;
    }
    const bool arreteeParTrafic = v.v < VITESSE_BLOQUEE && ecartTrafic < ecartJoueur && !passe;
    if (v.v <= 0) {
      v.v = 0;
      if (arreteeParTrafic) v.bloquee += dt;
      continue;
    }
    // Nouvelle position sur une copie : refusée si elle chevauche le joueur ou une autre voiture
    VoitureTrafic essai = v;
    avancerSurRoute(m, essai, v.v * dt, auHasard_);
    float x, y, a;
    poserSurRoute(essai, x, y, a);
    if (chevauchent(x, y, a, TRAFIC_DEMI_L, TRAFIC_DEMI_W, joueur.x, joueur.y, joueur.angle, DEMI_LONGUEUR,
                    DEMI_LARGEUR, 0.1f)) {
      v.v = 0;
      if (!attendJoueur) v.attente += dt;  // tout contre lui, mais pas droit devant
      continue;
    }
    bool gene = false;
    for (const VoitureTrafic& o : voitures_)
      if (&o != &v && o.active &&
          chevauchent(x, y, a, TRAFIC_DEMI_L, TRAFIC_DEMI_W, o.x, o.y, o.angle, TRAFIC_DEMI_L, TRAFIC_DEMI_W, 0.35f)) {
        gene = true;
        break;
      }
    // Gênée par une autre voiture : elle attend ; au bout de BLOQUEE_S (deux voitures face à face
    // dans un carrefour), elle passe à travers jusqu'à être dégagée
    if (gene && !passe) {
      v.v = 0;
      v.bloquee += dt;
      continue;
    }
    // Dégagée (rien qui gêne ni devant) : elle regarde de nouveau les autres
    essai.bloquee = gene || (passe && ecartTrafic < DISTANCE_SUIVI) ? v.bloquee : arreteeParTrafic ? v.bloquee + dt : 0;
    if (v.v >= VITESSE_BLOQUEE) essai.attente = 0;  // elle roule
    essai.x = x;
    essai.y = y;
    essai.angle = a;
    v = essai;
  }
}

}  // namespace pixelroad
