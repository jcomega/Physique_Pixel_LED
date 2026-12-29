// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_butin.h"

#include <cmath>

namespace aventure {

using namespace pixelroad;

namespace {
constexpr float BLOC = 256;  // px : un coffre au plus
constexpr int ESSAIS_COFFRE = 8;
constexpr float LOIN = 150;  // px : de la base et des lieux des cristaux

uint32_t melange(uint32_t a, uint32_t b, uint32_t c) {
  uint32_t h = a * 2654435761u ^ b * 2246822519u ^ c * 3266489917u;
  h ^= h >> 15;
  h *= 2246822519u;
  return h ^ h >> 13;
}
int place(int32_t v, int cote) { return (int)((v % cote + cote) % cote); }
bool pris(float x, float y, float bx, float by) { return (x - bx) * (x - bx) + (y - by) * (y - by) < RAYON_BUTIN * RAYON_BUTIN; }
}  // namespace

void Butin::commencer(const Monde& monde, float xBase, float yBase, const Lieu* lieux, int nbLieux) {
  monde_ = &monde;
  xBase_ = xBase;
  yBase_ = yBase;
  lieux_ = lieux;
  nbLieux_ = lieux ? nbLieux : 0;
  for (auto& b : blocs_) b.valide = false;
  for (auto& t : tombee_) t = false;
  prochaineTombee_ = nbOuverts_ = prochainOuvert_ = 0;
}

bool Butin::ouvert(int32_t i, int32_t j) const {
  for (int k = 0; k < nbOuverts_; k++)
    if (iOuvert_[k] == i && jOuvert_[k] == j) return true;
  return false;
}

// Un essai de place : loin des routes, des lieux et de l'eau, sans obstacle
bool Butin::chercherCoffre(BlocCoffre& b) {
  const uint32_t graine = monde_->graine();
  const uint32_t h = melange(graine ^ 0x7E50u, (uint32_t)b.i, (uint32_t)b.j);
  if (h % 2) return false;  // pas de coffre dans ce bloc
  while (b.essai < ESSAIS_COFFRE) {
    const uint32_t e = melange(h, (uint32_t)++b.essai, 77);
    const float x = b.i * BLOC + 20 + e % 216, y = b.j * BLOC + 20 + (e >> 10) % 216;
    if (hypotf(x - xBase_, y - yBase_) < LOIN) continue;
    bool loin = true;
    for (int k = 0; k < nbLieux_; k++) loin &= hypotf(x - lieux_[k].x, y - lieux_[k].y) >= LOIN;
    if (!loin) continue;
    const Sol s = monde_->sol(x, y);
    if (s == Sol::EAU || s == Sol::PONT || estRoute(s)) continue;
    for (float r = 6; loin && r <= COFFRE_LOIN_ROUTE; r += 6)
      for (int k = 0; loin && k < 24; k++) loin = !estRoute(monde_->sol(x + r * cosf(k * 0.2618f), y + r * sinf(k * 0.2618f)));
    if (!loin) return true;  // la suite à la prochaine image
    Objet o[MAX_OBJETS];
    const int n = monde_->objets((int32_t)floorf(x / CASE), (int32_t)floorf(y / CASE), o);
    for (int k = 0; k < n; k++)
      loin &= !(o[k].bloquant && fabsf(o[k].x - x) < o[k].demiL + 8 && fabsf(o[k].y - y) < o[k].demiH + 8);
    if (!loin) return true;
    b.x = floorf(x);
    b.y = floorf(y);
    b.coffre = true;
    return false;
  }
  return false;
}

bool Butin::suivre(float x, float y) {
  if (!monde_) return false;
  const int32_t bi = (int32_t)floorf(x / BLOC), bj = (int32_t)floorf(y / BLOC);
  for (int32_t j = bj - 1; j <= bj + 1; j++)
    for (int32_t i = bi - 1; i <= bi + 1; i++) {
      BlocCoffre& b = blocs_[place(i, 3) + 3 * place(j, 3)];
      if (b.valide && b.i == i && b.j == j && b.fini) continue;
      if (!b.valide || b.i != i || b.j != j) {
        b = BlocCoffre();
        b.i = i;
        b.j = j;
        b.valide = true;
      }
      b.fini = !chercherCoffre(b);
      return true;
    }
  return false;
}

void Butin::lacher(float x, float y) {
  xTombee_[prochaineTombee_] = x;
  yTombee_[prochaineTombee_] = y;
  tombee_[prochaineTombee_] = true;
  prochaineTombee_ = (prochaineTombee_ + 1) % TOMBEES;
}

int Butin::ramasser(float x, float y, bool* coffre) {
  int gain = 0;
  if (coffre) *coffre = false;
  for (int k = 0; k < TOMBEES; k++)
    if (tombee_[k] && pris(x, y, xTombee_[k], yTombee_[k])) {
      tombee_[k] = false;
      gain++;
    }
  for (const auto& b : blocs_)
    if (b.valide && b.coffre && pris(x, y, b.x, b.y) && !ouvert(b.i, b.j)) {
      iOuvert_[prochainOuvert_] = b.i;
      jOuvert_[prochainOuvert_] = b.j;
      prochainOuvert_ = (prochainOuvert_ + 1) % OUVERTS;
      if (nbOuverts_ < OUVERTS) nbOuverts_++;
      gain += PIECES_COFFRE;
      if (coffre) *coffre = true;
    }
  return gain;
}

int Butin::proches(float x, float y, float rayon, Tas* sortie, int max) const {
  int n = 0;
  auto ajouter = [&](float tx, float ty, GenreButin genre, bool vide) {
    if (n >= max || hypotf(tx - x, ty - y) > rayon) return;
    sortie[n].x = tx;
    sortie[n].y = ty;
    sortie[n].genre = genre;
    sortie[n++].ouvert = vide;
  };
  for (const auto& b : blocs_)
    if (b.valide && b.coffre) ajouter(b.x, b.y, GenreButin::COFFRE, ouvert(b.i, b.j));
  for (int k = 0; k < TOMBEES; k++)
    if (tombee_[k]) ajouter(xTombee_[k], yTombee_[k], GenreButin::PIECE, false);
  return n;
}

// ---------- Dessin ----------
namespace {
constexpr uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }
constexpr uint16_t BORD = rgb(120, 80, 10), OR = rgb(255, 205, 40), REFLET = rgb(255, 250, 200), BOIS = rgb(150, 85, 35),
                   BOIS_CLAIR = rgb(195, 120, 55), FOND = rgb(45, 28, 18);
struct Image {
  uint16_t* p;
  int L, H;
  void point(int x, int y, uint16_t c) {
    if (x >= 0 && x < L && y >= 0 && y < H) p[y * L + x] = c;
  }
  void rect(int x, int y, int l, int h, uint16_t c) {
    for (int v = 0; v < h; v++)
      for (int u = 0; u < l; u++) point(x + u, y + v, c);
  }
};
}  // namespace

void dessinerCoffre(uint16_t* image, int largeur, int hauteur, int cx, int cy, bool ouvert, float temps) {
  Image im{image, largeur, hauteur};
  const int x = cx - 6, y = cy - 5;
  if (x < -14 || y < -14 || x > largeur || y > hauteur) return;
  im.rect(x, y + 3, 13, 8, BORD);
  im.rect(x + 1, y + 4, 11, 6, BOIS);
  if (ouvert) {  // couvercle relevé, vide
    im.rect(x, y - 2, 13, 4, BORD);
    im.rect(x + 1, y - 1, 11, 2, BOIS_CLAIR);
    im.rect(x + 1, y + 3, 11, 3, FOND);
    return;
  }
  im.rect(x + 1, y, 11, 4, BORD);
  im.rect(x + 1, y + 1, 11, 3, BOIS_CLAIR);
  im.rect(x, y + 4, 13, 1, OR);
  im.rect(x + 2, y + 1, 1, 9, OR);
  im.rect(x + 10, y + 1, 1, 9, OR);
  im.rect(x + 5, y + 3, 3, 4, OR);
  if ((int)(temps * 3) % 3 == 0) im.point(x + 11, y - 2, REFLET);  // il scintille
}

void Butin::dessiner(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, float temps) const {
  Image im{image, largeur, hauteur};
  auto piece = [&](float fx, float fy) {
    const int x = (int)floorf(fx) - ox, y = (int)floorf(fy) - oy;
    if (x < -4 || y < -4 || x > largeur + 4 || y > hauteur + 4) return;
    im.rect(x - 2, y - 3, 5, 7, BORD);
    im.rect(x - 3, y - 2, 7, 5, BORD);
    im.rect(x - 2, y - 2, 5, 5, OR);
    const int r = (int)(temps * 8 + fx) % 12;  // un reflet qui passe
    im.rect(x - 2 + (r < 5 ? r : 1), y - 1, 1, 3, REFLET);
  };
  for (const auto& b : blocs_) {
    if (!b.valide || !b.coffre) continue;
    dessinerCoffre(image, largeur, hauteur, (int)floorf(b.x) - ox, (int)floorf(b.y) - oy, ouvert(b.i, b.j), temps);
  }
  for (int k = 0; k < TOMBEES; k++)
    if (tombee_[k]) piece(xTombee_[k], yTombee_[k]);
}

}  // namespace aventure
