#include "jeu_fluidite.h"

#include <math.h>

namespace {
constexpr float VITESSE_MAX = 70.0f;  // px/s (vitesse maxi de la voiture de Pixel Road)
constexpr float ANGLE_MAX = 15.0f;    // degrés d'inclinaison pour la vitesse maxi
constexpr float PI_F = 3.14159265f;

uint16_t rgb(uint32_t hex) {
  return ((hex >> 8) & 0xF800) | ((hex >> 5) & 0x07E0) | ((hex >> 3) & 0x001F);
}

// Petit hachage entier (taches d'herbe déterministes)
uint32_t hacher(uint32_t x, uint32_t y) {
  uint32_t h = x * 374761393u + y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}

// Écart signé entre a et b sur un tore de taille n
float ecart(float a, float b, float n) {
  float d = fmodf(a - b + n * 1.5f, n) - n / 2;
  return d;
}
}  // namespace

void JeuFluidite::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  monde_ = c_->arene->allouer<uint16_t>(MONDE * MONDE);
  image_ = c_->arene->allouer<uint16_t>(VUE * VUE);
  if (monde_) preparerMonde();
  debutMesure_ = millis();
  c_->reseau->texteTous("Test de fluidite : penchez la table ; Valider = changer de methode d'envoi");
  Serial.println("[fluidite] paysage 256 x 256 pret, envoi ligne par ligne");
}

void JeuFluidite::evenement(const noyau::Evenement& e) {
  if (e.type != noyau::TypeEvenement::Valider) return;
  parLigne_ = !parLigne_;
  debutMesure_ = millis();  // nouvelle mesure pour la nouvelle méthode
  nbImages_ = tPrep_ = tEnvoi_ = 0;
  c_->reseau->texteTous(parLigne_ ? "Envoi ligne par ligne (LIG)" : "Envoi pixel par pixel (PIX)");
  Serial.printf("[fluidite] envoi %s\n", parLigne_ ? "ligne par ligne" : "pixel par pixel");
}

void JeuFluidite::preparerMonde() {
  const uint16_t herbe = rgb(0x557d4b), herbe2 = rgb(0x5a824e), herbe3 = rgb(0x4c7445);
  const uint16_t bord = rgb(0xa5a17c), route = rgb(0x505259), ligne = rgb(0xebcd80);
  const uint16_t chemin = rgb(0xad875b), bordChemin = rgb(0x896b49);
  const uint16_t eau = rgb(0x397c89), eauClaire = rgb(0x8acbc0), rive = rgb(0xaaa872);
  const uint16_t mur = rgb(0xf2d5a4), toit = rgb(0xc96949), toitSombre = rgb(0x793c37);
  const uint16_t feuillage = rgb(0x62954f), feuillageSombre = rgb(0x2c5d3e), tronc = rgb(0x7c6146);

  for (int y = 0; y < MONDE; y++) {
    for (int x = 0; x < MONDE; x++) {
      uint16_t c = herbe;
      const uint32_t h = hacher(x / 3, y / 3) % 100;
      if (h < 8) c = herbe2;
      else if (h < 14) c = herbe3;

      // Lac (ellipse) autour de (190, 60)
      const float lx = ecart(x, 190, MONDE) / 26.0f, ly = ecart(y, 60, MONDE) / 17.0f;
      const float dl = lx * lx + ly * ly;
      if (dl < 1.0f) c = dl < 0.82f ? ((hacher(x, y) % 40 == 0) ? eauClaire : eau) : rive;

      // Route principale horizontale qui ondule (période = largeur du paysage)
      const float yr = 128 + 18 * sinf(2 * PI_F * x / MONDE);
      const float dh = fabsf(ecart(y, yr, MONDE));
      if (dh < 9.0f) c = dh < 7.5f ? route : bord;
      if (dh < 0.6f && (x % 9) < 5) c = ligne;

      // Chemin vertical qui ondule
      const float xr = 64 + 14 * sinf(2 * PI_F * 2 * y / MONDE);
      const float dv = fabsf(ecart(x, xr, MONDE));
      if (dv < 6.5f && dh >= 7.5f) c = dv < 5.0f ? chemin : bordChemin;

      monde_[y * MONDE + x] = c;
    }
  }

  // Maisons (toit + mur) et arbres, posés hors des routes
  const int maisons[][2] = {{20, 30}, {100, 40}, {150, 190}, {220, 220}, {30, 200}, {110, 230}};
  for (auto& m : maisons) {
    for (int dy = -6; dy <= 6; dy++) {
      for (int dx = -7; dx <= 7; dx++) {
        const uint16_t c = dy < -1 ? (dy == -6 || abs(dx) == 7 ? toitSombre : toit) : mur;
        monde_[((m[1] + dy) & (MONDE - 1)) * MONDE + ((m[0] + dx) & (MONDE - 1))] = c;
      }
    }
  }
  for (int n = 0; n < 40; n++) {
    const int ax = hacher(n, 7) % MONDE, ay = hacher(n, 11) % MONDE;
    if (monde_[ay * MONDE + ax] != herbe && monde_[ay * MONDE + ax] != herbe2 &&
        monde_[ay * MONDE + ax] != herbe3) continue;  // seulement dans l'herbe
    for (int dy = -4; dy <= 4; dy++) {
      for (int dx = -4; dx <= 4; dx++) {
        const int d = dx * dx + dy * dy;
        uint16_t c;
        if (d <= 9) c = (dx + dy < -1) ? feuillage : feuillageSombre;
        else if (dy >= 3 && abs(dx) <= 0) c = tronc;
        else continue;
        monde_[((ay + dy) & (MONDE - 1)) * MONDE + ((ax + dx) & (MONDE - 1))] = c;
      }
    }
  }
}

void JeuFluidite::actualiser(uint32_t dtMs) {
  const noyau::Inclinaison incl = c_->entrees->inclinaison();
  if (!incl.valide) return;
  const float dt = (dtMs > 100 ? 100 : dtMs) / 1000.0f;
  const float vx = constrain(incl.roulis / ANGLE_MAX, -1.0f, 1.0f) * VITESSE_MAX;
  const float vy = constrain(incl.tangage / ANGLE_MAX, -1.0f, 1.0f) * VITESSE_MAX;
  cx_ = fmodf(cx_ + vx * dt + MONDE, MONDE);
  cy_ = fmodf(cy_ + vy * dt + MONDE, MONDE);
}

void JeuFluidite::dessiner() {
  if (!monde_ || !image_) return;
  auto& g = c_->ecran->gfx();

  // 1) Préparation : copie de la vue (le paysage se répète)
  const uint32_t t0 = micros();
  const int ox = (int)cx_, oy = (int)cy_;
  for (int y = 0; y < VUE; y++) {
    const uint16_t* ligneMonde = monde_ + ((oy + y) & (MONDE - 1)) * MONDE;
    uint16_t* ligneImage = image_ + y * VUE;
    for (int x = 0; x < VUE; x++) ligneImage[x] = ligneMonde[(ox + x) & (MONDE - 1)];
  }

  // 2) Envoi à l'écran, selon la méthode choisie
  const uint32_t t1 = micros();
  if (parLigne_) {
    c_->ecran->envoyerImage(image_);
  } else {
    for (int y = 0; y < VUE; y++) {
      const uint16_t* ligneImage = image_ + y * VUE;
      for (int x = 0; x < VUE; x++) g.drawPixel(x, y, ligneImage[x]);
    }
  }
  const uint32_t t2 = micros();
  tPrep_ += t1 - t0;
  tEnvoi_ += t2 - t1;
  nbImages_++;

  const uint32_t maintenant = millis();
  if (maintenant - debutMesure_ >= 2000) {
    ips_ = nbImages_ * 1000.0f / (maintenant - debutMesure_);
    prepMs_ = tPrep_ / 1000.0f / nbImages_;
    envoiMs_ = tEnvoi_ / 1000.0f / nbImages_;
    Serial.printf("[fluidite] %s : %.1f images/s | preparation %.2f ms, envoi %.2f ms\n",
                  parLigne_ ? "LIG" : "PIX", ips_, prepMs_, envoiMs_);
    debutMesure_ = maintenant;
    nbImages_ = tPrep_ = tEnvoi_ = 0;
  }

  // Mesures dans le coin haut gauche, sur fond noir
  char texte[28];
  snprintf(texte, sizeof(texte), "%s %.0f i/s %.1fms", parLigne_ ? "LIG" : "PIX", ips_, envoiMs_);
  g.fillRect(0, 0, strlen(texte) * 6 + 1, 9, 0);
  g.setTextSize(1);
  g.setTextColor(0xFFFF);
  g.setCursor(1, 1);
  g.print(texte);
}
