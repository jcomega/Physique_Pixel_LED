// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "tuiles.h"

#include <cmath>

#include "bruit.h"

namespace pixelroad {

namespace {
constexpr uint32_t SEL_GRAIN = 900, SEL_TOIT = 901;  // hasard du dessin (indépendant du monde)

// Couleurs d'un sol : teinte de base, nuance sombre, nuance claire, bord (contact avec un autre sol)
struct Teintes {
  uint16_t base, sombre, clair, bord;
};
const Teintes TEINTES[] = {
    {rgb565(72, 74, 80), rgb565(64, 66, 72), rgb565(82, 84, 90), rgb565(205, 200, 175)},        // GRANDE_ROUTE
    {rgb565(90, 92, 98), rgb565(82, 84, 90), rgb565(100, 102, 106), rgb565(170, 168, 150)},     // ROUTE
    {rgb565(173, 135, 91), rgb565(160, 124, 82), rgb565(186, 148, 100), rgb565(137, 107, 73)},  // CHEMIN
    {rgb565(150, 118, 84), rgb565(132, 102, 72), rgb565(162, 130, 94), rgb565(70, 55, 40)},     // PONT
    {rgb565(165, 165, 158), rgb565(150, 150, 145), rgb565(178, 178, 170), rgb565(140, 140, 135)},  // BETON
    {rgb565(85, 125, 75), rgb565(74, 114, 67), rgb565(94, 134, 80), rgb565(85, 125, 75)},       // HERBE
    {rgb565(176, 160, 72), rgb565(150, 136, 58), rgb565(190, 174, 84), rgb565(150, 136, 58)},   // CHAMP
    {rgb565(120, 95, 60), rgb565(106, 84, 53), rgb565(134, 107, 68), rgb565(106, 84, 53)},      // TERRE
    {rgb565(220, 200, 140), rgb565(206, 186, 128), rgb565(230, 212, 154), rgb565(206, 186, 128)},  // SABLE
    {rgb565(235, 240, 245), rgb565(218, 226, 238), rgb565(248, 250, 252), rgb565(218, 226, 238)},  // NEIGE
    {rgb565(170, 210, 230), rgb565(154, 198, 222), rgb565(200, 228, 240), rgb565(236, 246, 252)},  // GLACE
    {rgb565(40, 99, 123), rgb565(35, 89, 112), rgb565(58, 124, 140), rgb565(80, 150, 160)},     // EAU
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
      const uint16_t vert = rgb565(70, 150, 70), sombre = rgb565(36, 92, 44);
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
      pin.disque(x, y, 2.6f, rgb565(52, 104, 52));
      pin.disque(x - 0.6f, y - 0.6f, 1.6f, rgb565(84, 148, 70));
      break;
    case TypeObjet::MEULE:
      pin.disque(x, y, 3.6f, rgb565(160, 128, 56));
      pin.disque(x, y, 2.8f, rgb565(214, 184, 92));
      pin.disque(x, y, 1.6f, rgb565(190, 158, 72));
      pin.disque(x, y, 0.8f, rgb565(232, 206, 120));
      break;
    case TypeObjet::MAISON:
    case TypeObjet::FERME: {
      // Toit à deux pans (faîte horizontal), vu de dessus ; la ferme est en tuiles rouges
      const uint16_t* t = TOITS[o.type == TypeObjet::FERME ? 0 : v];
      const int x0 = (int)lroundf(x - o.demiL), x1 = (int)lroundf(x + o.demiL);
      const int y0 = (int)lroundf(y - o.demiH), y1 = (int)lroundf(y + o.demiH);
      const int faite = (y0 + y1) / 2;
      pin.rect(x0, y0, x1, y1, t[0]);
      pin.rect(x0 + 1, y0 + 1, x1 - 1, faite, t[1]);
      pin.rect(x0 + 1, faite + 1, x1 - 1, y1 - 1, t[2]);
      if (o.type == TypeObjet::MAISON) {  // cheminée
        const int cx = x0 + 2 + (int)(hacher(graine, i, j, SEL_TOIT + (uint32_t)x) % (uint32_t)(x1 - x0 - 4));
        pin.rect(cx, faite - 3, cx + 2, faite - 1, rgb565(90, 60, 50));
      }
      break;
    }
    case TypeObjet::IMMEUBLE: {
      // Toit plat : rebord, terrasse, quelques blocs techniques
      static const uint16_t TERRASSE[4] = {rgb565(128, 128, 140), rgb565(150, 140, 125), rgb565(110, 118, 128),
                                           rgb565(140, 132, 150)};
      const int x0 = (int)lroundf(x - o.demiL), x1 = (int)lroundf(x + o.demiL);
      const int y0 = (int)lroundf(y - o.demiH), y1 = (int)lroundf(y + o.demiH);
      pin.rect(x0, y0, x1, y1, rgb565(60, 62, 70));
      pin.rect(x0 + 1, y0 + 1, x1 - 1, y1 - 1, TERRASSE[v]);
      for (int k = 0; k < 3; k++) {
        const uint32_t h = hacher(graine, i, j, SEL_TOIT + 7 * k + (uint32_t)(x * 4));
        const int bx = x0 + 2 + (int)(h % (uint32_t)(x1 - x0 - 5));
        const int by = y0 + 2 + (int)((h >> 8) % (uint32_t)(y1 - y0 - 5));
        pin.rect(bx, by, bx + 2, by + 2, rgb565(190, 190, 196));
      }
      break;
    }
    default:
      break;
  }
}
}  // namespace

void peindreTuile(const Monde& monde, int32_t i, int32_t j, const uint8_t* sols, uint16_t* pixels) {
  const uint32_t graine = monde.graine();
  const int32_t ox = i * CASE, oy = j * CASE;

  // 1) Sol : nuances au hasard (grain), sillons des champs, bords des routes et de l'eau
  for (int y = 0; y < CASE; y++) {
    const uint8_t* ligne = sols + (y + 1) * COTE_SOL + 1;
    for (int x = 0; x < CASE; x++) {
      const Sol s = (Sol)ligne[x];
      const Teintes& t = TEINTES[(int)s];
      const uint32_t h = hacher(graine, ox + x, oy + y, SEL_GRAIN) & 31;
      uint16_t c = h < 5 ? t.sombre : h < 8 ? t.clair : t.base;
      if (s == Sol::CHAMP && ((oy + y) & 3) == 0) c = t.sombre;          // sillons
      if (s == Sol::PONT && ((ox + x + oy + y) & 3) == 0) c = t.sombre;  // planches
      if (s == Sol::EAU && h == 31 && (hacher(graine, ox + x, oy + y, SEL_GRAIN + 1) & 3) == 0) c = rgb565(138, 203, 192);
      // Bord : un voisin (4 directions) d'un autre genre de sol
      const Sol n[4] = {(Sol)ligne[x - COTE_SOL], (Sol)ligne[x + COTE_SOL], (Sol)ligne[x - 1], (Sol)ligne[x + 1]};
      bool bord = false;
      for (Sol v : n) {
        if (estRoute(s) && s != Sol::PONT) bord |= !estRoute(v);
        else if (s == Sol::PONT) bord |= v == Sol::EAU || v == Sol::GLACE;  // garde-corps
        else if (s == Sol::EAU || s == Sol::GLACE) bord |= v != Sol::EAU && v != Sol::GLACE && v != Sol::PONT;
      }
      if (bord) c = t.bord;
      pixels[y * CASE + x] = c;
    }
  }

  // 2) Décor
  Objet objets[MAX_OBJETS];
  const int n = monde.objets(i, j, objets);
  const Pinceau pin{pixels};
  for (int k = 0; k < n; k++) peindreObjet(pin, objets[k], objets[k].x - ox, objets[k].y - oy, graine, i, j);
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
    peindreTuile(*monde_, t.i, t.j, t.sols, t.pixels);
    t.etape = PRETE;
    nbFinies_++;
  }
}

const uint16_t* Tuiles::pixels(int32_t i, int32_t j) const {
  const Tuile* t = trouver(i, j);
  return t && t->etape == PRETE ? t->pixels : nullptr;
}

const uint16_t* Tuiles::exiger(int32_t i, int32_t j) {
  Tuile* t = trouver(i, j);
  if (!t) t = place(i, j);
  if (!t) return nullptr;
  while (t->etape != PRETE) morceau(*t);
  return t->pixels;
}

bool Tuiles::avancer(float vx, float vy) {
  if (!tuiles_) return false;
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
