#include "jeu_laverush.h"

#include <math.h>
#include <string.h>

#include "aventure_jour.h"
#include "dessin_armes.h"
#include "dessin_lave.h"
#include "dessin_voiture.h"
#include "sons.h"
#include "journal.h"
#include "nuit.h"
#include "memoire_record.h"

using namespace pixelroad;
using laverush::Survie;

namespace {
const char* const SON_MOTEUR = "/sons/moteur.wav";
const char* const SON_BRULURE = "/sons/brulure.wav";
const char* const SON_MORT = "/sons/detruite.wav";
const char* const SON_CANON = "/sons/canon_a.wav";
const char* const SON_TIR_ENNEMI = "/sons/canon_b.wav";
const char* const SON_IMPACT = "/sons/touche_a.wav";
const char* const SON_MUR = "/sons/mur.wav";
const char* const SON_MINE = "/sons/mine_a.wav";
const char* const SON_POSEE = "/sons/mine_posee.wav";
const char* const SON_COEUR = "/sons/bonus.wav";
const char* const SON_DEPANNAGE = "/sons/test.wav";  // comme Pixel Road
const char* const SON_CAISSE = "/sons/coin01.wav";
const char* const SON_LAVE = "/sons/lave_grondement.wav";  // en boucle, plus fort près de la lave
const char* const SON_VAPEUR = "/sons/vapeur.wav";          // un cœur perdu dans la lave (avec la brûlure)
const char* const SON_PERDU = "/sons/perdu.wav";            // dernière vie perdue
const char* const SON_ARBRE = "/sons/arbre.wav";            // un arbre tombe sous le tank du joueur
constexpr uint8_t VOIX_ARME = 0, VOIX_MOTEUR = 1, VOIX_EFFET = 2, VOIX_LAVE = 3;  // tirs ennemis : VOIX_EFFET
constexpr float NUIT_APRES_S = 45;  // le jour tombe (cycle d'AVENTURE : 30 s de fondu, 2 min de nuit, puis le jour)
float partDeNuit(float duree) { return aventure::partDeNuit(duree + aventure::JOUR_S - NUIT_APRES_S); }
constexpr float LAVE_AUDIBLE = 64;  // px : grondement de la lave à partir de cette distance
// Inclinaison : mêmes réglages que Pixel Road
constexpr float ANGLE_MAX = 15.0f, ZONE_MORTE = 2.0f, ECART_BRAQUAGE = 0.5f;
constexpr float PI_F = 3.14159265f;
constexpr uint32_t BUDGET_TUILES_US = 6000;
constexpr float AVANCE_S = 0.8f;
constexpr uint32_t PERIODE_JOURNAL_MS = 2000;
constexpr uint32_t DUREE_FIN_TOUR_MS = 3000;

constexpr int16_t L = noyau::Ecran::LARGEUR, H = noyau::Ecran::HAUTEUR;
constexpr uint16_t NOIR = 0, BLANC = rgb565(255, 255, 255), JAUNE = rgb565(255, 210, 40),
                   ORANGE = rgb565(255, 120, 20), GRIS = rgb565(150, 150, 150), FOND_CADRE = rgb565(16, 20, 28);

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = sans téléphone
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {120, 150, 60}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};
const uint8_t* rgbJoueur(uint8_t j) { return COULEURS[j <= noyau::Reseau::MAX_JOUEURS ? j : 0]; }

int32_t caseDe(int32_t v) { return v >= 0 ? v / CASE : -((-v + CASE - 1) / CASE); }

// Durée « 1:07.4 »
void ecrireDuree(char* texte, size_t taille, float s) {
  const int dixiemes = (int)(s * 10);
  snprintf(texte, taille, "%d:%02d.%d", dixiemes / 600, dixiemes / 10 % 60, dixiemes % 10);
}
// Flèche au bord de l'écran vers la caisse la plus proche : désactivée le 2026-12-21 (aide trop facile)
constexpr bool FLECHE_CAISSE = false;
}  // namespace

void JeuLaveRush::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  image_ = c_->arene->allouer<uint16_t>((size_t)L * H);
  void* memoireTuiles = c_->arene->allouer(Tuiles::tailleMemoire(), 4);
  if (!image_ || !memoireTuiles) {
    noyau::journal.println("[laverush] arene pleine : retour au menu");
    image_ = nullptr;
    quitter();
    return;
  }
  toile_.attacher(image_);
  tuiles_.initialiser(&monde_, memoireTuiles);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MOTEUR, sonMoteur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_BRULURE, sonBrulure_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MORT, sonMort_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_CANON, sonCanon_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_TIR_ENNEMI, sonTirEnnemi_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_IMPACT, sonImpact_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MUR, sonMur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MINE, sonMine_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_POSEE, sonPosee_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_COEUR, sonCoeur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_DEPANNAGE, sonDepannage_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_CAISSE, sonCaisse_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_LAVE, sonLave_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_VAPEUR, sonVapeur_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_ARBRE, sonArbre_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_PERDU, sonPerdu_);
  creerSonVide();
  chargerRecord(record_);
  noyau::journal.printf("[laverush] record : %d points\n", record_.score);
  nouveauMonde();
  c_->reseau->texteTous("LAVE RUSH : survis le plus longtemps possible. Valider = jouer");
  debutMesure_ = millis();
}

// Plus de munitions : son calculé en mémoire (comme Arène Combat)
void JeuLaveRush::creerSonVide() {
  const uint32_t n = courtcircuit::tramesSon(courtcircuit::Effet::VIDE);
  int16_t* donnees = c_->arene->allouer<int16_t>(n);
  if (!donnees) return;
  courtcircuit::synthetiser(courtcircuit::Effet::VIDE, donnees);
  sonVide_.donnees = donnees;
  sonVide_.trames = n;
  sonVide_.frequence = courtcircuit::FREQUENCE_SONS;
  sonVide_.canaux = 1;
}

void JeuLaveRush::jouerSon(const noyau::Son& son, uint8_t voix, float volume) {
  if (son.donnees) c_->audio->jouer(son, voix, volume);
}

void JeuLaveRush::fin() { c_->audio->arreter(); }  // les sons viennent de l'arène

// Grondement de plus en plus fort près de la lave (au carré de la proximité, lissé)
void JeuLaveRush::sonsDeLaLave(float dt) {
  const Voiture& v = survie_.tank();
  const laverush::Lave& lave = survie_.lave();
  const float d = lave.distance(v.x, v.y, laverush::Lave::BRULANTE, (int)(LAVE_AUDIBLE / laverush::TAILLE_LAVE) + 1);
  const float proche = d < 0 ? 0 : fmaxf(0, 1 - d / LAVE_AUDIBLE);
  const float voulu = proche > 0 ? 0.08f + 0.82f * proche * proche : 0;  // 0,9 au plus près
  volumeLave_ += (voulu - volumeLave_) * fminf(1, dt * 4);
  c_->audio->regler(VOIX_LAVE, volumeLave_, 1);
}

// ---------- Déroulement ----------
void JeuLaveRush::nouveauMonde() {
  graine_ = esp_random();
  monde_.initialiser(graine_, false, true);  // grandes régions, comme AVENTURE
  tuiles_.vider();
  survie_.commencer(monde_, graine_);
  noyau::journal.printf("[laverush] monde %lu\n", (unsigned long)graine_);
  preparerDepart();
}

// Tuiles autour du départ d'un coup, écran fixe (comme Pixel Road)
void JeuLaveRush::preparerDepart() {
  const Voiture& v = survie_.tank();
  camera_.centrer(v);
  const int32_t ci = caseDe((int32_t)floorf(v.x)), cj = caseDe((int32_t)floorf(v.y));
  tuiles_.fenetre(ci, cj);
  for (int32_t j = cj - 2; j <= cj + 1; j++)
    for (int32_t i = ci - 1; i <= ci + 1; i++) tuiles_.exiger(i, j);
}

void JeuLaveRush::nouvelleManche() {
  nbParticipants_ = 0;
  for (uint8_t j = 1; j <= MAX_JOUEURS; j++)
    if (c_->reseau->connecte(j)) participants_[nbParticipants_++] = j;
  if (nbParticipants_ == 0) participants_[nbParticipants_++] = 0;
  for (int k = 0; k < MAX_JOUEURS; k++) {
    durees_[k] = 0;
    scores_[k] = 0;
    abandons_[k] = false;
  }
  indiceTour_ = 0;
  commencerTour();
}

void JeuLaveRush::commencerTour() {
  phase_ = Phase::Course;
  if (indiceTour_ > 0) tuiles_.vider();  // même monde, mais sans les cactus écrasés ni les traces du tour d'avant
  survie_.commencer(monde_, graine_);  // même monde pour tous
  preparerDepart();
  poussiere_.vider();
  traces_.oublier();
  annonces_.vider();
  levier_.oublier();
  genresVus_ = 1;
  if (sonMoteur_.donnees) c_->audio->jouer(sonMoteur_, VOIX_MOTEUR, 0.5f, true);
  if (sonLave_.donnees) c_->audio->jouer(sonLave_, VOIX_LAVE, 0, true);
  volumeLave_ = 0;
  const uint8_t j = joueurDuTour();
  char texte[64];
  snprintf(texte, sizeof(texte), "Tour de J%u (%d/%d)", j, indiceTour_ + 1, nbParticipants_);
  c_->reseau->texteTous(texte);
  if (j) c_->reseau->texte(j, "À toi ! ▲ ▼ avancer et reculer, ◀ ▶ tourner, Valider = obus, dé = mine, coincé = tape sur la table. Fuis la lave !");
}

void JeuLaveRush::terminerTour(bool abandon) {
  durees_[indiceTour_] = abandon ? 0 : survie_.duree();
  scores_[indiceTour_] = abandon ? 0 : survie_.score();
  abandons_[indiceTour_] = abandon;
  nouveauRecord_ = !abandon && record_.proposer(survie_.score(), survie_.duree());
  if (nouveauRecord_ && !enregistrerRecord(record_)) noyau::journal.println("[laverush] record non enregistre (NVS)");
  phase_ = Phase::FinTour;
  finPhase_ = millis() + DUREE_FIN_TOUR_MS;
  c_->audio->arreterVoix(VOIX_MOTEUR);
  c_->audio->arreterVoix(VOIX_LAVE);
  char duree[16], texte[64];
  ecrireDuree(duree, sizeof(duree), survie_.duree());
  if (abandon) snprintf(texte, sizeof(texte), "J%u : abandon", joueurDuTour());
  else snprintf(texte, sizeof(texte), "J%u : %d points, %s, %d ennemi(s)", joueurDuTour(), survie_.score(), duree,
                survie_.combat().detruits());
  c_->reseau->texteTous(texte);
  if (nouveauRecord_) c_->reseau->texteTous("NOUVEAU RECORD !");
  noyau::journal.printf("[laverush] fin du tour de J%u : %d points, %.1f s, %d ennemi(s)%s%s\n", joueurDuTour(), survie_.score(),
                survie_.duree(), survie_.combat().detruits(), abandon ? " (abandon)" : "", nouveauRecord_ ? ", nouveau record" : "");
  if (nouveauRecord_) noyau::sons::jouer(*c_->audio, sonVictoire_);
  else if (!abandon) jouerSon(sonPerdu_, VOIX_EFFET, 1.0f);
}

// Scores décroissants (4 joueurs au plus)
void JeuLaveRush::trierClassement(int ordre[]) const {
  for (int i = 0; i < nbParticipants_; i++) {
    int k = i;
    while (k > 0 && scores_[i] > scores_[ordre[k - 1]]) {
      ordre[k] = ordre[k - 1];
      k--;
    }
    ordre[k] = i;
  }
}

void JeuLaveRush::annoncerClassement() {
  phase_ = Phase::Classement;
  c_->reseau->texteTous("Valider = rejouer dans un nouveau monde");
  if (!nouveauRecord_) noyau::sons::jouer(*c_->audio, sonVictoire_);  // déjà applaudi pour le record
}

void JeuLaveRush::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  if (phase_ == Phase::Course) {
    // Coincé : tape sur le plateau ou BOOT pour tous, bouton de la télécommande. Au téléphone, Valider = obus et
    // dé = mine (à la télécommande, le levier vers le haut envoie aussi « dé » : il est lu dans lireLevier())
    if (e.type == TypeEvenement::Secousse || e.type == TypeEvenement::Bouton) return depanner();
    if (joueurDuTour() != 0 && e.joueur != joueurDuTour()) return;
    telecommande::Analogique a;
    const bool manette = c_->entrees->analogique(joueurDuTour(), a);
    if (e.type == TypeEvenement::Valider) manette ? depanner() : utiliser(true);
    else if (e.type == TypeEvenement::De && !manette) utiliser(false);
    return;
  }
  if (e.type != TypeEvenement::Valider && e.type != TypeEvenement::Bouton) return;
  switch (phase_) {
    case Phase::Attente: nouvelleManche(); break;
    case Phase::FinTour: finPhase_ = millis(); break;
    case Phase::Classement:
      nouveauMonde();
      nouvelleManche();
      break;
    default: break;
  }
}

// Levier de la télécommande : une action par poussée (telecommande::Poussees, même s'il ne revient pas au milieu)
void JeuLaveRush::lireLevier() {
  telecommande::Analogique a;
  if (joueurDuTour() == 0 || !c_->entrees->analogique(joueurDuTour(), a)) return levier_.oublier();
  if (const int sens = levier_.lire(a.levier)) utiliser(sens > 0);
}

// Refusé si le tank n'a rien touché récemment (tape involontaire en roulant)
void JeuLaveRush::depanner() {
  const uint32_t t0 = micros();
  const bool fait = survie_.depanner();
  const Voiture& v = survie_.tank();
  noyau::journal.printf("[laverush] depannage%s : x %.0f y %.0f, %.1f ms\n", fait ? "" : " refuse", v.x, v.y,
                (micros() - t0) / 1000.0f);
  if (!fait) return;
  traces_.oublier();  // pas de trait jusqu'au point de dépannage
  camera_.centrer(v);
  jouerSon(sonDepannage_, VOIX_EFFET, 1.0f);
}

void JeuLaveRush::utiliser(bool canon) {
  if (survie_.etat() != laverush::Etat::COURSE) return;
  const int reste = canon ? survie_.combat().obus() : survie_.combat().mines();
  if (canon && survie_.combat().enRafale()) return;
  if (canon ? survie_.tirer() : survie_.poserMine()) {
    jouerSon(canon ? sonCanon_ : sonPosee_, VOIX_ARME, 0.9f);
    if (!canon) noyau::journal.printf("[laverush] mine posee, reste %d\n", survie_.combat().mines());
  } else if (reste == 0) {
    jouerSon(sonVide_, VOIX_ARME, 1.0f);
  }
}

// effetPris : la voix des effets vient déjà de servir pendant cette image (brûlure)
void JeuLaveRush::sonsDuCombat(uint16_t evt, bool effetPris) {
  using namespace laverush;
  if (evt & EVT_RAFALE) jouerSon(sonCanon_, VOIX_ARME, 0.6f);
  // Un seul son d'effet à la fois : le plus important
  if (!effetPris) {
    if (evt & EVT_MEGA) jouerSon(sonMine_, VOIX_EFFET, 1.0f);
    else if (evt & EVT_DETRUIT) jouerSon(sonMort_, VOIX_EFFET, 0.9f);
    else if (evt & EVT_MINE) jouerSon(sonMine_, VOIX_EFFET, 1.0f);
    else if (evt & (EVT_COUP | EVT_TOUCHE)) jouerSon(sonImpact_, VOIX_EFFET, evt & EVT_COUP ? 1.0f : 0.8f);
    else if (evt & EVT_RICOCHET) jouerSon(sonMur_, VOIX_EFFET, 1.0f);
    else if (evt & EVT_IMPACT) jouerSon(sonMur_, VOIX_EFFET, 0.5f);
    else if (evt & EVT_TIR_ENNEMI) jouerSon(sonTirEnnemi_, VOIX_EFFET, 0.5f);
  }
  if (evt & EVT_COEUR) jouerSon(sonCoeur_, VOIX_ARME, 0.8f);
  else if (evt & EVT_CAISSE) jouerSon(sonCaisse_, VOIX_ARME, 0.9f);
  if (evt & EVT_CAISSE) {
    static const struct {
      const char* texte;
      uint16_t couleur;
    } CONTENUS[] = {{"+3 OBUS", JAUNE}, {"+2 MINES", rgb565(90, 230, 255)}, {"+1 COEUR", rgb565(255, 90, 100)},
                    {"RECHARGE !", BLANC}, {"+5 POINTS", JAUNE}, {"MEGA-OBUS !", ORANGE}, {"RAFALE !", JAUNE}, {"SUPER BONUS", JAUNE}};
    const auto& c = CONTENUS[(int)survie_.combat().contenu()];
    annonces_.ajouter(survie_.tank().x, survie_.tank().y - 12, c.texte, c.couleur);
    noyau::journal.printf("[laverush] %.1f s : caisse, %s, %d obus, %d mines\n", survie_.duree(), c.texte, survie_.combat().obus(),
                  survie_.combat().mines());
  }
  if (evt & (EVT_COUP | EVT_MEGA)) camera_.secouer();
  if (evt & (EVT_COUP | EVT_DETRUIT | EVT_COEUR))
    noyau::journal.printf("[laverush] %.1f s :%s%s%s, %d vie(s), %d points\n", survie_.duree(), evt & EVT_COUP ? " coup recu" : "",
                  evt & EVT_DETRUIT ? " ennemi detruit" : "", evt & EVT_COEUR ? " coeur" : "", survie_.vies(),
                  survie_.score());
}

// Nouveau genre d'ennemi : son nom, la première fois à l'écran
void JeuLaveRush::annoncerGenres() {
  const Voiture& v = survie_.tank();
  for (int k = 0; k < laverush::MAX_ENNEMIS; k++) {
    const laverush::Ennemi& e = survie_.combat().ennemi(k);
    const int genre = e.champ > 0 ? laverush::NB_GENRES : (int)e.genre;  // le champ de force s'annonce à part
    if (!e.actif || genresVus_ >> genre & 1 || fabsf(e.tank.x - v.x) > 56 || fabsf(e.tank.y - v.y) > 50) continue;
    genresVus_ |= 1 << genre;
    const char* nom = e.champ > 0 ? "CHAMP DE FORCE" : laverush::nomGenre(e.genre);
    char t[20];
    snprintf(t, sizeof(t), "%s !", nom);
    annonces_.ajouter(e.tank.x, e.tank.y - 12, t, ORANGE);
    noyau::journal.printf("[laverush] %.1f s : premier %s\n", survie_.duree(), nom);
  }
}

// Comme AVENTURE : le sol s'assombrit, les phares s'allument ; la lave, dessinée après, brille
void JeuLaveRush::nuit(int32_t ox, int32_t oy) {
  const float n = partDeNuit(survie_.duree());
  obscurite_.regler(n);
  if (obscurite_.jour()) return;
  obscurite_.appliquer(image_, L * H);
  for (auto& e : eau_) e = obscurite_.vu(e);  // reconnue par dessinerLave()
  const float force = n * n;  // les lumières s'allument peu à peu
  auto phares = [&](const Voiture& v, float portee) {
    const float x = v.x - ox, y = v.y - oy;
    if (x < -portee || y < -portee || x > L + portee || y > H + portee) return;
    pixelroad::eclairerPhares(image_, L, H, x + sinf(v.angle) * 5.5f, y - cosf(v.angle) * 5.5f, v.angle, portee, force);
  };
  for (int k = 0; k < laverush::MAX_ENNEMIS; k++)
    if (survie_.combat().ennemi(k).actif) phares(survie_.combat().ennemi(k).tank, pixelroad::PORTEE_PHARES_TRAFIC);
  phares(survie_.tank(), pixelroad::PORTEE_PHARES);
}

Commande JeuLaveRush::lireCommande() const {
  Commande c;
  const uint8_t j = joueurDuTour();
  if (j == 0) {  // inclinaison, conduite absolue : vers le côté le plus bas
    const noyau::Inclinaison incl = c_->entrees->inclinaison();
    if (!incl.valide) return c;
    const float pente = hypotf(incl.roulis, incl.tangage) * c_->reglages->sensibilite();
    if (pente < ZONE_MORTE) return c;
    const float ecart = remainderf(atan2f(incl.roulis, -incl.tangage) - survie_.tank().angle, 2 * PI_F);
    c.volant = fmaxf(-1, fminf(1, ecart / ECART_BRAQUAGE));
    if (fabsf(ecart) < 1) c.gaz = fminf(1, (pente - ZONE_MORTE) / (ANGLE_MAX - ZONE_MORTE));
  } else if (telecommande::Analogique a; c_->entrees->analogique(j, a)) {
    c.gaz = -a.gy;
    c.volant = a.dx;
  } else {
    const uint8_t m = c_->entrees->maintenus(j);
    using noyau::Entrees;
    c.gaz = (m & Entrees::MAINTENU_HAUT) ? 1.0f : (m & Entrees::MAINTENU_BAS) ? -1.0f : 0.0f;
    c.volant = ((m & Entrees::MAINTENU_DROITE) ? 1.0f : 0.0f) - ((m & Entrees::MAINTENU_GAUCHE) ? 1.0f : 0.0f);
  }
  return c;
}

void JeuLaveRush::actualiser(uint32_t dtMs) {
  if (!image_) return;
  const float dt = dtMs / 1000.0f;
  temps_ += dt;
  if (phase_ == Phase::Course) {
    if (joueurDuTour() != 0 && !c_->reseau->connecte(joueurDuTour())) {
      terminerTour(true);
    } else {
      const Commande commande = lireCommande();
      lireLevier();
      const uint32_t t0 = micros();
      survie_.actualiser(dt, commande);
      const uint32_t us = micros() - t0;
      if (us > usLogiqueMax_) usLogiqueMax_ = us;
      const Voiture& v = survie_.tank();
      const float vitesse = v.vitesseAvant();
      chenilles_ = fmodf(chenilles_ + vitesse * dt, 1000);
      poussiere_.emettre(v, survie_.sol(), false, dt);
      traces_.avancer(v, survie_.sol(), dt,
                      [this](float x, float y, pixelroad::GenreTrace g) { tuiles_.marquer(x, y, g); });
      survie_.combatModifiable().traces([this](float x, float y, int r) { tuiles_.noircir(x, y, r); });
      survie_.chutes([this](const pixelroad::Objet& o) {
        tuiles_.ruiner(o);
        noyau::journal.printf("[laverush] %.1f s : maison en ruines\n", survie_.duree());
      });
      survie_.viderChutes();
      annoncerGenres();
      survie_.ecrases([this](float x, float y, pixelroad::TypeObjet type) { tuiles_.ecraser(x, y, type); });
      const uint8_t evt = survie_.evenements();
      if (evt & laverush::EVT_BRULE) {
        camera_.secouer();
        jouerSon(sonBrulure_, VOIX_EFFET, 1.0f);
        jouerSon(sonVapeur_, VOIX_ARME, 0.9f);
        noyau::journal.printf("[laverush] brule a %.1f s : %d vie(s), %d cases de lave\n", survie_.duree(), survie_.vies(),
                      survie_.lave().nbBrulantes());
      }
      if (evt & laverush::EVT_DEPART || survie_.etat() != laverush::Etat::ATTENTE)
        sonsDuCombat(survie_.combat().evenements(), evt & laverush::EVT_BRULE);
      if (evt & laverush::EVT_ARBRE) jouerSon(sonArbre_, VOIX_EFFET, 1.0f);  // après le combat : pas couvert
      sonsDeLaLave(dt);
      // Moteur plus grave que celui des voitures
      const float regime = fminf(1, fabsf(vitesse) / 54);
      c_->audio->regler(VOIX_MOTEUR, 0.5f + 0.4f * regime, 0.6f + 0.45f * regime);
      if (evt & laverush::EVT_FIN) terminerTour(false);
    }
  } else if (phase_ == Phase::FinTour && (int32_t)(millis() - finPhase_) >= 0) {
    if (++indiceTour_ < nbParticipants_) commencerTour();
    else annoncerClassement();
  }
  camera_.suivre(survie_.tank(), dt);
  poussiere_.actualiser(dt);
  annonces_.actualiser(dt);
  preparerTuiles();
  journal();
}

// Tuiles visibles finies tout de suite (urgence), puis préparation en avance dans le temps donné
void JeuLaveRush::preparerTuiles() {
  const Voiture& v = survie_.tank();
  const int32_t cx = (int32_t)floorf(camera_.x()), cy = (int32_t)floorf(camera_.y());
  tuiles_.fenetre(caseDe(cx), caseDe(cy));
  const int32_t ox = cx - L / 2, oy = cy - H / 2;
  const uint32_t t0 = micros();
  for (int32_t j = caseDe(oy); j <= caseDe(oy + H - 1); j++)
    for (int32_t i = caseDe(ox); i <= caseDe(ox + L - 1); i++) {
      if (tuiles_.pixels(i, j)) continue;
      tuiles_.exiger(i, j);
      nbUrgences_++;
    }
  const uint32_t t1 = micros();
  const float vx = camera_.x() + v.vx * AVANCE_S, vy = camera_.y() + v.vy * AVANCE_S;
  while (micros() - t1 < BUDGET_TUILES_US && tuiles_.avancer(vx, vy)) {
  }
  const uint32_t us = micros() - t0;
  if (us > usTuilesMax_) usTuilesMax_ = us;
}

// ---------- Dessin ----------
// Copie des tuiles visibles dans l'image (comme Pixel Road)
void JeuLaveRush::assembler(int32_t ox, int32_t oy) {
  couleursEau(temps_, eau_);
  for (int16_t y = 0; y < H; y++) {
    const int32_t wy = oy + y, tj = caseDe(wy), ly = wy - tj * CASE;
    uint16_t* ligne = image_ + y * L;
    int16_t x = 0;
    while (x < L) {
      const int32_t wx = ox + x, ti = caseDe(wx), lx = wx - ti * CASE;
      int16_t n = (int16_t)(CASE - lx);
      if (n > L - x) n = L - x;
      bool avecEau = false;
      const uint16_t* tuile = tuiles_.pixels(ti, tj, &avecEau);
      if (!tuile) memset(ligne + x, 0, n * sizeof(uint16_t));
      else if (avecEau) copierAvecEau(ligne + x, tuile + ly * CASE + lx, n, eau_);
      else memcpy(ligne + x, tuile + ly * CASE + lx, n * sizeof(uint16_t));
      x += n;
    }
  }
}

void JeuLaveRush::cadre(int16_t y, int16_t hauteur) {
  toile_.fillRect(6, y, L - 12, hauteur, FOND_CADRE);
  toile_.drawRect(6, y, L - 12, hauteur, GRIS);
}

void JeuLaveRush::texteCentre(int16_t y, const char* texte, uint16_t couleur) {
  toile_.texteContour((L - toile_.largeurTexte(texte)) / 2, y, texte, couleur, NOIR);
}

void JeuLaveRush::dessiner() {
  if (!image_) return;
  const int32_t ox = (int32_t)floorf(camera_.x()) - L / 2, oy = (int32_t)floorf(camera_.y()) - H / 2;
  assembler(ox, oy);
  const uint32_t t0 = micros();
  nuit(ox, oy);
  laverush::dessinerLave(image_, L, H, ox, oy, survie_.lave(), eau_, millis());
  survie_.combat().dessinerSol(image_, L, H, ox, oy);
  const uint32_t us = micros() - t0;
  if (us > usLaveMax_) usLaveMax_ = us;
  poussiere_.dessiner(image_, L, H, ox, oy);
  const bool enTour = phase_ == Phase::Course || phase_ == Phase::FinTour;
  const uint8_t j = enTour ? joueurDuTour() : 0;
  const Voiture& v = survie_.tank();
  // Clignote juste après avoir perdu une vie
  if (!survie_.clignote() || (int)(temps_ * 14) % 2)
    laverush::dessinerTank(image_, L, H, v.x - ox, v.y - oy, v.angle, chenilles_, rgbJoueur(j));
  survie_.combat().dessinerTirs(image_, L, H, ox, oy);

  char texte[24];
  toile_.setTextSize(1);
  for (int k = 0; k < annonces_.nombre(); k++) {  // 6 px par lettre, gardé dans l'écran
    const pixelroad::Annonce& a = annonces_.annonce(k);
    const int l = 6 * (int)strlen(a.texte), x = (int)floorf(a.x) - ox - l / 2;
    toile_.texteContour(x < 1 ? 1 : x > L - l - 1 ? L - l - 1 : x, (int)floorf(a.y) - oy, a.texte, a.couleur, NOIR);
  }
  if (enTour) {
    snprintf(texte, sizeof(texte), "%d", survie_.score());
    toile_.texteContour(2, 2, texte, JAUNE, NOIR);
    ecrireDuree(texte, sizeof(texte), survie_.duree());
    toile_.texteContour(2, 12, texte, BLANC, NOIR);
    dessinerMunitions();
    if (FLECHE_CAISSE && phase_ == Phase::Course) flecheCaisse(ox, oy);
    for (int k = 0; k < laverush::VIES; k++)
      laverush::dessinerCoeur(image_, L, H, L - 9 * (laverush::VIES - k), 2, k < survie_.vies());
    if (j) {
      snprintf(texte, sizeof(texte), "J%u", j);
      toile_.texteContour(2, H - 10, texte, teinte(rgbJoueur(j)), NOIR);
    }
  }
  if (phase_ == Phase::Attente) {
    cadre(30, 68);
    toile_.setTextSize(2);
    texteCentre(37, "LAVE", ORANGE);
    texteCentre(55, "RUSH", ORANGE);
    toile_.setTextSize(1);
    if (record_.score > 0) {
      snprintf(texte, sizeof(texte), "Record %d", record_.score);
      texteCentre(74, texte, JAUNE);
    }
    texteCentre(record_.score > 0 ? 86 : 80, "Valider : jouer", GRIS);
  } else if (phase_ == Phase::FinTour) {
    const int16_t y = nouveauRecord_ ? 34 : 40;
    cadre(y, nouveauRecord_ ? 62 : 50);
    if (nouveauRecord_) texteCentre(39, "NOUVEAU RECORD !", JAUNE);
    if (j) snprintf(texte, sizeof(texte), abandons_[indiceTour_] ? "J%u : abandon" : "J%u", j);
    else snprintf(texte, sizeof(texte), "Survie");
    const int16_t d = nouveauRecord_ ? 12 : 0;  // tout descend sous « NOUVEAU RECORD ! »
    texteCentre(y + 5 + d, texte, teinte(rgbJoueur(j)));
    snprintf(texte, sizeof(texte), "%d", survie_.score());
    toile_.setTextSize(2);
    texteCentre(y + 16 + d, texte, JAUNE);
    toile_.setTextSize(1);
    ecrireDuree(texte, sizeof(texte), survie_.duree());
    texteCentre(y + 36 + d, texte, BLANC);
  } else if (phase_ == Phase::Classement) {
    int ordre[MAX_JOUEURS];
    trierClassement(ordre);
    const int16_t hauteur = 30 + 12 * nbParticipants_, y0 = (H - hauteur) / 2;
    cadre(y0, hauteur);
    texteCentre(y0 + 5, "CLASSEMENT", JAUNE);
    for (int r = 0; r < nbParticipants_; r++) {
      const int k = ordre[r];
      if (abandons_[k]) snprintf(texte, sizeof(texte), "%d. J%u  abandon", r + 1, participants_[k]);
      else snprintf(texte, sizeof(texte), "%d. J%u  %d pts", r + 1, participants_[k], scores_[k]);
      texteCentre(y0 + 18 + 12 * r, texte, teinte(rgbJoueur(participants_[k])));
    }
    texteCentre(y0 + hauteur - 11, "Valider : rejouer", GRIS);
  }
  c_->ecran->envoyerImage(image_);
}

void JeuLaveRush::flecheCaisse(int32_t ox, int32_t oy) {
  float bx = 0, by = 0, meilleur = 1e9f;
  for (int k = 0; k < laverush::PLACES_CAISSES; k++) {
    float x, y;
    if (!survie_.combat().caisse(k, x, y)) continue;
    const float dx = x - ox - L / 2.0f, dy = y - oy - H / 2.0f, d = hypotf(dx, dy);
    if (fabsf(dx) < L / 2 && fabsf(dy) < H / 2) return;  // visible
    if (d < meilleur) {
      meilleur = d;
      bx = dx;
      by = dy;
    }
  }
  if (meilleur < 1e9f) toile_.flecheBord(bx, by, ORANGE);
}

// Sous les cœurs : obus en jaune, mines en cyan (comme leurs voyants)
void JeuLaveRush::dessinerMunitions() {
  using arenecombat::remplirRect;
  const laverush::Combat& c = survie_.combat();
  const int x0 = L - 25;
  remplirRect(image_, L, H, x0 - 1, 11, 25, 9, FOND_CADRE);
  for (int k = 0; k < laverush::OBUS_MAX; k++)
    remplirRect(image_, L, H, x0 + 1 + k * 4, 12, 3, 3, k < c.obus() ? JAUNE : rgb565(70, 70, 70));
  for (int k = 0; k < laverush::MINES_MAX; k++)
    remplirRect(image_, L, H, x0 + 1 + k * 4, 16, 3, 3, k < c.mines() ? rgb565(90, 230, 255) : rgb565(70, 70, 70));
  if (c.mega()) {  // prêt : il part au prochain tir
    laverush::dessinerBouleDeFeu(image_, L, H, L - 31, 28, temps_);
    toile_.texteContour(L - 25, 25, "MEGA", ORANGE, NOIR);
  } else if (c.rafale() || c.enRafale()) {
    toile_.texteContour(L - 37, 25, "RAFALE", c.enRafale() && (int)(temps_ * 12) % 2 ? BLANC : JAUNE, NOIR);
  }
}

void JeuLaveRush::journal() {
  const uint32_t t = millis() - debutMesure_;
  if (t < PERIODE_JOURNAL_MS) return;
  if (phase_ == Phase::Course) {
    const Voiture& v = survie_.tank();
    noyau::journal.printf("[laverush] %.1f s, %d vie(s), lave %d cases, %d ennemi(s) | logique max %.1f ms, dessin lave max %.1f, tuiles max %.1f "
                  "dont urgences %lu | x %.0f y %.0f, %.0f px/s\n",
                  survie_.duree(), survie_.vies(), survie_.lave().nbBrulantes(), survie_.combat().nbEnnemis(), usLogiqueMax_ / 1000.0f,
                  usLaveMax_ / 1000.0f, usTuilesMax_ / 1000.0f, (unsigned long)nbUrgences_, v.x, v.y, v.vitesseAvant());
  }
  debutMesure_ = millis();
  nbUrgences_ = usLogiqueMax_ = usLaveMax_ = usTuilesMax_ = 0;
}
