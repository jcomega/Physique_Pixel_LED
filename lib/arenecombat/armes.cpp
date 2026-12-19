// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "armes.h"

#include <cmath>

#include "tuiles.h"

namespace arenecombat {

using pixelroad::DEMI_LARGEUR;
using pixelroad::DEMI_LONGUEUR;

namespace {
constexpr uint16_t JAUNE = 0xFE85, BLANC = 0xFFFF, ORANGE = 0xFC40, ROUGE = 0xF904, SOMBRE = 0x2104, GRIS = 0x8410,
                   VIDE = 0x4208, FOND = 0x10A3;

bool arreteObus(const Arene& a, float x, float y) {
  const Cellule c = a.cellule(x, y);
  return c == OBJET || c == MUR || c == BARRIERE;
}

void rect(uint16_t* image, int largeur, int hauteur, int x, int y, int l, int h, uint16_t couleur) {
  for (int j = y < 0 ? 0 : y; j < y + h && j < hauteur; j++)
    for (int i = x < 0 ? 0 : x; i < x + l && i < largeur; i++) image[j * largeur + i] = couleur;
}
}  // namespace

bool surVoiture(const Voiture& v, float x, float y, float marge) {
  const float dx = x - v.x, dy = y - v.y, s = sinf(v.angle), c = cosf(v.angle);
  return fabsf(dx * s - dy * c) <= DEMI_LONGUEUR + marge && fabsf(dx * c + dy * s) <= DEMI_LARGEUR + marge;
}

void Armes::nouvelleManche() {
  vider();
  recharger();
}

void Armes::recharger() {
  for (int k = 0; k < 2; k++) {
    obus_[k] = OBUS_PAR_MANCHE;
    mines_[k] = MINES_PAR_MANCHE;
    recharge_[k] = rechargeMine_[k] = 0;
  }
}

void Armes::ajouter(int k, int obus, int mines) {
  obus_[k] = obus_[k] + obus > OBUS_PAR_MANCHE ? OBUS_PAR_MANCHE : obus_[k] + obus;
  mines_[k] = mines_[k] + mines > MINES_PAR_MANCHE ? MINES_PAR_MANCHE : mines_[k] + mines;
}

bool Armes::aSec() const { return obus_[0] + obus_[1] + mines_[0] + mines_[1] == 0; }

void Armes::vider() {
  for (Obus& o : tirs_) o.actif = false;
  for (Mine& m : posees_) m.active = false;
  for (Explosion& e : explosions_) e.active = false;
  evenements_ = 0;
}

bool Armes::tirer(int k, const Duel& duel) {
  if (obus_[k] <= 0 || recharge_[k] > 0 || duel.cachee(k)) return false;
  for (Obus& o : tirs_) {
    if (o.actif) continue;
    const Voiture& v = duel.voiture(k);
    const float fx = sinf(v.angle), fy = -cosf(v.angle);
    // Part du nez de la voiture (toujours hors du décor) : touche aussi ce qui est tout contre
    o = {v.x + fx * DEMI_LONGUEUR, v.y + fy * DEMI_LONGUEUR, fx * VITESSE_OBUS, fy * VITESSE_OBUS, k, true};
    obus_[k]--;
    recharge_[k] = RECHARGE_CANON_S;
    return true;
  }
  return false;
}

bool Armes::poser(int k, const Duel& duel) {
  if (mines_[k] <= 0 || rechargeMine_[k] > 0 || duel.cachee(k)) return false;
  const Voiture& v = duel.voiture(k);
  const float fx = sinf(v.angle), fy = -cosf(v.angle);
  for (Mine& m : posees_) {
    if (m.active) continue;
    // Derrière la voiture ; contre un obstacle, plus près (au pire sous elle)
    for (float d = DEMI_LONGUEUR + 4; d >= 0; d -= 3) {
      const float x = v.x - fx * d, y = v.y - fy * d;
      if (duel.arene().sorti(x, y) || !duel.arene().libre(x, y)) continue;
      m = {x, y, 0, true};
      mines_[k]--;
      rechargeMine_[k] = RECHARGE_MINE_S;
      return true;
    }
    return false;
  }
  return false;
}

int Armes::minesPosees(Place* sortie) const {
  int n = 0;
  for (const Mine& m : posees_)
    if (m.active) sortie[n].x = m.x, sortie[n++].y = m.y;
  return n;
}

void Armes::animer(float dt) {
  for (Explosion& e : explosions_)
    if (e.active && (e.age += dt) >= DUREE_EXPLOSION_S) e.active = false;
}

void Armes::detruire(float x, float y) {
  for (Explosion& e : explosions_) e.active = false;
  static const float ECLATS[6][3] = {{0, 0, 0}, {-6, -4, 0.1f}, {6, 3, 0.18f}, {3, -7, 0.28f}, {-4, 6, 0.36f}, {0, 0, 0.46f}};
  for (const auto& e : ECLATS) exploser(x + e[0], y + e[1], RAYON_TRACE_MINE, e[2]);
}

void Armes::exploser(float x, float y, int rayonTrace, float retard) {
  Explosion* plusVieille = &explosions_[0];
  for (Explosion& e : explosions_) {
    if (!e.active) {
      plusVieille = &e;
      break;
    }
    if (e.age > plusVieille->age) plusVieille = &e;
  }
  *plusVieille = {x, y, -retard, true, (uint8_t)rayonTrace};
}

uint8_t Armes::actualiser(float dt, const Duel& duel, uint8_t intouchables) {
  evenements_ = 0;
  if (dt > 0.1f) dt = 0.1f;  // comme Duel
  uint8_t touchees = 0;
  for (float& r : recharge_) r = r > dt ? r - dt : 0;
  for (float& r : rechargeMine_) r = r > dt ? r - dt : 0;
  animer(dt);

  for (Obus& o : tirs_) {
    if (!o.actif) continue;
    const int autre = 1 - o.tireur;
    const int pas = (int)ceilf(VITESSE_OBUS * dt);  // 1 px au plus : ne traverse rien
    for (int p = 0; p < pas && o.actif; p++) {
      if (!duel.cachee(autre) && surVoiture(duel.voiture(autre), o.x, o.y, 1)) {
        o.actif = false;
        if (intouchables & (1 << autre)) {
          evenements_ |= EVT_PARE;
        } else {
          touchees |= 1 << autre;
          evenements_ |= EVT_OBUS;
        }
      } else if (arreteObus(duel.arene(), o.x, o.y)) {
        o.actif = false;
        evenements_ |= EVT_IMPACT;
      }
      if (!o.actif) {
        exploser(o.x, o.y, RAYON_TRACE_OBUS);
        break;
      }
      o.x += o.vx * dt / pas;
      o.y += o.vy * dt / pas;
    }
  }

  for (Mine& m : posees_) {
    if (!m.active) continue;
    m.age += dt;
    if (m.age < ARMEMENT_MINE_S) continue;
    for (int k = 0; k < 2; k++) {
      if (duel.cachee(k) || (intouchables & (1 << k)) || !surVoiture(duel.voiture(k), m.x, m.y, 1.5f)) continue;
      m.active = false;
      touchees |= 1 << k;
    }
    if (!m.active) {
      evenements_ |= EVT_MINE;
      exploser(m.x, m.y, RAYON_TRACE_MINE);
    }
  }
  return touchees;
}

// ---------- Dessin ----------
void Armes::noircirFond(const Arene& a, uint16_t* fond) {
  for (Explosion& e : explosions_) {
    if (!e.active || e.trace == 0 || e.age < 0) continue;
    const int cx = (int)floorf(e.x - a.x0()), cy = (int)floorf(e.y - a.y0()), r = e.trace;
    e.trace = 0;
    for (int y = cy - r < 0 ? 0 : cy - r; y <= cy + r && y < COTE_ARENE; y++)
      for (int x = cx - r < 0 ? 0 : cx - r; x <= cx + r && x < COTE_ARENE; x++) {
        uint16_t& pixel = fond[y * COTE_ARENE + x];
        if (pixelroad::estEau(pixel)) continue;
        // 1 au centre, 0 au bord ; bord irrégulier (grain propre à chaque pixel)
        const uint32_t grain = ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u) * 2654435761u >> 24;
        const float d = sqrtf((float)((x - cx) * (x - cx) + (y - cy) * (y - cy))) / r + (grain / 255.0f - 0.5f) * 0.4f;
        if (d >= 1) continue;
        // Mélange vers un charbon (jamais tout à fait noir : le sol se devine), sur 32
        const int part = d < 0.45f ? 27 : (int)(27 * (1 - d) / 0.55f);
        const int rouge = pixel >> 11, vert = pixel >> 5 & 63, bleu = pixel & 31;
        uint16_t c = (rouge + (2 - rouge) * part / 32) << 11 | (vert + (4 - vert) * part / 32) << 5 |
                     (bleu + (2 - bleu) * part / 32);
        if (pixelroad::estEau(c)) c ^= 1 << 5;  // ne pas le prendre pour de l'eau (couleurs repères)
        pixel = c;
      }
  }
}

void Armes::dessinerMines(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const {
  for (const Mine& m : posees_) {
    if (!m.active) continue;
    const int x = (int)floorf(m.x) - ox - 2, y = (int)floorf(m.y) - oy - 2;
    rect(image, largeur, hauteur, x + 1, y, 3, 5, SOMBRE);  // disque de 5 px
    rect(image, largeur, hauteur, x, y + 1, 5, 3, SOMBRE);
    // Voyant : gris en attente, puis rouge clignotant
    const bool vif = (int)(m.age * 4) % 2 == 0;
    rect(image, largeur, hauteur, x + 1, y + 1, 3, 3, m.age < ARMEMENT_MINE_S ? GRIS : vif ? ROUGE : 0x7800);
  }
}

void Armes::dessinerTirs(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const {
  for (const Obus& o : tirs_) {
    if (!o.actif) continue;
    // Traînée derrière l'obus
    const int tx = (int)floorf(o.x - o.vx * 0.02f) - ox, ty = (int)floorf(o.y - o.vy * 0.02f) - oy;
    rect(image, largeur, hauteur, tx, ty, 1, 1, ORANGE);
    const int x = (int)floorf(o.x) - ox - 1, y = (int)floorf(o.y) - oy - 1;
    rect(image, largeur, hauteur, x - 1, y - 1, 4, 4, 0);
    rect(image, largeur, hauteur, x, y, 2, 2, JAUNE);
  }
  for (const Explosion& e : explosions_) {
    if (!e.active || e.age < 0) continue;
    const float t = e.age / DUREE_EXPLOSION_S, r = 2 + 6 * sqrtf(t), creux = t > 0.5f ? r * (t - 0.5f) * 1.8f : 0;
    const int cx = (int)floorf(e.x) - ox, cy = (int)floorf(e.y) - oy;
    for (int dy = -8; dy <= 8; dy++)
      for (int dx = -8; dx <= 8; dx++) {
        const float d2 = (float)(dx * dx + dy * dy);
        if (d2 > r * r || d2 < creux * creux) continue;
        const uint16_t couleur = d2 < r * r * 0.2f ? BLANC : d2 < r * r * 0.55f ? JAUNE : t < 0.6f ? ORANGE : ROUGE;
        rect(image, largeur, hauteur, cx + dx, cy + dy, 1, 1, couleur);
      }
  }
}

void Armes::dessinerMunitions(uint16_t* image, int largeur, int hauteur) const {
  constexpr int CADRE_L = 18, Y = 11, CADRE_H = 9;  // même largeur que dessinerScore()
  for (int k = 0; k < 2; k++) {
    const int x0 = k == 0 ? 0 : largeur - CADRE_L;
    rect(image, largeur, hauteur, x0, Y, CADRE_L, CADRE_H, FOND);
    auto rangee = [&](int nombre, int reste, int pas, int l, int y, int h, uint16_t couleur) {
      for (int n = 0; n < nombre; n++) {
        const int x = k == 0 ? x0 + 2 + n * pas : x0 + CADRE_L - 2 - l - n * pas;
        rect(image, largeur, hauteur, x, y, l, h, n < reste ? couleur : VIDE);
      }
    };
    rangee(OBUS_PAR_MANCHE, obus_[k], 3, 2, Y + 1, 3, JAUNE);
    rangee(MINES_PAR_MANCHE, mines_[k], 5, 3, Y + 5, 3, ROUGE);
  }
}

}  // namespace arenecombat
