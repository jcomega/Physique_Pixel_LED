// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_magasins.h"

#include <cmath>

namespace aventure {

using namespace pixelroad;

namespace {
constexpr int COTE_BLOC = (int)(BLOC_MAGASIN / CASE);  // cases
constexpr int NB_U = 5, NB_COTES = 3;  // endroits le long d'une route ; au-dessus, à droite, à gauche
constexpr int CANDIDATS = COTE_BLOC * COTE_BLOC * NB_U * NB_COTES;
constexpr float BORD_BLOC = 60;  // px : avec le damier, jamais deux magasins à moins de 170 px
constexpr float SOUS_ROUTE = MAGASIN_DEMI_H + 2 * ZONE_DEMI_H + 1;  // de la façade au bord de la route
constexpr int NB_COULEURS = 4;

uint32_t melange(uint32_t a, uint32_t b, uint32_t c) {
  uint32_t h = a * 2654435761u ^ b * 2246822519u ^ c * 3266489917u;
  h ^= h >> 15;
  h *= 2246822519u;
  return h ^ h >> 13;
}
int32_t bloc(float v) { return (int32_t)floorf(v / BLOC_MAGASIN); }
bool batiment(TypeObjet t) { return t == TypeObjet::MAISON || t == TypeObjet::FERME || t == TypeObjet::IMMEUBLE; }
bool chevauche(const Objet& o, float x, float y, float demiL, float demiH) {
  return fabsf(o.x - x) < demiL + o.demiL && fabsf(o.y - y) < demiH + o.demiH;
}
// Comme le château : la façade recouvre arbres et rochers, pas les maisons ; la zone n'a aucun obstacle
bool gene(const Magasin& m, const Objet& o) {
  if (batiment(o.type) && chevauche(o, m.x, m.y, MAGASIN_DEMI_L + 3, MAGASIN_DEMI_H + 3)) return true;
  return o.bloquant && chevauche(o, m.xZone(), m.yZone(), ZONE_DEMI_L + 1, ZONE_DEMI_H);
}
}  // namespace

bool sousLeTank(const Magasin& m, float x, float y, float rayon) {
  const float dx = fmaxf(0, fabsf(x - m.x) - MAGASIN_DEMI_L), dy = fmaxf(0, fabsf(y - m.y) - MAGASIN_DEMI_H);
  return dx * dx + dy * dy < rayon * rayon;  // la même règle que les murs (Decor::libre)
}

void Magasins::commencer(const Monde& monde, float xBase, float yBase, const Lieu* lieux, int nbLieux, const Postes* postes) {
  monde_ = &monde;
  xBase_ = xBase;
  yBase_ = yBase;
  lieux_ = lieux;
  nbLieux_ = lieux ? nbLieux : 0;
  postes_ = postes;
  for (auto& b : blocs_) b.valide = false;
  enCours_ = nullptr;
}

bool Magasins::loinDeTout(float x, float y) const {
  if (hypotf(x - xBase_, y - yBase_) < MAGASIN_LOIN_BASE) return false;
  for (int k = 0; k < nbLieux_; k++)
    if (hypotf(x - lieux_[k].x, y - lieux_[k].y) < MAGASIN_LOIN_LIEU) return false;
  if (postes_)
    for (int k = 0; k < postes_->nb(); k++)
      if (hypotf(x - postes_->poste(k).x, y - postes_->poste(k).y) < MAGASIN_LOIN_POSTE) return false;
  return true;
}

// Façade : ni eau ni route ; zone : pas d'eau (la route peut la mordre)
bool Magasins::solLibre(float x, float y) const {
  for (float v = y - MAGASIN_DEMI_H; v <= y + MAGASIN_DEMI_H + 0.5f; v += 3.4f)
    for (float u = x - MAGASIN_DEMI_L; u <= x + MAGASIN_DEMI_L + 0.5f; u += 3.8f) {
      const Sol s = monde_->sol(u, v);
      if (s == Sol::EAU || estRoute(s)) return false;
    }
  const float zy = y + MAGASIN_DEMI_H + ZONE_DEMI_H;
  for (float v = zy - ZONE_DEMI_H; v <= zy + ZONE_DEMI_H; v += 6)
    for (float u = x - ZONE_DEMI_L; u <= x + ZONE_DEMI_L; u += 6.5f) {
      const Sol s = monde_->sol(u, v);
      if (s == Sol::EAU || s == Sol::PONT) return false;
    }
  return true;
}

// Un bout de la recherche d'un bloc : des candidats écartés d'un coup d'œil, puis un examen du sol ou une case d'objets
bool Magasins::avancer(Bloc& b) {
  const uint32_t graine = monde_->graine();
  if (case_ < 0) {
    for (; candidat_ < CANDIDATS; candidat_++) {
      // Les routes de chaque case du bloc, dans un ordre propre au bloc (7 et 16 sont premiers entre eux)
      const uint32_t h = melange(graine, (uint32_t)b.i, (uint32_t)b.j);
      const int c = (int)((h + (candidat_ / (NB_U * NB_COTES)) * 7u) % (COTE_BLOC * COTE_BLOC));
      const int cote = candidat_ / NB_U % NB_COTES;  // 0 : au-dessus d'une route qui va de côté
      Route r;
      if (!monde_->route(b.i * COTE_BLOC + c % COTE_BLOC, b.j * COTE_BLOC + c / COTE_BLOC, cote ? VERTICALE : HORIZONTALE, r))
        continue;
      const float us[NB_U] = {0.5f, 0.42f, 0.58f, 0.34f, 0.66f};
      float x, y;
      Monde::point(r, us[candidat_ % NB_U], x, y);
      if (cote) {  // à côté d'une route qui monte : la zone est à quelques px de son bord
        x += (cote == 1 ? 1 : -1) * (r.largeur / 2 + MAGASIN_DEMI_L + 2);
        y -= MAGASIN_DEMI_H;
      } else {
        y -= r.largeur / 2 + SOUS_ROUTE;
      }
      x = floorf(x);
      y = floorf(y);
      const float dx = x - b.i * BLOC_MAGASIN, dy = y - b.j * BLOC_MAGASIN;
      if (dx < BORD_BLOC || dy < BORD_BLOC || dx > BLOC_MAGASIN - BORD_BLOC || dy > BLOC_MAGASIN - BORD_BLOC) continue;
      if (!loinDeTout(x, y)) continue;
      candidat_++;
      if (solLibre(x, y)) {
        essai_.x = x;
        essai_.y = y;
        essai_.couleurs = (uint8_t)(melange(graine, (uint32_t)b.i, (uint32_t)b.j) >> 8) % NB_COULEURS;
        case_ = 0;
      }
      return true;
    }
    b.fini = true;  // aucune place dans ce bloc
    return false;
  }
  const float x0 = essai_.x - MAGASIN_DEMI_L - 3, x1 = essai_.x + MAGASIN_DEMI_L + 3;
  const float y0 = essai_.y - MAGASIN_DEMI_H - 3, y1 = essai_.yZone() + ZONE_DEMI_H;
  const int32_t i0 = (int32_t)floorf(x0 / CASE), j0 = (int32_t)floorf(y0 / CASE);
  const int large = (int32_t)floorf(x1 / CASE) - i0 + 1, haut = (int32_t)floorf(y1 / CASE) - j0 + 1;
  Objet o[MAX_OBJETS];
  const int n = monde_->objets(i0 + case_ % large, j0 + case_ / large, o);
  for (int k = 0; k < n; k++)
    if (gene(essai_, o[k])) {
      case_ = -1;  // candidat suivant
      return true;
    }
  if (++case_ < large * haut) return true;
  case_ = -1;
  b.magasin = essai_;
  b.trouve = b.fini = true;
  return false;
}

bool Magasins::suivre(float x, float y) {
  if (!monde_) return false;
  const int32_t ci = bloc(x), cj = bloc(y);
  auto voisin = [ci, cj](const Bloc& b) { return b.i >= ci - 1 && b.i <= ci + 1 && b.j >= cj - 1 && b.j <= cj + 1; };
  if (enCours_ && !voisin(*enCours_)) {  // parti ailleurs : abandonné
    enCours_->valide = false;
    enCours_ = nullptr;
  }
  if (!enCours_) {
    static constexpr int8_t ORDRE[9][2] = {{0, 0}, {0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
    for (const auto& d : ORDRE) {
      const int32_t i = ci + d[0], j = cj + d[1];
      Bloc& b = blocs_[place(i, j)];
      if (b.valide && b.i == i && b.j == j && b.fini) continue;
      b = Bloc();
      b.i = i;
      b.j = j;
      b.valide = true;
      if ((i + j) & 1) {  // en damier : un bloc sur deux reste vide
        b.fini = true;
        return true;
      }
      enCours_ = &b;
      candidat_ = 0;
      case_ = -1;
      break;
    }
    if (!enCours_) return false;
  }
  avancer(*enCours_);
  if (enCours_->fini) enCours_ = nullptr;
  return true;
}

int Magasins::proches(float x, float y, float rayon, Magasin* sortie, int max) const {
  int n = 0;
  for (const auto& b : blocs_)
    if (n < max && b.valide && b.trouve && hypotf(b.magasin.x - x, b.magasin.y - y) <= rayon) sortie[n++] = b.magasin;
  return n;
}

// ---------- Dessin (modèle « grand magasin » choisi le 2026-12-26) ----------
namespace {
constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }
constexpr uint16_t NOIR = rgb(28, 26, 26), BLANC = rgb(250, 250, 245), OR = rgb(255, 205, 40), OR_CLAIR = rgb(255, 240, 150),
                   VITRE = rgb(255, 236, 150), VITRE_PORTE = rgb(150, 220, 255), ENSEIGNE = rgb(30, 34, 70),
                   LETTRES = rgb(255, 240, 120), DALLE = rgb(190, 180, 150), DALLE_SOMBRE = rgb(158, 148, 120);
constexpr uint16_t ROUGE = rgb(235, 50, 50), ORANGE = rgb(255, 140, 30), JAUNE = rgb(255, 215, 50), VERT = rgb(60, 195, 75),
                   BLEU = rgb(50, 120, 240), ROSE = rgb(250, 100, 180), VIOLET = rgb(150, 80, 220);
constexpr uint16_t ARC[6] = {ROUGE, ORANGE, JAUNE, VERT, BLEU, VIOLET};
struct Couleurs {
  uint16_t mur, soubassement, porte, toit;
};
constexpr Couleurs COULEURS[NB_COULEURS] = {{rgb(150, 225, 250), rgb(105, 180, 215), ROSE, rgb(235, 90, 90)},
                                            {rgb(255, 170, 200), rgb(225, 125, 165), VERT, rgb(80, 200, 150)},
                                            {rgb(255, 225, 120), rgb(225, 180, 80), BLEU, rgb(60, 150, 230)},
                                            {rgb(190, 240, 150), rgb(140, 200, 105), ROUGE, rgb(165, 100, 225)}};
// Lettres de 3 x 5 px, une ligne par groupe de 3 bits, de haut en bas
constexpr uint16_t M = 0x5FED, A = 0x2BED, G = 0x396B, S = 0x388E, I = 0x7497, N = 0x6B6D;
constexpr uint16_t MAGASIN[7] = {M, A, G, A, S, I, N};

// (u, v) = (0, 0) au coin haut gauche de la façade de 38 x 34 px
struct Pinceau {
  uint16_t* image;
  int largeur, hauteur, x0, y0;
  bool dedans(int x, int y) const { return x >= 0 && x < largeur && y >= 0 && y < hauteur; }
  void point(int u, int v, uint16_t c) {
    if (dedans(x0 + u, y0 + v)) image[(y0 + v) * largeur + x0 + u] = c;
  }
  void ombrer(int u, int v) {
    if (!dedans(x0 + u, y0 + v)) return;
    uint16_t& p = image[(y0 + v) * largeur + x0 + u];
    p = (p >> 1) & 0x7BEF;
  }
  void rect(int u, int v, int l, int h, uint16_t c) {
    for (int b = 0; b < h; b++)
      for (int a = 0; a < l; a++) point(u + a, v + b, c);
  }
  void cadre(int u, int v, int l, int h, uint16_t c) {
    rect(u, v, l, 1, c);
    rect(u, v + h - 1, l, 1, c);
    rect(u, v, 1, h, c);
    rect(u + l - 1, v, 1, h, c);
  }
};

void zone(Pinceau& p) {
  const int L = (int)ZONE_DEMI_L, H = (int)ZONE_DEMI_H, cx = (int)MAGASIN_DEMI_L, cy = 2 * (int)MAGASIN_DEMI_H + H;
  for (int v = -H; v <= H; v++)
    for (int u = -L; u <= L; u++) {
      const float d = (float)(u * u) / (L * L) + (float)(v * v) / (H * H);
      if (d > 1) continue;
      p.point(cx + u, cy + v,
              d > 0.74f ? ((u + v + 40) / 3 % 2 ? OR : OR_CLAIR) : ((u + 40) / 4 + (v + 40) / 4) % 2 ? DALLE : DALLE_SOMBRE);
    }
}

void vitrine(Pinceau& p, int u, int v) {
  p.rect(u, v, 12, 9, VITRE);
  p.cadre(u, v, 12, 9, NOIR);
  p.rect(u + 1, v + 1, 2, 1, BLANC);
  const uint16_t objets[3] = {ROUGE, VERT, BLEU};
  for (int k = 0; k < 3; k++) {
    p.rect(u + 2 + 3 * k, v + 6, 1, 2, objets[k]);
    p.point(u + 3 + 3 * k, v + 7, objets[k]);
  }
}

void facade(Pinceau& p, const Couleurs& c) {
  for (int v = 4; v < 37; v++)  // ombre portée, vers le bas à droite comme le décor
    for (int u = 38; u < 43; u++) p.ombrer(u, v);
  p.rect(0, 0, 38, 34, c.mur);
  p.cadre(0, 0, 38, 34, NOIR);
  p.rect(1, 1, 36, 3, c.toit);
  for (int k = 0; k < 12; k++) p.rect(1 + 3 * k, 4, 3, 1, ARC[k % 6]);  // guirlande
  p.rect(3, 6, 32, 9, ENSEIGNE);
  p.cadre(3, 6, 32, 9, OR);
  for (int k = 0; k < 7; k++)
    for (int b = 0; b < 15; b++)
      if (MAGASIN[k] >> (14 - b) & 1) p.point(6 + 4 * k + b % 3, 8 + b / 3, LETTRES);
  vitrine(p, 2, 22);
  vitrine(p, 24, 22);
  p.rect(15, 21, 8, 13, c.porte);
  p.cadre(15, 21, 8, 13, NOIR);
  p.rect(17, 23, 4, 5, VITRE_PORTE);
  p.point(20, 29, OR);
  p.rect(1, 31, 14, 2, c.soubassement);
  p.rect(23, 31, 14, 2, c.soubassement);
  for (int u = 0; u < 36; u++) {  // auvent rayé à festons
    const int bas = u % 3 == 0 || u % 3 == 2 ? 3 : 4;
    p.rect(1 + u, 16, 1, bas, ARC[u / 3 % 6]);
    p.point(1 + u, 16 + bas, NOIR);
    p.point(1 + u, 15, NOIR);
  }
}
}  // namespace

void Magasins::dessiner(uint16_t* image, int L, int H, int32_t ox, int32_t oy) const {
  for (const auto& b : blocs_) {
    if (!b.valide || !b.trouve) continue;
    const int x0 = (int)b.magasin.x - (int)MAGASIN_DEMI_L - ox, y0 = (int)b.magasin.y - (int)MAGASIN_DEMI_H - oy;
    if (x0 > L || y0 > H || x0 < -48 || y0 < -56) continue;
    Pinceau p{image, L, H, x0, y0};
    zone(p);
    facade(p, COULEURS[b.magasin.couleurs % NB_COULEURS]);
  }
}

}  // namespace aventure
