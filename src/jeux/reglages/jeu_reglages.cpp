#include "jeu_reglages.h"

#include "memoire_reglages.h"
#include "sons.h"
#include "journal.h"

namespace {
constexpr uint32_t DUREE_SECOUSSE_MS = 600;                 // affichage de « SECOUSSE ! »
constexpr int16_t Y_PREMIERE = 20, HAUTEUR_LIGNE = 18;       // lignes à l'écran
}  // namespace

void JeuReglages::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  auto& g = c_->ecran->gfx();
  blanc_ = g.color565(255, 255, 255);
  gris_ = g.color565(90, 90, 90);
  jaune_ = g.color565(255, 200, 0);
  barre_ = g.color565(40, 90, 255);
  rouge_ = g.color565(255, 50, 50);
  ligne_ = 0;
  modifie_ = false;
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::FLECHE, sonFleche_);
  annoncer();
}

void JeuReglages::fin() {
  if (!modifie_) return;
  const bool ok = noyau::enregistrerReglages(*c_->reglages);
  noyau::journal.printf("Reglages : %s\n", ok ? "enregistres" : "ECHEC de l'enregistrement");
}

void JeuReglages::annoncer() {
  char texte[96];
  if (ligne_ == LIGNE_RECALIBRER) {
    snprintf(texte, sizeof(texte), "Réglages : Recalibrer — table à plat, puis Valider");
  } else {
    const reglages::Champ champ = (reglages::Champ)ligne_;
    char valeur[16];
    c_->reglages->formater(champ, valeur, sizeof(valeur));
    snprintf(texte, sizeof(texte), "Réglages : %s %s — ▲ ▼ choisir, ◀ ▶ changer", reglages::nom(champ), valeur);
  }
  c_->reseau->texteTous(texte);
}

void JeuReglages::appliquer(reglages::Champ champ) {
  const reglages::Reglages& r = *c_->reglages;
  switch (champ) {
    case reglages::LUMINOSITE: c_->ecran->luminosite(r.luminosite()); break;
    case reglages::VOLUME:
      c_->audio->volume(r.volume());  // le laser de la flèche fait entendre le niveau
      break;
    case reglages::SECOUSSE: c_->entrees->seuilSecousse(r.seuilSecousse()); break;
    default: break;  // sensibilité : lue par les jeux à chaque image
  }
}

void JeuReglages::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  const bool fleche = e.type == TypeEvenement::Haut || e.type == TypeEvenement::Bas ||
                      e.type == TypeEvenement::Gauche || e.type == TypeEvenement::Droite;
  switch (e.type) {
    case TypeEvenement::Haut:
      ligne_ = (ligne_ + NB_LIGNES - 1) % NB_LIGNES;
      annoncer();
      break;
    case TypeEvenement::Bas:
      ligne_ = (ligne_ + 1) % NB_LIGNES;
      annoncer();
      break;
    case TypeEvenement::Gauche:
    case TypeEvenement::Droite:
      if (ligne_ != LIGNE_RECALIBRER) {
        const reglages::Champ champ = (reglages::Champ)ligne_;
        c_->reglages->ajuster(champ, e.type == TypeEvenement::Droite ? +1 : -1);
        modifie_ = true;
        appliquer(champ);
        annoncer();
      }
      break;
    case TypeEvenement::Valider:
    case TypeEvenement::Bouton:
      if (ligne_ == LIGNE_RECALIBRER) {
        c_->entrees->recalibrer();
        c_->reseau->texteTous("Réglages : recalibrage, ne pas bouger la table");
      }
      break;
    case TypeEvenement::Secousse:
      finSecousse_ = millis() + DUREE_SECOUSSE_MS;
      break;
    default:
      break;
  }
  if (fleche) noyau::sons::jouer(*c_->audio, sonFleche_);  // après un changement de volume : au nouveau niveau
}

void JeuReglages::dessiner() {
  auto& g = c_->ecran->gfx();
  const reglages::Reglages& r = *c_->reglages;
  g.setTextSize(1);
  g.setTextColor(jaune_);
  g.setCursor(40, 4);
  g.print("REGLAGES");

  char valeur[16];
  for (int i = 0; i < NB_LIGNES; i++) {
    const int16_t y = Y_PREMIERE + i * HAUTEUR_LIGNE;
    const bool choisie = i == ligne_;
    g.setTextColor(choisie ? jaune_ : blanc_);
    if (choisie) {
      g.setCursor(0, y);
      g.print(">");
    }
    g.setCursor(8, y);
    if (i == LIGNE_RECALIBRER) {
      g.print("RECALIBRER");
      const bool pret = c_->entrees->inclinaison().valide;
      g.setTextColor(pret ? gris_ : jaune_);
      g.setCursor(pret ? 86 : 74, y);
      g.print(pret ? "VALIDER" : "EN COURS");
      continue;
    }
    const reglages::Champ champ = (reglages::Champ)i;
    g.print(reglages::nom(champ));
    r.formater(champ, valeur, sizeof(valeur));
    g.setCursor(127 - (int16_t)strlen(valeur) * 6, y);
    g.print(valeur);
    // Barre : position entre le minimum et le maximum
    const reglages::Bornes& b = reglages::bornes(champ);
    const int16_t largeur = (int16_t)(1 + (118L * (r.valeur(champ) - b.mini)) / (b.maxi - b.mini));
    g.drawFastHLine(8, y + 10, 119, gris_);
    g.fillRect(8, y + 9, largeur, 3, choisie ? jaune_ : barre_);
  }

  if ((int32_t)(finSecousse_ - millis()) > 0) {  // essai du seuil de secousse
    g.fillRect(28, 113, 72, 13, rouge_);
    g.setTextColor(blanc_);
    g.setCursor(34, 116);
    g.print("SECOUSSE !");
  }
}
