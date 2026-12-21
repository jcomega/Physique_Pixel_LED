#include "jeu_evasion.h"

#include "calculs.h"
#include "sons.h"
#include "journal.h"

namespace {
const char* const SON_ENNEMI = "/sons/ennemi.wav";  // un ennemi de plus
const char* const SON_ATTRAPE = "/sons/hungry.wav";
const char* const SON_RONFLE = "/sons/snoring.wav";
const char* const SONS_COEUR[3] = {"/sons/heartbeats1.wav", "/sons/heartbeats2.wav", "/sons/heartbeats3.wav"};
// Battement de cœur : un seul coup (le début du fichier), de plus en plus souvent quand
// l'ennemi accélère ; les micros écoutent entre deux coups
constexpr uint32_t DUREE_BATTEMENT_MS = 350;
const uint32_t PERIODES_BATTEMENT_MS[3] = {1500, 900, 500};  // lent, moyen, rapide
const char* const NOMS_VITESSE[3] = {"lent", "moyen", "rapide"};
// Ronflement (ennemi tout près) : 1 s de son, puis 1 s d'écoute
constexpr uint32_t DUREE_RONFLE_MS = 1000, ECOUTE_RONFLE_MS = 1000;
constexpr float DISTANCE_RONFLE = 30.0f;        // ennemi « tout près » de la bille (px entre les centres)
constexpr uint32_t DUREE_MAX_MS = 120000;    // 2 min par tour, sinon abandon
constexpr uint32_t DUREE_ARRIVEE_MS = 2500;  // résultat affiché avant le joueur suivant
// Bille : mêmes réglages que le labyrinthe
constexpr float GRAVITE = 0.010f;    // par degré d'inclinaison (px / image²)
constexpr float FROTTEMENT = 0.98f;  // par image
constexpr float VITESSE_MAX = 2.5f;  // px par image
constexpr float DUREE_IMAGE_MS = 20.0f;
// Seuil de bruit choisi avant chaque partie (dBFS)
constexpr int SEUIL_MIN = -70, SEUIL_MAX = -20, SEUIL_PAS = 5;
constexpr float LISSAGE_BRUIT = 0.15f;  // part de la nouvelle mesure à chaque image
// Vu-mètre de l'écran de choix : de -80 à -10 dBFS
constexpr float VU_MIN = -80.0f, VU_MAX = -10.0f;
constexpr int16_t VU_X = 8, VU_LARGEUR = 112;

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = sans téléphone (blanc)
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {255, 255, 255}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};

int16_t xVu(float db) {
  const float f = (db - VU_MIN) / (VU_MAX - VU_MIN);
  return VU_X + (int16_t)((f < 0 ? 0 : (f > 1 ? 1 : f)) * VU_LARGEUR);
}
}  // namespace

void JeuEvasion::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  auto& g = c_->ecran->gfx();
  murs_ = g.color565(40, 90, 255);
  sortie_ = g.color565(0, 230, 60);
  blanc_ = g.color565(255, 255, 255);
  gris_ = g.color565(90, 90, 90);
  jaune_ = g.color565(255, 200, 0);
  vert_ = g.color565(0, 200, 60);
  rouge_ = g.color565(255, 40, 40);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::FLECHE, sonFleche_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_ENNEMI, sonEnnemi_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::ARRIVEE, sonArrivee_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_ATTRAPE, sonAttrape_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_RONFLE, sonRonfle_);
  for (int i = 0; i < 3; i++) noyau::sons::charger(*c_->stockage, *c_->arene, SONS_COEUR[i], sonsCoeur_[i]);
  c_->audio->ecouter(true);  // micros mesurés dès qu'aucun son ne joue
  etat_ = Etat::ChoixSeuil;
  annoncerChoix();
}

void JeuEvasion::fin() {
  c_->audio->arreter();  // le son vient de l'arène
  c_->audio->ecouter(false);
}

uint16_t JeuEvasion::couleurJoueur(uint8_t joueur) const {
  const uint8_t* c = COULEURS[joueur <= noyau::Reseau::MAX_JOUEURS ? joueur : 0];
  return c_->ecran->gfx().color565(c[0], c[1], c[2]);
}

void JeuEvasion::formaterTemps(uint32_t ms, char* sortie, size_t taille) {
  if (ms == ABANDON) {
    snprintf(sortie, taille, "abandon");
  } else if (ms == ATTRAPE) {
    snprintf(sortie, taille, "attrape");
  } else {
    snprintf(sortie, taille, "%lu,%lu s", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000 / 100));
  }
}

// Bruit de la pièce : le plus fort des deux micros, lissé (pas de mesure pendant un son)
void JeuEvasion::mesurerBruit() {
  // Pendant un son les micros se taisent : on garde la dernière mesure (l'ennemi garde sa vitesse)
  if (!c_->audio->enEcoute() || c_->audio->enLecture()) return;
  float gauche, droite;
  c_->audio->niveaux(gauche, droite);
  const float niveau = gauche > droite ? gauche : droite;
  bruitDb_ += (niveau - bruitDb_) * LISSAGE_BRUIT;
}

// Sons de la course. Ennemi tout près : ronflement (1 s, puis 1 s d'écoute). Sinon, s'il
// bouge : un coup de cœur (fichier lent, moyen ou rapide selon sa vitesse), répété d'autant
// plus souvent qu'il va vite. Une ligne sur le port série par son joué (suivi des réglages).
void JeuEvasion::sonDeCourse(uint32_t maintenant) {
  if ((int32_t)(maintenant - prochainSon_) < 0) return;
  float distance = 1e9f;  // ennemi le plus proche
  for (int i = 0; i < nbEnnemis_; i++) {
    const float dx = ennemis_[i].x - bille_.x, dy = ennemis_[i].y - bille_.y;
    const float d = sqrtf(dx * dx + dy * dy);
    if (d < distance) distance = d;
  }
  const float f = vitesseEnnemi_ / evasion::VITESSE_MAX_ENNEMI;
  if (distance < DISTANCE_RONFLE) {
    if (noyau::sons::jouer(*c_->audio, sonRonfle_, DUREE_RONFLE_MS)) {
      prochainSon_ = maintenant + DUREE_RONFLE_MS + ECOUTE_RONFLE_MS;
      noyau::journal.printf("[evasion] ronflement : distance %.0f px, vitesse %.0f %%, bruit %.1f dB, seuil %d dB\n", distance,
                    f * 100, bruitDb_, seuilDb_);
      return;
    }
  } else if (vitesseEnnemi_ > 0) {
    const int i = f < 1.0f / 3 ? 0 : (f < 2.0f / 3 ? 1 : 2);
    if (noyau::sons::jouer(*c_->audio, sonsCoeur_[i], DUREE_BATTEMENT_MS)) {
      prochainSon_ = maintenant + PERIODES_BATTEMENT_MS[i];
      noyau::journal.printf("[evasion] coeur %s : vitesse %.0f %%, bruit %.1f dB, seuil %d dB, distance %.0f px\n",
                    NOMS_VITESSE[i], f * 100, bruitDb_, seuilDb_, distance);
      return;
    }
  }
  prochainSon_ = maintenant + 100;  // rien à jouer : on regarde de nouveau bientôt
}

// ---------- Déroulement ----------
void JeuEvasion::annoncerChoix() {
  char texte[112];
  snprintf(texte, sizeof(texte), "Evasion : %sseuil %d dB, %smurs %s — ▲ ▼ choisir, ◀ ▶ changer, Valider",
           ligneChoix_ == 0 ? "► " : "", seuilDb_, ligneChoix_ == 1 ? "► " : "", evasion::nomDensite(densite_));
  c_->reseau->texteTous(texte);
}

void JeuEvasion::nouvelleManche() {
  terrain_.creer(esp_random(), densite_);  // même terrain pour tous les joueurs de la manche
  // Participants : les téléphones connectés maintenant, dans l'ordre J1 -> J4
  nbParticipants_ = 0;
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++)
    if (c_->reseau->connecte(j)) participants_[nbParticipants_++] = j;
  if (nbParticipants_ == 0) participants_[nbParticipants_++] = 0;  // sans téléphone : un tour
  for (uint32_t& t : temps_) t = ABANDON;
  tour_ = 0;
  commencerTour();
}

void JeuEvasion::commencerTour() {
  etat_ = Etat::Attente;
  evasion::placerBille(bille_);
  nbEnnemis_ = 1;  // chaque tour repart avec un seul ennemi
  evasion::placerEnnemi(ennemis_[0], terrain_, 0);
  vitesseEnnemi_ = 0;
  prochainSon_ = 0;
  const uint8_t j = joueurDuTour();
  char texte[64];
  snprintf(texte, sizeof(texte), "Tour de J%u (%d/%d)", j, tour_ + 1, nbParticipants_);
  c_->reseau->texteTous(texte);
  if (j) c_->reseau->texte(j, "À toi ! Valider pour partir, puis penche la table. Silence !");
}

// Bouton dé : un ennemi de plus près de la sortie (4 au plus)
void JeuEvasion::ajouterEnnemi(uint8_t joueur) {
  if (nbEnnemis_ >= evasion::MAX_ENNEMIS) return;
  evasion::placerEnnemi(ennemis_[nbEnnemis_], terrain_, nbEnnemis_);
  nbEnnemis_++;
  noyau::sons::jouer(*c_->audio, sonEnnemi_);
  char texte[48];
  snprintf(texte, sizeof(texte), "J%u ajoute un ennemi (%d/%d)", joueur, nbEnnemis_, evasion::MAX_ENNEMIS);
  c_->reseau->texteTous(texte);
}

void JeuEvasion::terminerTour(uint32_t temps) {
  temps_[tour_] = temps;
  etat_ = Etat::Arrivee;
  finArrivee_ = millis() + DUREE_ARRIVEE_MS;
  char duree[16], texte[48];
  formaterTemps(temps, duree, sizeof(duree));
  snprintf(texte, sizeof(texte), "J%u : %s", joueurDuTour(), duree);
  c_->reseau->texteTous(texte);
  if (temps == ATTRAPE) {
    noyau::sons::jouer(*c_->audio, sonAttrape_);
  } else if (temps != ABANDON) {
    noyau::sons::jouer(*c_->audio, sonArrivee_);
  }
}

// Ordre des temps (tri par insertion : 4 joueurs au plus) ; attrapé et abandon en dernier
void JeuEvasion::trierClassement(int ordre[]) const {
  for (int i = 0; i < nbParticipants_; i++) {
    int k = i;
    while (k > 0 && temps_[ordre[k - 1]] > temps_[i]) {
      ordre[k] = ordre[k - 1];
      k--;
    }
    ordre[k] = i;
  }
}

void JeuEvasion::annoncerClassement() {
  etat_ = Etat::Classement;
  int ordre[noyau::Reseau::MAX_JOUEURS];
  trierClassement(ordre);
  if (temps_[ordre[0]] < ATTRAPE) noyau::sons::jouer(*c_->audio, sonVictoire_);  // pour le gagnant
  char texte[120] = "Classement :";
  for (int r = 0; r < nbParticipants_; r++) {
    char duree[16], ligne[32];
    formaterTemps(temps_[ordre[r]], duree, sizeof(duree));
    snprintf(ligne, sizeof(ligne), " %d. J%u %s ;", r + 1, participants_[ordre[r]], duree);
    strlcat(texte, ligne, sizeof(texte));
  }
  strlcat(texte, " Valider = rejouer, dé = réglages", sizeof(texte));
  c_->reseau->texteTous(texte);
}

void JeuEvasion::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  const bool valider = e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton;
  switch (etat_) {
    case Etat::ChoixSeuil:
      if (e.type == TypeEvenement::Haut || e.type == TypeEvenement::Bas) {
        ligneChoix_ = 1 - ligneChoix_;
        annoncerChoix();
        noyau::sons::jouer(*c_->audio, sonFleche_);
      } else if (e.type == TypeEvenement::Gauche || e.type == TypeEvenement::Droite) {
        const int sens = e.type == TypeEvenement::Droite ? 1 : -1;
        if (ligneChoix_ == 0) {
          seuilDb_ += sens * SEUIL_PAS;
          seuilDb_ = seuilDb_ < SEUIL_MIN ? SEUIL_MIN : (seuilDb_ > SEUIL_MAX ? SEUIL_MAX : seuilDb_);
        } else {
          densite_ = (evasion::Densite)((densite_ + evasion::NB_DENSITES + sens) % evasion::NB_DENSITES);
        }
        annoncerChoix();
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
      } else if (e.type == TypeEvenement::De) {
        ajouterEnnemi(e.joueur);
      }
      break;
    case Etat::Arrivee:
      if (valider) finArrivee_ = millis();  // passer tout de suite au joueur suivant
      break;
    case Etat::Classement:
      if (valider) {
        nouvelleManche();
      } else if (e.type == TypeEvenement::De) {
        etat_ = Etat::ChoixSeuil;
        annoncerChoix();
      }
      break;
    case Etat::Course:
      if (e.type == TypeEvenement::De) ajouterEnnemi(e.joueur);
      break;
  }
}

void JeuEvasion::actualiser(uint32_t dtMs) {
  const uint32_t maintenant = millis();
  mesurerBruit();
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
      evasion::avancerBille(bille_, terrain_, k);
      // Ennemi : vitesse selon le bruit de la pièce
      vitesseEnnemi_ = evasion::vitesseEnnemi(bruitDb_, (float)seuilDb_);
      bool attrapee = false;
      for (int i = 0; i < nbEnnemis_; i++) {  // tous à la même vitesse ; ils ne se gênent pas
        evasion::avancerEnnemi(ennemis_[i], terrain_, bille_, vitesseEnnemi_, k);
        attrapee |= evasion::attrape(bille_, ennemis_[i]);
      }
      sonDeCourse(maintenant);
      if (bille_.sortie) {
        terminerTour(ecoule);
      } else if (attrapee) {
        terminerTour(ATTRAPE);
      } else if (ecoule >= DUREE_MAX_MS) {
        terminerTour(ABANDON);
      } else if (ecoule / 1000 > secondesAnnoncees_) {  // chrono sur les téléphones
        secondesAnnoncees_ = ecoule / 1000;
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
void JeuEvasion::cadreTexte(int16_t y, uint16_t couleur, const char* texte) {
  auto& g = c_->ecran->gfx();
  const int16_t largeur = (int16_t)strlen(texte) * 6 + 8;
  const int16_t x = (noyau::Ecran::LARGEUR - largeur) / 2;
  g.fillRect(x, y, largeur, 13, 0);
  g.drawRect(x, y, largeur, 13, couleur);
  g.setTextColor(couleur);
  g.setCursor(x + 4, y + 3);
  g.print(texte);
}

void JeuEvasion::dessinerTerrain() {
  auto& g = c_->ecran->gfx();
  // Murs (cadre compris) : rectangles de 1 px de large
  for (int i = 0; i < terrain_.nbMurs; i++) {
    const evasion::Mur& m = terrain_.murs[i];
    if (m.x0 == m.x1) {
      g.drawFastVLine(m.x0, m.y0, m.y1 - m.y0 + 1, murs_);
    } else {
      g.drawFastHLine(m.x0, m.y0, m.x1 - m.x0 + 1, murs_);
    }
  }
  // Ouverture de sortie en vert
  const int16_t d = terrain_.debut, n = terrain_.fin - terrain_.debut + 1;
  switch (terrain_.cote) {
    case labyrinthe::HAUT: g.drawFastHLine(d, 0, n, sortie_); break;
    case labyrinthe::BAS: g.drawFastHLine(d, evasion::PIXELS - 1, n, sortie_); break;
    case labyrinthe::GAUCHE: g.drawFastVLine(0, d, n, sortie_); break;
    default: g.drawFastVLine(evasion::PIXELS - 1, d, n, sortie_); break;
  }
  if (!bille_.sortie) {
    g.fillCircle((int16_t)floorf(bille_.x), (int16_t)floorf(bille_.y), 3, couleurJoueur(joueurDuTour()));
  }
  for (int i = 0; i < nbEnnemis_; i++) dessinerEnnemi(ennemis_[i]);
}

// Ennemi : boule violette (rouge quand il va vite), un gros œil, une bouche tournée vers la
// bille qui s'ouvre et se ferme quand il avance
void JeuEvasion::dessinerEnnemi(const evasion::Ennemi& ennemi) {
  auto& g = c_->ecran->gfx();
  const float f = vitesseEnnemi_ / evasion::VITESSE_MAX_ENNEMI;  // 0 = immobile, 1 = au plus vite
  const uint16_t corps = g.color565(150 + (int)(105 * f), 50 - (int)(20 * f), 220 - (int)(180 * f));
  const float cx = ennemi.x, cy = ennemi.y, dx = ennemi.dirX, dy = ennemi.dirY;
  const int16_t x = (int16_t)floorf(cx), y = (int16_t)floorf(cy);
  g.fillCircle(x, y, (int16_t)evasion::RAYON_ENNEMI, corps);
  // Bouche : triangle noir vers la bille, ouverture qui varie avec le temps quand il bouge
  const float ouverture = f > 0 ? 0.25f + 0.45f * (0.5f + 0.5f * sinf(millis() / 70.0f)) : 0.15f;
  const float R = evasion::RAYON_ENNEMI + 1;
  const float c = cosf(ouverture), s = sinf(ouverture);
  g.fillTriangle(x, y, (int16_t)(cx + R * (dx * c - dy * s)), (int16_t)(cy + R * (dy * c + dx * s)),
                 (int16_t)(cx + R * (dx * c + dy * s)), (int16_t)(cy + R * (dy * c - dx * s)), 0);
  // Œil : sur le côté de la bouche, un peu en arrière, pupille tournée vers la bille
  const float ox = cx - dy * 2.5f - dx * 0.5f, oy = cy + dx * 2.5f - dy * 0.5f;
  g.fillCircle((int16_t)floorf(ox), (int16_t)floorf(oy), 1, blanc_);
  g.drawPixel((int16_t)floorf(ox + dx), (int16_t)floorf(oy + dy), 0);
}

void JeuEvasion::dessiner() {
  auto& g = c_->ecran->gfx();
  g.setTextSize(1);
  char texte[32];
  switch (etat_) {
    case Etat::ChoixSeuil: {
      g.setTextColor(jaune_);
      g.setCursor(43, 4);
      g.print("EVASION");
      // Deux lignes : seuil de bruit, puis murs ; la ligne choisie en jaune avec ◀ ▶
      const char* titres[2] = {"SEUIL DE BRUIT", "MURS"};
      const int16_t yTitre[2] = {20, 82};
      for (int i = 0; i < 2; i++) {
        const bool choisie = i == ligneChoix_;
        g.setTextSize(1);
        g.setTextColor(choisie ? jaune_ : gris_);
        g.setCursor((noyau::Ecran::LARGEUR - (int16_t)strlen(titres[i]) * 6) / 2, yTitre[i]);
        g.print(titres[i]);
        const int16_t y = yTitre[i] + 11;
        if (choisie) {
          g.fillTriangle(6, y + 7, 13, y, 13, y + 14, blanc_);
          g.fillTriangle(121, y + 7, 114, y, 114, y + 14, blanc_);
        }
        if (i == 0) {
          snprintf(texte, sizeof(texte), "%d DB", seuilDb_);
        } else {
          snprintf(texte, sizeof(texte), "%s", evasion::nomDensite(densite_));
        }
        g.setTextSize(2);
        g.setTextColor(choisie ? blanc_ : gris_);
        g.setCursor((noyau::Ecran::LARGEUR - (int16_t)strlen(texte) * 12) / 2, y);
        g.print(texte);
      }
      g.setTextSize(1);
      // Vu-mètre : bruit actuel (vert sous le seuil, rouge au-dessus) et repère du seuil
      const bool fort = bruitDb_ > seuilDb_;
      g.drawRect(VU_X - 1, 52, VU_LARGEUR + 2, 10, gris_);
      const int16_t largeur = xVu(bruitDb_) - VU_X;
      if (largeur > 0) g.fillRect(VU_X, 53, largeur, 8, fort ? rouge_ : vert_);
      g.drawFastVLine(xVu((float)seuilDb_), 49, 16, blanc_);
      g.setTextColor(fort ? rouge_ : vert_);
      const char* etat = fort ? "L'ENNEMI BOUGE" : "L'ENNEMI DORT";
      g.setCursor((noyau::Ecran::LARGEUR - (int16_t)strlen(etat) * 6) / 2, 67);
      g.print(etat);
      g.setTextColor(gris_);
      g.setCursor(10, 117);
      g.print("VALIDER POUR JOUER");
      break;
    }
    case Etat::Attente:
      dessinerTerrain();
      snprintf(texte, sizeof(texte), "J%u : VALIDER", joueurDuTour());
      cadreTexte(20, couleurJoueur(joueurDuTour()), joueurDuTour() ? texte : "VALIDER");
      break;
    case Etat::Course:
      dessinerTerrain();
      break;
    case Etat::Arrivee: {
      dessinerTerrain();
      char duree[16];
      formaterTemps(temps_[tour_], duree, sizeof(duree));
      if (temps_[tour_] == ATTRAPE) {
        snprintf(texte, sizeof(texte), "J%u ATTRAPE !", joueurDuTour());
      } else {
        snprintf(texte, sizeof(texte), "J%u : %s", joueurDuTour(), duree);
      }
      cadreTexte(20, couleurJoueur(joueurDuTour()), texte);
      break;
    }
    case Etat::Classement: {
      g.setTextColor(jaune_);
      g.setCursor(34, 6);
      g.print("CLASSEMENT");
      int ordre[noyau::Reseau::MAX_JOUEURS];
      trierClassement(ordre);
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
      g.print("DE : REGLAGES");
      break;
    }
  }
}
