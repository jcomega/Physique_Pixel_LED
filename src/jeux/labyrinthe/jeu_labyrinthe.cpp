#include "jeu_labyrinthe.h"

#include "sons.h"

namespace {
const int TAILLES_PX[3] = {8, 9, 10};
constexpr uint32_t DUREE_MAX_MS = 120000;     // 2 min par tour, sinon abandon
constexpr uint32_t DUREE_ARRIVEE_MS = 2500;   // temps affiché avant le joueur suivant
// Bille : plus lente et plus freinée que dans « Balles », pour pouvoir la diriger
constexpr float GRAVITE = 0.010f;     // par degré d'inclinaison (px / image²)
constexpr float FROTTEMENT = 0.98f;   // par image
constexpr float VITESSE_MAX = 2.5f;   // px par image
constexpr float DUREE_IMAGE_MS = 20.0f;

// Sons : la bille qui roule (en boucle, selon sa vitesse), ses chocs, les 10 dernières secondes
const char* const SON_ROULE = "/sons/bille_roule.wav";
const char* const SON_MUR = "/sons/bille_mur.wav";
const char* const SON_TIC = "/sons/menu_b.wav";
constexpr uint8_t VOIX_ROULE = 1, VOIX_MUR = 2;
constexpr float CHOC_MIN = 0.6f;             // changement de vitesse (px par image) pour entendre un choc
constexpr uint32_t ENTRE_CHOCS_MS = 80;
constexpr uint32_t DERNIERES_SECONDES = 10;

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = sans téléphone (blanc)
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {255, 255, 255}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};
}  // namespace

void JeuLabyrinthe::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  auto& g = c_->ecran->gfx();
  murs_ = g.color565(40, 90, 255);
  sortie_ = g.color565(0, 230, 60);
  blanc_ = g.color565(255, 255, 255);
  gris_ = g.color565(90, 90, 90);
  jaune_ = g.color565(255, 200, 0);
  noir_ = 0;
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::FLECHE, sonFleche_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::ARRIVEE, sonArrivee_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_ROULE, sonRoule_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MUR, sonMur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_TIC, sonTic_);
  etat_ = Etat::ChoixTaille;
  annoncerTaille();
}

void JeuLabyrinthe::fin() { c_->audio->arreter(); }  // le son vient de l'arène

uint16_t JeuLabyrinthe::couleurJoueur(uint8_t joueur) const {
  const uint8_t* c = COULEURS[joueur <= noyau::Reseau::MAX_JOUEURS ? joueur : 0];
  return c_->ecran->gfx().color565(c[0], c[1], c[2]);
}

void JeuLabyrinthe::formaterTemps(uint32_t ms, char* sortie, size_t taille) {
  if (ms == ABANDON) {
    snprintf(sortie, taille, "abandon");
  } else {
    snprintf(sortie, taille, "%lu,%lu s", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000 / 100));
  }
}

// ---------- Déroulement ----------
void JeuLabyrinthe::annoncerTaille() {
  const labyrinthe::Geometrie g = labyrinthe::Geometrie::pour(TAILLES_PX[indiceTaille_]);
  char texte[96];
  snprintf(texte, sizeof(texte), "Labyrinthe : cases de %d px (%d x %d) — ◀ ▶ puis Valider", TAILLES_PX[indiceTaille_],
           g.cases, g.cases);
  c_->reseau->texteTous(texte);
}

void JeuLabyrinthe::nouvelleManche() {
  geometrie_ = labyrinthe::Geometrie::pour(TAILLES_PX[indiceTaille_]);
  lab_.generer(geometrie_.cases, esp_random());
  // Participants : les téléphones connectés maintenant, dans l'ordre J1 -> J4
  nbParticipants_ = 0;
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++)
    if (c_->reseau->connecte(j)) participants_[nbParticipants_++] = j;
  if (nbParticipants_ == 0) participants_[nbParticipants_++] = 0;  // sans téléphone : un tour
  for (uint32_t& t : temps_) t = ABANDON;
  tour_ = 0;
  commencerTour();
}

void JeuLabyrinthe::commencerTour() {
  etat_ = Etat::Attente;
  labyrinthe::placerBille(bille_, lab_, geometrie_);
  const uint8_t j = joueurDuTour();
  char texte[64];
  snprintf(texte, sizeof(texte), "Tour de J%u (%d/%d)", j, tour_ + 1, nbParticipants_);
  c_->reseau->texteTous(texte);
  if (j) c_->reseau->texte(j, "À toi ! Valider pour partir, puis penche la table");
}

void JeuLabyrinthe::terminerTour(uint32_t temps) {
  temps_[tour_] = temps;
  etat_ = Etat::Arrivee;
  finArrivee_ = millis() + DUREE_ARRIVEE_MS;
  char duree[16], texte[48];
  formaterTemps(temps, duree, sizeof(duree));
  snprintf(texte, sizeof(texte), "J%u : %s", joueurDuTour(), duree);
  c_->reseau->texteTous(texte);
  c_->audio->arreterVoix(VOIX_ROULE);
  if (temps != ABANDON) noyau::sons::jouer(*c_->audio, sonArrivee_);
}

void JeuLabyrinthe::annoncerClassement() {
  etat_ = Etat::Classement;
  // Ordre des temps (tri par insertion : 4 joueurs au plus)
  int ordre[noyau::Reseau::MAX_JOUEURS];
  for (int i = 0; i < nbParticipants_; i++) {
    int k = i;
    while (k > 0 && temps_[ordre[k - 1]] > temps_[i]) {
      ordre[k] = ordre[k - 1];
      k--;
    }
    ordre[k] = i;
  }
  if (temps_[ordre[0]] != ABANDON) noyau::sons::jouer(*c_->audio, sonVictoire_);  // pour le gagnant
  char texte[120] = "Classement :";
  for (int r = 0; r < nbParticipants_; r++) {
    char duree[16], ligne[32];
    formaterTemps(temps_[ordre[r]], duree, sizeof(duree));
    snprintf(ligne, sizeof(ligne), " %d. J%u %s ;", r + 1, participants_[ordre[r]], duree);
    strlcat(texte, ligne, sizeof(texte));
  }
  strlcat(texte, " Valider = rejouer, dé = taille", sizeof(texte));
  c_->reseau->texteTous(texte);
}

void JeuLabyrinthe::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  const bool valider = e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton;
  switch (etat_) {
    case Etat::ChoixTaille:
      if (e.type == TypeEvenement::Gauche || e.type == TypeEvenement::Haut) {
        indiceTaille_ = (indiceTaille_ + 2) % 3;
        annoncerTaille();
        noyau::sons::jouer(*c_->audio, sonFleche_);
      } else if (e.type == TypeEvenement::Droite || e.type == TypeEvenement::Bas) {
        indiceTaille_ = (indiceTaille_ + 1) % 3;
        annoncerTaille();
        noyau::sons::jouer(*c_->audio, sonFleche_);
      } else if (valider) {
        nouvelleManche();
      }
      break;
    case Etat::Attente:
      // Seul le joueur du tour lance son chrono (n'importe qui s'il n'y a pas de téléphone)
      if (valider && (joueurDuTour() == 0 || e.joueur == joueurDuTour())) {
        etat_ = Etat::Course;
        debutCourse_ = millis();
        secondesAnnoncees_ = 0;
        if (sonRoule_.donnees) c_->audio->jouer(sonRoule_, VOIX_ROULE, 0.0f, true);
      }
      break;
    case Etat::Arrivee:
      if (valider) finArrivee_ = millis();  // passer tout de suite au joueur suivant
      break;
    case Etat::Classement:
      if (valider) {
        nouvelleManche();
      } else if (e.type == TypeEvenement::De) {
        etat_ = Etat::ChoixTaille;
        annoncerTaille();
      }
      break;
    case Etat::Course:
      break;
  }
}

void JeuLabyrinthe::actualiser(uint32_t dtMs) {
  const uint32_t maintenant = millis();
  switch (etat_) {
    case Etat::Attente:
      // Joueur parti pendant son tour : abandon, au suivant
      if (joueurDuTour() != 0 && !c_->reseau->connecte(joueurDuTour())) terminerTour(ABANDON);
      break;
    case Etat::Course: {
      const uint32_t ecoule = maintenant - debutCourse_;
      const noyau::Inclinaison incl = c_->entrees->inclinaison();
      const float k = (dtMs > 100 ? 100 : (dtMs == 0 ? 1 : dtMs)) / DUREE_IMAGE_MS;
      const float gravite = GRAVITE * c_->reglages->sensibilite();  // réglage « Sensibilité »
      if (incl.valide) {  // la bille descend vers le bord le plus bas
        bille_.vx += incl.roulis * gravite * k;
        bille_.vy += incl.tangage * gravite * k;
      }
      bille_.vx = constrain(bille_.vx * FROTTEMENT, -VITESSE_MAX, VITESSE_MAX);
      bille_.vy = constrain(bille_.vy * FROTTEMENT, -VITESSE_MAX, VITESSE_MAX);
      const float vxAvant = bille_.vx, vyAvant = bille_.vy;
      labyrinthe::avancerBille(bille_, lab_, geometrie_, k);
      // Sons : roulement plus fort et plus aigu avec la vitesse, choc selon la vitesse perdue
      const float allure = fminf(1.0f, sqrtf(bille_.vx * bille_.vx + bille_.vy * bille_.vy) / VITESSE_MAX);
      c_->audio->regler(VOIX_ROULE, 0.7f * allure, 0.7f + 0.6f * allure);
      const float choc = fmaxf(fabsf(bille_.vx - vxAvant), fabsf(bille_.vy - vyAvant));
      if (choc > CHOC_MIN && sonMur_.donnees && maintenant - dernierChoc_ >= ENTRE_CHOCS_MS) {
        dernierChoc_ = maintenant;
        c_->audio->jouer(sonMur_, VOIX_MUR, fminf(1.0f, 0.25f + 0.25f * choc));
      }
      if (bille_.sortie) {
        terminerTour(ecoule);
      } else if (ecoule >= DUREE_MAX_MS) {
        terminerTour(ABANDON);
      } else if (ecoule / 1000 > secondesAnnoncees_) {  // chrono sur les téléphones
        secondesAnnoncees_ = ecoule / 1000;
        if (secondesAnnoncees_ >= DUREE_MAX_MS / 1000 - DERNIERES_SECONDES) noyau::sons::jouer(*c_->audio, sonTic_);
        char texte[32];
        snprintf(texte, sizeof(texte), "J%u : %lu s", joueurDuTour(), (unsigned long)secondesAnnoncees_);
        c_->reseau->texteTous(texte);
      }
      break;
    }
    case Etat::Arrivee:
      if ((int32_t)(maintenant - finArrivee_) >= 0) {
        if (++tour_ < nbParticipants_) {
          commencerTour();
        } else {
          annoncerClassement();
        }
      }
      break;
    default:
      break;
  }
}

// ---------- Dessin ----------
void JeuLabyrinthe::cadreTexte(int16_t y, uint16_t couleur, const char* texte) {
  auto& g = c_->ecran->gfx();
  const int16_t largeur = (int16_t)strlen(texte) * 6 + 8;
  const int16_t x = (noyau::Ecran::LARGEUR - largeur) / 2;
  g.fillRect(x, y, largeur, 13, noir_);
  g.drawRect(x, y, largeur, 13, couleur);
  g.setTextColor(couleur);
  g.setCursor(x + 4, y + 3);
  g.print(texte);
}

void JeuLabyrinthe::dessinerLabyrinthe() {
  auto& g = c_->ecran->gfx();
  const labyrinthe::Geometrie& geo = geometrie_;
  const int n = lab_.cases();
  // Murs du haut et de gauche de chaque case, puis bords droit et bas (extrémités comprises)
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      const int x0 = geo.bord(x), x1 = geo.bord(x + 1), y0 = geo.bord(y), y1 = geo.bord(y + 1);
      if (lab_.mur(x, y, labyrinthe::HAUT)) g.drawFastHLine(x0, y0, x1 - x0 + 1, murs_);
      if (lab_.mur(x, y, labyrinthe::GAUCHE)) g.drawFastVLine(x0, y0, y1 - y0 + 1, murs_);
      if (x == n - 1 && lab_.mur(x, y, labyrinthe::DROITE)) g.drawFastVLine(x1, y0, y1 - y0 + 1, murs_);
      if (y == n - 1 && lab_.mur(x, y, labyrinthe::BAS)) g.drawFastHLine(x0, y1, x1 - x0 + 1, murs_);
    }
  }
  // Ouverture de sortie en vert (entre ses deux poteaux)
  const int sx = lab_.sortieX(), sy = lab_.sortieY();
  switch (lab_.sortieCote()) {
    case labyrinthe::HAUT: g.drawFastHLine(geo.bord(sx) + 1, geo.bord(0), geo.bord(sx + 1) - geo.bord(sx) - 1, sortie_); break;
    case labyrinthe::BAS: g.drawFastHLine(geo.bord(sx) + 1, geo.bord(n), geo.bord(sx + 1) - geo.bord(sx) - 1, sortie_); break;
    case labyrinthe::GAUCHE: g.drawFastVLine(geo.bord(0), geo.bord(sy) + 1, geo.bord(sy + 1) - geo.bord(sy) - 1, sortie_); break;
    case labyrinthe::DROITE: g.drawFastVLine(geo.bord(n), geo.bord(sy) + 1, geo.bord(sy + 1) - geo.bord(sy) - 1, sortie_); break;
  }
  // Bille, à la couleur du joueur (pixels dans la zone testée par la physique)
  if (!bille_.sortie) {
    g.fillCircle((int16_t)floorf(bille_.x), (int16_t)floorf(bille_.y), geo.rayonBille(), couleurJoueur(joueurDuTour()));
  }
}

void JeuLabyrinthe::dessiner() {
  auto& g = c_->ecran->gfx();
  g.setTextSize(1);
  char texte[32];
  switch (etat_) {
    case Etat::ChoixTaille: {
      const int px = TAILLES_PX[indiceTaille_];
      const labyrinthe::Geometrie geo = labyrinthe::Geometrie::pour(px);
      g.setTextColor(jaune_);
      g.setCursor(34, 8);
      g.print("LABYRINTHE");
      g.setTextColor(gris_);
      g.setCursor(16, 28);
      g.print("TAILLE DES CASES");
      // ◀ 9 PX ▶ en grand
      g.fillTriangle(14, 56, 22, 48, 22, 64, blanc_);
      g.fillTriangle(113, 56, 105, 48, 105, 64, blanc_);
      g.setTextSize(2);
      g.setTextColor(blanc_);
      snprintf(texte, sizeof(texte), "%d PX", px);
      g.setCursor((noyau::Ecran::LARGEUR - (int16_t)strlen(texte) * 12) / 2, 49);
      g.print(texte);
      g.setTextSize(1);
      snprintf(texte, sizeof(texte), "%d x %d CASES", geo.cases, geo.cases);
      g.setTextColor(murs_);
      g.setCursor((noyau::Ecran::LARGEUR - (int16_t)strlen(texte) * 6) / 2, 74);
      g.print(texte);
      // Aperçu : une case à la vraie taille avec la bille
      const int16_t x0 = 64 - px / 2, y0 = 88;
      g.drawRect(x0, y0, px + 1, px + 1, murs_);
      g.fillCircle(x0 + px / 2, y0 + px / 2, geo.rayonBille(), blanc_);
      g.setTextColor(gris_);
      g.setCursor(10, 112);
      g.print("VALIDER POUR JOUER");
      break;
    }
    case Etat::Attente:
      dessinerLabyrinthe();
      snprintf(texte, sizeof(texte), "J%u : VALIDER", joueurDuTour());
      cadreTexte(4, couleurJoueur(joueurDuTour()), joueurDuTour() ? texte : "VALIDER");
      break;
    case Etat::Course:
      dessinerLabyrinthe();
      break;
    case Etat::Arrivee: {
      dessinerLabyrinthe();
      char duree[16];
      formaterTemps(temps_[tour_], duree, sizeof(duree));
      snprintf(texte, sizeof(texte), "J%u : %s", joueurDuTour(), duree);
      cadreTexte(4, couleurJoueur(joueurDuTour()), texte);
      break;
    }
    case Etat::Classement: {
      g.setTextColor(jaune_);
      g.setCursor(34, 6);
      g.print("CLASSEMENT");
      // Même tri que annoncerClassement (4 joueurs au plus)
      int ordre[noyau::Reseau::MAX_JOUEURS];
      for (int i = 0; i < nbParticipants_; i++) {
        int k = i;
        while (k > 0 && temps_[ordre[k - 1]] > temps_[i]) {
          ordre[k] = ordre[k - 1];
          k--;
        }
        ordre[k] = i;
      }
      for (int r = 0; r < nbParticipants_; r++) {
        char duree[16];
        formaterTemps(temps_[ordre[r]], duree, sizeof(duree));
        const uint8_t j = participants_[ordre[r]];
        snprintf(texte, sizeof(texte), "%d. J%u  %s", r + 1, j, duree);
        g.setTextColor(couleurJoueur(j));
        g.setCursor(16, 28 + r * 16);
        g.print(texte);
      }
      g.setTextColor(gris_);
      g.setCursor(10, 100);
      g.print("VALIDER : REJOUER");
      g.setCursor(10, 112);
      g.print("DE : TAILLE");
      break;
    }
  }
}
