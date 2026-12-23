#include "jeu_arenecombat.h"

#include <math.h>
#include <string.h>

#include "aventure_dessin_lave.h"
#include "dessin_voiture.h"
#include "sons.h"
#include "journal.h"

using namespace pixelroad;
using namespace arenecombat;

namespace {
constexpr int16_t L = noyau::Ecran::LARGEUR, H = noyau::Ecran::HAUTEUR;
constexpr float DUREE_GLISSEMENT_S = 0.5f;   // l'image glisse vers l'arène suivante
constexpr float DUREE_DECOMPTE_S = 3;
constexpr float DUREE_DESTRUCTION_S = 1;     // explosion de la voiture, avant le score
constexpr float DUREE_FIN_MANCHE_S = DUREE_DESTRUCTION_S + 3;  // score, puis manche suivante
constexpr float DUREE_FIN_MATCH_S = DUREE_DESTRUCTION_S + 6;       // gagnant du match, puis retour au menu
constexpr float ATTENTE_FIN_MATCH_S = DUREE_DESTRUCTION_S + 1;     // appuis ignorés juste après la fin du match
constexpr float CLIGNOTE_DEPANNAGE_S = 1;     // pour retrouver sa voiture (elle reste vulnérable)
constexpr uint32_t BUDGET_SUIVANTE_US = 4000;  // préparation de l'arène suivante, par image
constexpr uint32_t PERIODE_JOURNAL_MS = 2000;

// Sons : un moteur en boucle par voiture, chocs, barrière de l'arène suivante
const char* const SON_MOTEUR = "/sons/moteur.wav";
const char* const SON_ARBRE = "/sons/arbre.wav";  // comme AVENTURE
const char* const SON_CHOC = "/sons/collision.wav";
const char* const SON_BARRIERE = "/sons/barriere.wav";
const char* const SON_CANON = "/sons/canon_a.wav";
const char* const SON_IMPACT = "/sons/touche_a.wav";
const char* const SON_MINE = "/sons/mine_a.wav";
const char* const SON_POSEE = "/sons/mine_posee.wav";
const char* const SON_BONUS = "/sons/bonus.wav";
const char* const SON_MUR = "/sons/mur.wav";
const char* const SON_DETRUITE = "/sons/detruite.wav";
const char* const SON_DEPANNAGE = "/sons/test.wav";  // comme Pixel Road
constexpr uint8_t VOIX_BARRIERE = 0, VOIX_CHOC = 2, VOIX_BIP = 2, VOIX_ARME = 0, VOIX_EXPLOSION = 2;
constexpr uint8_t VOIX_MOTEURS[2] = {1, 3};
constexpr float REGIME_PX_S = 54;       // vitesse du moteur à fond (comme AVENTURE)
constexpr float ECHELLE_TANK = 0.85f;  // environ 10 x 8 px : il tient dans les passages

constexpr uint16_t NOIR = 0, BLANC = rgb565(255, 255, 255), JAUNE = rgb565(255, 210, 40),
                   GRIS = rgb565(150, 150, 150), FOND_CADRE = rgb565(16, 20, 28);

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = place libre (gris)
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {120, 120, 120}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};

const uint8_t* rgbJoueur(uint8_t joueur) { return COULEURS[joueur <= noyau::Reseau::MAX_JOUEURS ? joueur : 0]; }
uint16_t couleurJoueur(uint8_t joueur) { return teinte(rgbJoueur(joueur)); }

const char* const NOMS_SUIVANTE[] = {"aucune", "grille", "tuiles", "fond", "prete"};
}  // namespace

void JeuAreneCombat::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  image_ = c_->arene->allouer<uint16_t>((size_t)L * H);
  for (auto& f : fonds_) f = c_->arene->allouer<uint16_t>((size_t)COTE_ARENE * COTE_ARENE);
  void* memoireTuiles = c_->arene->allouer(Tuiles::tailleMemoire(), 4);
  if (!image_ || !fonds_[0] || !fonds_[1] || !memoireTuiles) {
    noyau::journal.println("[arenecombat] arene pleine : retour au menu");
    image_ = nullptr;
    quitter();
    return;
  }
  toile_.attacher(image_);
  tuiles_.initialiser(&monde_, memoireTuiles);
  noyau::journal.printf("[arenecombat] memoire : image %u Ko, fonds 2 x %u Ko, tuiles %u Ko\n", (unsigned)(L * H * 2 / 1024),
                (unsigned)(COTE_ARENE * COTE_ARENE * 2 / 1024), (unsigned)(Tuiles::tailleMemoire() / 1024));
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MOTEUR, sonMoteur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_CHOC, sonChoc_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_BARRIERE, sonBarriere_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_CANON, sonCanon_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_IMPACT, sonImpact_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MINE, sonMine_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_POSEE, sonPosee_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_BONUS, sonBonus_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_DEPANNAGE, sonDepannage_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MUR, sonMur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_ARBRE, sonArbre_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_DETRUITE, sonDetruite_);
  creerSon(courtcircuit::Effet::BIP, sonBip_);
  creerSon(courtcircuit::Effet::BIP_DEPART, sonDepart_);
  creerSon(courtcircuit::Effet::VIDE, sonVide_);
  nouvellePartie();
  debutMesure_ = millis();
}

// Son calculé en mémoire (rien sur la carte SD) ; muet si l'arène est pleine
void JeuAreneCombat::creerSon(courtcircuit::Effet effet, noyau::Son& son) {
  const uint32_t n = courtcircuit::tramesSon(effet);
  int16_t* donnees = c_->arene->allouer<int16_t>(n);
  if (!donnees) return;
  courtcircuit::synthetiser(effet, donnees);
  son.donnees = donnees;
  son.trames = n;
  son.frequence = courtcircuit::FREQUENCE_SONS;
  son.canaux = 1;
}

void JeuAreneCombat::fin() { c_->audio->arreter(); }

// ---------- Déroulement ----------
// Nouveau monde, première arène prête d'un coup (écran d'attente), voitures aux places de départ
void JeuAreneCombat::nouvellePartie() {
  const uint32_t t0 = micros();
  graine_ = esp_random();
  monde_.initialiser(graine_, true);  // moins de décor et d'eau que Pixel Road
  tuiles_.vider();
  courante_ = 0;
  ancienne_ = 1;
  preparation_.commencer(monde_, graine_, nullptr, arenes_[0]);
  preparation_.finir();
  fenetreTuiles();
  for (int k = 0; k < 4; k++) composerTuile(0, k, true);
  duel_.commencer(monde_, arenes_[0]);
  oublierTraces();
  commencerSuivante();
  phase_ = Phase::Attente;
  for (uint8_t voix : VOIX_MOTEURS) c_->audio->arreterVoix(voix);
  choisirJoueurs();
  noyau::journal.printf("[arenecombat] monde %lu : premiere arene en %.0f ms%s\n", (unsigned long)graine_,
                (micros() - t0) / 1000.0f, arenes_[0].piste ? " (piste)" : "");
  c_->reseau->texteTous("ARENE COMBAT : 2 joueurs, Valider pour jouer");
}

// Les 2 premiers joueurs connectés (J1 -> J4)
void JeuAreneCombat::choisirJoueurs() {
  joueurs_[0] = joueurs_[1] = 0;
  int n = 0;
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS && n < 2; j++)
    if (c_->reseau->connecte(j)) joueurs_[n++] = j;
}

void JeuAreneCombat::commencerSuivante() {
  preparation_.commencer(monde_, graine_, &arenes_[courante_], arenes_[1 - courante_]);
  suivante_ = Suivante::Arene;
  debutSuivante_ = millis();
  usSuivante_ = imagesSuivante_ = 0;
}

// Fenêtre des tuiles : l'arène courante et la suivante (collée à sa sortie) y tiennent toutes les
// deux (5 x 5 cases autour du centre)
void JeuAreneCombat::fenetreTuiles() {
  const Arene& a = arenes_[courante_];
  tuiles_.fenetre(a.ci + 1, a.sortie.bord == HAUT ? a.cj : a.cj + 1);
}

// Tuile k (0 à 3) de l'arène de la place p, avec mur et piste, recopiée dans son fond ;
// exiger : peinte tout de suite si elle n'est pas prête (sinon rien)
void JeuAreneCombat::composerTuile(int p, int k, bool exiger) {
  const Arene& a = arenes_[p];
  const int32_t i = a.ci + k % 2, j = a.cj + k / 2;
  const uint16_t* pixels = exiger ? tuiles_.exiger(i, j) : tuiles_.pixels(i, j);
  if (!pixels) return;
  memcpy(tampon_, pixels, sizeof(tampon_));
  peindreArene(a, i, j, tampon_);
  uint16_t* fond = fonds_[p] + (k / 2) * CASE * COTE_ARENE + (k % 2) * CASE;
  for (int y = 0; y < CASE; y++) memcpy(fond + y * COTE_ARENE, tampon_ + y * CASE, CASE * sizeof(uint16_t));
}

// Un peu de la préparation de l'arène suivante (grille, puis tuiles, puis fond) dans le temps donné
void JeuAreneCombat::preparerSuivante(uint32_t budgetUs) {
  if (suivante_ == Suivante::Aucune || suivante_ == Suivante::Prete) return;
  const uint32_t t0 = micros();
  fenetreTuiles();
  const Arene& a = arenes_[1 - courante_];
  do {
    switch (suivante_) {
      case Suivante::Arene:
        if (preparation_.avancer()) suivante_ = Suivante::Tuiles;
        break;
      case Suivante::Tuiles: {
        bool toutes = true;
        for (int k = 0; k < 4; k++) toutes &= tuiles_.pixels(a.ci + k % 2, a.cj + k / 2) != nullptr;
        if (toutes) {
          suivante_ = Suivante::Fond;
          tuilesComposees_ = 0;
        } else if (!tuiles_.avancer(a.x0() + COTE_ARENE / 2, a.y0() + COTE_ARENE / 2)) {
          for (int k = 0; k < 4; k++) tuiles_.exiger(a.ci + k % 2, a.cj + k / 2);  // ne devrait pas arriver
        }
        break;
      }
      case Suivante::Fond:
        composerTuile(1 - courante_, tuilesComposees_, true);
        if (++tuilesComposees_ == 4) suivante_ = Suivante::Prete;
        break;
      default:
        break;
    }
  } while (suivante_ != Suivante::Prete && micros() - t0 < budgetUs);
  const uint32_t us = micros() - t0;
  usPreparation_ += us;
  if (us > usPreparationMax_) usPreparationMax_ = us;
  usSuivante_ += us;
  imagesSuivante_++;
  if (suivante_ == Suivante::Prete)
    noyau::journal.printf("[arenecombat] arene %d prete : %.1f ms de calcul sur %lu images (%.1f s)%s\n", a.numero,
                  usSuivante_ / 1000.0f, (unsigned long)imagesSuivante_, (millis() - debutSuivante_) / 1000.0f,
                  a.piste ? ", piste" : "");
}

// Arène suivante finie d'un coup (changement demandé avant qu'elle soit prête)
void JeuAreneCombat::finirSuivante() {
  preparation_.finir();
  fenetreTuiles();
  for (int k = 0; k < 4; k++) composerTuile(1 - courante_, k, true);
  suivante_ = Suivante::Prete;
}

// Les deux sont sortis (ou le délai de poursuite est écoulé) : glissement vers l'arène suivante
void JeuAreneCombat::changerArene() {
  const int fuyard = duel_.fuyard();
  const bool suivi = duel_.cachee(0) && duel_.cachee(1);
  glisserVersSuivante();
  armes_.vider();
  duel_.changerArene(arenes_[courante_]);
  bonus_.placer(duel_, graine_);
  noyau::journal.printf("[arenecombat] arene %d : J%u %s\n", arenes_[courante_].numero, joueurs_[fuyard >= 0 ? fuyard : 0],
                suivi ? "suivi" : "pas suivi a temps");
}

void JeuAreneCombat::glisserVersSuivante() {
  if (suivante_ != Suivante::Prete) {
    const uint32_t t0 = micros();
    finirSuivante();
    const uint32_t us = micros() - t0;
    if (us > usChangementMax_) usChangementMax_ = us;
    noyau::journal.printf("[arenecombat] suivante finie d'un coup : %.1f ms\n", us / 1000.0f);
  }
  ancienne_ = courante_;
  courante_ = 1 - courante_;
  suivante_ = Suivante::Aucune;  // la place de l'ancienne arène est encore affichée pendant le glissement
  glisse_ = 0;
  oublierTraces();
  phase_ = Phase::Glissement;
  mancheSuivante_ = false;
}

void JeuAreneCombat::lancerDecompte() {
  phase_ = Phase::Decompte;
  attente_ = 0;
  bips_ = 0;
}

void JeuAreneCombat::finirManche() {
  phase_ = Phase::FinManche;
  attente_ = 0;
  for (int k = 0; k < 2; k++) c_->audio->regler(VOIX_MOTEURS[k], 0, 1);
  const int g = match_.gagnantManche();
  const Voiture& perdante = duel_.voiture(1 - g);
  armes_.detruire(perdante.x, perdante.y);
  if (sonDetruite_.donnees) c_->audio->jouer(sonDetruite_, VOIX_EXPLOSION, 1.0f);
  char texte[96];
  snprintf(texte, sizeof(texte), "J%u gagne %s : %d a %d", joueurs_[g], match_.gagnantMatch() >= 0 ? "le match" : "la manche",
           match_.manches(0), match_.manches(1));
  c_->reseau->texteTous(texte);
  noyau::journal.printf("[arenecombat] %s\n", texte);
}

// Nouvelle manche dans l'arène suivante, voitures aux places de départ
void JeuAreneCombat::passerManche() {
  match_.nouvelleManche();
  armes_.nouvelleManche();
  glisserVersSuivante();
  duel_.commencer(monde_, arenes_[courante_]);
  bonus_.placer(duel_, graine_);
  mancheSuivante_ = true;
}

void JeuAreneCombat::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  if (phase_ == Phase::FinManche && match_.gagnantMatch() >= 0 && attente_ >= ATTENTE_FIN_MATCH_S &&
      (e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton))
    quitter();
  // Téléphone : Valider = canon, dé = mine. Télécommande : le levier est lu dans actualiser(), et le
  // bouton (Valider) remet la voiture sur la route
  if (phase_ == Phase::Jeu && (e.type == TypeEvenement::Valider || e.type == TypeEvenement::De)) {
    telecommande::Analogique a;
    for (int k = 0; k < 2; k++) {
      if (joueurs_[k] != e.joueur) continue;
      if (!c_->entrees->analogique(e.joueur, a)) utiliser(k, e.type == TypeEvenement::Valider);
      else if (e.type == TypeEvenement::Valider) depanner(k);
    }
  }
  if (phase_ != Phase::Attente) return;
  if (e.type == TypeEvenement::Connexion) {
    c_->reseau->texte(e.joueur, "ARENE COMBAT : 2 joueurs, Valider pour jouer");
  } else if (e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton) {
    choisirJoueurs();
    if (joueurs_[1] == 0) {
      c_->reseau->texteTous("ARENE COMBAT : il faut 2 joueurs");
      return;
    }
    match_.commencer();
    armes_.nouvelleManche();
    bonus_.placer(duel_, graine_);
    lancerDecompte();
    for (uint8_t voix : VOIX_MOTEURS)
      if (sonMoteur_.donnees) c_->audio->jouer(sonMoteur_, voix, 0.0f, true);
    char texte[96];
    snprintf(texte, sizeof(texte), "C'est parti : J%u contre J%u ! Sortie = chevrons jaunes", joueurs_[0], joueurs_[1]);
    c_->reseau->texteTous(texte);
    noyau::journal.printf("[arenecombat] partie : J%u contre J%u\n", joueurs_[0], joueurs_[1]);
  }
}

// Télécommande (comme une voiture radiocommandée, sans turbo) ou flèches gardées enfoncées
Commande JeuAreneCombat::lireCommande(uint8_t joueur) const {
  Commande c;
  if (telecommande::Analogique a; c_->entrees->analogique(joueur, a)) {
    c.gaz = -a.gy;
    c.volant = a.dx;
  } else {
    const uint8_t m = c_->entrees->maintenus(joueur);
    c.gaz = (m & noyau::Entrees::MAINTENU_HAUT) ? 1.0f : (m & noyau::Entrees::MAINTENU_BAS) ? -1.0f : 0.0f;
    c.volant = ((m & noyau::Entrees::MAINTENU_DROITE) ? 1.0f : 0.0f) -
               ((m & noyau::Entrees::MAINTENU_GAUCHE) ? 1.0f : 0.0f);
  }
  return c;
}

// Levier de la télécommande : une action par poussée (telecommande::Poussees, même s'il ne revient pas au milieu)
void JeuAreneCombat::lireLevier(int k) {
  telecommande::Analogique a;
  if (!c_->entrees->analogique(joueurs_[k], a)) return levier_[k].oublier();
  const int sens = levier_[k].lire(a.levier);
  if (sens && phase_ == Phase::Jeu) utiliser(k, sens > 0);
}

void JeuAreneCombat::depanner(int k) {
  Place mines[Armes::MAX_MINES];
  const uint32_t t0 = micros();
  const bool fait = duel_.depanner(k, mines, armes_.minesPosees(mines));
  noyau::journal.printf("[arenecombat] J%u remise sur la route %s (%.1f ms)\n", joueurs_[k], fait ? "faite" : "refusee",
                (micros() - t0) / 1000.0f);
  if (!fait) return;
  traces_[k].oublier();
  finDepannage_[k] = temps_ + CLIGNOTE_DEPANNAGE_S;
  if (sonDepannage_.donnees) c_->audio->jouer(sonDepannage_, VOIX_ARME, 0.9f);
}

void JeuAreneCombat::ramasser() {
  static const char* const NOMS[] = {"munitions", "reparation", "bouclier"};
  for (int k = 0; k < 2; k++) {
    TypeBonus type;
    if (!bonus_.pris(k, type)) continue;
    if (type == TypeBonus::MUNITIONS) armes_.ajouter(k, BONUS_OBUS, BONUS_MINES);
    else if (type == TypeBonus::REPARATION) match_.reparer(k);
    else match_.proteger(k);
    if (sonBonus_.donnees) c_->audio->jouer(sonBonus_, VOIX_ARME, 0.8f);
    noyau::journal.printf("[arenecombat] J%u prend un bonus : %s (%d vie(s), %d obus, %d mine(s))\n", joueurs_[k],
                  NOMS[(int)type], match_.vies(k), armes_.obus(k), armes_.mines(k));
  }
}

void JeuAreneCombat::utiliser(int k, bool canon) {
  if (!(canon ? armes_.tirer(k, duel_) : armes_.poser(k, duel_))) {
    if ((canon ? armes_.obus(k) : armes_.mines(k)) == 0 && !duel_.cachee(k) && sonVide_.donnees)
      c_->audio->jouer(sonVide_, VOIX_ARME, 1.0f);
    return;
  }
  const noyau::Son& son = canon ? sonCanon_ : sonPosee_;
  if (son.donnees) c_->audio->jouer(son, VOIX_ARME, 0.9f);
  noyau::journal.printf("[arenecombat] J%u %s : reste %d obus, %d mine(s)\n", joueurs_[k], canon ? "tire" : "pose une mine",
                armes_.obus(k), armes_.mines(k));
}

// Moteurs : régime selon la vitesse et les gaz, muet pour une voiture sortie ; la 2e un peu plus grave
void JeuAreneCombat::reglerMoteurs(const Commande commandes[2]) {
  for (int k = 0; k < 2; k++) {
    const Voiture& v = duel_.voiture(k);
    const float regime = fminf(1.0f, fmaxf(sqrtf(v.vx * v.vx + v.vy * v.vy) / REGIME_PX_S, fabsf(commandes[k].volant) * 0.5f));
    const float volume = duel_.cachee(k) ? 0.0f : 0.35f + 0.3f * regime;  // deux moteurs : moins fort que dans AVENTURE
    c_->audio->regler(VOIX_MOTEURS[k], volume, (0.6f + 0.45f * regime) * (k ? 0.85f : 1.0f));
  }
}

void JeuAreneCombat::oublierTraces() {
  for (Traces& t : traces_) t.oublier();
  for (Poussiere& p : poussieres_) p.vider();
}

// Arbres, cactus et buissons sous les tanks : écrasés ; un arbre freine et s'entend
void JeuAreneCombat::ecraserDecor() {
  Arene& a = arenes_[courante_];
  for (int k = 0; k < 2; k++) {
    if (duel_.cachee(k)) continue;
    const Voiture& v = duel_.voiture(k);
    for (int n; (n = a.sousLeTank(v.x, v.y, v.angle)) >= 0;) {
      const Chose& o = a.choses[n];
      a.ecraser(n, monde_);
      tuiles_.ecraser(o.x, o.y, o.type);
      repeindre(o.x, o.y);
      if (o.type != TypeObjet::ARBRE && o.type != TypeObjet::SAPIN) continue;
      duel_.freiner(k);
      if (sonArbre_.donnees) c_->audio->jouer(sonArbre_, VOIX_CHOC, 1.0f);
      noyau::journal.printf("[arenecombat] J%u ecrase un arbre\n", joueurs_[k]);
    }
  }
}

// Le petit carré du fond autour d'un objet écrasé, repris de la tuile (mur et piste par-dessus)
void JeuAreneCombat::repeindre(float x, float y) {
  const Arene& a = arenes_[courante_];
  const int cx = (int)floorf(x - a.x0()), cy = (int)floorf(y - a.y0());
  for (int k = 0; k < 4; k++) {
    const int ox = (k % 2) * CASE, oy = (k / 2) * CASE;
    const int x0 = max(cx - 5, ox), x1 = min(cx + 9, ox + (int)CASE), y0 = max(cy - 5, oy), y1 = min(cy + 9, oy + (int)CASE);
    if (x0 >= x1 || y0 >= y1) continue;
    const int32_t i = a.ci + k % 2, j = a.cj + k / 2;
    memcpy(tampon_, tuiles_.exiger(i, j), sizeof(tampon_));
    peindreArene(a, i, j, tampon_);
    for (int ly = y0; ly < y1; ly++)
      memcpy(fonds_[courante_] + ly * COTE_ARENE + x0, tampon_ + (ly - oy) * CASE + x0 - ox, (x1 - x0) * sizeof(uint16_t));
  }
}

// Traces de pneus peintes dans le fond de l'arène, fumée et poussière (mêmes règles que Pixel Road)
void JeuAreneCombat::laisserTraces(const Commande commandes[2], float dt) {
  const Arene& a = arenes_[courante_];
  uint16_t* fond = fonds_[courante_];
  for (int k = 0; k < 2; k++) {
    if (duel_.cachee(k)) {
      traces_[k].oublier();
      continue;
    }
    const Voiture& v = duel_.voiture(k);
    const Sol sol = duel_.sol(k);
    traces_[k].avancer(v, commandes[k], sol,
                       [&](float x, float y, GenreTrace genre) { marquerTrace(a, monde_, fond, x, y, genre); });
    poussieres_[k].emettre(v, sol, derape(v, commandes[k], sol), dt);
  }
}

void JeuAreneCombat::actualiser(uint32_t dtMs) {
  if (!image_) return;
  const float dt = dtMs / 1000.0f;
  temps_ += dt;
  attente_ += dt;
  if (phase_ != Phase::Attente && (!c_->reseau->connecte(joueurs_[0]) || !c_->reseau->connecte(joueurs_[1]))) {
    noyau::journal.println("[arenecombat] joueur deconnecte : retour a l'attente");
    nouvellePartie();
  }
  if (phase_ != Phase::Attente)
    for (int k = 0; k < 2; k++) lireLevier(k);
  for (Poussiere& p : poussieres_) p.actualiser(dt);
  switch (phase_) {
    case Phase::Attente:
      choisirJoueurs();
      break;
    case Phase::Decompte: {  // moteurs au ralenti, voitures immobiles
      const Commande aucune[2];
      reglerMoteurs(aucune);
      if (attente_ >= DUREE_DECOMPTE_S) {
        phase_ = Phase::Jeu;
        if (sonDepart_.donnees) c_->audio->jouer(sonDepart_, VOIX_BIP, 0.9f);
      } else if (bips_ <= (int)attente_) {  // un par chiffre
        bips_++;
        if (sonBip_.donnees) c_->audio->jouer(sonBip_, VOIX_BIP, 0.9f);
      }
      break;
    }
    case Phase::FinManche:
      armes_.animer(dt);  // explosion de la voiture détruite
      armes_.noircirFond(arenes_[courante_], fonds_[courante_]);
      if (match_.gagnantMatch() >= 0) {
        if (attente_ >= DUREE_FIN_MATCH_S) quitter();
      } else if (attente_ >= DUREE_FIN_MANCHE_S) {
        passerManche();
      }
      break;
    case Phase::Jeu: {
      const Commande commandes[2] = {lireCommande(joueurs_[0]), lireCommande(joueurs_[1])};
      const int fuyardAvant = duel_.fuyard();
      const uint32_t t0 = micros();
      duel_.actualiser(dt, commandes);
      ecraserDecor();
      for (int k = 0; k < 2; k++)
        chenilles_[k] = fmodf(chenilles_[k] + duel_.voiture(k).vitesseAvant() * dt, 1000);
      laisserTraces(commandes, dt);
      usDuel_ += micros() - t0;
      reglerMoteurs(commandes);
      if (duel_.evenements() & EVT_CHOC) {
        noyau::journal.printf("[arenecombat] choc entre les voitures : %.0f px/s\n", duel_.vitesseChoc());
        if (sonChoc_.donnees) c_->audio->jouer(sonChoc_, VOIX_CHOC, 1.0f);
      }
      match_.actualiser(dt);
      const uint8_t intouchables = (match_.intouchable(0) ? 1 : 0) | (match_.intouchable(1) ? 2 : 0);
      const uint8_t touchees = armes_.actualiser(dt, duel_, intouchables);
      armes_.noircirFond(arenes_[courante_], fonds_[courante_]);
      const uint8_t evt = armes_.evenements();
      if ((evt & EVT_MINE) && sonMine_.donnees) c_->audio->jouer(sonMine_, VOIX_EXPLOSION, 1.0f);
      else if ((evt & (EVT_OBUS | EVT_PARE)) && sonImpact_.donnees)
        c_->audio->jouer(sonImpact_, VOIX_EXPLOSION, evt & EVT_OBUS ? 1.0f : 0.5f);
      else if ((evt & EVT_IMPACT) && sonMur_.donnees)
        c_->audio->jouer(sonMur_, VOIX_EXPLOSION, 0.7f);
      for (int k = 0; k < 2; k++) {
        if (!(touchees & (1 << k))) continue;
        if (match_.bouclier(k)) noyau::journal.printf("[arenecombat] J%u : coup arrete par le bouclier\n", joueurs_[k]);
        if (match_.toucher(k))
          noyau::journal.printf("[arenecombat] J%u touche (%s) : %d vie(s)\n", joueurs_[k], evt & EVT_MINE ? "mine" : "obus",
                        match_.vies(k));
      }
      if (match_.gagnantManche() >= 0) {
        finirManche();
        break;
      }
      bonus_.actualiser(dt, duel_, armes_.aSec());
      ramasser();
      if (fuyardAvant < 0 && duel_.fuyard() >= 0) {
        const uint8_t f = joueurs_[duel_.fuyard()], p = joueurs_[1 - duel_.fuyard()];
        char texte[80];
        snprintf(texte, sizeof(texte), "J%u s'enfuit ! J%u : %d s pour le suivre", f, p, (int)DELAI_POURSUITE_S);
        c_->reseau->texteTous(texte);
        noyau::journal.printf("[arenecombat] J%u sort de l'arene %d\n", f, arenes_[courante_].numero);
      }
      if (duel_.changementDemande()) changerArene();
      break;
    }
    case Phase::Glissement:
      glisse_ += dt / DUREE_GLISSEMENT_S;
      if (glisse_ >= 1) {
        glisse_ = 1;
        if (mancheSuivante_) lancerDecompte();
        else phase_ = Phase::Jeu;
        if (sonBarriere_.donnees) c_->audio->jouer(sonBarriere_, VOIX_BARRIERE, 0.8f);  // l'entrée se ferme
        commencerSuivante();
      }
      break;
  }
  preparerSuivante(BUDGET_SUIVANTE_US);
  journal();
}

// ---------- Dessin ----------
// Fond de l'arène de la place p dans l'image dont le coin haut gauche est au point (ox, oy) du monde
void JeuAreneCombat::copierFond(int p, int32_t ox, int32_t oy, const uint16_t eau[4]) {
  const int32_t ax = (int32_t)arenes_[p].x0(), ay = (int32_t)arenes_[p].y0();
  const int32_t dx = ox - ax;  // colonne du fond sous la colonne 0 de l'image
  const int x0 = dx < 0 ? (int)-dx : 0, x1 = dx > 0 ? (int)(L - dx) : L;
  if (x1 <= x0) return;
  for (int y = 0; y < H; y++) {
    const int32_t ly = oy + y - ay;
    if (ly < 0 || ly >= COTE_ARENE) continue;
    copierAvecEau(image_ + y * L + x0, fonds_[p] + ly * COTE_ARENE + x0 + dx, x1 - x0, eau);
  }
}

void JeuAreneCombat::dessiner() {
  if (!image_) return;
  const uint32_t t0 = micros();
  uint16_t eau[4];
  couleursEau(temps_, eau);
  const Arene& a = arenes_[courante_];
  int32_t ox = (int32_t)a.x0(), oy = (int32_t)a.y0();
  if (phase_ == Phase::Glissement) {
    // De l'ancienne arène vers la nouvelle, en ralentissant au début et à la fin
    const Arene& b = arenes_[ancienne_];
    const float s = glisse_ * glisse_ * (3 - 2 * glisse_);
    ox = (int32_t)lroundf(b.x0() + (a.x0() - b.x0()) * s);
    oy = (int32_t)lroundf(b.y0() + (a.y0() - b.y0()) * s);
    copierFond(ancienne_, ox, oy, eau);
  }
  copierFond(courante_, ox, oy, eau);
  if (phase_ == Phase::Jeu) dessinerSortie(a, image_, L, H, ox, oy, (int)(temps_ * 6));
  if (phase_ != Phase::Attente) {
    const uint16_t couleurs[2] = {couleurJoueur(joueurs_[0]), couleurJoueur(joueurs_[1])};
    bonus_.dessiner(image_, L, H, ox, oy, temps_);
    armes_.dessinerMines(image_, L, H, ox, oy);
    dessinerScore(match_, couleurs, image_, L, H);
    armes_.dessinerMunitions(image_, L, H);
  }
  for (const Poussiere& p : poussieres_) p.dessiner(image_, L, H, ox, oy);
  for (int k = 0; k < 2; k++) {
    if (duel_.cachee(k)) continue;
    if (phase_ == Phase::FinManche && match_.vies(k) == 0) continue;  // détruite
    if (phase_ == Phase::Jeu && (match_.intouchable(k) || temps_ < finDepannage_[k]) && (int)(temps_ * 12) % 2)
      continue;  // touchée ou remise sur la route : clignote
    const Voiture& v = duel_.voiture(k);
    aventure::dessinerTank(image_, L, H, v.x - ox, v.y - oy, v.angle, chenilles_[k], rgbJoueur(joueurs_[k]), ECHELLE_TANK);
    if (phase_ != Phase::Attente && match_.bouclier(k) && !(match_.bouclierFaiblit(k) && (int)(temps_ * 8) % 2))
      dessinerBouclier(image_, L, H, (int)floorf(v.x) - ox, (int)floorf(v.y) - oy, temps_);
  }
  if (phase_ != Phase::Attente) armes_.dessinerTirs(image_, L, H, ox, oy);
  if (phase_ == Phase::Attente) dessinerAttente();
  else if (phase_ == Phase::Jeu) dessinerJeu();
  else if (phase_ == Phase::FinManche && attente_ >= DUREE_DESTRUCTION_S) dessinerFinManche();
  else if (phase_ == Phase::Decompte) {
    char chiffre[4];
    snprintf(chiffre, sizeof(chiffre), "%d", max(1, (int)ceilf(DUREE_DECOMPTE_S - attente_)));
    toile_.setTextSize(4);
    texteCentre(50, chiffre, JAUNE);
    toile_.setTextSize(1);
  }
  const uint32_t t1 = micros();
  c_->ecran->envoyerImage(image_);
  usEnvoi_ += micros() - t1;
  usAssemblage_ += t1 - t0;
  nbImages_++;
}

void JeuAreneCombat::cadre(int16_t y, int16_t hauteur) {
  toile_.fillRect(6, y, L - 12, hauteur, FOND_CADRE);
  toile_.drawRect(6, y, L - 12, hauteur, GRIS);
}

void JeuAreneCombat::texteCentre(int16_t y, const char* texte, uint16_t couleur) {
  toile_.texteContour((L - toile_.largeurTexte(texte)) / 2, y, texte, couleur, NOIR);
}

void JeuAreneCombat::dessinerAttente() {
  cadre(26, 76);
  toile_.setTextSize(2);
  texteCentre(32, "ARENE", JAUNE);
  texteCentre(50, "COMBAT", JAUNE);
  toile_.setTextSize(1);
  char texte[16];
  for (int k = 0; k < 2; k++) {
    if (joueurs_[k]) snprintf(texte, sizeof(texte), "J%u", joueurs_[k]);
    else snprintf(texte, sizeof(texte), "...");
    toile_.texteContour(k == 0 ? 30 : L - 30 - toile_.largeurTexte(texte), 70, texte, couleurJoueur(joueurs_[k]), NOIR);
  }
  texteCentre(70, "vs", BLANC);
  texteCentre(86, joueurs_[1] ? "Valider : jouer" : "2 joueurs", GRIS);
}

// Gagnant de la manche ou du match, et score
void JeuAreneCombat::dessinerFinManche() {
  const bool match = match_.gagnantMatch() >= 0;
  const uint8_t g = joueurs_[match_.gagnantManche()];
  char texte[24];
  cadre(26, 76);
  toile_.setTextSize(match ? 2 : 1);
  snprintf(texte, sizeof(texte), match ? "J%u GAGNE" : "Manche pour J%u", g);
  texteCentre(match ? 33 : 36, texte, couleurJoueur(g));
  toile_.setTextSize(2);
  snprintf(texte, sizeof(texte), "%d - %d", match_.manches(0), match_.manches(1));
  texteCentre(58, texte, BLANC);
  toile_.setTextSize(1);
  for (int k = 0; k < 2; k++) {
    snprintf(texte, sizeof(texte), "J%u", joueurs_[k]);
    toile_.texteContour(k == 0 ? 14 : L - 14 - toile_.largeurTexte(texte), 62, texte, couleurJoueur(joueurs_[k]), NOIR);
  }
  texteCentre(86, match ? "Fin du match" : "Arene suivante...", GRIS);
}

// Fuyard sorti : son numéro et le temps laissé au poursuivant, en haut
void JeuAreneCombat::dessinerJeu() {
  if (duel_.fuyard() < 0) return;
  const uint8_t f = joueurs_[duel_.fuyard()];
  char texte[24];
  toile_.setTextSize(1);
  snprintf(texte, sizeof(texte), "J%u s'enfuit", f);
  texteCentre(8, texte, couleurJoueur(f));
  snprintf(texte, sizeof(texte), "%d", (int)ceilf(DELAI_POURSUITE_S - duel_.attente()));
  texteCentre(18, texte, BLANC);
}

void JeuAreneCombat::journal() {
  const uint32_t maintenant = millis();
  if (maintenant - debutMesure_ < PERIODE_JOURNAL_MS || nbImages_ == 0) return;
  const float secondes = (maintenant - debutMesure_) / 1000.0f;
  noyau::journal.printf(
      "[arenecombat] %.1f images/s | assemblage %.2f ms, envoi %.1f ms, duel %.2f ms | suivante (%s) %.2f ms/image "
      "(max %.1f) | changement force max %.1f ms | arene %d\n",
      nbImages_ / secondes, usAssemblage_ / 1000.0f / nbImages_, usEnvoi_ / 1000.0f / nbImages_,
      usDuel_ / 1000.0f / nbImages_, NOMS_SUIVANTE[(int)suivante_], usPreparation_ / 1000.0f / nbImages_,
      usPreparationMax_ / 1000.0f, usChangementMax_ / 1000.0f, arenes_[courante_].numero);
  debutMesure_ = maintenant;
  nbImages_ = usAssemblage_ = usEnvoi_ = usDuel_ = usPreparation_ = usPreparationMax_ = usChangementMax_ = 0;
}
