// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "tuiles.h"

#include <cmath>
#include <initializer_list>
#include <cstring>

#include "bruit.h"
#include "nuit.h"

namespace pixelroad {

namespace {
constexpr uint32_t SEL_GRAIN = 900, SEL_TOIT = 901;  // hasard du dessin (indépendant du monde)

// Couleurs d'un sol : teinte de base, nuance sombre, nuance claire, bord (contact avec un autre sol),
// traces de pneus légère et de gomme
struct Teintes {
  uint16_t base, sombre, clair, bord, legere, gomme;
};
const Teintes TEINTES[] = {
    {rgb565(72, 74, 80), rgb565(64, 66, 72), rgb565(82, 84, 90), rgb565(205, 200, 175), rgb565(50, 50, 56), rgb565(22, 22, 24)},        // GRANDE_ROUTE
    {rgb565(90, 92, 98), rgb565(82, 84, 90), rgb565(100, 102, 106), rgb565(170, 168, 150), rgb565(62, 62, 68), rgb565(28, 28, 30)},     // ROUTE
    {rgb565(173, 135, 91), rgb565(160, 124, 82), rgb565(186, 148, 100), rgb565(137, 107, 73), rgb565(128, 94, 58), rgb565(100, 72, 44)},  // CHEMIN
    {rgb565(150, 118, 84), rgb565(132, 102, 72), rgb565(162, 130, 94), rgb565(70, 55, 40), rgb565(132, 102, 72), rgb565(132, 102, 72)},     // PONT
    {rgb565(165, 165, 158), rgb565(150, 150, 145), rgb565(178, 178, 170), rgb565(140, 140, 135), rgb565(120, 120, 116), rgb565(80, 80, 82)},  // BETON
    {rgb565(85, 125, 75), rgb565(74, 114, 67), rgb565(94, 134, 80), rgb565(85, 125, 75), rgb565(58, 86, 46), rgb565(50, 70, 40)},       // HERBE
    {rgb565(176, 160, 72), rgb565(150, 136, 58), rgb565(190, 174, 84), rgb565(150, 136, 58), rgb565(122, 104, 44), rgb565(96, 82, 36)},   // CHAMP
    {rgb565(120, 95, 60), rgb565(106, 84, 53), rgb565(134, 107, 68), rgb565(106, 84, 53), rgb565(82, 62, 38), rgb565(66, 48, 30)},      // TERRE
    {rgb565(220, 200, 140), rgb565(206, 186, 128), rgb565(230, 212, 154), rgb565(206, 186, 128), rgb565(178, 152, 96), rgb565(150, 126, 80)},  // SABLE
    {rgb565(235, 240, 245), rgb565(218, 226, 238), rgb565(248, 250, 252), rgb565(218, 226, 238), rgb565(170, 182, 204), rgb565(146, 158, 184)},  // NEIGE
    {rgb565(170, 210, 230), rgb565(154, 198, 222), rgb565(200, 228, 240), rgb565(236, 246, 252), rgb565(126, 170, 200), rgb565(106, 148, 184)},  // GLACE
    {rgb565(40, 99, 123), rgb565(35, 89, 112), rgb565(58, 124, 140), rgb565(80, 150, 160), rgb565(40, 99, 123), rgb565(40, 99, 123)},     // EAU
};

// Peinture d'une tuile : pixels locaux (0..CASE-1), coupés au bord
struct Pinceau {
  uint16_t* p;
  void point(int x, int y, uint16_t c) const {
    if (x >= 0 && y >= 0 && x < CASE && y < CASE) p[y * CASE + x] = c;
  }
  // Disque de centre (cx, cy) et rayon r (pixels dont le centre est dedans)
  void disque(float cx, float cy, float r, uint16_t c) const {
    const int x0 = (int)floorf(cx - r), x1 = (int)ceilf(cx + r), y0 = (int)floorf(cy - r), y1 = (int)ceilf(cy + r);
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        if (dx * dx + dy * dy <= r * r) point(x, y, c);
      }
  }
  // Rectangle de pixels [x0, x1[ x [y0, y1[
  void rect(int x0, int y0, int x1, int y1, uint16_t c) const {
    for (int y = y0; y < y1; y++)
      for (int x = x0; x < x1; x++) point(x, y, c);
  }
};

// Couleurs du décor, par variante (0 à 3)
const uint16_t FEUILLAGE[4][3] = {  // contour, feuillage, reflet
    {rgb565(30, 72, 38), rgb565(56, 116, 52), rgb565(98, 152, 74)},
    {rgb565(34, 80, 40), rgb565(66, 128, 56), rgb565(112, 164, 80)},
    {rgb565(28, 66, 36), rgb565(50, 104, 48), rgb565(88, 140, 66)},
    {rgb565(60, 70, 30), rgb565(120, 120, 50), rgb565(170, 160, 70)},  // arbre jauni
};
const uint16_t TOITS[4][3] = {  // contour, pan éclairé, pan à l'ombre
    {rgb565(110, 48, 40), rgb565(201, 105, 73), rgb565(150, 70, 55)},   // tuiles rouges
    {rgb565(70, 52, 40), rgb565(150, 110, 80), rgb565(112, 80, 60)},    // brun
    {rgb565(50, 56, 66), rgb565(110, 120, 135), rgb565(80, 88, 100)},   // ardoise
    {rgb565(40, 60, 90), rgb565(80, 120, 170), rgb565(60, 90, 130)},    // bleu
};

// Phase des vagues (0 à 3) d'un pixel d'eau : bandes en biais légèrement ondulées, quelques
// pixels décalés (grain h) pour casser la régularité
int phaseEau(int32_t x, int32_t y, uint32_t h) {
  const int32_t ondule = ((y >> 3) & 1) ? (y & 7) : 7 - (y & 7);  // dent de scie douce, 0 à 7
  const int32_t v = x + 2 * y + ondule + (h < 3 ? 3 : 0);
  return (int)((v >= 0 ? v / 5 : -((-v + 4) / 5)) & 3);
}

// Pixel dans l'ombre d'un objet : r, g, b x 0,55
uint16_t ombrer(uint16_t c) {
  return (uint16_t)(((((c >> 11) & 31) * 35 / 64) << 11) | ((((c >> 5) & 63) * 35 / 64) << 5) | ((c & 31) * 35 / 64));
}

// Buisson debout : contour, feuillage
constexpr uint16_t BUISSON_SOMBRE = rgb565(52, 104, 52), BUISSON_CLAIR = rgb565(84, 148, 70);

// Cactus debout : pixel (dx, dy) par rapport à son coin (floor du centre) dans sa silhouette
bool dansCactus(int dx, int dy) { return (dx >= -1 && dx < 2 && dy >= -2 && dy < 3) || (dx >= -2 && dx < 3 && dy >= -1 && dy < 1); }

// Longueur de l'ombre (px) : 0,8 x la hauteur, au moins 1 (buissons compris), au plus 8
int longueurOmbre(const Objet& o) {
  const int l = (int)lroundf(o.hauteur * 0.8f);
  return l < 1 ? 1 : l > 8 ? 8 : l;
}

// Couleur du sol au pixel x de la ligne de sols (sols de la tuile, marge comprise : ligne[x - COTE_SOL] est
// au-dessus), au point (wx, wy) du monde : nuances au hasard (grain), sillons, bords des routes et de l'eau
uint16_t couleurSol(uint32_t graine, const uint8_t* ligne, int x, int32_t wx, int32_t wy) {
  const Sol s = (Sol)ligne[x];
  const Teintes& t = TEINTES[(int)s];
  const uint32_t h = hacher(graine, wx, wy, SEL_GRAIN) & 31;
  uint16_t c = h < 5 ? t.sombre : h < 8 ? t.clair : t.base;
  if (s == Sol::CHAMP && (wy & 3) == 0) c = t.sombre;          // sillons
  if (s == Sol::PONT && ((wx + wy) & 3) == 0) c = t.sombre;  // planches
  if (s == Sol::EAU && h == 31 && (hacher(graine, wx, wy, SEL_GRAIN + 1) & 3) == 0) c = rgb565(138, 203, 192);
  // Bord : un voisin (4 directions) d'un autre genre de sol
  const Sol n[4] = {(Sol)ligne[x - COTE_SOL], (Sol)ligne[x + COTE_SOL], (Sol)ligne[x - 1], (Sol)ligne[x + 1]};
  bool bord = false;
  for (Sol v : n) {
    if (estRoute(s) && s != Sol::PONT) bord |= !estRoute(v);
    else if (s == Sol::PONT) bord |= v == Sol::EAU || v == Sol::GLACE;  // garde-corps
    else if (s == Sol::EAU || s == Sol::GLACE) bord |= v != Sol::EAU && v != Sol::GLACE && v != Sol::PONT;
  }
  if (bord) c = t.bord;
  else if (s == Sol::EAU && c != rgb565(138, 203, 192)) c = EAU_REPERE | phaseEau(wx, wy, h);
  return c;
}

void peindreObjet(const Pinceau& pin, const Objet& o, float x, float y, uint32_t graine, int32_t i, int32_t j) {
  const int v = o.variante & 3;
  switch (o.type) {
    case TypeObjet::ARBRE:
      pin.disque(x, y, 3.4f, FEUILLAGE[v][0]);
      pin.disque(x, y, 2.6f, FEUILLAGE[v][1]);
      pin.disque(x - 0.8f, y - 0.8f, 1.3f, FEUILLAGE[v][2]);
      break;
    case TypeObjet::SAPIN: {
      const uint16_t contour = rgb565(18, 52, 40), sapin = rgb565(30, 84, 58), cime = rgb565(52, 112, 72);
      pin.disque(x, y, 3.4f, contour);
      pin.disque(x, y, 2.5f, sapin);
      pin.disque(x, y, 1.3f, cime);
      pin.point((int)floorf(x), (int)floorf(y), v == 3 ? rgb565(240, 244, 248) : rgb565(70, 130, 84));
      break;
    }
    case TypeObjet::CACTUS: {
      const int cx = (int)floorf(x), cy = (int)floorf(y);
      const uint16_t vert = rgb565(70, 150, 70), sombre = rgb565(36, 92, 44);  // silhouette : dansCactus()
      pin.rect(cx - 1, cy - 2, cx + 2, cy + 3, sombre);
      pin.rect(cx - 2, cy - 1, cx + 3, cy + 1, sombre);
      pin.rect(cx, cy - 2, cx + 1, cy + 3, vert);
      pin.rect(cx - 2, cy - 1, cx + 3, cy, vert);
      break;
    }
    case TypeObjet::ROCHER:
      pin.disque(x, y, 3.6f, rgb565(96, 96, 92));
      pin.disque(x - 0.4f, y - 0.4f, 2.8f, rgb565(132, 132, 126));
      pin.disque(x - 1.2f, y - 1.2f, 1.2f, rgb565(170, 170, 164));
      break;
    case TypeObjet::BUISSON:
      pin.disque(x, y, 2.6f, BUISSON_SOMBRE);
      pin.disque(x - 0.6f, y - 0.6f, 1.6f, BUISSON_CLAIR);
      break;
    case TypeObjet::MEULE:
      pin.disque(x, y, 3.6f, rgb565(160, 128, 56));
      pin.disque(x, y, 2.8f, rgb565(214, 184, 92));
      pin.disque(x, y, 1.6f, rgb565(190, 158, 72));
      pin.disque(x, y, 0.8f, rgb565(232, 206, 120));
      break;
    case TypeObjet::MAISON:
    case TypeObjet::FERME: {
      // Faux relief : toit à deux pans (faîte horizontal) en haut, façade visible en bas (lumière du
      // haut à gauche, on voit le mur sud) ; la ferme est en tuiles rouges
      const uint16_t* t = TOITS[o.type == TypeObjet::FERME ? 0 : v];
      const int x0 = (int)lroundf(x - o.demiL), x1 = (int)lroundf(x + o.demiL);
      const int y0 = (int)lroundf(y - o.demiH), y1 = (int)lroundf(y + o.demiH);
      const int facade = o.hauteur >= 5 ? 3 : 2, bas = y1 - facade;  // toit : [y0, bas[
      const int faite = (y0 + bas) / 2;
      pin.rect(x0, y0, x1, bas, t[0]);
      pin.rect(x0 + 1, y0 + 1, x1 - 1, faite, t[1]);
      pin.rect(x0 + 1, faite + 1, x1 - 1, bas - 1, t[2]);
      const uint16_t mur = o.type == TypeObjet::FERME ? rgb565(150, 96, 64) : rgb565(196, 178, 146);
      pin.rect(x0, bas, x1, y1, mur);
      pin.rect(x0, y1 - 1, x1, y1, rgb565(110, 96, 80));  // pied du mur
      const int porte = (x0 + x1) / 2;
      pin.rect(porte, bas, porte + (o.type == TypeObjet::FERME ? 3 : 1), y1, rgb565(90, 60, 44));
      if (o.type == TypeObjet::MAISON) {
        pin.point(x0 + 2, bas, FENETRE_MAISON);
        pin.point(x1 - 3, bas, FENETRE_MAISON);
        const int cx = x0 + 2 + (int)(hacher(graine, i, j, SEL_TOIT + (uint32_t)x) % (uint32_t)(x1 - x0 - 4));
        pin.rect(cx, faite - 3, cx + 2, faite - 1, rgb565(90, 60, 50));  // cheminée
      }
      break;
    }
    case TypeObjet::IMMEUBLE: {
      // Toit plat (rebord, terrasse, blocs techniques) en haut, façade avec rangées de fenêtres en bas
      static const uint16_t TERRASSE[4] = {rgb565(128, 128, 140), rgb565(150, 140, 125), rgb565(110, 118, 128),
                                           rgb565(140, 132, 150)};
      const int x0 = (int)lroundf(x - o.demiL), x1 = (int)lroundf(x + o.demiL);
      const int y0 = (int)lroundf(y - o.demiH), y1 = (int)lroundf(y + o.demiH);
      const int facade = o.hauteur / 2, bas = y1 - facade;
      pin.rect(x0, y0, x1, bas, rgb565(60, 62, 70));
      pin.rect(x0 + 1, y0 + 1, x1 - 1, bas - 1, TERRASSE[v]);
      for (int k = 0; k < 2; k++) {
        const uint32_t h = hacher(graine, i, j, SEL_TOIT + 7 * k + (uint32_t)(x * 4));
        const int bx = x0 + 2 + (int)(h % (uint32_t)(x1 - x0 - 5));
        const int by = y0 + 2 + (int)((h >> 8) % (uint32_t)(bas - y0 - 4));
        pin.rect(bx, by, bx + 2, by + 2, rgb565(190, 190, 196));
      }
      pin.rect(x0, bas, x1, y1, rgb565(84, 88, 100));
      for (int fy = bas + 1; fy < y1 - 1; fy += 2)
        for (int fx = x0 + 1; fx < x1 - 1; fx += 2) pin.point(fx, fy, FENETRE_IMMEUBLE);
      pin.rect(x0, y1 - 1, x1, y1, rgb565(50, 52, 60));  // pied
      break;
    }
    default:
      break;
  }
}
}  // namespace

void PeintureTuile::commencer(const Monde& monde, int32_t i, int32_t j, bool nuit) {
  monde_ = &monde;
  nuit_ = nuit;
  i_ = i;
  j_ = j;
  etape_ = SOL;
  ligne_ = voisine_ = objet_ = 0;
  nbObjets_ = -1;
  memset(masque_, 0, sizeof(masque_));
}

bool PeintureTuile::morceau(const uint8_t* sols, uint16_t* pixels) {
  if (etape_ == FINIE) return true;
  const uint32_t graine = monde_->graine();
  const int32_t ox = i_ * CASE, oy = j_ * CASE;
  switch (etape_) {
    case SOL: {
      // 1) Sol : nuances au hasard (grain), sillons des champs, bords des routes et de l'eau
      const int fin = ligne_ + LIGNES_PEINTES_PAR_MORCEAU < CASE ? ligne_ + LIGNES_PEINTES_PAR_MORCEAU : CASE;
      for (int y = ligne_; y < fin; y++) {
        const uint8_t* ligne = sols + (y + 1) * COTE_SOL + 1;
        for (int x = 0; x < CASE; x++) {
          const uint16_t c = couleurSol(graine, ligne, x, ox + x, oy + y);
          pixels[y * CASE + x] = c;
        }
      }
      ligne_ = fin;
      if (ligne_ == CASE) etape_ = OMBRES;
      return false;
    }
    case OMBRES: {
      // 2) Ombres portées vers le bas à droite (lumière du haut à gauche), longueur selon la hauteur
      // de l'objet ; aussi celles des objets des cases voisines en haut et à gauche qui débordent
      // ici. Un objet qui projette une ombre dans la tuile par morceau (ceux qui n'y arrivent pas
      // sont passés dans le même morceau)
      while (voisine_ < 4) {
        const int32_t vi = i_ + (voisine_ >> 1) - 1, vj = j_ + (voisine_ & 1) - 1;  // ordre d'origine : di puis dj
        if (nbObjets_ < 0) {
          nbObjets_ = monde_->objets(vi, vj, objets_);
          objet_ = 0;
        }
        while (objet_ < nbObjets_) {
          const Objet& o = objets_[objet_++];
          const float cx = o.x - ox, cy = o.y - oy;
          const int longueur = longueurOmbre(o);
          if (cx + o.demiL + longueur < 0 || cy + o.demiH + longueur < 0) continue;  // n'atteint pas la tuile
          for (int d = 1; d <= longueur; d++) {
            const float sx = cx + d, sy = cy + d;
            const int x0 = (int)floorf(sx - o.demiL), x1 = (int)ceilf(sx + o.demiL);
            const int y0 = (int)floorf(sy - o.demiH), y1 = (int)ceilf(sy + o.demiH);
            for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < CASE; y++)
              for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < CASE; x++) {
                const float dx = x + 0.5f - sx, dy = y + 0.5f - sy;
                const bool dedans = o.rond ? dx * dx + dy * dy <= o.demiL * o.demiL
                                           : fabsf(dx) <= o.demiL && fabsf(dy) <= o.demiH;
                if (dedans) masque_[(y * CASE + x) >> 3] |= (uint8_t)(1 << (x & 7));
              }
          }
          return false;
        }
        voisine_++;
        nbObjets_ = -1;
      }
      etape_ = ASSOMBRIR;
      return false;
    }
    case ASSOMBRIR:
      for (int p = 0; p < CASE * CASE; p++)
        if (masque_[p >> 3] & (1 << (p & 7))) {
          pixels[p] = ombrer(pixels[p]);
        }
      etape_ = DECOR;
      nbObjets_ = -1;
      return false;
    case DECOR: {
      // 3) Décor : un objet par morceau
      if (nbObjets_ < 0) {
        nbObjets_ = monde_->objets(i_, j_, objets_);
        objet_ = 0;
      }
      if (objet_ < nbObjets_) {
        const Objet& o = objets_[objet_++];
        peindreObjet(Pinceau{pixels}, o, o.x - ox, o.y - oy, graine, i_, j_);
      }
      if (objet_ < nbObjets_) return false;
      etape_ = nuit_ ? NUIT : FINIE;
      return !nuit_;
    }
    case NUIT:
      // 4) Nuit : tout assombri (l'eau garde ses repères), fenêtres allumées ou éteintes
      for (int p = 0; p < CASE * CASE; p++) {
        const uint16_t c = pixels[p];
        if (estEau(c)) continue;
        pixels[p] = c == FENETRE_MAISON || c == FENETRE_IMMEUBLE ? fenetreDeNuit(ox + p % CASE, oy + p / CASE, graine)
                                                                 : enNuit(c);
      }
      etape_ = FINIE;
      return true;
    case FINIE:
      break;
  }
  return true;
}

void peindreTuile(const Monde& monde, int32_t i, int32_t j, const uint8_t* sols, uint16_t* pixels, bool nuit) {
  PeintureTuile p;
  p.commencer(monde, i, j, nuit);
  while (!p.morceau(sols, pixels)) {
  }
}

// ---------- Tuiles ----------
size_t Tuiles::tailleMemoire() { return sizeof(Tuile) * NB_TUILES; }

void Tuiles::initialiser(const Monde* monde, void* memoire) {
  monde_ = monde;
  tuiles_ = static_cast<Tuile*>(memoire);
  vider();
}

void Tuiles::vider() {
  if (!tuiles_) return;
  for (int k = 0; k < NB_TUILES; k++) tuiles_[k].etape = LIBRE;
  peinture_.abandonner();
  nbEcrases_ = prochainEcrase_ = 0;
  nbRuines_ = prochaineRuine_ = 0;
}

void Tuiles::nuit(bool nuit) {
  if (nuit == nuit_) return;
  nuit_ = nuit;
  vider();
}

void Tuiles::fenetre(int32_t ci, int32_t cj) {
  ci_ = ci;
  cj_ = cj;
}

bool Tuiles::dansFenetre(int32_t i, int32_t j) const {
  return i >= ci_ - RAYON_FENETRE && i <= ci_ + RAYON_FENETRE && j >= cj_ - RAYON_FENETRE && j <= cj_ + RAYON_FENETRE;
}

Tuiles::Tuile* Tuiles::trouver(int32_t i, int32_t j) const {
  if (!tuiles_) return nullptr;
  for (int k = 0; k < NB_TUILES; k++) {
    Tuile& t = tuiles_[k];
    if (t.etape != LIBRE && t.i == i && t.j == j) return &t;
  }
  return nullptr;
}

Tuiles::Tuile* Tuiles::place(int32_t i, int32_t j) {
  if (!tuiles_) return nullptr;
  // Un emplacement libre, sinon la tuile hors de la fenêtre la plus éloignée de son centre
  Tuile* choix = nullptr;
  int32_t loin = -1;
  for (int k = 0; k < NB_TUILES; k++) {
    Tuile& t = tuiles_[k];
    if (t.etape == LIBRE) { choix = &t; break; }
    if (dansFenetre(t.i, t.j)) continue;
    const int32_t di = t.i - ci_, dj = t.j - cj_;
    const int32_t d = (di < 0 ? -di : di) + (dj < 0 ? -dj : dj);
    if (d > loin) { loin = d; choix = &t; }
  }
  if (!choix) choix = &tuiles_[0];  // ne devrait pas arriver (fenêtre = nombre de tuiles)
  choix->i = i;
  choix->j = j;
  choix->etape = 0;
  if (peinture_.pour(i, j)) peinture_.abandonner();  // tuile reprise depuis le début : sa peinture aussi
  return choix;
}

void Tuiles::morceau(Tuile& t) {
  if (t.etape < COTE_SOL) {
    // Lignes de sol (marge de 1 px : ligne 0 = y du monde j * CASE - 1), au centre des pixels
    const float x0 = t.i * (float)CASE - 1 + 0.5f, y0 = t.j * (float)CASE - 1 + 0.5f;
    const int fin = t.etape + LIGNES_PAR_MORCEAU < COTE_SOL ? t.etape + LIGNES_PAR_MORCEAU : COTE_SOL;
    if (!zone_.prete(*monde_, x0, y0)) zone_.preparer(*monde_, x0, y0, COTE_SOL, COTE_SOL);
    zone_.lignes(t.etape, fin, t.sols + t.etape * COTE_SOL);
    t.etape = (int16_t)fin;
  } else {
    // Peinture : un morceau (commencée ici si ce n'est pas la peinture en cours)
    if (!peinture_.pour(t.i, t.j)) peinture_.commencer(*monde_, t.i, t.j, nuit_);
    if (!peinture_.morceau(t.sols, t.pixels)) return;
    t.eau = false;
    for (int p = 0; p < CASE * CASE && !t.eau; p++) t.eau = estEau(t.pixels[p]);
    t.etape = PRETE;
    nbFinies_++;
    reprendreEcrases(t);
  }
}

void marquerSol(uint16_t& p, Sol s, GenreTrace genre, bool nuit) {
  if (s == Sol::EAU || s == Sol::PONT || genre == GenreTrace::AUCUNE) return;
  const Teintes& te = TEINTES[(int)s];
  // La nuit, les mêmes couleurs passées en nuit
  auto vu = [nuit](uint16_t c) { return nuit ? enNuit(c) : c; };
  // Seulement le sol nu (ses nuances, son bord ou une trace déjà là) : ni décor, ni ombre
  if (p == vu(te.base) || p == vu(te.sombre) || p == vu(te.clair) || p == vu(te.bord) || p == vu(te.legere) ||
      p == vu(te.gomme))
    p = vu(genre == GenreTrace::GOMME ? te.gomme : te.legere);
}

void noircirPixel(uint16_t& pixel, int gx, int gy, int dx, int dy, int r) {
  if (estEau(pixel)) return;
  // 1 au centre, 0 au bord ; bord irrégulier (grain propre à chaque pixel)
  const uint32_t grain = ((uint32_t)gx * 73856093u ^ (uint32_t)gy * 19349663u) * 2654435761u >> 24;
  const float d = sqrtf((float)(dx * dx + dy * dy)) / r + (grain / 255.0f - 0.5f) * 0.4f;
  if (d >= 1) return;
  // Mélange vers un charbon (jamais tout à fait noir : le sol se devine), sur 32
  const int part = d < 0.45f ? 27 : (int)(27 * (1 - d) / 0.55f);
  const int rouge = pixel >> 11, vert = pixel >> 5 & 63, bleu = pixel & 31;
  uint16_t c = (rouge + (2 - rouge) * part / 32) << 11 | (vert + (4 - vert) * part / 32) << 5 |
               (bleu + (2 - bleu) * part / 32);
  if (estEau(c)) c ^= 1 << 5;  // ne pas le prendre pour de l'eau (couleurs repères)
  pixel = c;
}

void Tuiles::noircir(float x, float y, int r) {
  const int32_t cx = (int32_t)floorf(x), cy = (int32_t)floorf(y);
  for (int32_t wy = cy - r; wy <= cy + r; wy++)
    for (int32_t wx = cx - r; wx <= cx + r; wx++) {
      const int32_t i = wx >= 0 ? wx / CASE : -((-wx + CASE - 1) / CASE);
      const int32_t j = wy >= 0 ? wy / CASE : -((-wy + CASE - 1) / CASE);
      Tuile* t = trouver(i, j);
      if (!t || t->etape != PRETE) continue;
      noircirPixel(t->pixels[(wy - j * CASE) * CASE + (wx - i * CASE)], (int)wx, (int)wy, (int)(wx - cx), (int)(wy - cy), r);
    }
}

// Pixel d'un arbre ou d'un sapin debout, à sa couleur (vu : version de nuit comprise)
template <class Vu>
bool couleurArbre(uint16_t p, Vu vu) {
  for (int v = 0; v < 4; v++)
    for (int k = 0; k < 3; k++)
      if (p == vu(FEUILLAGE[v][k])) return true;
  for (uint16_t c : {rgb565(18, 52, 40), rgb565(30, 84, 58), rgb565(52, 112, 72), rgb565(240, 244, 248), rgb565(70, 130, 84)})
    if (p == vu(c)) return true;
  return false;
}

// Cactus écrasé : silhouette et ombre du cactus debout remplacées par le sol (l'ombre seulement là où elle
// assombrit le sol nu : pas celle d'un autre objet ni une trace), puis la galette aplatie. Refaire ne
// change rien. Buisson et arbre : leurs pixels sont reconnus à leur couleur ; l'arbre tombé montre son tronc
void Tuiles::peindreEcrase(float x, float y, TypeObjet type) {
  const bool buisson = type == TypeObjet::BUISSON, arbre = type == TypeObjet::ARBRE || type == TypeObjet::SAPIN;
  const uint16_t tronc = rgb565(122, 82, 48), bout = rgb565(186, 146, 96);
  const int32_t cx = (int32_t)floorf(x), cy = (int32_t)floorf(y);
  const uint32_t graine = monde_->graine();
  auto vu = [this](uint16_t c) { return nuit_ ? enNuit(c) : c; };
  // Galette : deux rangées vert sombre, quelques taches plus claires (pixels du monde)
  const uint16_t sombre = vu(rgb565(44, 84, 40)), clair = vu(rgb565(92, 132, 62));
  const int32_t avant = arbre ? 4 : 3, apres = arbre ? 7 : 5;  // un arbre et son ombre sont plus grands
  for (int32_t wy = cy - avant; wy <= cy + apres; wy++)
    for (int32_t wx = cx - avant; wx <= cx + apres; wx++) {
      const int32_t i = wx >= 0 ? wx / CASE : -((-wx + CASE - 1) / CASE);
      const int32_t j = wy >= 0 ? wy / CASE : -((-wy + CASE - 1) / CASE);
      Tuile* t = trouver(i, j);
      if (!t || t->etape != PRETE) continue;
      const int lx = (int)(wx - i * CASE), ly = (int)(wy - j * CASE);
      uint16_t& p = t->pixels[ly * CASE + lx];
      const uint16_t sol = couleurSol(graine, t->sols + (ly + 1) * COTE_SOL + 1, lx, wx, wy);
      const int dx = (int)(wx - cx), dy = (int)(wy - cy);
      bool debout = false;
      if (buisson) debout = p == vu(BUISSON_SOMBRE) || p == vu(BUISSON_CLAIR);
      else if (!arbre) debout = dansCactus(dx, dy);
      else if (dx >= -4 && dx <= 4 && dy >= -4 && dy <= 4) debout = couleurArbre(p, vu);
      if (debout || (p == vu(ombrer(sol)) && (buisson || (dx >= -2 && dy >= -2)))) p = vu(sol);
      if (arbre) {  // couché : le tronc, puis le feuillage aplati et déchiqueté, avec son contour sombre
        const bool sapin = type == TypeObjet::SAPIN;
        const uint16_t vert = vu(sapin ? rgb565(30, 84, 58) : rgb565(62, 122, 54));
        const uint16_t pale = vu(sapin ? rgb565(70, 130, 84) : rgb565(112, 164, 80));
        const uint16_t contour = vu(sapin ? rgb565(18, 52, 40) : rgb565(30, 72, 38));
        const int e = (2 * dx - 3) * (2 * dx - 3) * 4 + (2 * dy - 1) * (2 * dy - 1) * 5;  // ovale autour de (1,5 ; 0,5)
        if ((dy == 0 || dy == 1) && dx >= -4 && dx <= 0) p = dx == -4 ? vu(bout) : vu(tronc);
        else if (e <= 150) p = e > 90 ? contour : ((dx * 3 + dy) & 3) == 0 ? pale : vert;
      } else if (dy == 0 && dx >= -2 && dx <= 2) p = (dx & 1) ? clair : sombre;
      else if (dy == 1 && dx >= -1 && dx <= 3) p = dx == 1 ? clair : sombre;
    }
}

void Tuiles::ecraser(float x, float y, TypeObjet type) {
  ecrasesType_[prochainEcrase_] = type;
  ecrasesX_[prochainEcrase_] = x;
  ecrasesY_[prochainEcrase_] = y;
  prochainEcrase_ = (prochainEcrase_ + 1) % MAX_ECRASES;
  if (nbEcrases_ < MAX_ECRASES) nbEcrases_++;
  peindreEcrase(x, y, type);
}

// Maison écroulée : toit et façade remplacés par le sol, des gravats et des bouts de murs ; son ombre effacée.
// Tout vient du sol et de la place du pixel : refaire ne change rien
void Tuiles::peindreRuine(const Objet& o) {
  const int32_t x0 = (int32_t)lroundf(o.x - o.demiL), x1 = (int32_t)lroundf(o.x + o.demiL);
  const int32_t y0 = (int32_t)lroundf(o.y - o.demiH), y1 = (int32_t)lroundf(o.y + o.demiH);
  const int ombre = longueurOmbre(o);
  const uint32_t graine = monde_->graine();
  auto vu = [this](uint16_t c) { return nuit_ ? enNuit(c) : c; };
  const uint16_t pierre = rgb565(150, 142, 132), pierreSombre = rgb565(96, 90, 84), brique = rgb565(150, 88, 64),
                 poutre = rgb565(74, 52, 36), mur = rgb565(188, 172, 144);
  for (int32_t wy = y0; wy < y1 + ombre + 1; wy++)
    for (int32_t wx = x0; wx < x1 + ombre + 1; wx++) {
      const int32_t i = wx >= 0 ? wx / CASE : -((-wx + CASE - 1) / CASE);
      const int32_t j = wy >= 0 ? wy / CASE : -((-wy + CASE - 1) / CASE);
      Tuile* t = trouver(i, j);
      if (!t || t->etape != PRETE) continue;
      const int lx = (int)(wx - i * CASE), ly = (int)(wy - j * CASE);
      uint16_t& p = t->pixels[ly * CASE + lx];
      const uint16_t sol = couleurSol(graine, t->sols + (ly + 1) * COTE_SOL + 1, lx, wx, wy);
      if (wx >= x1 || wy >= y1) {
        if (p == vu(ombrer(sol))) p = vu(sol);
        continue;
      }
      uint32_t h = (uint32_t)wx * 2654435761u ^ (uint32_t)wy * 2246822519u ^ graine;
      h = (h ^ h >> 15) * 3266489917u;
      h ^= h >> 13;
      const bool bord = wx == x0 || wx == x1 - 1 || wy == y0 || wy == y1 - 1;
      uint16_t c = sol;
      if (bord && h % 3 == 0) c = mur;                        // restes de murs
      else if ((wx - x0 == wy - y0 + 2) && h % 4) c = poutre;  // une poutre en travers
      else if (h % 100 < 22) c = pierre;
      else if (h % 100 < 38) c = pierreSombre;
      else if (h % 100 < 48) c = brique;
      p = vu(c);
    }
}

void Tuiles::ruiner(const Objet& maison) {
  ruines_[prochaineRuine_] = maison;
  prochaineRuine_ = (prochaineRuine_ + 1) % MAX_RUINES;
  if (nbRuines_ < MAX_RUINES) nbRuines_++;
  peindreRuine(maison);
}

// Tuile qui vient d'être (re)peinte : ses cactus écrasés le restent
void Tuiles::reprendreEcrases(const Tuile& t) {
  const float x0 = t.i * (float)CASE, y0 = t.j * (float)CASE;
  for (int k = 0; k < nbRuines_; k++) {
    const Objet& o = ruines_[k];
    if (o.x + o.demiL + 10 >= x0 && o.x - o.demiL - 2 < x0 + CASE && o.y + o.demiH + 10 >= y0 && o.y - o.demiH - 2 < y0 + CASE)
      peindreRuine(o);
  }
  for (int k = 0; k < nbEcrases_; k++) {
    const float x = ecrasesX_[k], y = ecrasesY_[k];
    if (x + 8 >= x0 && x - 5 < x0 + CASE && y + 8 >= y0 && y - 5 < y0 + CASE) peindreEcrase(x, y, ecrasesType_[k]);
  }
}

void Tuiles::marquer(float x, float y, GenreTrace genre) {
  const int32_t wx = (int32_t)floorf(x), wy = (int32_t)floorf(y);
  const int32_t i = wx >= 0 ? wx / CASE : -((-wx + CASE - 1) / CASE), j = wy >= 0 ? wy / CASE : -((-wy + CASE - 1) / CASE);
  Tuile* t = trouver(i, j);
  if (!t || t->etape != PRETE || genre == GenreTrace::AUCUNE) return;
  const int lx = wx - i * CASE, ly = wy - j * CASE;
  const Sol s = (Sol)t->sols[(ly + 1) * COTE_SOL + lx + 1];
  marquerSol(t->pixels[ly * CASE + lx], s, genre, nuit_);
}

const uint16_t* Tuiles::pixels(int32_t i, int32_t j, bool* avecEau) const {
  const Tuile* t = trouver(i, j);
  if (!t || t->etape != PRETE) return nullptr;
  if (avecEau) *avecEau = t->eau;
  return t->pixels;
}

void couleursEau(float t, uint16_t couleurs[4]) {
  // Creux, eau, crête, eau claire : les bandes avancent d'une phase tous les quarts de seconde
  static const uint16_t NUANCES[4] = {rgb565(30, 82, 106), rgb565(40, 99, 123), rgb565(64, 132, 150),
                                      rgb565(48, 112, 134)};
  const int decalage = (int)(t * 4) & 3;
  for (int p = 0; p < 4; p++) couleurs[p] = NUANCES[(p + decalage) & 3];
}

void copierAvecEau(uint16_t* dest, const uint16_t* source, int n, const uint16_t couleurs[4]) {
  // Copie d'un bloc (rapide en PSRAM), puis remplacement des repères en lisant la destination deux
  // pixels à la fois (mots de 32 bits alignés) : une paire sans eau ne coûte qu'un test
  memcpy(dest, source, (size_t)n * sizeof(uint16_t));
  int k = 0;
  if (n > 0 && ((uintptr_t)dest & 2)) {  // premier pixel seul pour aligner sur 4 octets
    if (estEau(dest[0])) dest[0] = couleurs[dest[0] & 3];
    k = 1;
  }
  constexpr uint32_t MASQUE = 0xFFFCFFFCu, PAIRE = ((uint32_t)EAU_REPERE << 16) | EAU_REPERE;
  uint32_t* mots = (uint32_t*)(dest + k);
  const int nbMots = (n - k) / 2;
  for (int m = 0; m < nbMots; m++) {
    const uint32_t w = mots[m], ecart = (w & MASQUE) ^ PAIRE;
    if ((ecart & 0xFFFFu) && (ecart >> 16)) continue;  // aucun des deux n'est de l'eau
    uint16_t* p = (uint16_t*)&mots[m];
    if (estEau(p[0])) p[0] = couleurs[p[0] & 3];
    if (estEau(p[1])) p[1] = couleurs[p[1] & 3];
  }
  for (k += 2 * nbMots; k < n; k++)
    if (estEau(dest[k])) dest[k] = couleurs[dest[k] & 3];
}

const uint16_t* Tuiles::exiger(int32_t i, int32_t j) {
  Tuile* t = trouver(i, j);
  if (!t) t = place(i, j);
  if (!t) return nullptr;
  while (t->etape < COTE_SOL) morceau(*t);
  if (t->etape == PRETE) return t->pixels;
  if (peinture_.pour(i, j)) {
    while (t->etape != PRETE) morceau(*t);  // reprend la peinture en cours
  } else {
    // Peinte d'un coup à part : la peinture en cours (une autre tuile) reste où elle en est
    peindreTuile(*monde_, i, j, t->sols, t->pixels, nuit_);
    t->eau = false;
    for (int p = 0; p < CASE * CASE && !t->eau; p++) t->eau = estEau(t->pixels[p]);
    t->etape = PRETE;
    nbFinies_++;
    reprendreEcrases(*t);
  }
  return t->pixels;
}

bool Tuiles::avancer(float vx, float vy) {
  if (!tuiles_) return false;
  // Peinture en cours d'abord (une seule à la fois), si sa tuile est encore dans la fenêtre
  for (int k = 0; k < NB_TUILES; k++) {
    Tuile& t = tuiles_[k];
    if (t.etape == COTE_SOL && peinture_.pour(t.i, t.j) && dansFenetre(t.i, t.j)) {
      morceau(t);
      return true;
    }
  }
  // Case de la fenêtre pas encore prête dont le centre est le plus proche du point visé
  int32_t bi = 0, bj = 0;
  float meilleure = -1;
  for (int32_t j = cj_ - RAYON_FENETRE; j <= cj_ + RAYON_FENETRE; j++) {
    for (int32_t i = ci_ - RAYON_FENETRE; i <= ci_ + RAYON_FENETRE; i++) {
      const Tuile* t = trouver(i, j);
      if (t && t->etape == PRETE) continue;
      const float dx = (i + 0.5f) * CASE - vx, dy = (j + 0.5f) * CASE - vy;
      const float d = dx * dx + dy * dy;
      if (meilleure < 0 || d < meilleure) { meilleure = d; bi = i; bj = j; }
    }
  }
  if (meilleure < 0) return false;
  Tuile* t = trouver(bi, bj);
  if (!t) t = place(bi, bj);
  if (!t) return false;
  morceau(*t);
  return true;
}

}  // namespace pixelroad
