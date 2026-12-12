#pragma once
// Pixel Road : hasard déterministe et bruit lissé (C++ pur, sans allocation, testé en native).
// Tout le monde du jeu se déduit d'une graine et des coordonnées : la même graine redonne
// exactement le même monde (tous les joueurs d'une manche roulent dans le même).
#include <cmath>
#include <cstdint>

namespace pixelroad {

// Mélange de bits (fonction de hachage entière, bonne répartition)
inline uint32_t melanger(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

// Entier pseudo-aléatoire pour (a, b) ; sel = numéro d'usage (deux usages différents ne
// donnent pas les mêmes valeurs)
inline uint32_t hacher(uint32_t graine, int32_t a, int32_t b, uint32_t sel) {
  return melanger(graine ^ melanger((uint32_t)a * 0x9E3779B1u ^ melanger((uint32_t)b * 0x85EBCA77u ^ sel * 0xC2B2AE3Du)));
}

// Réel pseudo-aléatoire dans [0, 1)
inline float hasard01(uint32_t graine, int32_t a, int32_t b, uint32_t sel) {
  return (hacher(graine, a, b, sel) >> 8) * (1.0f / 16777216.0f);
}

// Bruit de valeurs lissé dans [0, 1] : valeurs au hasard aux nœuds d'une grille de pas
// « echelle » (px), interpolées en douceur entre eux. Varie doucement sur ~echelle pixels.
inline float bruitValeur(uint32_t graine, float x, float y, float echelle, uint32_t sel) {
  const float fx = x / echelle, fy = y / echelle;
  const float x0 = floorf(fx), y0 = floorf(fy);
  float tx = fx - x0, ty = fy - y0;
  tx = tx * tx * (3 - 2 * tx);
  ty = ty * ty * (3 - 2 * ty);
  const int32_t ix = (int32_t)x0, iy = (int32_t)y0;
  const float a = hasard01(graine, ix, iy, sel), b = hasard01(graine, ix + 1, iy, sel);
  const float c = hasard01(graine, ix, iy + 1, sel), d = hasard01(graine, ix + 1, iy + 1, sel);
  const float haut = a + (b - a) * tx, bas = c + (d - c) * tx;
  return haut + (bas - haut) * ty;
}

// Deux octaves (grandes formes + détails), dans [0, 1]
inline float bruitDouble(uint32_t graine, float x, float y, float echelle, uint32_t sel) {
  return (bruitValeur(graine, x, y, echelle, sel) * 2 + bruitValeur(graine, x, y, echelle / 3, sel + 101)) / 3;
}

}  // namespace pixelroad
