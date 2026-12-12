#include "tour.h"

#include <cmath>
#include <initializer_list>

#include "bruit.h"

namespace pixelroad {

namespace {
constexpr uint32_t CLE_EAU = 0xFFFFFFFFu;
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
  dernierObstacle_ = TypeObjet::NB;
  nbPrises_ = 0;
  for (auto& v : voisines_) v.valide = false;
  chargerVoisinage(caseDe(voiture_.x), caseDe(voiture_.y));
  sol_ = monde.sol(voiture_.x, voiture_.y);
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

void Tour::heurter(uint32_t cleObstacle) {
  if (cleObstacle == contact_) return;  // toujours le même choc
  contact_ = cleObstacle;
  if (delaiChoc_ > 0) return;
  temps_ -= PENALITE_S;
  if (temps_ < 0) temps_ = 0;
  delaiChoc_ = DELAI_CHOC_S;
  tempsDepuisChoc_ = 0;
  evenements_ |= EVT_COLLISION;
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

  sol_ = monde_->sol(voiture_.x, voiture_.y);
  conduire(voiture_, c, sol_, PAS_S);
  const float nx = voiture_.x + voiture_.vx * PAS_S, ny = voiture_.y + voiture_.vy * PAS_S;
  const float dx = nx - voiture_.x, dy = ny - voiture_.y;
  const float d = sqrtf(dx * dx + dy * dy);
  if (d < 1e-4f) return;
  const uint32_t cle = collision(nx, ny, voiture_.angle);
  if (cle) {  // bloquée : la voiture s'arrête là
    heurter(cle);
    voiture_.vx = voiture_.vy = 0;
    return;
  }
  if (d > 0.025f) contact_ = 0;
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
