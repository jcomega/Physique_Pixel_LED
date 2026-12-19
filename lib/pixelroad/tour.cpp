// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "tour.h"

#include <cmath>
#include <initializer_list>

#include "bruit.h"

namespace pixelroad {

namespace {
constexpr uint32_t CLE_EAU = 0xFFFFFFFFu;
constexpr uint32_t CLE_TRAFIC = 0xFFFFFF00u;  // + indice de la voiture du trafic
constexpr float DELAI_CHOC_S = 0.85f;  // pas de nouvelle pénalité pendant ce délai (jeu d'origine)

int32_t caseDe(float v) { return (int32_t)floorf(v / CASE); }
}  // namespace

void Tour::commencer(const Monde& monde) {
  monde_ = &monde;
  const Depart d = monde.depart();
  voiture_ = Voiture();
  voiture_.x = d.x;
  voiture_.y = d.y;
  voiture_.angle = d.angle;
  etat_ = Etat::ATTENTE;
  temps_ = DUREE_TOUR_S;
  ecoule_ = reste_ = 0;
  points_ = pieces_ = combo_ = meilleurCombo_ = 0;
  dernierePiece_ = -100;
  distance_ = 0;
  evenements_ = 0;
  contact_ = 0;
  delaiChoc_ = 0;
  tempsDepuisChoc_ = 100;
  tempsDepuisContact_ = 100;
  contactConnu_ = false;
  depannages_ = 0;
  dernierObstacle_ = TypeObjet::NB;
  nbPrises_ = 0;
  for (auto& v : voisines_) v.valide = false;
  chargerVoisinage(caseDe(voiture_.x), caseDe(voiture_.y));
  sol_ = monde.sol(voiture_.x, voiture_.y);
  poseLibre_ = collision(voiture_.x, voiture_.y, voiture_.angle) == 0;
}

int Tour::multiplicateur() const { return combo_ >= 5 ? 3 : combo_ >= 3 ? 2 : 1; }

bool Tour::prise(uint32_t cle) const {
  for (int k = 0; k < nbPrises_; k++)
    if (prises_[k] == cle) return true;
  return false;
}

void Tour::ramasser(const Piece& p) {
  if (prise(p.cle)) return;
  if (nbPrises_ < MAX_PRISES) prises_[nbPrises_++] = p.cle;
  pieces_++;
  combo_ = ecoule_ - dernierePiece_ <= COMBO_S ? combo_ + 1 : 1;
  dernierePiece_ = ecoule_;
  if (combo_ > meilleurCombo_) meilleurCombo_ = combo_;
  if (p.type == TypePiece::CHRONO) {
    temps_ += BONUS_CHRONO_S;
    points_ += multiplicateur();
    evenements_ |= EVT_CHRONO;
  } else {
    temps_ += BONUS_PIECE_S;
    points_ += (p.type == TypePiece::TRIPLE ? 3 : 1) * multiplicateur();
    if (p.type == TypePiece::TRIPLE) evenements_ |= EVT_TRIPLE;
  }
  evenements_ |= EVT_PIECE;
}

bool Tour::piecePlusProche(int rayonCases, Piece& sortie) const {
  if (!monde_) return false;
  const int32_t ci = (int32_t)floorf(voiture_.x / CASE), cj = (int32_t)floorf(voiture_.y / CASE);
  float meilleure = -1;
  Piece p[2];
  for (int32_t j = cj - rayonCases; j <= cj + rayonCases; j++)
    for (int32_t i = ci - rayonCases; i <= ci + rayonCases; i++) {
      const int n = monde_->pieces(i, j, p);
      for (int k = 0; k < n; k++) {
        if (prise(p[k].cle)) continue;
        const float dx = p[k].x - voiture_.x, dy = p[k].y - voiture_.y, d = dx * dx + dy * dy;
        if (meilleure < 0 || d < meilleure) {
          meilleure = d;
          sortie = p[k];
        }
      }
    }
  return meilleure >= 0;
}

bool RecherchePiece::avancer(const Tour& tour, const Monde& monde, int rayonCases) {
  if (rangee_ == 0) {  // nouveau passage depuis la position actuelle
    x_ = tour.voiture().x;
    y_ = tour.voiture().y;
    ci_ = (int32_t)floorf(x_ / CASE);
    cj_ = (int32_t)floorf(y_ / CASE);
    meilleure_ = -1;
  }
  const int32_t j = cj_ - rayonCases + rangee_;
  Piece p[2];
  for (int32_t i = ci_ - rayonCases; i <= ci_ + rayonCases; i++) {
    const int n = monde.pieces(i, j, p);
    for (int k = 0; k < n; k++) {
      if (tour.prise(p[k].cle)) continue;
      const float dx = p[k].x - x_, dy = p[k].y - y_, d = dx * dx + dy * dy;
      if (meilleure_ < 0 || d < meilleure_) {
        meilleure_ = d;
        enCours_ = p[k];
      }
    }
  }
  if (++rangee_ < 2 * rayonCases + 1) return false;
  rangee_ = 0;
  trouvee_ = meilleure_ >= 0;
  if (trouvee_) piece_ = enCours_;
  return true;
}

void Tour::heurter(uint32_t cleObstacle, float vitesse) {
  tempsDepuisContact_ = 0;
  xContact_ = voiture_.x;
  yContact_ = voiture_.y;
  contactConnu_ = true;
  if (cleObstacle == contact_) return;  // toujours le même choc
  contact_ = cleObstacle;
  // Voiture du trafic touchée : elle s'arrête, seulement au début du choc (en la poussant ensuite,
  // elle ne restait jamais arrêtée : bloquée avec celles de derrière)
  if (trafic_ && cleObstacle >= CLE_TRAFIC && cleObstacle < CLE_TRAFIC + MAX_TRAFIC)
    trafic_->heurtee((int)(cleObstacle - CLE_TRAFIC));  // choc lent : le même contact ne sera pas pénalisé en accélérant ensuite
  if (delaiChoc_ > 0 || vitesse < VITESSE_CHOC_MIN) return;
  temps_ -= PENALITE_S;
  if (temps_ < 0) temps_ = 0;
  delaiChoc_ = DELAI_CHOC_S;
  tempsDepuisChoc_ = 0;
  evenements_ |= EVT_COLLISION;
}

void Tour::capturer() {
  if (etat_ != Etat::COURSE) return;
  temps_ -= PENALITE_POLICE_S;
  if (temps_ < 0) temps_ = 0;
  evenements_ |= EVT_POLICE;
}

bool Tour::depanner() {
  if (etat_ != Etat::COURSE || !contactConnu_) return false;
  const float ex = voiture_.x - xContact_, ey = voiture_.y - yContact_;
  const bool presDuChoc = ex * ex + ey * ey < DEPANNAGE_PRES_DU_CHOC * DEPANNAGE_PRES_DU_CHOC;
  if (tempsDepuisContact_ > DEPANNAGE_APRES_CONTACT_S && !presDuChoc) return false;
  const Voiture v = voiture_;
  // Redemandé peu après, au même endroit : plus loin à chaque fois
  const bool encore = depannages_ > 0 && ecoule_ - finDepannage_ < DEPANNAGE_REPETE_S &&
                      hypotf(v.x - xDepannage_, v.y - yDepannage_) < RAYON_DEPANNAGE;
  depannages_ = encore ? depannages_ + 1 : 1;
  const float ecart = fminf((depannages_ - 1) * ECART_DEPANNAGES, ECART_DEPANNAGES_MAX);
  sansTrafic_ = true;
  // Dégagé : la voiture tient dans les 8 directions aussi à MARGE_DEPANNAGE px autour du point,
  // pour avoir la place de tourner en roulant
  auto degage = [this](float x, float y) {
    const float d = MARGE_DEPANNAGE;
    const float decalages[4][2] = {{d, 0}, {-d, 0}, {0, d}, {0, -d}};
    for (const auto& e : decalages)
      for (int o = 0; o < 8; o++)
        if (collision(x + e[0], y + e[1], o * 3.14159265f / 4)) return false;
    return true;
  };

  // Points du milieu des routes voisines, du plus proche au plus loin : le premier dégagé (pas un
  // pont) ; à défaut, le premier où la voiture tient dans le sens de la route
  constexpr int PAS_ROUTE = 16;  // points par route : environ tous les 4 px
  Route routes[18];
  int nb = 0;
  const int32_t ci = caseDe(v.x), cj = caseDe(v.y);
  for (int32_t j = cj - 1; j <= cj + 1; j++)
    for (int32_t i = ci - 1; i <= ci + 1; i++)
      for (Axe axe : {HORIZONTALE, VERTICALE})
        if (monde_->route(i, j, axe, routes[nb])) nb++;
  float px = 0, py = 0, pa = 0, sx = 0, sy = 0, sa = 0;
  bool trouve = false, secours = false;
  // Par anneaux de 4 px autour de la voiture (pas de tri ni de liste à garder)
  for (float r = 0; r < RAYON_DEPANNAGE && !trouve; r += 4) {
    for (int k = 0; k < nb && !trouve; k++) {
      for (int n = 0; n <= PAS_ROUTE && !trouve; n++) {
        const float u = (float)n / PAS_ROUTE;
        float x, y;
        Monde::point(routes[k], u, x, y);
        const float d = hypotf(x - v.x, y - v.y);
        if (d < r || d >= r + 4) continue;
        if (ecart > 0 && hypotf(x - xDepannage_, y - yDepannage_) < ecart) continue;
        const Sol s = monde_->sol(x, y);
        if (!estRoute(s) || s == Sol::PONT) continue;
        float ax, ay, bx, by;
        Monde::point(routes[k], fmaxf(0, u - 0.03f), ax, ay);
        Monde::point(routes[k], fminf(1, u + 0.03f), bx, by);
        const float angle = atan2f(bx - ax, ay - by);
        if (collision(x, y, angle)) continue;
        if (degage(x, y)) {
          px = x;
          py = y;
          pa = angle;
          trouve = true;
        } else if (!secours) {
          sx = x;
          sy = y;
          sa = angle;
          secours = true;
        }
      }
    }
  }
  if (!trouve && secours) {
    px = sx;
    py = sy;
    pa = sa;
    trouve = true;
  }
  if (trouve) {
    // Des deux sens de la route : celui de la voiture s'il est libre tout droit, sinon le plus libre
    chargerVoisinage(caseDe(px), caseDe(py));
    if (cosf(pa - v.angle) < 0) pa += 3.14159265f;
    // (un pont compte comme un obstacle : étroit, la voiture s'y bloque en faisant demi-tour)
    auto libre = [&](float angle) {
      for (float d = 6; d <= LIBRE_DEPANNAGE; d += 6) {
        const float x = px + d * sinf(angle), y = py - d * cosf(angle);
        if (monde_->sol(x, y) == Sol::PONT || collision(x, y, angle)) return d - 6;
      }
      return LIBRE_DEPANNAGE;
    };
    const float devant = libre(pa);
    if (devant < LIBRE_DEPANNAGE && libre(pa + 3.14159265f) > devant) pa += 3.14159265f;
  } else {
    const Depart d = monde_->depart();
    px = d.x;
    py = d.y;
    pa = d.angle;
  }
  xDepannage_ = px;
  yDepannage_ = py;
  finDepannage_ = ecoule_;
  placer(px, py, pa);
  sansTrafic_ = false;
  if (trafic_) trafic_->degager(px, py, DEGAGEMENT_TRAFIC);  // sinon, remis entre les mêmes voitures
  contact_ = 0;
  tempsDepuisContact_ = 100;  // un nouveau dépannage demandera un nouveau contact
  contactConnu_ = false;
  evenements_ |= EVT_DEPANNAGE;  // gratuit : le chrono ne bouge pas
  return true;
}

void Tour::placer(float x, float y, float angle) {
  voiture_ = Voiture();
  voiture_.x = x;
  voiture_.y = y;
  voiture_.angle = angle;
  chargerVoisinage(caseDe(x), caseDe(y));  // garde les cases déjà connues (~5 ms chacune sur l'ESP32)
  sol_ = monde_->sol(x, y);
  poseLibre_ = collision(x, y, angle) == 0;
}

void Tour::chargerVoisinage(int32_t ci, int32_t cj) {
  // Libère les cases sorties de la fenêtre 3 x 3, puis calcule seulement les nouvelles
  for (auto& v : voisines_)
    if (v.valide && (v.i < ci - 1 || v.i > ci + 1 || v.j < cj - 1 || v.j > cj + 1)) v.valide = false;
  for (int32_t j = cj - 1; j <= cj + 1; j++) {
    for (int32_t i = ci - 1; i <= ci + 1; i++) {
      bool present = false;
      for (const auto& v : voisines_) present = present || (v.valide && v.i == i && v.j == j);
      if (present) continue;
      for (auto& v : voisines_) {
        if (v.valide) continue;
        v.i = i;
        v.j = j;
        v.nbObjets = monde_->objets(i, j, v.objets);
        v.nbPieces = monde_->pieces(i, j, v.pieces);
        v.valide = true;
        break;
      }
    }
  }
}

uint32_t Tour::collision(float x, float y, float angle) {
  const float fx = sinf(angle), fy = -cosf(angle);  // avant
  const float rx = -fy, ry = fx;                     // droite
  for (float u : {-DEMI_LONGUEUR, 0.0f, DEMI_LONGUEUR}) {
    for (float w : {-DEMI_LARGEUR, 0.0f, DEMI_LARGEUR}) {
      const float px = x + u * fx + w * rx, py = y + u * fy + w * ry;
      if (monde_->sol(px, py) == Sol::EAU) {
        dernierObstacle_ = TypeObjet::NB;
        return CLE_EAU;
      }
      for (const auto& v : voisines_) {
        if (!v.valide) continue;
        for (int k = 0; k < v.nbObjets; k++) {
          const Objet& o = v.objets[k];
          if (!o.bloquant) continue;
          const float dx = px - o.x, dy = py - o.y;
          const bool touche = o.rond ? dx * dx + dy * dy < o.demiL * o.demiL
                                     : fabsf(dx) < o.demiL && fabsf(dy) < o.demiH;
          if (touche) {
            dernierObstacle_ = o.type;
            return melanger((uint32_t)(v.i * 73856093) ^ (uint32_t)(v.j * 19349663) ^ (uint32_t)(k * 83492791)) | 1u;
          }
        }
      }
    }
  }
  if (trafic_ && !sansTrafic_) {
    const int k = trafic_->touche(x, y, angle, DEMI_LONGUEUR, DEMI_LARGEUR);
    if (k >= 0) return CLE_TRAFIC + (uint32_t)k;
  }
  return 0;
}

void Tour::pas(const Commande& c) {
  if (etat_ == Etat::FINI) return;
  if (etat_ == Etat::ATTENTE) {
    if (c.gaz <= 0.1f) return;  // le chrono part à la première accélération
    etat_ = Etat::COURSE;
    evenements_ |= EVT_DEPART;
  }
  ecoule_ += PAS_S;
  temps_ -= PAS_S;
  if (temps_ <= 0) {
    temps_ = 0;
    etat_ = Etat::FINI;
    evenements_ |= EVT_FIN;
    return;
  }
  delaiChoc_ -= PAS_S;
  tempsDepuisChoc_ += PAS_S;
  tempsDepuisContact_ += PAS_S;

  sol_ = monde_->sol(voiture_.x, voiture_.y);
  const float angleAvant = voiture_.angle;
  conduire(voiture_, c, sol_, PAS_S);
  // Tourner est aussi un déplacement : refusé s'il fait entrer la voiture dans un obstacle
  // (sinon, collée à lui, elle pivotait dedans et ne pouvait plus jamais repartir)
  if (poseLibre_ && voiture_.angle != angleAvant && collision(voiture_.x, voiture_.y, voiture_.angle))
    voiture_.angle = angleAvant;
  float nx = voiture_.x + voiture_.vx * PAS_S, ny = voiture_.y + voiture_.vy * PAS_S;
  const uint32_t cle = collision(nx, ny, voiture_.angle);
  if (cle && poseLibre_) {
    // Contre un obstacle : la voiture glisse le long (seulement en x, sinon seulement en y) ;
    // si rien ne passe, elle s'arrête là
    heurter(cle, sqrtf(voiture_.vx * voiture_.vx + voiture_.vy * voiture_.vy));
    if (!collision(nx, voiture_.y, voiture_.angle)) {
      ny = voiture_.y;
      voiture_.vy = 0;
    } else if (!collision(voiture_.x, ny, voiture_.angle)) {
      nx = voiture_.x;
      voiture_.vx = 0;
    } else {
      // Bloquée : en accélérant (ou reculant) volant tourné, elle pivote lentement sur place si
      // la place le permet (sinon, en travers d'un pont étroit, elle restait coincée)
      voiture_.vx = voiture_.vy = 0;
      if (c.volant != 0 && c.gaz != 0) {
        const float angle = voiture_.angle + c.volant * PIVOT_BLOQUEE * PAS_S * (c.gaz > 0 ? 1 : -1);
        if (!collision(voiture_.x, voiture_.y, angle)) voiture_.angle = angle;
      }
      return;
    }
  }
  const float dx = nx - voiture_.x, dy = ny - voiture_.y;
  const float d = sqrtf(dx * dx + dy * dy);
  if (d < 1e-4f) return;
  // Déjà dans un obstacle (ne devrait plus arriver) : elle a le droit d'en sortir, sans pénalité
  if (!poseLibre_) poseLibre_ = collision(nx, ny, voiture_.angle) == 0;
  if (d > 0.025f && !cle) contact_ = 0;  // vraiment dégagée (glisser le long = même contact)
  const int32_t ancienI = caseDe(voiture_.x), ancienJ = caseDe(voiture_.y);
  voiture_.x = nx;
  voiture_.y = ny;
  distance_ += d;
  const int32_t ci = caseDe(nx), cj = caseDe(ny);
  if (ci != ancienI || cj != ancienJ) chargerVoisinage(ci, cj);

  for (const auto& v : voisines_) {
    if (!v.valide) continue;
    for (int k = 0; k < v.nbPieces; k++) {
      const Piece& p = v.pieces[k];
      const float ex = p.x - nx, ey = p.y - ny;
      if (ex * ex + ey * ey < RAYON_PIECE * RAYON_PIECE && !prise(p.cle)) ramasser(p);
    }
  }
}

void Tour::actualiser(float dt, const Commande& commande) {
  evenements_ = 0;
  if (!monde_) return;
  if (dt > 0.1f) dt = 0.1f;  // image très longue : on ne rattrape pas plus de 0,1 s
  reste_ += dt;
  while (reste_ >= PAS_S) {
    pas(commande);
    reste_ -= PAS_S;
  }
}

}  // namespace pixelroad
