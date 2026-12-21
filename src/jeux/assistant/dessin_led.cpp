#include "dessin_led.h"

#include <algorithm>
#include <cmath>

#include "ecran.h"

namespace assistant {

namespace {

constexpr int L = noyau::Ecran::LARGEUR, H = noyau::Ecran::HAUTEUR;
constexpr int16_t BAS_LED = 107;  // en dessous : bande de texte

struct Rvb {
  float r, g, b;  // 0..255
};

uint16_t en565(const Rvb& c) {
  const auto o = [](float v) { return (uint16_t)std::min(255.0f, std::max(0.0f, v + 0.5f)); };
  return (uint16_t)(((o(c.r) & 0xF8) << 8) | ((o(c.g) & 0xFC) << 3) | (o(c.b) >> 3));
}
uint16_t en565(uint8_t r, uint8_t g, uint8_t b) { return en565(Rvb{(float)r, (float)g, (float)b}); }

// Couleur teinte (degrés), saturation et luminosité (0..100), comme hsl() des pages web
Rvb tsl(float t, float s, float l) {
  s = std::min(100.0f, std::max(0.0f, s)) / 100;
  l = std::min(100.0f, std::max(0.0f, l)) / 100;
  const float a = s * std::min(l, 1 - l);
  const auto f = [&](float n) {
    const float k = std::fmod(n + t / 30, 12.0f);
    return 255 * (l - a * std::max(-1.0f, std::min(std::min(k - 3, 9 - k), 1.0f)));
  };
  return Rvb{f(0), f(8), f(4)};
}

float arrondi(float v) { return std::floor(v + 0.5f); }  // comme Math.round

float teinte(Humeur h) {
  switch (h) {
    case Humeur::Ecoute:
    case Humeur::Transcrit: return 190;
    case Humeur::Reflechit: return 280;
    case Humeur::Triste: return 215;
    default: return 45;
  }
}

const Rvb PISTE{6, 64, 42};

}  // namespace

void DessinLed::preparer() {
  uint64_t graine = 7;
  const auto alea = [&](int n) {
    graine = graine * 48271 % 2147483647;
    return (int)(graine % n);
  };
  for (int i = 0; i < NB_PISTES; i++) {
    Piste& p = pistes_[i];
    const int cote = i % 4;
    int x = 4 + alea(120), y = 4 + alea(100);
    if (cote == 0) x = 0;
    if (cote == 1) x = 127;
    if (cote == 2) y = 0;
    if (cote == 3) y = 105;
    int dx = cote == 0 ? 1 : cote == 1 ? -1 : 0, dy = cote == 2 ? 1 : cote == 3 ? -1 : 0;
    p.n = 0;
    p.x[p.n] = x;
    p.y[p.n++] = y;
    const int longueur = 12 + alea(26);
    for (int k = 0; k < longueur; k++) {
      if (k == 7 + alea(8)) {  // un coude en diagonale
        if (dx) dy = alea(2) * 2 - 1;
        else dx = alea(2) * 2 - 1;
      }
      x += dx;
      y += dy;
      if (y > 105 || p.n >= POINTS_MAX) break;
      p.x[p.n] = x;
      p.y[p.n++] = y;
    }
    p.pos = alea(40);
  }
}

void DessinLed::rect(float x, float y, float l, float h, uint16_t couleur) {
  int x0 = arrondi(x), y0 = arrondi(y);
  int x1 = x0 + (int)arrondi(l), y1 = y0 + (int)arrondi(h);
  x0 = std::max(x0, 0);
  y0 = std::max(y0, 0);
  x1 = std::min(x1, L);
  y1 = std::min(y1, H);
  for (int j = y0; j < y1; j++) std::fill(image_ + j * L + x0, image_ + j * L + std::max(x0, x1), couleur);
}

void DessinLed::ovale(float cx, float cy, float rx, float ry, uint16_t couleur) {
  for (int y = -(int)arrondi(ry); y <= ry; y++) {
    const float l = arrondi(rx * std::sqrt(std::max(0.0f, 1 - (float)(y * y) / (ry * ry + ry * 0.8f))));
    rect(cx - l, cy + y, 2 * l + 1, 1, couleur);
  }
}

void DessinLed::dessiner(noyau::Toile& toile, Humeur humeur, float t, float dt, uint8_t bouche, float micros) {
  image_ = toile.image();
  if (!image_) return;
  fond(humeur, dt, bouche);
  led(humeur, t, bouche, micros);
}

// Circuit imprimé : impulsions plus ou moins rapides selon l'humeur, à la couleur de la LED
void DessinLed::fond(Humeur humeur, float dt, uint8_t bouche) {
  rect(0, 0, L, H, en565(0, 20, 12));
  float vitesse = 8;
  switch (humeur) {
    case Humeur::Ecoute:
    case Humeur::Transcrit: vitesse = 16; break;
    case Humeur::Reflechit: vitesse = 55; break;
    case Humeur::Parle: vitesse = 20 + bouche * 20; break;
    case Humeur::Triste: vitesse = 3; break;
    default: break;
  }
  const Rvb impulsion = tsl(teinte(humeur), 90, 60);
  const uint16_t piste = en565(PISTE);
  for (Piste& p : pistes_) {
    for (int k = 0; k < p.n; k++) rect(p.x[k], p.y[k], 1, 1, piste);
    p.pos = std::fmod(p.pos + vitesse * dt, (float)(p.n + 20));
    for (int k = 0; k < 4; k++) {
      const int i = (int)p.pos - k;
      if (i < 0 || i >= p.n) continue;
      const float a = 1 - k * 0.25f;  // traîne qui s'efface
      const Rvb c{impulsion.r * a + PISTE.r * (1 - a), impulsion.g * a + PISTE.g * (1 - a),
                  impulsion.b * a + PISTE.b * (1 - a)};
      rect(p.x[i], p.y[i], 1, 1, en565(c));
    }
  }
  rect(0, BAS_LED, L, H - BAS_LED, 0);
}

void DessinLed::led(Humeur humeur, float t, uint8_t bouche, float micros) {
  const bool triste = humeur == Humeur::Triste, parle = humeur == Humeur::Parle;
  const bool ecoute = humeur == Humeur::Ecoute || humeur == Humeur::Transcrit;
  const float b = triste ? 2 : arrondi(std::sin(t * 2)) - (parle ? std::min<int>(2, bouche) : 0);
  const float h = teinte(humeur), sat = triste ? 25 : 100;
  const float lum = triste ? 40 : (parle ? 50 + bouche * 4 : 52);
  const uint16_t gris = en565(0xaa, 0xaa, 0xbb), sombre = en565(0x66, 0x66, 0x77);
  const uint16_t encre = en565(0x22, 0x11, 0x00), blanc = en565(255, 255, 255);
  const uint16_t corps = en565(tsl(h, sat, lum));

  // pattes, halo, dôme et corps, collerette, reflet
  rect(48, 87, 5, 18, gris);
  rect(51, 87, 2, 18, sombre);
  rect(76, 87, 5, 13, gris);
  rect(79, 87, 2, 13, sombre);
  if (!triste) {
    const uint16_t halo = en565(tsl(h, sat, 14 + bouche * 5));
    ovale(64, 38 + b, 39, 37, halo);
    rect(25, 38 + b, 79, 44, halo);
  }
  ovale(64, 38 + b, 36, 34, corps);
  rect(28, 38 + b, 73, 42, corps);
  rect(23, 80 + b, 83, 7, en565(tsl(h, sat * 0.9f, lum - 14)));
  ovale(44, 22 + b, 5, 9, en565(tsl(h, sat, 85)));

  // yeux et sourcils
  const float cy = 42 + b;
  const bool cligne = std::fmod(t, 3.7f) < 0.13f && humeur == Humeur::Attente;
  const float ry = ecoute ? 10 : 8;
  float px = 0, py = 0;
  if (humeur == Humeur::Reflechit) {
    px = arrondi(std::sin(t * 3) * 2);
    py = -3;
  } else if (humeur == Humeur::Attente) {
    px = arrondi(std::sin(t * 0.7f) * 2);
  }
  if (triste) py = 2;
  for (int s = -1; s <= 1; s += 2) {
    const float x = 64 + s * 15;
    if (cligne) {
      rect(x - 6, cy, 13, 2, encre);
      continue;
    }
    ovale(x, cy, 6, ry, blanc);
    ovale(x + px, cy + py + 1, 3, 4, encre);
    rect(x + px - 2, cy + py - 2, 2, 2, blanc);
    if (triste) rect(x - 7, cy - ry - 1, 15, ry, corps);  // paupières tombantes
    const float sy = cy - ry - 5 - (humeur == Humeur::Ecoute ? 2 : 0);
    if (triste) {
      for (int i = 0; i < 11; i++) rect(x - 5 + i, sy + 3 + arrondi((s < 0 ? i : 10 - i) * -0.3f) + 3, 1, 2, encre);
    } else {
      rect(x - 5, sy, 11, 2, encre);
    }
  }
  rect(62, cy + 11, 4, 3, en565(0xff, 0x88, 0x00));  // nez

  // bouche : ouverte selon la voix, sinon sourire (ou moue)
  const float by = cy + 23, w = 11;
  const int o = parle ? bouche : 0;
  if (o > 0) {
    static constexpr float HAUTEURS[4] = {0, 3, 5, 6};
    const float hh = HAUTEURS[std::min(o, 3)];
    ovale(64, by, w - o, hh, encre);
    ovale(64, by + hh * 0.55f, w * 0.45f, hh * 0.35f, en565(0xff, 0x44, 0x66));
    if (o > 1) rect(58, by - hh + 1, 13, 2, blanc);
  } else {
    for (int x = -(int)w; x <= w; x++) {
      if (triste) rect(64 + x, by + (x * x) / (w * w) * 5, 1, 2, encre);
      else rect(64 + x, by + 4 - (x * x) / (w * w) * 7, 1, 3, encre);
    }
  }

  // ondes à l'écoute (volume des micros), points qui montent pendant la réflexion
  if (humeur == Humeur::Ecoute) {
    const uint16_t bleu = en565(0x33, 0xcc, 0xff);
    for (int i = 0; i < 3; i++) {
      const float hh = 2 + arrondi(micros * (14 - i * 3));
      rect(14 - i * 5, 48 - hh / 2, 3, hh, bleu);
      rect(111 + i * 5, 48 - hh / 2, 3, hh, bleu);
    }
  }
  if (humeur == Humeur::Reflechit) {
    for (int i = 0; i < 3; i++)
      rect(104 + i * 7, 8 - (std::fmod(t * 3 + i, 3.0f) < 1 ? 3 : 0), 4, 4, en565(0xff, 0xcc, 0x33));
  }
}

}  // namespace assistant
