#include "plateau.h"

namespace plateau {

namespace {
// Colonne ou rangée contenant la coordonnée p (intérieur d'une case), -1 sinon
int indiceSousPixel(const Geometrie& g, int p) {
  for (int k = 0; k < g.cases; k++)
    if (p > g.bord(k) && p < g.bord(k + 1)) return k;
  return -1;
}
}  // namespace

Case caseDuParcours(const Geometrie& g, int k) {
  const int n = g.cases;
  if (k < 0) k = 0;
  if (k > derniereCase(g)) k = derniereCase(g);
  const int rangee = k / n;  // 0 = rangée du bas
  const int rang = k % n;
  Case c;
  c.y = n - 1 - rangee;
  c.x = rangee % 2 == 0 ? rang : n - 1 - rang;  // une rangée sur deux à l'envers
  return c;
}

int numeroDuParcours(const Geometrie& g, Case c) {
  const int n = g.cases;
  if (c.x < 0 || c.y < 0 || c.x >= n || c.y >= n) return -1;
  const int rangee = n - 1 - c.y;
  const int rang = rangee % 2 == 0 ? c.x : n - 1 - c.x;
  return rangee * n + rang;
}

int avancer(const Geometrie& g, int position, int pas) {
  int p = position + pas;
  if (p > derniereCase(g)) p = derniereCase(g);
  if (p < 0) p = 0;
  return p;
}

bool caseSousPixel(const Geometrie& g, int px, int py, Case& c) {
  const int x = indiceSousPixel(g, px), y = indiceSousPixel(g, py);
  if (x < 0 || y < 0) return false;
  c.x = x;
  c.y = y;
  return true;
}

}  // namespace plateau
