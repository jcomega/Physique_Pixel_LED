// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "dessin.h"

#include <cstdlib>

namespace courtcircuit {

namespace {
constexpr uint16_t TEINTES[NB_COULEURS][3] = {
    {couleur565(0, 70, 110), couleur565(0, 190, 255), couleur565(170, 245, 255)},    // cyan
    {couleur565(110, 0, 70), couleur565(255, 30, 160), couleur565(255, 180, 230)},   // magenta
    {couleur565(120, 60, 0), couleur565(255, 165, 0), couleur565(255, 240, 150)}};   // ambre
constexpr uint16_t BLANC = couleur565(255, 255, 255), JAUNE = couleur565(255, 235, 90);

// Bugs de 6 x 6, 2 poses : '#' corps, '+' clair, 'o' yeux, '-' sombre (pattes)
const char* const BUGS[NB_COULEURS][2][6] = {
    // Scarabée : carapace ronde, pattes sur les côtés
    {{"-.##.-", ".o##o.", "-####-", ".#++#.", "-####-", ".-..-."},
     {".-##-.", "-o##o-", ".####.", "-#++#-", ".####.", "-.--.-"}},
    // Puce électronique : carrée, broches et grands yeux
    {{"-.-.-.", "######", "#o##o#", "######", "#+++##", ".-.-.-"},
     {".-.-.-", "######", "#o##o#", "######", "##+++#", "-.-.-."}},
    // Araignée : petit corps, longues pattes
    {{"-....-", ".-##-.", "-o##o-", ".####.", "-.++.-", "-....-"},
     {".-..-.", "-.##.-", ".o##o.", "-####-", ".-++-.", ".-..-."}}};

// LED de 6 ou 7 px : ampoule ronde du côté libre, collée à l'autre moitié du côté du lien
void dessinerLed(Image& im, int x, int y, int t, int couleur, Lien lien) {
  const uint16_t* c = TEINTES[couleur];
  const int f = t - 1;  // case pleine de 0 à f - 1 : 1 px de séparation
  const int x1 = lien == Lien::DROITE ? t : f, y1 = lien == Lien::BAS ? t : f;
  for (int b = 0; b < y1; b++)
    for (int a = 0; a < x1; a++) {
      const bool g = a == 0 && lien != Lien::GAUCHE, d = a == f - 1 && lien != Lien::DROITE;
      const bool h = b == 0 && lien != Lien::HAUT, p = b == f - 1 && lien != Lien::BAS;
      if ((g || d) && (h || p)) continue;  // coins arrondis
      im.point(x + a, y + b, g || d || h || p ? c[0] : c[1]);
    }
  // Reflet
  im.point(x + 1, y + 2, c[2]);
  im.point(x + 2, y + 1, c[2]);
  im.point(x + 1, y + 1, BLANC);
}

void dessinerResistance(Image& im, int x, int y, int t) {
  const int f = t - 1;
  im.rect(x, y + 1, f, f - 2, couleur565(95, 95, 100));
  im.rect(x + 1, y, f - 2, f, couleur565(130, 130, 135));
  // Anneaux ternes et traces de brûlé
  im.rect(x + 1, y + 1, 1, f - 2, couleur565(60, 45, 40));
  im.rect(x + 3, y + 1, 1, f - 2, couleur565(60, 45, 40));
  im.point(x + f - 1, y + 2, couleur565(180, 180, 185));
}

// Moitié d'éclair : boule de foudre qui scintille
void dessinerFoudre(Image& im, int x, int y, int t, float temps, int k) {
  const int f = t - 1, phase = (int)(temps * 12) + k;
  for (int b = 0; b < f; b++)
    for (int a = 0; a < f; a++) {
      const int d = abs(2 * a - f + 1) + abs(2 * b - f + 1);
      if (d > f + 2) continue;
      im.point(x + a, y + b, d <= 2 ? BLANC : ((a * 5 + b * 3 + phase) & 3) ? JAUNE : couleur565(120, 110, 255));
    }
}

void dessinerMoitie(Image& im, int x, int y, int t, const Piece& p, int k, float temps) {
  if (p.eclair) dessinerFoudre(im, x, y, t, temps, k);
  else dessinerLed(im, x, y, t, p.couleurs[k], p.lien(k));
}

// Case qui grille : flash, puis étincelles qui s'éteignent vers le centre
void dessinerGrillade(Image& im, int x, int y, int t, const Cellule& c, float avance, int graine) {
  const int f = t - 1;
  const uint16_t vive = c.type == Type::BUG || c.type == Type::LED ? TEINTES[c.couleur][2] : JAUNE;
  if (avance < 0.45f) {
    im.rect(x, y, f, f, ((int)(avance * 20) & 1) ? vive : BLANC);
    return;
  }
  const int reste = (int)((1 - avance) / 0.55f * f);  // demi-diagonale allumée
  for (int b = 0; b < f; b++)
    for (int a = 0; a < f; a++) {
      const int d = abs(2 * a - f + 1) + abs(2 * b - f + 1);
      if (d <= 2 * reste && ((a * 3 + b * 5 + graine + (int)(avance * 16)) % 3)) im.point(x + a, y + b, d < reste ? BLANC : vive);
    }
}
}  // namespace

uint16_t teinteJeu(int couleur, int nuance) { return TEINTES[couleur][nuance]; }

void assombrir(Image& im, int x, int y, int l, int h, int force) {
  for (int b = y < 0 ? 0 : y; b < y + h && b < im.hauteur; b++)
    for (int a = x < 0 ? 0 : x; a < x + l && a < im.largeur; a++) {
      uint16_t& c = im.pixels[b * im.largeur + a];
      c = (uint16_t)((((c >> 11) * force / 16) << 11) | ((((c >> 5) & 63) * force / 16) << 5) | ((c & 31) * force / 16));
    }
}

void peindreCircuit(Image& im) {
  const uint16_t vernis = couleur565(0, 62, 40), vernis2 = couleur565(0, 70, 44);
  const uint16_t piste = couleur565(40, 190, 100), pastille = couleur565(240, 190, 60), trou = couleur565(30, 24, 8);
  for (int y = 0; y < im.hauteur; y++)
    for (int x = 0; x < im.largeur; x++) im.point(x, y, ((x ^ y) & 3) ? vernis : vernis2);
  uint32_t h = 0x2F6E2B1u;  // suite fixe : toujours le même circuit
  auto tirer = [&](int n) {
    h ^= h << 13;
    h ^= h >> 17;
    h ^= h << 5;
    return (int)((h >> 5) % (uint32_t)n);
  };
  // Nappes de 1 à 3 pistes parallèles : droites, coude à 45 degrés, droites, une pastille à chaque bout
  for (int k = 0; k < 26; k++) {
    const int x0 = tirer(im.largeur / 8) * 8 + 3, y0 = tirer(im.hauteur / 8) * 8 + 3;
    const bool horizontale = tirer(2) != 0;
    const int sens = tirer(2) ? 1 : -1, biais = tirer(2) ? 1 : -1, nappe = 1 + tirer(3);
    const int droit = 10 + tirer(5) * 4, coude = 4 * tirer(4), fin = 6 + tirer(5) * 4;
    for (int v = 0; v < nappe; v++) {
      int x = x0 + (horizontale ? 0 : 4 * v), y = y0 + (horizontale ? 4 * v : 0);
      const int xa = x, ya = y;
      for (int n = 0; n < droit + coude + fin; n++) {
        im.point(x, y, piste);
        const bool enBiais = n >= droit && n < droit + coude;
        if (horizontale || enBiais) x += horizontale ? sens : biais;
        if (!horizontale || enBiais) y += horizontale ? biais : sens;
      }
      for (int e = 0; e < 2; e++) {
        const int px = e ? x : xa, py = e ? y : ya;
        im.rect(px - 1, py - 1, 3, 3, pastille);
        im.point(px, py, trou);
      }
    }
  }
  // Puces : boîtier noir, repère, pattes argentées
  const int puces[][4] = {{82, 88, 30, 16}, {8, 98, 22, 14}, {98, 30, 16, 22}, {14, 34, 14, 24}, {50, 58, 20, 12}};
  for (const auto& p : puces) {
    const uint16_t patte = couleur565(190, 200, 205);
    if (p[2] >= p[3])
      for (int x = p[0] + 2; x < p[0] + p[2] - 1; x += 3) im.rect(x, p[1] - 2, 1, p[3] + 4, patte);
    else
      for (int y = p[1] + 2; y < p[1] + p[3] - 1; y += 3) im.rect(p[0] - 2, y, p[2] + 4, 1, patte);
    im.rect(p[0], p[1], p[2], p[3], couleur565(26, 28, 34));
    im.rect(p[0], p[1], p[2], 1, couleur565(70, 74, 84));
    im.rect(p[0] + 2, p[1] + 3, 2, 2, couleur565(150, 155, 165));
  }
}

void peindreCadre(Image& im, int x, int y, int t, uint16_t lisere) {
  const int l = COLONNES * t, h = RANGEES * t;
  assombrir(im, x - 1, y - 1, l + 1, h + 1, 4);
  im.rect(x - 2, y - 1, 1, h + 2, lisere);
  im.rect(x + l, y - 1, 1, h + 2, lisere);
  im.rect(x - 2, y + h, l + 3, 1, lisere);
  // Haut ouvert au milieu : c'est là qu'entrent les pièces
  const int entree = (COLONNES / 2 - 1) * t;
  im.rect(x - 2, y - 2, entree + 1, 1, lisere);
  im.rect(x + entree + 2 * t, y - 2, l - entree - 2 * t + 1, 1, lisere);
}

void dessinerBug(Image& im, int x, int y, int couleur, int e, int pose) {
  for (int b = 0; b < 6; b++)
    for (int a = 0; a < 6; a++) {
      const char s = BUGS[couleur][pose & 1][b][a];
      if (s == '.') continue;
      const uint16_t c = s == '#' ? TEINTES[couleur][1] : s == '+' ? TEINTES[couleur][2] : s == 'o' ? BLANC : TEINTES[couleur][0];
      im.rect(x + a * e, y + b * e, e, e, c);
    }
}

void dessinerGrille(Image& im, int x0, int y0, int t, const Partie& p, float temps) {
  // Repère : où la pièce va se poser
  if (p.etat() == Etat::CHUTE) {
    Piece fantome = p.piece();
    fantome.rangee = p.rangeePose();
    for (int k = 0; k < 2; k++) {
      int c, r;
      fantome.moitie(k, c, r);
      if (r < 0) continue;
      const uint16_t teinte = fantome.eclair ? couleur565(90, 85, 30) : TEINTES[fantome.couleurs[k]][0];
      const int x = x0 + c * t, y = y0 + r * t, f = t - 1;
      for (int a = 1; a < f - 1; a++) im.point(x + a, y, teinte), im.point(x + a, y + f - 1, teinte);
      for (int b = 1; b < f - 1; b++) im.point(x, y + b, teinte), im.point(x + f - 1, y + b, teinte);
    }
  }
  const float avance = p.progressionGrillade();
  for (int r = 0; r < RANGEES; r++)
    for (int c = 0; c < COLONNES; c++) {
      const Cellule& x = p.cellule(c, r);
      const int px = x0 + c * t, py = y0 + r * t;
      if (p.grillee(c, r)) {
        dessinerGrillade(im, px, py, t, x, avance, r * COLONNES + c);
        continue;
      }
      switch (x.type) {
        case Type::BUG: dessinerBug(im, px, py, x.couleur, 1, (int)(temps * 3) + c + r); break;
        case Type::LED: dessinerLed(im, px, py, t, x.couleur, x.lien); break;
        case Type::RESISTANCE: dessinerResistance(im, px, py, t); break;
        default: break;
      }
    }
  if (p.etat() != Etat::CHUTE && p.etat() != Etat::PERDU) return;
  for (int k = 0; k < 2; k++) {
    int c, r;
    p.piece().moitie(k, c, r);
    if (r >= 0) dessinerMoitie(im, x0 + c * t, y0 + r * t, t, p.piece(), k, temps);
  }
}

void dessinerApercu(Image& im, int x, int y, int t, const Piece& piece, float temps) {
  for (int k = 0; k < 2; k++) dessinerMoitie(im, x + k * t, y, t, piece, k, temps);
}

void dessinerJauge(Image& im, int x, int y, int l, int h, int charge, float temps) {
  im.rect(x, y, l, h, couleur565(60, 60, 66));
  im.rect(x + 1, y + 1, l - 2, h - 2, couleur565(8, 8, 12));
  const bool debout = h > l;
  const int longueur = (debout ? h : l) - 2;
  int plein = longueur * (charge > CHARGE_MAX ? CHARGE_MAX : charge) / CHARGE_MAX;
  const uint16_t c = ((int)(temps * 6) & 1) && charge >= CHARGE_MAX * 3 / 4 ? BLANC : JAUNE;
  if (debout) im.rect(x + 1, y + h - 1 - plein, l - 2, plein, c);
  else im.rect(x + 1, y + 1, plein, h - 2, c);
}

// Motif de 7 lignes : un bit par pixel, bit de poids fort (sur l colonnes) à gauche
static void motif(Image& im, int x, int y, int l, const uint8_t* lignes, uint16_t couleur) {
  for (int b = 0; b < 7; b++)
    for (int a = 0; a < l; a++)
      if (lignes[b] >> (l - 1 - a) & 1) im.point(x + a, y + b, couleur);
}

void dessinerEclair(Image& im, int x, int y, uint16_t couleur) {
  static const uint8_t LIGNES[7] = {0b00011, 0b00110, 0b01100, 0b11111, 0b00110, 0b01100, 0b11000};
  motif(im, x, y, 5, LIGNES, couleur);
}

void dessinerEtoile(Image& im, int x, int y, uint16_t couleur) {
  static const uint8_t LIGNES[7] = {0b0001000, 0b0011100, 0b1111111, 0b0111110, 0b0111110, 0b0110110, 0b0100010};
  motif(im, x, y, 7, LIGNES, couleur);
}

}  // namespace courtcircuit
