#include "jeu_courtcircuit.h"
#include "journal.h"

#include <string.h>

using namespace courtcircuit;
using noyau::TypeEvenement;

namespace {
constexpr int16_t L = noyau::Ecran::LARGEUR, H = noyau::Ecran::HAUTEUR;
// 1 joueur : grille à gauche, cases de 7 px ; 2 joueurs : deux grilles, cases de 6 px
constexpr int CASE_SOLO = 7, X1 = 4, Y1 = 5;
constexpr int CASE_DUEL = 6, Y2 = 23;
constexpr int X2[2] = {4, 71};
constexpr int PANNEAU = 71;  // 1 joueur : première colonne des informations
constexpr int MANCHES_POUR_GAGNER = 3;
constexpr float DUREE_DEPART_S = 1.1f;
constexpr float ATTENTE_RESULTAT_S = 0.8f;  // appuis ignorés juste après la fin (on martelait)
constexpr float SEUIL_JOYSTICK = 0.6f, RETOUR_JOYSTICK = 0.3f;
// Descente au joystick gauche : à partir de 3/4 de la course, de plus en plus vite jusqu'à fond
// (fractions de la chute rapide : 5 à 15 rangées par seconde)
constexpr float SEUIL_DESCENTE = 0.75f, RETOUR_DESCENTE = 0.5f;
constexpr float DESCENTE_MIN = 0.2f, DESCENTE_MAX = 0.6f;

// Voix du mélangeur
constexpr uint8_t VOIX_ANNONCE = 0, VOIX_PIECE = 1, VOIX_GRILLE = 2, VOIX_MUSIQUE = 3;
constexpr float VOLUME_MUSIQUE = 0.30f;
constexpr uint32_t BUDGET_MUSIQUE_US = 4000;  // calcul des musiques, par image
constexpr uint32_t MESURES_AVANCE = 2;       // mesures calculées avant de jouer un morceau

constexpr uint16_t NOIR = 0, BLANC = couleur565(255, 255, 255), JAUNE = couleur565(255, 220, 60),
                   GRIS = couleur565(190, 190, 190), VERT = couleur565(90, 255, 120), ROUGE = couleur565(255, 70, 60),
                   FOND_CADRE = couleur565(8, 14, 18);
// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = place libre
const uint16_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1] = {
    couleur565(120, 120, 120), couleur565(255, 64, 64), couleur565(64, 160, 255), couleur565(64, 255, 64),
    couleur565(255, 208, 0)};
const char* const VITESSES[NB_VITESSES] = {"lente", "moyenne", "vive"};
}  // namespace

void JeuCourtCircuit::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  const uint32_t t0 = millis();
  image_ = c_->arene->allouer<uint16_t>((size_t)L * H);
  fond_ = c_->arene->allouer<uint16_t>((size_t)L * H);
  if (!image_ || !fond_) {
    noyau::journal.println("[courtcircuit] arene pleine : retour au menu");
    image_ = nullptr;
    quitter();
    return;
  }
  toile_.attacher(image_);
  for (int k = 0; k < (int)Effet::NB; k++) {
    const uint32_t n = tramesSon((Effet)k);
    int16_t* donnees = c_->arene->allouer<int16_t>(n);
    if (!donnees) continue;  // ce son restera muet
    synthetiser((Effet)k, donnees);
    sons_[k].donnees = donnees;
    sons_[k].trames = n;
    sons_[k].frequence = FREQUENCE_SONS;
    sons_[k].canaux = 1;
  }
  // Musiques : d'abord un des deux débuts (au hasard), puis la fin, puis l'autre début
  const bool neon = esp_random() & 1;
  ordre_[0] = neon ? Morceau::NEON : Morceau::RETRO;
  ordre_[1] = Morceau::COURSE;
  ordre_[2] = neon ? Morceau::RETRO : Morceau::NEON;
  for (Morceau m : ordre_) {
    tampons_[(int)m] = c_->arene->allouer<int16_t>(tramesMorceau(m));
    if (!tampons_[(int)m]) noyau::journal.println("[courtcircuit] arene pleine : une musique en moins");
  }
  debutCalcul_ = millis();
  noyau::journal.printf("[courtcircuit] sons et images prets en %lu ms\n", (unsigned long)(millis() - t0));
  choisirJoueurs();
  if (joueurs_[1]) nb_ = 2;
  allerAuChoix();
}

void JeuCourtCircuit::fin() { c_->audio->arreter(); }

// ---------- Sons ----------
void JeuCourtCircuit::son(Effet effet, uint8_t voix, float volume) {
  const noyau::Son& s = sons_[(int)effet];
  if (s.donnees) c_->audio->jouer(s, voix, volume);
}

void JeuCourtCircuit::musique(bool active) {
  if (active == musique_) return;
  musique_ = active;
  morceauJoue_ = false;
  if (active) jouerMorceau();
  else c_->audio->arreterVoix(VOIX_MUSIQUE);
}

void JeuCourtCircuit::jouerMorceau() {
  const Morceau m = deroulement_.morceau();
  if (!prete(m)) return;
  deroulement_.reprendre();
  morceauJoue_ = c_->audio->jouer(musiques_[(int)m], VOIX_MUSIQUE, VOLUME_MUSIQUE, true);
}

void JeuCourtCircuit::suivreMusique(float dt) {
  if (!morceauJoue_) {  // pas encore calculée au début de la manche
    jouerMorceau();
    return;
  }
  bool finProche = false;
  for (int k = 0; k < nb_; k++) finProche |= parties_[k].finProche();
  if (!deroulement_.actualiser(dt, finProche, prete(Morceau::COURSE))) return;
  noyau::journal.println("[courtcircuit] fin proche : musique de fin");
  morceauJoue_ = false;
  jouerMorceau();
}

void JeuCourtCircuit::preparerMusiques() {
  if (calculees_ >= (int)Morceau::NB) return;
  const Morceau m = ordre_[calculees_];
  int16_t* const tampon = tampons_[(int)m];
  if (!tampon) {
    calculees_++;
    return;
  }
  const uint32_t t0 = micros();
  if (!preparation_.enCours()) preparation_.commencer(m, tampon);
  bool finie = false;
  while (!finie && micros() - t0 < BUDGET_MUSIQUE_US) finie = preparation_.avancer();
  tempsCalcul_ += micros() - t0;
  // Jouable dès les premières mesures : la suite est calculée plus vite qu'elle n'est jouée
  noyau::Son& s = musiques_[(int)m];
  if (!s.donnees && preparation_.pretes() >= MESURES_AVANCE * tramesMesure(m)) {
    s.trames = tramesMorceau(m);
    s.frequence = FREQUENCE_MUSIQUE;
    s.canaux = 1;
    s.donnees = tampon;
    noyau::journal.printf("[courtcircuit] musique %d jouable %.1f s apres le lancement\n", (int)m, (millis() - debutCalcul_) / 1000.0f);
  }
  if (!finie) return;
  calculees_++;
  noyau::journal.printf("[courtcircuit] musique %d finie %.1f s apres le lancement (%lu ms de calcul)\n", (int)m,
                (millis() - debutCalcul_) / 1000.0f, (unsigned long)(tempsCalcul_ / 1000));
  tempsCalcul_ = 0;
}

// ---------- Déroulement ----------
// Les premiers joueurs connectés (J1 -> J4)
void JeuCourtCircuit::choisirJoueurs() {
  joueurs_[0] = joueurs_[1] = 0;
  int n = 0;
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS && n < 2; j++)
    if (c_->reseau->connecte(j)) joueurs_[n++] = j;
}

int JeuCourtCircuit::indiceJoueur(uint8_t joueur) const {
  for (int k = 0; k < nb_; k++)
    if (joueur && joueurs_[k] == joueur) return k;
  return -1;
}

bool JeuCourtCircuit::absent() const {
  for (int k = 0; k < nb_; k++)
    if (!c_->reseau->connecte(joueurs_[k])) return true;
  return false;
}

void JeuCourtCircuit::allerAuChoix() {
  phase_ = Phase::Choix;
  pause_ = false;
  musique(false);
  score_ = 0;
  manches_[0] = manches_[1] = 0;
  peindreFond();
  c_->reseau->texteTous("COURT-CIRCUIT : haut/bas = ligne, gauche/droite = valeur, Valider = jouer");
}

void JeuCourtCircuit::commencerManche() {
  const uint32_t graine = esp_random();  // mêmes pièces pour les deux
  for (int k = 0; k < nb_; k++) {
    parties_[k].commencer(graine, niveaux_[k], vitesse_);
    joystick_[k] = 0;
  }
  phase_ = Phase::Depart;
  attente_ = 0;
  pause_ = false;
  gagnant_ = -1;
  musique(false);
  // Morceau du début tiré au sort ; pas encore calculé : l'autre s'il l'est, sinon le premier prévu
  Morceau debut = esp_random() & 1 ? Morceau::NEON : Morceau::RETRO;
  if (!prete(debut)) debut = ordre_[0];
  deroulement_.commencer(debut);
  peindreFond();
  son(Effet::DEPART, VOIX_ANNONCE, 0.8f);
  c_->reseau->texteTous("Haut ou Valider = tourner, bas = accelerer, dé = poser d'un coup");
  if (nb_ == 2) noyau::journal.printf("[courtcircuit] manche : J%u niveau %d contre J%u niveau %d\n", joueurs_[0], niveaux_[0], joueurs_[1], niveaux_[1]);
  else noyau::journal.printf("[courtcircuit] J%u : niveau %d\n", joueurs_[0], niveaux_[0]);
}

void JeuCourtCircuit::terminerManche() {
  phase_ = Phase::Resultat;
  attente_ = 0;
  musique(false);
  char t[64];
  if (nb_ == 1) {
    const bool gagne = parties_[0].etat() == Etat::GAGNE;
    gagnant_ = gagne ? 0 : -1;
    score_ += parties_[0].score();
    snprintf(t, sizeof(t), "%s niveau %d, score %lu", gagne ? "Circuit repare !" : "Surcharge...", niveaux_[0], (unsigned long)score_);
  } else {
    // Gagne : celui qui a tout grillé, ou dont l'adversaire est bloqué (les deux à la fois : égalité)
    bool gagne[2];
    for (int k = 0; k < 2; k++)
      gagne[k] = parties_[k].etat() == Etat::GAGNE || parties_[1 - k].etat() == Etat::PERDU;
    for (int k = 0; k < 2; k++)
      if (parties_[k].etat() == Etat::PERDU) gagne[k] = false;
    gagnant_ = gagne[0] == gagne[1] ? -1 : gagne[0] ? 0 : 1;
    if (gagnant_ >= 0) manches_[gagnant_]++;
    if (gagnant_ < 0) snprintf(t, sizeof(t), "Egalite : %d a %d", manches_[0], manches_[1]);
    else snprintf(t, sizeof(t), "J%u gagne la manche : %d a %d", joueurs_[gagnant_], manches_[0], manches_[1]);
  }
  son(nb_ == 2 || gagnant_ == 0 ? Effet::GAGNE : Effet::PERDU, VOIX_ANNONCE, 0.9f);
  c_->reseau->texteTous(t);
  noyau::journal.printf("[courtcircuit] %s\n", t);
}

void JeuCourtCircuit::evenement(const noyau::Evenement& e) {
  const bool valider = e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton;
  switch (phase_) {
    case Phase::Choix: {
      choisirJoueurs();
      const int sens = e.type == TypeEvenement::Droite ? 1 : e.type == TypeEvenement::Gauche ? -1 : 0;
      if (e.type == TypeEvenement::Haut || e.type == TypeEvenement::Bas) {
        ligne_ = (ligne_ + (e.type == TypeEvenement::Bas ? 1 : 2)) % 3;
        son(Effet::DEPLACE, VOIX_PIECE, 1);
      } else if (sens) {
        if (ligne_ == 0) {
          nb_ = 3 - nb_;
        } else if (ligne_ == 1) {
          // À 2 joueurs, chacun règle son niveau
          const int k = nb_ == 2 && e.joueur && e.joueur == joueurs_[1] ? 1 : 0;
          niveaux_[k] += sens;
          if (niveaux_[k] < 1) niveaux_[k] = NIVEAU_MAX;
          if (niveaux_[k] > NIVEAU_MAX) niveaux_[k] = 1;
        } else {
          vitesse_ = (vitesse_ + sens + NB_VITESSES) % NB_VITESSES;
        }
        son(Effet::TOURNE, VOIX_PIECE, 1);
      } else if (valider) {
        // À 1 joueur, celui qui valide joue
        if (nb_ == 1 && e.joueur) joueurs_[0] = e.joueur;
        if (joueurs_[nb_ - 1]) commencerManche();
        else c_->reseau->texteTous("COURT-CIRCUIT : il manque un joueur");
      }
      break;
    }
    case Phase::Partie: {
      if (pause_) {
        if (e.type == TypeEvenement::De) allerAuChoix();
        break;
      }
      const int k = indiceJoueur(e.joueur);
      if (k < 0) break;
      Partie& p = parties_[k];
      switch (e.type) {
        case TypeEvenement::Gauche: p.action(Action::GAUCHE); break;
        case TypeEvenement::Droite: p.action(Action::DROITE); break;
        case TypeEvenement::Haut: {  // téléphone seulement : à la télécommande, tourner = joystick droit
          telecommande::Analogique manette;  // (le gauche poussé un peu vers le haut en visant tournait la pièce)
          if (!c_->entrees->analogique(e.joueur, manette)) p.action(Action::TOURNER);
          break;
        }
        case TypeEvenement::Valider: p.action(Action::TOURNER); break;
        case TypeEvenement::De: p.action(Action::LACHER); break;
        default: break;
      }
      break;
    }
    case Phase::Resultat:
      if (attente_ < ATTENTE_RESULTAT_S) break;
      if (e.type == TypeEvenement::De) {
        allerAuChoix();
      } else if (valider) {
        if (nb_ == 1) {
          if (gagnant_ == 0) {
            if (niveaux_[0] < NIVEAU_MAX) niveaux_[0]++;
          } else {
            score_ = 0;  // on recommence le niveau
          }
        } else if (manches_[0] >= MANCHES_POUR_GAGNER || manches_[1] >= MANCHES_POUR_GAGNER) {
          manches_[0] = manches_[1] = 0;
        }
        if (!absent()) commencerManche();
        else allerAuChoix();
      }
      break;
    default:
      break;
  }
}

void JeuCourtCircuit::commander(int k) {
  using noyau::Entrees;
  const uint8_t m = c_->entrees->maintenus(joueurs_[k]);
  const bool gauche = m & Entrees::MAINTENU_GAUCHE, droite = m & Entrees::MAINTENU_DROITE;
  telecommande::Analogique a;
  if (!c_->entrees->analogique(joueurs_[k], a)) {  // téléphone
    parties_[k].maintenir(gauche, droite, m & Entrees::MAINTENU_BAS ? 1.0f : 0.0f);
    joystick_[k] = 0;
    descente_[k] = false;
    return;
  }
  // Télécommande : descente progressive au joystick gauche
  descente_[k] = a.gy > (descente_[k] ? RETOUR_DESCENTE : SEUIL_DESCENTE);
  const float pousse = fmaxf(0.0f, (a.gy - SEUIL_DESCENTE) / (1 - SEUIL_DESCENTE));
  parties_[k].maintenir(gauche, droite, descente_[k] ? DESCENTE_MIN + (DESCENTE_MAX - DESCENTE_MIN) * pousse : 0.0f);
  // Joystick droit : un quart de tour par poussée
  if (joystick_[k] == 0 && fabsf(a.dx) > SEUIL_JOYSTICK) {
    joystick_[k] = a.dx > 0 ? 1 : -1;
    parties_[k].action(a.dx > 0 ? Action::TOURNER : Action::TOURNER_INVERSE);
  } else if (fabsf(a.dx) < RETOUR_JOYSTICK) {
    joystick_[k] = 0;
  }
}

void JeuCourtCircuit::jouerEvenements(int k) {
  const uint16_t e = parties_[k].prendreEvenements();
  // Un seul son par voix : le plus important
  if (e & EVT_POSE) son(Effet::POSE, VOIX_PIECE, 0.9f);
  else if (e & EVT_TOURNE) son(Effet::TOURNE, VOIX_PIECE, 0.8f);
  else if (e & EVT_DEPLACE) son(Effet::DEPLACE, VOIX_PIECE, 0.7f);
  if (e & EVT_ECLAIR) son(Effet::ECLAIR, VOIX_GRILLE, 1);
  else if (e & EVT_GRILLE) son(Effet::GRILLE, VOIX_GRILLE, 0.9f);
  else if (e & EVT_RESISTANCES) son(Effet::RESISTANCES, VOIX_GRILLE, 0.9f);
  if (e & EVT_CHAINE) son(Effet::CHAINE, VOIX_ANNONCE, 0.8f);
  else if (e & EVT_CHARGE) son(Effet::CHARGE, VOIX_ANNONCE, 0.7f);
}

void JeuCourtCircuit::actualiser(uint32_t dtMs) {
  if (!image_) return;
  const float dt = dtMs / 1000.0f;
  temps_ += dt;
  attente_ += dt;
  preparerMusiques();
  switch (phase_) {
    case Phase::Choix:
      choisirJoueurs();
      break;
    case Phase::Depart:
      if (attente_ < DUREE_DEPART_S) break;
      phase_ = Phase::Partie;
      musique(true);
      break;
    case Phase::Partie: {
      const bool manque = absent();
      if (manque != pause_) {
        pause_ = manque;
        musique(!manque);
        noyau::journal.printf("[courtcircuit] %s\n", manque ? "joueur absent : pause" : "reprise");
      }
      if (pause_) break;
      for (int k = 0; k < nb_; k++) {
        commander(k);
        parties_[k].actualiser(dt);
      }
      if (nb_ == 2)
        for (int k = 0; k < 2; k++) {
          const int n = parties_[k].prendreAttaque();
          if (n) {
            parties_[1 - k].recevoir(n);
            noyau::journal.printf("[courtcircuit] J%u envoie %d resistances\n", joueurs_[k], n);
          }
        }
      bool finie = false;
      for (int k = 0; k < nb_; k++) {
        jouerEvenements(k);
        finie |= parties_[k].finie();
      }
      if (finie) {
        terminerManche();
        break;
      }
      suivreMusique(dt);
      break;
    }
    default:
      break;
  }
}

// ---------- Dessin ----------
void JeuCourtCircuit::peindreFond() {
  Image f{fond_, L, H};
  peindreCircuit(f);
  if (phase_ == Phase::Choix) {
    assombrir(f, 8, 58, L - 16, 64, 7);  // derrière les lignes de réglage
    return;
  }
  if (nb_ == 1) {
    peindreCadre(f, X1, Y1, CASE_SOLO, COULEURS[joueurs_[0]]);
    assombrir(f, PANNEAU, 0, L - PANNEAU, H, 8);
  } else {
    for (int k = 0; k < 2; k++) {
      peindreCadre(f, X2[k], Y2, CASE_DUEL, COULEURS[joueurs_[k]]);
      assombrir(f, X2[k] - 2, 0, COLONNES * CASE_DUEL + 3, 20, 7);
    }
  }
}

void JeuCourtCircuit::texte(int16_t x, int16_t y, const char* t, uint16_t couleur) {
  toile_.texteContour(x, y, t, couleur, NOIR);
}
void JeuCourtCircuit::texteCentre(int16_t y, const char* t, uint16_t couleur) {
  texte((L - toile_.largeurTexte(t)) / 2, y, t, couleur);
}
void JeuCourtCircuit::cadre(int16_t y, int16_t hauteur) {
  toile_.fillRect(6, y, L - 12, hauteur, FOND_CADRE);
  toile_.drawRect(6, y, L - 12, hauteur, GRIS);
}

void JeuCourtCircuit::message(const char* titre, uint16_t couleur, const char* ligne1, const char* ligne2) {
  cadre(40, 50);
  toile_.setTextSize(strlen(titre) <= 9 ? 2 : 1);
  texteCentre(46, titre, couleur);
  toile_.setTextSize(1);
  texteCentre(66, ligne1, BLANC);
  texteCentre(78, ligne2, GRIS);
}

void JeuCourtCircuit::dessinerChoix() {
  Image im{image_, L, H};
  toile_.setTextSize(2);
  texteCentre(8, "COURT", JAUNE);
  texteCentre(25, "CIRCUIT", JAUNE);
  // Les trois bugs dansent sous le titre
  for (int k = 0; k < NB_COULEURS; k++)
    dessinerBug(im, 28 + k * 30, 43 + ((int)(temps_ * 4 + k) & 1), k, 2, (int)(temps_ * 4) + k);
  toile_.setTextSize(1);
  char t[24];
  for (int l = 0; l < 3; l++) {
    const int16_t y = 62 + 13 * l;
    const uint16_t c = l == ligne_ ? BLANC : GRIS;
    if (l == ligne_) {
      toile_.fillRect(9, y - 2, L - 18, 11, couleur565(0, 60, 80));
      texte(11, y, "<", JAUNE);
      texte(L - 17, y, ">", JAUNE);
    }
    if (l == 0) {
      snprintf(t, sizeof(t), nb_ == 1 ? "1 joueur" : "2 joueurs");
      texteCentre(y, t, c);
    } else if (l == 2) {
      snprintf(t, sizeof(t), "Vit. %s", VITESSES[vitesse_]);
      texteCentre(y, t, c);
    } else if (nb_ == 1) {
      snprintf(t, sizeof(t), "Niveau %d", niveaux_[0]);
      texteCentre(y, t, c);
    } else {
      // Le niveau de chacun, à sa couleur
      texteCentre(y, "Niv", c);
      for (int k = 0; k < 2; k++) {
        snprintf(t, sizeof(t), "%d", niveaux_[k]);
        texte(k ? 86 : 42 - toile_.largeurTexte(t), y, t, COULEURS[joueurs_[k]]);
      }
    }
  }
  if (joueurs_[nb_ - 1]) texteCentre(110, "Valider : jouer", VERT);
  else texteCentre(110, nb_ == 2 ? "Il faut 2 joueurs" : "Manette ?", ROUGE);
}

void JeuCourtCircuit::dessinerSolo() {
  Image im{image_, L, H};
  const Partie& p = parties_[0];
  dessinerGrille(im, X1, Y1, CASE_SOLO, p, temps_);
  toile_.setTextSize(1);
  char t[16];
  texte(PANNEAU + 2, 6, "Suivante", GRIS);
  dessinerApercu(im, PANNEAU + 19, 17, CASE_SOLO, p.suivante(), temps_);
  snprintf(t, sizeof(t), "Niv. %d", niveaux_[0]);
  texte(PANNEAU + 2, 29, t, BLANC);
  texte(PANNEAU + 2, 41, "Score", GRIS);
  snprintf(t, sizeof(t), "%lu", (unsigned long)(score_ + (phase_ == Phase::Resultat ? 0 : p.score())));
  texte(PANNEAU + 2, 51, t, JAUNE);
  texte(PANNEAU + 2, 63, "Eclair", GRIS);
  dessinerJauge(im, PANNEAU + 2, 73, 49, 6, p.charge(), temps_);
  // Les bugs qui restent, par couleur : ils dansent, puis disparaissent
  for (int k = 0; k < NB_COULEURS; k++) {
    const int n = p.bugs(k);
    const int16_t y = 83 + 14 * k;
    if (n) dessinerBug(im, PANNEAU + 6, y + ((int)(temps_ * 4 + k) & 1), k, 2, (int)(temps_ * 4) + k);
    snprintf(t, sizeof(t), "%d", n);
    texte(PANNEAU + 28, y + 3, t, n ? teinteJeu(k, 1) : GRIS);
  }
}

void JeuCourtCircuit::dessinerDuel() {
  Image im{image_, L, H};
  toile_.setTextSize(1);
  char t[16];
  for (int k = 0; k < 2; k++) {
    const Partie& p = parties_[k];
    const int x = X2[k];
    dessinerGrille(im, x, Y2, CASE_DUEL, p, temps_);
    // En haut : joueur et bugs restants, pièce suivante au-dessus de l'entrée, éclair, manches
    snprintf(t, sizeof(t), "J%u", joueurs_[k]);
    texte(x, 2, t, COULEURS[joueurs_[k]]);
    snprintf(t, sizeof(t), "%d", p.bugs());
    texte(x + 54 - toile_.largeurTexte(t), 2, t, p.bugs() <= 3 ? ROUGE : BLANC);
    dessinerApercu(im, x + 18, 3, CASE_DUEL, p.suivante(), temps_);
    dessinerEclair(im, x, 11, JAUNE);
    dessinerJauge(im, x + 6, 12, 23, 5, p.charge(), temps_);
    for (int m = 0; m < MANCHES_POUR_GAGNER; m++)
      dessinerEtoile(im, x + 31 + m * 8, 11, m < manches_[k] ? VERT : couleur565(50, 70, 60));
    // Résistances en route : clignotent à l'entrée de la grille
    if (p.enAttente() && ((int)(temps_ * 6) & 1))
      for (int n = 0; n < p.enAttente() && n < 9; n++) im.rect(x + n * CASE_DUEL + 1, Y2, 3, 2, ROUGE);
  }
}

void JeuCourtCircuit::dessiner() {
  if (!image_) return;
  memcpy(image_, fond_, (size_t)L * H * sizeof(uint16_t));
  if (phase_ == Phase::Choix) {
    dessinerChoix();
  } else {
    if (nb_ == 1) dessinerSolo();
    else dessinerDuel();
    char t[24];
    if (phase_ == Phase::Depart) {
      if (nb_ == 1) snprintf(t, sizeof(t), "Niveau %d", niveaux_[0]);
      else snprintf(t, sizeof(t), "J%u contre J%u", joueurs_[0], joueurs_[1]);
      message("PRET ?", JAUNE, t, "Grillez les bugs !");
    } else if (pause_) {
      message("PAUSE", JAUNE, "Joueur absent", "De : quitter");
    } else if (phase_ == Phase::Resultat) {
      if (nb_ == 1) {
        snprintf(t, sizeof(t), "Score %lu", (unsigned long)score_);
        const bool dernier = niveaux_[0] == NIVEAU_MAX;
        if (gagnant_ == 0) message(dernier ? "CHAMPION" : "REPARE !", VERT, t, "Valider : suite");
        else message("PANNE...", ROUGE, t, "Valider : rejouer");
      } else if (gagnant_ < 0) {
        message("EGALITE", JAUNE, "Manche nulle", "Valider : suite");
      } else {
        const bool match = manches_[gagnant_] >= MANCHES_POUR_GAGNER;
        char titre[12];
        snprintf(titre, sizeof(titre), "J%u GAGNE", joueurs_[gagnant_]);
        snprintf(t, sizeof(t), match ? "le match %d a %d !" : "la manche (%d a %d)", manches_[0], manches_[1]);
        message(titre, COULEURS[joueurs_[gagnant_]], t, match ? "Valider : revanche" : "Valider : suite");
      }
    }
  }
  c_->ecran->envoyerImage(image_);
}
