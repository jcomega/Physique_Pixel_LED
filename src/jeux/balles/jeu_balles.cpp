#include "jeu_balles.h"

namespace {
constexpr float BORD_MIN = 1, BORD_MAX = 126;  // intérieur du cadre (pixels)
constexpr float GRAVITE = 0.012f;    // accélération par degré d'inclinaison (px / image² à 50 images/s)
constexpr float FROTTEMENT = 0.995f; // par image : les balles finissent par ralentir
constexpr float VITESSE_MAX = 6.0f;  // px par image
constexpr float DUREE_IMAGE_MS = 20.0f;

float hasard(float mini, float maxi) { return mini + (maxi - mini) * (esp_random() % 10000) / 10000.0f; }
}  // namespace

void JeuBalles::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  cadre_ = c_->ecran->gfx().color565(60, 60, 90);
  for (int i = 0; i < BALLES_DEPART; i++) ajouterBalle();
  annoncer();
}

void JeuBalles::ajouterBalle() {
  if (nombre_ >= MAX_BALLES) return;
  calculs::Balle& b = balles_[nombre_];
  b.r = hasard(2.5f, 5.0f);
  b.x = hasard(20, 108);
  b.y = hasard(20, 108);
  b.vx = hasard(-2, 2);
  b.vy = hasard(-2, 2);
  // Couleur vive au hasard (une composante forte, les autres variées)
  const uint8_t r = esp_random() % 256, v = esp_random() % 256, bl = esp_random() % 256;
  const uint8_t fort = esp_random() % 3;
  couleurs_[nombre_] = c_->ecran->gfx().color565(fort == 0 ? 255 : r, fort == 1 ? 255 : v, fort == 2 ? 255 : bl);
  nombre_++;
}

void JeuBalles::annoncer() {
  char texte[64];
  snprintf(texte, sizeof(texte), "Balles : %d — penchez la table ; Valider = +1, dé = 5", nombre_);
  c_->reseau->texteTous(texte);
}

void JeuBalles::evenement(const noyau::Evenement& e) {
  switch (e.type) {
    case noyau::TypeEvenement::Valider:
      ajouterBalle();
      annoncer();
      break;
    case noyau::TypeEvenement::De:
      nombre_ = 0;
      for (int i = 0; i < BALLES_DEPART; i++) ajouterBalle();
      annoncer();
      break;
    case noyau::TypeEvenement::Secousse:
      for (int i = 0; i < nombre_; i++) {
        balles_[i].vx += hasard(-4, 4);
        balles_[i].vy += hasard(-4, 4);
      }
      break;
    default:
      break;
  }
}

void JeuBalles::actualiser(uint32_t dtMs) {
  const noyau::Inclinaison incl = c_->entrees->inclinaison();
  // Images plus ou moins longues : tout est exprimé pour une image de 20 ms
  const float k = (dtMs > 100 ? 100 : (dtMs == 0 ? 1 : dtMs)) / DUREE_IMAGE_MS;
  const float gravite = GRAVITE * c_->reglages->sensibilite();  // réglage « Sensibilité »
  for (int i = 0; i < nombre_; i++) {
    calculs::Balle& b = balles_[i];
    if (incl.valide) {  // la bille descend vers le bord le plus bas
      b.vx += incl.roulis * gravite * k;
      b.vy += incl.tangage * gravite * k;
    }
    b.vx = constrain(b.vx * FROTTEMENT, -VITESSE_MAX, VITESSE_MAX);
    b.vy = constrain(b.vy * FROTTEMENT, -VITESSE_MAX, VITESSE_MAX);
    // avancerBalle avance d'une image : vitesse mise à l'échelle le temps du pas
    calculs::Balle pas = b;
    pas.vx *= k;
    pas.vy *= k;
    calculs::avancerBalle(pas, BORD_MIN, BORD_MIN, BORD_MAX, BORD_MAX);
    b.x = pas.x;
    b.y = pas.y;
    if ((pas.vx > 0) != (b.vx > 0) && b.vx != 0) b.vx = -b.vx * 0.8f;  // rebond : perd un peu d'élan
    if ((pas.vy > 0) != (b.vy > 0) && b.vy != 0) b.vy = -b.vy * 0.8f;
  }
}

void JeuBalles::dessiner() {
  auto& g = c_->ecran->gfx();
  g.drawRect(0, 0, noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR, cadre_);
  for (int i = 0; i < nombre_; i++) {
    const calculs::Balle& b = balles_[i];
    g.fillCircle(lroundf(b.x), lroundf(b.y), lroundf(b.r), couleurs_[i]);
  }
}
