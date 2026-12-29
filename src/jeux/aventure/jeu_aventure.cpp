#include "jeu_aventure.h"

#include "aventure_forteresse.h"

#include "memoire_aventure.h"

#include <math.h>
#include <string.h>

#include "dessin_armes.h"
#include "aventure_dessin_lave.h"
#include "nuit.h"
#include "dessin_voiture.h"
#include "sons.h"
#include "journal.h"

using namespace pixelroad;
using aventure::Partie;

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
const char* const SON_ARBRE = "/sons/arbre.wav";            // un arbre tombe sous le tank du joueur
const char* const SON_VAPEUR = "/sons/vapeur.wav";          // un cœur perdu dans la lave (avec la brûlure)
const char* const SON_SIRENE = "/sons/sirene.wav";          // police, en ville (comme Pixel Road)
const char* const SON_PERDU = "/sons/perdu.wav";            // dernière vie perdue
const char* const SON_BOULE = "/sons/boule_feu.wav";          // volcan : une boule de feu tombe
const char* const SON_CHEF = "/sons/chef_detruit.wav";
const char* const SON_MONDE = "/sons/monde_sauve.wav";
// Boss final (tools/sons_boss.py)
enum { BOSS_ARRIVE, BOSS_EVENTAIL, BOSS_VISE, BOSS_CANON, BOSS_COURONNE, BOSS_MONTEE, BOSS_CHOC, NB_SONS_BOSS };
const char* const SONS_BOSS[NB_SONS_BOSS] = {"/sons/boss_arrivee.wav", "/sons/boss_eventail.wav", "/sons/boss_visee.wav", "/sons/boss_canon.wav",
                                             "/sons/boss_couronne.wav", "/sons/boss_lave.wav", "/sons/boss_choc.wav"};
constexpr uint32_t DUREE_BOULE_MS = 1300, DUREE_CHEF_MS = 1800;  // le temps que ces sons gardent leur voix
constexpr uint32_t ENTRE_ECLATS_MS = 180;  // le boss final explose de partout
constexpr uint8_t VOIX_ARME = 0, VOIX_MOTEUR = 1, VOIX_EFFET = 2, VOIX_LAVE = 3;  // tirs ennemis : VOIX_EFFET
constexpr float LAVE_AUDIBLE = 64;  // px : grondement de la lave à partir de cette distance
// Inclinaison : mêmes réglages que Pixel Road
constexpr float ANGLE_MAX = 15.0f, ZONE_MORTE = 2.0f, ECART_BRAQUAGE = 0.5f;
constexpr float PI_F = 3.14159265f;
constexpr uint32_t BUDGET_TUILES_US = 6000;
constexpr float AVANCE_S = 0.8f;
constexpr uint32_t PERIODE_JOURNAL_MS = 2000;
constexpr uint32_t DUREE_PERDU_MS = 2500;
constexpr uint32_t DUREE_PLONGEON_MS = 3000;  // les cristaux dans le cratère, avant le message
constexpr uint32_t BUDGET_RECHERCHE_US = 5000, BUDGET_PREPARATION_US = 60000;  // par image : accueil, préparation
constexpr int RAYON_LUMIERE_POSTE = 30;  // px, la nuit
constexpr float DUREE_DESCENTE_S = 0.8f;  // l'écran s'assombrit, puis s'éclaire
constexpr float REGION_STABLE_S = 0.6f, DUREE_NOM_REGION_S = 2.5f;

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
// Couleur de chaque région (ordre de pixelroad::Region) : cristal et flèche
constexpr uint16_t COULEURS_REGION[] = {rgb565(120, 255, 90), rgb565(0, 190, 90),  rgb565(255, 90, 220),
                                        rgb565(70, 150, 255), rgb565(255, 190, 40), rgb565(190, 245, 255)};
}  // namespace

void JeuAventure::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  image_ = c_->arene->allouer<uint16_t>((size_t)L * H);
  void* memoireTuiles = c_->arene->allouer(Tuiles::tailleMemoire(), 4);
  forteresse_ = c_->arene->allouer<uint16_t>((size_t)aventure::COTE_FORTERESSE * aventure::COTE_FORTERESSE);
  montagne_ = c_->arene->allouer<uint16_t>((size_t)aventure::MONTAGNE_IMAGE_L * aventure::MONTAGNE_IMAGE_H);
  ile_ = c_->arene->allouer<uint16_t>((size_t)aventure::ILE_COTE * aventure::ILE_COTE);
  fondCratere_ = c_->arene->allouer<uint16_t>((size_t)aventure::COTE_CRATERE * aventure::COTE_CRATERE);
  imagesBoss_ = c_->arene->allouer<aventure::ImagesBoss>(1);
  if (!image_ || !memoireTuiles || !forteresse_ || !montagne_ || !ile_ || !fondCratere_ || !imagesBoss_) {
    noyau::journal.println("[aventure] arene pleine : retour au menu");
    image_ = nullptr;
    quitter();
    return;
  }
  toile_.attacher(image_);
  aventure::preparerMontagne(montagne_);
  aventure::preparerIle(ile_);
  aventure::preparerBoss(*imagesBoss_);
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
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_BOULE, sonBoule_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_CHEF, sonChef_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MONDE, sonMonde_);
  for (int k = 0; k < NB_SONS_BOSS; k++) noyau::sons::charger(*c_->stockage, *c_->arene, SONS_BOSS[k], sonsBoss_[k]);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_PERDU, sonPerdu_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_SIRENE, sonSirene_);
  creerSonVide();
  accueil();
  c_->reseau->texteTous("AVENTURE : trouve les six cristaux et ramène-les à ta base. Valider = jouer");
  debutMesure_ = millis();
}

// Plus de munitions : son calculé en mémoire (comme Arène Combat)
void JeuAventure::creerSonVide() {
  const uint32_t n = courtcircuit::tramesSon(courtcircuit::Effet::VIDE);
  int16_t* donnees = c_->arene->allouer<int16_t>(n);
  if (!donnees) return;
  courtcircuit::synthetiser(courtcircuit::Effet::VIDE, donnees);
  sonVide_.donnees = donnees;
  sonVide_.trames = n;
  sonVide_.frequence = courtcircuit::FREQUENCE_SONS;
  sonVide_.canaux = 1;
}

void JeuAventure::jouerSon(const noyau::Son& son, uint8_t voix, float volume) {
  if (son.donnees) c_->audio->jouer(son, voix, volume);
}

void JeuAventure::fin() {
  garderPieces();
  c_->audio->arreter();  // les sons viennent de l'arène
}

// Au volcan, un son à chaque nouvelle boule de feu annoncée
void JeuAventure::sonDesBoules() {
  float recente = 1;  // part de l'annonce déjà passée, de la dernière boule
  partie_.lave().jetsAnnonces([&](float, float, float part) { recente = fminf(recente, part); });
  const uint32_t t = millis();
  if ((partie_.auVolcan() || partie_.auCratere()) && recente < partBoule_ && (int32_t)(finChef_ - t) <= 0) {
    jouerSon(sonBoule_, VOIX_EFFET, 1.0f);
    finBoule_ = t + DUREE_BOULE_MS;
  }
  partBoule_ = recente;
}

// Grondement de plus en plus fort près de la lave (au carré de la proximité, lissé)
void JeuAventure::sonsDeLaLave(float dt) {
  sirene();
  if (sirene_) return;
  const Voiture& v = partie_.tank();
  const aventure::Lave& lave = partie_.lave();
  const float d = lave.distance(v.x, v.y, aventure::Lave::BRULANTE, (int)(LAVE_AUDIBLE / aventure::TAILLE_LAVE) + 1);
  const float proche = d < 0 ? 0 : fmaxf(0, 1 - d / LAVE_AUDIBLE);
  const float voulu = proche > 0 ? 0.08f + 0.82f * proche * proche : 0;  // 0,9 au plus près
  volumeLave_ += (voulu - volumeLave_) * fminf(1, dt * 4);
  c_->audio->regler(VOIX_LAVE, volumeLave_, 1);
}

void JeuAventure::sirene() {
  const Police& police = partie_.police();
  const bool voulue = police.nombre() > 0 && sonSirene_.donnees;
  const float volume = voulue ? volumeSirene(police.plusProche(partie_.tank().x, partie_.tank().y)) : 0;
  if (voulue && sirene_) c_->audio->regler(VOIX_LAVE, volume, 1);
  else if (voulue) sirene_ = c_->audio->jouer(sonSirene_, VOIX_LAVE, volume, true);
  else if (sirene_) {  // la lave reprend sa voix
    sirene_ = false;
    volumeLave_ = 0;
    c_->audio->arreterVoix(VOIX_LAVE);
    if (sonLave_.donnees) c_->audio->jouer(sonLave_, VOIX_LAVE, 0, true);
  }
}

// ---------- Déroulement ----------
void JeuAventure::accueil() {
  sauvegarde_ = chargerAventure();
  choix_ = sauvegarde_.aContinuer() ? CONTINUER : NOUVELLE;
  essai_ = versBoss_ = false;
  lueur_ = 1;
  phase_ = Phase::Attente;
  if (sauvegarde_.aContinuer()) nouveauMonde(sauvegarde_.graine, sauvegarde_.cristaux);
  else nouveauMonde(esp_random(), 0);
}

void JeuAventure::nouveauMonde(uint32_t graine, uint8_t cristaux) {
  graine_ = graine;
  cristaux_ = cristaux;
  volcanLance_ = false;
  cratere_.commencer(fondCratere_);  // à repeindre, sans les traces de la partie d'avant
  garderPieces();
  boursePrise_ = false;  // la partie qui commence repart de la mémoire
  monde_.initialiser(graine_, false, true);  // grandes régions
  postes_.vider();
  tuiles_.vider();
  iForteresse_ = INT32_MAX;
  const uint32_t t0 = millis();
  aventure::Base base;
  const bool placee = aventure::placerBase(monde_, base);
  partie_.commencer(monde_, graine_, nullptr, 0, cristaux_, base);
  recherche_.commencer(monde_, base.dx, base.dy);
  lieuxGardes_ = cristaux_ != 0 && chargerLieux(gardes_) && aventure::reprendre(gardes_, monde_, recherche_, postes_);
  if (lieuxGardes_) noyau::journal.println("[aventure] lieux et postes repris de la sauvegarde");
  noyau::journal.printf("[aventure] monde %lu, %d cristal(aux), base en x %.0f y %.0f%s (%lu ms)\n", (unsigned long)graine_,
                        aventure::nbCristaux(cristaux_), base.x, base.y, placee ? "" : " (faute de place)",
                        (unsigned long)(millis() - t0));
  poussiere_.vider();
  traces_.oublier();
  annonces_.vider();
  region_ = regionVue_ = -1;
  nomRegion_ = 0;
  preparerDepart();
}

void JeuAventure::chercherLieux(uint32_t budgetUs) {
  const uint32_t t0 = micros();
  while (micros() - t0 < budgetUs && recherche_.avancer()) {
  }
}

bool JeuAventure::chercherPostes() {
  if (!postes_.commence())
    postes_.commencer(monde_, partie_.base().dx, partie_.base().dy, recherche_.lieux(), aventure::NB_CRISTAUX);
  const uint32_t t0 = micros();
  while (postes_.avancer())
    if (micros() - t0 >= BUDGET_PREPARATION_US) return true;
  return false;
}

void JeuAventure::preparer(uint8_t pilote) {
  pilote_ = pilote;
  phase_ = Phase::Preparation;
  finPhase_ = millis();  // début, pour la mesure
}

// Tuiles autour du départ d'un coup, écran fixe (comme Pixel Road)
void JeuAventure::preparerDepart() {
  const Voiture& v = partie_.tank();
  camera_.centrer(v);
  if (partie_.auCratere()) return;
  const int32_t ci = caseDe((int32_t)floorf(v.x)), cj = caseDe((int32_t)floorf(v.y));
  tuiles_.fenetre(ci, cj);
  for (int32_t j = cj - 2; j <= cj + 1; j++)
    for (int32_t i = ci - 1; i <= ci + 1; i++) tuiles_.exiger(i, j);
}

void JeuAventure::commencer(uint8_t pilote) {
  if (!recherche_.trouve()) {  // une région manque à portée (un monde sur six) : un autre
    noyau::journal.printf("[aventure] lieux manquants : %02x, autre monde\n", recherche_.manquent());
    if (cristaux_ == 0) return nouveauMonde(esp_random(), 0);
    cristaux_ = 0;  // sauvegarde d'un programme aux règles différentes : ne peut plus continuer
    return nouveauMonde(esp_random(), essai_ ? aventure::TOUS_LES_CRISTAUX : 0);
  }
  partie_.commencer(monde_, graine_, recherche_.lieux(), aventure::NB_CRISTAUX, cristaux_, aventure::Base(partie_.base()));
  if (!essai_) {  // la bourse des parties précédentes
    partie_.crediter(chargerPieces());
    boursePrise_ = true;
    piecesGardees_ = partie_.pieces();
  }
  noyau::journal.printf("[aventure] lieux prets apres %lu ms d'attente\n", (unsigned long)(millis() - finPhase_));
  for (int k = 0; k < aventure::NB_CRISTAUX; k++) {
    const aventure::Lieu& l = recherche_.lieux()[k];
    noyau::journal.printf("[aventure] cristal %s en x %.0f y %.0f, a %.0f px de la base, parcours de %d px%s\n",
                          aventure::nomRegion(k), l.x, l.y, hypotf(l.x - partie_.base().dx, l.y - partie_.base().dy),
                          l.parcours.longueur, partie_.enPlace(k) ? "" : ", gagne");
  }
  if (cristaux_ != 0 && !essai_) garderLieux();  // sauvegarde d'avant : la prochaine reprise sera rapide
  partie_.surveiller(&postes_);
  noyau::journal.printf("[aventure] %d postes de controle\n", postes_.nb());
  phase_ = Phase::Course;
  lancerSons();
  prendre(pilote);
  if (tousLesCristaux()) allerAuVolcan();
}

// Le volcan : loin de la base et des cristaux, toujours au même endroit pour un même monde
bool JeuAventure::chercherVolcan(uint32_t budgetUs) {
  if (!volcanLance_) {
    volcanLance_ = true;
    volcanPartout_ = false;
    volcan_.commencer(monde_, partie_.base().dx, partie_.base().dy, aventure::TOUTES_LES_REGIONS, aventure::DISTANCE_VOLCAN,
                      recherche_.lieux(), aventure::NB_CRISTAUX, false);
  }
  const uint32_t t0 = micros();
  bool epuise = false;
  while (!volcan_.premier() && micros() - t0 < budgetUs) {
    if (volcan_.avancer() || volcan_.premier()) continue;
    if ((epuise = volcanPartout_)) break;
    volcanPartout_ = true;  // rien aussi loin : plus près
    volcan_.commencer(monde_, partie_.base().dx, partie_.base().dy, aventure::TOUTES_LES_REGIONS, aventure::DISTANCE_MIN,
                      nullptr, 0, false);
  }
  return epuise || volcan_.premier() != nullptr;
}

void JeuAventure::allerAuVolcan() {
  chercherVolcan(UINT32_MAX);
  if (!volcan_.premier()) {
    noyau::journal.println("[aventure] pas de place pour le volcan : accueil");
    return accueil();
  }
  const aventure::Lieu& l = *volcan_.premier();
  partie_.viserVolcan(l, true);
  noyau::journal.printf("[aventure] volcan en x %.0f y %.0f, a %.0f px de la base, parcours de %d px\n", l.x, l.y,
                        hypotf(l.x - partie_.base().dx, l.y - partie_.base().dy), l.parcours.longueur);
  annonces_.ajouter(partie_.tank().x, partie_.tank().y - 20, "AU VOLCAN !", ORANGE);
  c_->reseau->texteTous("Direction le volcan ! Suis la flèche jusqu'à la grotte.");
}

void JeuAventure::peindreCratere(uint32_t budgetUs) {
  const uint32_t t0 = micros();
  while (micros() - t0 < budgetUs && cratere_.peindre()) {
  }
}

void JeuAventure::descendre() {
  phase_ = Phase::Descente;
  c_->audio->arreterVoix(VOIX_MOTEUR);
  c_->audio->arreterVoix(VOIX_LAVE);
  noyau::journal.printf("[aventure] %.1f s : descente dans le cratere, %d vie(s)\n", partie_.duree(), partie_.vies());
}

void JeuAventure::arriverAuCratere() {
  partie_.entrerCratere(cratere_);
  preparerDepart();
  poussiere_.vider();
  traces_.oublier();
  annonces_.vider();
  levier_.oublier();
  nomRegion_ = 0;
  phase_ = Phase::Course;
  lancerSons();
  camera_.secouer();
  sonDuBoss(BOSS_ARRIVE, 3000);  // l'entrée s'effondre, il sort
  annonces_.ajouter(partie_.tank().x, partie_.tank().y - 20, "PLUS DE SORTIE !", ORANGE);
}

void JeuAventure::origine(int32_t& ox, int32_t& oy) const {
  if (partie_.auCratere()) return aventure::Cratere::cadrer(camera_.x(), camera_.y(), L, H, ox, oy);
  ox = (int32_t)floorf(camera_.x()) - L / 2;
  oy = (int32_t)floorf(camera_.y()) - H / 2;
}

void JeuAventure::sonDuBoss(int k, uint32_t dureeMs) {
  jouerSon(sonsBoss_[k], VOIX_EFFET, k == BOSS_VISE ? 0.6f : 1.0f);  // les bips portent plus que le reste
  finBoule_ = millis() + dureeMs;
}

void JeuAventure::suivreBoss() {
  using namespace aventure;
  const Boss& boss = partie_.boss();
  const Voiture& v = partie_.tank();
  const uint8_t evt = boss.evenements();
  static const char* const VISER[] = {"LES CHENILLES !", "LES CANONS !", "LA TOURELLE !", "LE COEUR !"};
  if (evt & (BOSS_SORTI | BOSS_ZONE)) {
    camera_.secouer();
    if (boss.zone() != ZoneBoss::DETRUIT) annonces_.ajouter(v.x, v.y - 12, VISER[(int)boss.zone()], ORANGE);
  }
  if (evt & BOSS_ZONE) {
    jouerSon(sonChef_, VOIX_EFFET, 1.0f);
    finChef_ = millis() + DUREE_CHEF_MS;
    noyau::journal.printf("[aventure] %.1f s : zone %d du boss detruite, %d vie(s), %d obus\n", partie_.duree(), (int)boss.zone(),
                          partie_.vies(), partie_.combat().obus());
  }
  if (boss.nbTirs() > 0) sonDuBoss(boss.nbTirs() == 1 ? BOSS_CANON : boss.nbTirs() == OBUS_COURONNE ? BOSS_COURONNE : BOSS_EVENTAIL, 400);
  float x, y, angle, portee;
  bool figee;
  const bool vise = boss.visee(x, y, angle, portee, figee);
  if (vise && !bossVise_) sonDuBoss(BOSS_VISE, 900);
  bossVise_ = vise;
  if (bossExplose() && (int32_t)(millis() - prochainEclat_) >= 0) {  // une pluie d'explosions, à des hauteurs différentes
    static const uint8_t VOIX[] = {VOIX_ARME, VOIX_MOTEUR, VOIX_LAVE};
    const uint8_t voix = VOIX[eclat_ % 3];
    const float volume = 0.7f + 0.1f * (eclat_ % 4);
    jouerSon(eclat_ % 2 ? sonMort_ : sonMine_, voix, volume);
    c_->audio->regler(voix, volume, 0.65f + 0.13f * (eclat_ * 3 % 7));
    camera_.secouer();
    eclat_++;
    prochainEclat_ = millis() + ENTRE_ECLATS_MS;
  }
  if (evt & BOSS_LAVE) {
    annonces_.ajouter(v.x, v.y - 20, "LA LAVE MONTE !", ORANGE);
    sonDuBoss(BOSS_MONTEE, 2400);
    camera_.secouer();
  }
  if (evt & BOSS_ROCHER) jouerSon(sonMur_, VOIX_EFFET, 1.0f);
  if (partie_.heurteParBoss()) {
    camera_.secouer();
    sonDuBoss(BOSS_CHOC, 500);
    noyau::journal.printf("[aventure] %.1f s : heurte par le boss, %d vie(s)\n", partie_.duree(), partie_.vies());
  }
  if (const int k = partie_.coffrePris()) {
    static const char* const CONTENUS[] = {"BOUCLIER !", "MEGA-OBUS !", "SUPER COFFRE !", "BOUCLIER !"};
    annonces_.ajouter(v.x, v.y - 12, CONTENUS[k - 1], JAUNE);
    jouerSon(sonCaisse_, VOIX_ARME, 1.0f);
    noyau::journal.printf("[aventure] %.1f s : coffre %d du boss, %d vie(s)\n", partie_.duree(), k, partie_.vies());
  }
  if (evt & BOSS_VAINCU) sauverLeMonde();
}

void JeuAventure::dessinerBoss(int32_t ox, int32_t oy) {
  const aventure::Boss& boss = partie_.boss();
  aventure::dessinerBoss(image_, L, H, ox, oy, boss, *imagesBoss_, temps_);
  aventure::dessinerVisee(image_, L, H, ox, oy, boss);
  for (int k = 0; k < Partie::COFFRES_BOSS; k++) {
    const auto& c = partie_.coffreBoss(k);
    if (c.pose) aventure::dessinerCoffre(image_, L, H, (int)floorf(c.x) - ox, (int)floorf(c.y) - oy, c.pris, temps_);
  }
}

void JeuAventure::sauverLeMonde() {
  phase_ = Phase::Fini;
  finPhase_ = millis() + DUREE_PLONGEON_MS;
  c_->audio->arreterVoix(VOIX_MOTEUR);
  c_->audio->arreterVoix(VOIX_LAVE);
  noyau::sons::jouer(*c_->audio, sonMonde_);
  c_->reseau->texteTous("Monde sauvé ! Valider = accueil");
  noyau::journal.printf("[aventure] MONDE SAUVE a %.1f s : %d vie(s), %d ennemi(s) detruit(s), %d retour(s) a la base%s\n",
                        partie_.duree(), partie_.vies(), partie_.combat().detruits(), partie_.retours(), essai_ ? " (essai)" : "");
  if (essai_) return;
  sauvegarde_.graine = graine_;
  sauvegarde_.cristaux = cristaux_;
  sauvegarde_.finie = true;
  if (!enregistrerAventure(sauvegarde_)) noyau::journal.println("[aventure] victoire NON ENREGISTREE");
}

void JeuAventure::gagner() {
  const int region = (int)partie_.cristal().region;
  cristaux_ = partie_.gagnes();
  sauvegarde_.graine = graine_;
  sauvegarde_.cristaux = cristaux_;
  sauvegarde_.finie = false;  // seulement une fois le volcan atteint
  const bool ecrite = enregistrerAventure(sauvegarde_);
  garderLieux();
  noyau::journal.printf("[aventure] cristal %s : %d sur 6, %s, sauvegarde %s\n", aventure::nomRegion(region),
                        aventure::nbCristaux(cristaux_), aventure::nomAmelioration(region), ecrite ? "ecrite" : "RATEE");
}

void JeuAventure::garderLieux() {
  if (lieuxGardes_) return;
  aventure::garder(gardes_, graine_, recherche_, postes_);
  lieuxGardes_ = enregistrerLieux(gardes_);
  noyau::journal.printf("[aventure] lieux et postes %s\n", lieuxGardes_ ? "gardes" : "NON GARDES");
}

// Changement de région : son nom s'affiche quand on y reste un peu
void JeuAventure::suivreRegion(float dt) {
  const int r = (int)partie_.region();
  nomRegion_ = fmaxf(0, nomRegion_ - dt);
  if (r != regionVue_) {
    regionVue_ = r;
    depuisRegion_ = 0;
  }
  depuisRegion_ += dt;
  if (r == region_ || depuisRegion_ < REGION_STABLE_S) return;
  region_ = r;
  nomRegion_ = DUREE_NOM_REGION_S;
}

void JeuAventure::prendre(uint8_t pilote) {
  pilote_ = pilote;
  levier_.oublier();
  if (pilote == 0) return;
  char texte[64];
  snprintf(texte, sizeof(texte), "J%u conduit le tank", pilote);
  c_->reseau->texteTous(texte);
  c_->reseau->texte(pilote, "À toi ! ▲ ▼ avancer et reculer, ◀ ▶ tourner, Valider = obus, dé = mine, coincé = tape sur la table. Suis la flèche !");
}

void JeuAventure::lancerSons() {
  if (sonMoteur_.donnees) c_->audio->jouer(sonMoteur_, VOIX_MOTEUR, 0.5f, true);
  if (sonLave_.donnees) c_->audio->jouer(sonLave_, VOIX_LAVE, 0, true);
  volumeLave_ = 0;
  sirene_ = false;
}

void JeuAventure::repartir() {
  partie_.repartir();
  preparerDepart();
  poussiere_.vider();
  traces_.oublier();
  annonces_.vider();
  levier_.oublier();
  lancerSons();
  phase_ = Phase::Course;
  if (partie_.auCratere()) sonDuBoss(BOSS_ARRIVE, 3000);
}

void JeuAventure::ouvrirBoutique() {
  phase_ = Phase::Boutique;
  article_ = 0;
  reponse_ = nullptr;
  ecart_ = 0;
  ouverte_ = millis();
  c_->audio->arreterVoix(VOIX_MOTEUR);
  c_->audio->arreterVoix(VOIX_LAVE);  // ou la sirène
  jouerSon(sonCaisse_, VOIX_ARME, 0.9f);
  noyau::journal.printf("[aventure] %.1f s : magasin, %d piece(s)\n", partie_.duree(), partie_.pieces());
}

void JeuAventure::evenementBoutique(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  using namespace aventure;
  const bool bouton = e.type == TypeEvenement::Bouton;  // BOOT : sortir
  if (!bouton && pilote_ != 0 && e.joueur != pilote_) return;
  const bool avant = e.type == TypeEvenement::Gauche || e.type == TypeEvenement::Haut;
  if (avant || e.type == TypeEvenement::Droite || e.type == TypeEvenement::Bas) {
    article_ = (article_ + (avant ? NB_ARTICLES : 1)) % (NB_ARTICLES + 1);
    reponse_ = nullptr;
    ecart_ = 0;
    return;
  }
  if (!bouton && (e.type != TypeEvenement::Valider || millis() - ouverte_ < 600)) return;
  if (bouton || article_ == NB_ARTICLES) {  // sortir
    garderPieces();
    phase_ = Phase::Course;
    levier_.oublier();
    lancerSons();
    return;
  }
  const Article a = (Article)article_;
  const int avant_ = partie_.pieces();
  const Achat achat = partie_.acheter(a);
  ecart_ = partie_.pieces() - avant_;
  couleurReponse_ = achat == Achat::OK ? JAUNE : ORANGE;
  reponse_ = achat == Achat::OK ? "ACHETE !" : achat == Achat::PAS_ASSEZ ? "PAS ASSEZ" : "DEJA PLEIN";
  if (achat == Achat::OK && a == Article::MYSTERE) {
    static const char* const SURPRISES[] = {"+1 COEUR !", "RECHARGE !", "MEGA-OBUS !", "BOUCLIER !", "DES PIECES !"};
    reponse_ = SURPRISES[(int)partie_.surprise()];
  }
  if (achat == Achat::OK) jouerSon(a == Article::MYSTERE ? sonCoeur_ : sonCaisse_, VOIX_ARME, 1.0f);
  else jouerSon(sonVide_, VOIX_ARME, 1.0f);
  noyau::journal.printf("[aventure] magasin : %s, %s, %d piece(s)\n", nomArticle(a), reponse_, partie_.pieces());
}

void JeuAventure::dessinerBoutique() {
  using namespace aventure;
  cadre(8, 112);
  texteCentre(11, "MAGASIN", ORANGE);
  // Ce qui reste, en grand : une pièce, le nombre, et ce que le dernier achat a changé
  char texte[24];
  snprintf(texte, sizeof(texte), "%d", partie_.pieces());
  toile_.setTextSize(2);
  const int large = 17 + toile_.largeurTexte(texte), x0 = (L - large) / 2;
  toile_.fillCircle(x0 + 6, 28, 6, rgb565(255, 205, 40));
  toile_.drawCircle(x0 + 6, 28, 6, rgb565(120, 80, 10));
  toile_.fillRect(x0 + 5, 25, 2, 7, rgb565(255, 250, 200));
  toile_.texteContour(x0 + 17, 21, texte, JAUNE, NOIR);
  toile_.setTextSize(1);
  if (ecart_) {
    snprintf(texte, sizeof(texte), "%+d", ecart_);
    toile_.texteContour(x0 + large + 5, 25, texte, ecart_ < 0 ? ORANGE : BLANC, NOIR);
  }
  for (int k = 0; k <= NB_ARTICLES; k++) {
    const int x = 30 + 34 * (k % 3), y = 49 + 20 * (k / 3);
    dessinerArticle(image_, L, H, x, y, k);
    if (k == article_) toile_.drawRect(x - 11, y - 9, 23, 19, BLANC);
  }
  if (article_ == NB_ARTICLES) {
    texteCentre(82, "SORTIR", BLANC);
  } else {
    texteCentre(82, nomArticle((Article)article_), BLANC);
    const int prix = prixArticle((Article)article_);
    snprintf(texte, sizeof(texte), "%d piece%s", prix, prix > 1 ? "s" : "");
    texteCentre(93, texte, partie_.pieces() >= prix ? JAUNE : GRIS);
  }
  texteCentre(105, reponse_ ? reponse_ : "Valider", reponse_ ? couleurReponse_ : GRIS);
}

// Écrite à quelques moments seulement (chaque écriture fige la carte un instant)
void JeuAventure::garderPieces() {
  if (!boursePrise_ || partie_.pieces() == piecesGardees_) return;
  if (enregistrerPieces(partie_.pieces())) piecesGardees_ = partie_.pieces();
  else noyau::journal.println("[aventure] pieces NON ENREGISTREES");
}

void JeuAventure::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  if (phase_ == Phase::Boutique) return evenementBoutique(e);
  if (phase_ == Phase::Course) {
    // Coincé : tape sur le plateau ou BOOT pour tous, bouton de la télécommande. Au téléphone, Valider = obus et
    // dé = mine (à la télécommande, le levier vers le haut envoie aussi « dé » : il est lu dans lireLevier())
    if (e.type == TypeEvenement::Secousse || e.type == TypeEvenement::Bouton) return depanner();
    if (pilote_ != 0 && e.joueur != pilote_) return;
    telecommande::Analogique a;
    const bool manette = c_->entrees->analogique(pilote_, a);
    if (e.type == TypeEvenement::Valider) manette ? depanner() : utiliser(true);
    else if (e.type == TypeEvenement::De && !manette) utiliser(false);
    return;
  }
  const bool fleche = e.type == TypeEvenement::Haut || e.type == TypeEvenement::Bas;
  if (fleche && phase_ == Phase::Attente) {
    const int premier = sauvegarde_.aContinuer() ? CONTINUER : NOUVELLE, nb = NB_CHOIX - premier;
    choix_ = premier + (choix_ - premier + (e.type == TypeEvenement::Bas ? 1 : nb - 1)) % nb;
  }
  if ((fleche || e.type == TypeEvenement::Gauche || e.type == TypeEvenement::Droite) && phase_ == Phase::Confirmer)
    phase_ = Phase::Attente;
  if (e.type != TypeEvenement::Valider && e.type != TypeEvenement::Bouton) return;
  const uint8_t j = e.type == TypeEvenement::Valider ? e.joueur : 0;  // BOOT : à l'inclinaison
  switch (phase_) {
    case Phase::Attente:
      if (choix_ >= ESSAI) {
        versBoss_ = choix_ == ESSAI_BOSS;
        essai_ = true;  // dans le monde de la partie sauvegardée, s'il y en a une
        nouveauMonde(sauvegarde_.aContinuer() ? sauvegarde_.graine : esp_random(), aventure::TOUS_LES_CRISTAUX);
        preparer(j);
      } else if (choix_ == NOUVELLE && sauvegarde_.aContinuer()) {
        phase_ = Phase::Confirmer;
      } else {
        preparer(j);
      }
      break;
    case Phase::Confirmer:
      nouveauMonde(esp_random(), 0);
      preparer(j);
      break;
    case Phase::Pause:
      phase_ = Phase::Course;
      lancerSons();
      prendre(j);
      break;
    case Phase::Perdu: finPhase_ = millis(); break;
    case Phase::Gagne:
      partie_.continuer();
      phase_ = Phase::Course;
      lancerSons();
      prendre(j);
      if (tousLesCristaux()) allerAuVolcan();
      break;
    case Phase::Fini:  // pas tout de suite : on était peut-être en train de tirer
      if ((int32_t)(millis() - finPhase_) >= 0) accueil();
      break;
    default: break;
  }
}

// Levier de la télécommande : une action par poussée (telecommande::Poussees, même s'il ne revient pas au milieu)
void JeuAventure::lireLevier() {
  telecommande::Analogique a;
  if (pilote_ == 0 || !c_->entrees->analogique(pilote_, a)) return levier_.oublier();
  if (const int sens = levier_.lire(a.levier)) utiliser(sens > 0);
}

// Refusé si le tank n'a rien touché récemment (tape involontaire en roulant)
void JeuAventure::depanner() {
  const uint32_t t0 = micros();
  const bool fait = partie_.depanner();
  const Voiture& v = partie_.tank();
  noyau::journal.printf("[aventure] depannage%s : x %.0f y %.0f, %.1f ms\n", fait ? "" : " refuse", v.x, v.y,
                (micros() - t0) / 1000.0f);
  if (!fait) return;
  traces_.oublier();  // pas de trait jusqu'au point de dépannage
  camera_.centrer(v);
  jouerSon(sonDepannage_, VOIX_EFFET, 1.0f);
}

void JeuAventure::utiliser(bool canon) {
  if (partie_.etat() != aventure::Etat::COURSE) return;
  const int reste = canon ? partie_.combat().obus() : partie_.combat().mines();
  if (canon && partie_.combat().enRafale()) return;
  if (canon ? partie_.tirer() : partie_.poserMine()) {
    jouerSon(canon ? sonCanon_ : sonPosee_, VOIX_ARME, 0.9f);
    if (!canon) noyau::journal.printf("[aventure] mine posee, reste %d\n", partie_.combat().mines());
  } else if (reste == 0) {
    jouerSon(sonVide_, VOIX_ARME, 1.0f);
  }
}

// effetPris : la voix des effets vient déjà de servir pendant cette image (brûlure)
void JeuAventure::sonsDuCombat(uint16_t evt, bool effetPris) {
  using namespace aventure;
  if (evt & EVT_RAFALE) jouerSon(sonCanon_, VOIX_ARME, 0.6f);
  const uint32_t t = millis();
  const bool siffle = (int32_t)(finBoule_ - t) > 0;  // une boule de feu : les petits bruits se taisent
  if (evt & EVT_CHEF) {
    jouerSon(sonChef_, VOIX_EFFET, 1.0f);
    finChef_ = t + DUREE_CHEF_MS;
  }
  // Un seul son d'effet à la fois : le plus important
  if (!effetPris && (int32_t)(finChef_ - t) <= 0) {
    if (evt & EVT_MEGA) jouerSon(sonMine_, VOIX_EFFET, 1.0f);
    else if (evt & EVT_DETRUIT) jouerSon(sonMort_, VOIX_EFFET, 0.9f);
    else if (evt & EVT_MINE) jouerSon(sonMine_, VOIX_EFFET, 1.0f);
    else if (evt & (EVT_COUP | EVT_TOUCHE)) jouerSon(sonImpact_, VOIX_EFFET, evt & EVT_COUP ? 1.0f : 0.8f);
    else if (siffle) {
    } else if (evt & EVT_RICOCHET) jouerSon(sonMur_, VOIX_EFFET, 1.0f);
    else if (evt & EVT_IMPACT) jouerSon(sonMur_, VOIX_EFFET, 0.5f);
    else if ((evt & EVT_TIR_ENNEMI) && !partie_.auCratere()) jouerSon(sonTirEnnemi_, VOIX_EFFET, 0.5f);
  }
  if (evt & EVT_COEUR) jouerSon(sonCoeur_, VOIX_ARME, 0.8f);
  else if (evt & EVT_CAISSE) jouerSon(sonCaisse_, VOIX_ARME, 0.9f);
  if (evt & EVT_CAISSE) {
    static const struct {
      const char* texte;
      uint16_t couleur;
    } CONTENUS[] = {{"+3 OBUS", JAUNE}, {"+2 MINES", rgb565(90, 230, 255)}, {"+1 COEUR", rgb565(255, 90, 100)},
                    {"RECHARGE !", BLANC}, {"VIDE", GRIS}, {"MEGA-OBUS !", ORANGE}, {"RAFALE !", JAUNE}, {"SUPER BONUS", JAUNE}};
    const auto& c = CONTENUS[(int)partie_.combat().contenu()];
    annonces_.ajouter(partie_.tank().x, partie_.tank().y - 12, c.texte, c.couleur);
    noyau::journal.printf("[aventure] %.1f s : caisse, %s, %d obus, %d mines\n", partie_.duree(), c.texte, partie_.combat().obus(),
                  partie_.combat().mines());
  }
  if (evt & (EVT_COUP | EVT_MEGA)) camera_.secouer();
  if (evt & (EVT_COUP | EVT_DETRUIT | EVT_COEUR))
    noyau::journal.printf("[aventure] %.1f s :%s%s%s, %d vie(s)\n", partie_.duree(), evt & EVT_COUP ? " coup recu" : "",
                  evt & EVT_DETRUIT ? " ennemi detruit" : "", evt & EVT_COEUR ? " coeur" : "", partie_.vies());
}

Commande JeuAventure::lireCommande() const {
  Commande c;
  const uint8_t j = pilote_;
  if (j == 0) {  // inclinaison, conduite absolue : vers le côté le plus bas
    const noyau::Inclinaison incl = c_->entrees->inclinaison();
    if (!incl.valide) return c;
    const float pente = hypotf(incl.roulis, incl.tangage) * c_->reglages->sensibilite();
    if (pente < ZONE_MORTE) return c;
    const float ecart = remainderf(atan2f(incl.roulis, -incl.tangage) - partie_.tank().angle, 2 * PI_F);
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

void JeuAventure::actualiser(uint32_t dtMs) {
  if (!image_) return;
  const float dt = dtMs / 1000.0f;
  temps_ += dt;
  if (phase_ == Phase::Course) {
    if (pilote_ != 0 && !c_->reseau->connecte(pilote_)) {
      phase_ = Phase::Pause;
      c_->audio->arreterVoix(VOIX_MOTEUR);
      c_->audio->arreterVoix(VOIX_LAVE);
      noyau::journal.printf("[aventure] pause : J%u deconnecte\n", pilote_);
    } else {
      const Commande commande = lireCommande();
      lireLevier();
      const uint32_t t0 = micros();
      partie_.actualiser(dt, commande);
      const uint32_t us = micros() - t0;
      if (us > usLogiqueMax_) usLogiqueMax_ = us;
      const bool auCratere = partie_.auCratere();
      const Voiture& v = partie_.tank();
      const float vitesse = v.vitesseAvant();
      chenilles_ = fmodf(chenilles_ + vitesse * dt, 1000);
      poussiere_.emettre(v, partie_.sol(), false, dt);
      auCratere ? suivreBoss() : suivreRegion(dt);
      traces_.avancer(v, partie_.sol(), dt,
                      [this, auCratere](float x, float y, pixelroad::GenreTrace g) { auCratere ? cratere_.marquer(x, y) : tuiles_.marquer(x, y, g); });
      partie_.combatModifiable().traces([this, auCratere](float x, float y, int r) { auCratere ? cratere_.noircir(x, y, r) : tuiles_.noircir(x, y, r); });
      partie_.ecrases([this](float x, float y, TypeObjet type) { tuiles_.ecraser(x, y, type); });
      partie_.maisonsTombees([this](const Objet& o) {
        tuiles_.ruiner(o);
        noyau::journal.printf("[aventure] %.1f s : maison en ruines, x %.0f y %.0f\n", partie_.duree(), o.x, o.y);
      });
      const uint16_t evt = partie_.evenements();
      if (evt & aventure::EVT_BRULE) {
        camera_.secouer();
        jouerSon(sonBrulure_, VOIX_EFFET, 1.0f);
        jouerSon(sonVapeur_, VOIX_ARME, 0.9f);
        noyau::journal.printf("[aventure] brule a %.1f s : %d vie(s), %d cases de lave\n", partie_.duree(), partie_.vies(),
                      partie_.lave().nbBrulantes());
      }
      sonDesBoules();
      if (evt & aventure::EVT_DEPART || partie_.etat() != aventure::Etat::ATTENTE)
        sonsDuCombat(partie_.combat().evenements(), evt & aventure::EVT_BRULE);
      if (!bossExplose()) sonsDeLaLave(dt);
      // Moteur plus grave que celui des voitures
      const float regime = fminf(1, fabsf(vitesse) / 54);
      if (!bossExplose()) c_->audio->regler(VOIX_MOTEUR, 0.5f + 0.4f * regime, 0.6f + 0.45f * regime);
      if (evt & aventure::EVT_CRISTAL_PRIS) {
        camera_.secouer();
        jouerSon(sonCoeur_, VOIX_ARME, 1.0f);
        noyau::journal.printf("[aventure] cristal pris a %.1f s, %d vie(s)\n", partie_.duree(), partie_.vies());
      }
      if (partie_.auVolcan() && (partie_.combat().evenements() & aventure::EVT_CHEF)) {
        annonces_.ajouter(v.x, v.y - 12, "GROTTE OUVERTE !", ORANGE);
        noyau::journal.printf("[aventure] %.1f s : chef detruit, %d vie(s)\n", partie_.duree(), partie_.vies());
      }
      for (int k = 0; k < aventure::MAX_ENNEMIS; k++) {  // nouveau genre d'ennemi : son nom, la première fois à l'écran
        const aventure::Ennemi& e = partie_.combat().ennemi(k);
        const int genre = e.champ > 0 ? aventure::NB_GENRES : (int)e.genre;  // le champ de force s'annonce à part
        if (!e.actif || genresVus_ >> genre & 1 || fabsf(e.tank.x - v.x) > 56 || fabsf(e.tank.y - v.y) > 50) continue;
        genresVus_ |= 1 << genre;
        const char* nom = e.champ > 0 ? "CHAMP DE FORCE" : aventure::nomGenre(e.genre);
        char t[20];
        snprintf(t, sizeof(t), "%s !", nom);
        annonces_.ajouter(e.tank.x, e.tank.y - 12, t, ORANGE);
        noyau::journal.printf("[aventure] %.1f s : premier %s\n", partie_.duree(), nom);
      }
      if (evt & aventure::EVT_GROTTE_FERMEE) annonces_.ajouter(v.x, v.y - 12, "DETRUIS LE CHEF !", ORANGE);
      if (evt & aventure::EVT_RENFORT) {
        annonces_.ajouter(v.x, v.y - 12, "RENFORTS !", ORANGE);
        noyau::journal.printf("[aventure] %.1f s : renfort, %d vie(s)\n", partie_.duree(), partie_.vies());
      }
      if (evt & aventure::EVT_PONT) {
        camera_.secouer();
        annonces_.ajouter(v.x, v.y - 12, "PONT OUVERT !", JAUNE);
        noyau::journal.printf("[aventure] %.1f s : pont-levis baisse, %d vie(s), %d obus\n", partie_.duree(), partie_.vies(),
                              partie_.combat().obus());
      }
      if (evt & aventure::EVT_VOLCAN) descendre();
      if (partie_.gainPieces()) {
        jouerSon(sonCaisse_, VOIX_ARME, 0.9f);
        if (partie_.coffreOuvert()) {
          char t[16];
          snprintf(t, sizeof(t), "TRESOR +%d", partie_.gainPieces());
          annonces_.ajouter(v.x, v.y - 12, t, JAUNE);
          noyau::journal.printf("[aventure] %.1f s : tresor, %d pieces\n", partie_.duree(), partie_.pieces());
        }
      }
      if (evt & aventure::EVT_ARBRE) jouerSon(sonArbre_, VOIX_EFFET, 1.0f);
      if (evt & aventure::EVT_ARRETE) {
        camera_.secouer();
        annonces_.ajouter(v.x, v.y - 12, "POLICE !", rgb565(110, 170, 255));
        jouerSon(sonImpact_, VOIX_EFFET, 1.0f);
        noyau::journal.printf("[aventure] %.1f s : touche par la police, %d vie(s)\n", partie_.duree(), partie_.vies());
      }
      if (evt & aventure::EVT_EMBUSCADE) {
        annonces_.ajouter(v.x, v.y - 12, "EMBUSCADE !", ORANGE);
        noyau::journal.printf("[aventure] %.1f s : embuscade, %d vie(s)\n", partie_.duree(), partie_.vies());
      }
      if (evt & aventure::EVT_POSTE) {
        jouerSon(sonMine_, VOIX_EFFET, 0.9f);
        noyau::journal.printf("[aventure] %.1f s : poste de controle ouvert, x %.0f y %.0f, %d vie(s)\n", partie_.duree(), v.x,
                              v.y, partie_.vies());
      }
      if (evt & aventure::EVT_SORTI) {
        annonces_.ajouter(v.x, v.y - 20, "A LA BASE !", BLANC);
        noyau::journal.printf("[aventure] sorti de la lave a %.1f s, %d vie(s), base a %.0f px\n", partie_.duree(), partie_.vies(),
                              partie_.distanceBase());
      }
      if (evt & aventure::EVT_RECHARGE && !(evt & aventure::EVT_CRISTAL_GAGNE)) {
        annonces_.ajouter(v.x, v.y - 12, "RECHARGE !", BLANC);
        jouerSon(sonCaisse_, VOIX_ARME, 0.9f);
      }
      if (evt & (aventure::EVT_FIN | aventure::EVT_CRISTAL_GAGNE)) {
        const bool gagne = evt & aventure::EVT_CRISTAL_GAGNE;
        phase_ = gagne ? Phase::Gagne : Phase::Perdu;
        finPhase_ = millis() + DUREE_PERDU_MS;
        garderPieces();
        c_->audio->arreterVoix(VOIX_MOTEUR);
        c_->audio->arreterVoix(VOIX_LAVE);
        if (gagne) noyau::sons::jouer(*c_->audio, sonVictoire_);
        else jouerSon(sonPerdu_, VOIX_EFFET, 1.0f);
        c_->reseau->texteTous(gagne ? "Cristal ramené à la base ! Valider = continuer" : auCratere ? "Perdu ! On recommence" : "Perdu ! Retour à la base");
        noyau::journal.printf("[aventure] %s a %.1f s : %d vie(s), %d ennemi(s) detruit(s), %d retour(s) a la base, cristal %s, a %.0f px\n",
                              gagne ? "cristal gagne" : "perdu", partie_.duree(), partie_.vies(),
                              partie_.combat().detruits(), partie_.retours(),
                              gagne ? "depose" : partie_.cristalPorte() ? "porte" : "a prendre", partie_.distanceCristal());
        if (gagne) gagner();
      }
      if (evt & aventure::EVT_BOUCLIER) {
        annonces_.ajouter(v.x, v.y - 12, "BOUCLIER !", rgb565(90, 220, 255));
        jouerSon(sonImpact_, VOIX_EFFET, 1.0f);
      }
      if (phase_ == Phase::Course && !auCratere && partie_.entreBoutique()) ouvrirBoutique();
    }
  } else if (phase_ == Phase::Attente || phase_ == Phase::Confirmer) {
    chercherLieux(BUDGET_RECHERCHE_US);
  } else if (phase_ == Phase::Preparation) {
    if (versBoss_) {  // rien à chercher dans le monde
      peindreCratere(BUDGET_PREPARATION_US);
      if (cratere_.pret()) {
        arriverAuCratere();
        lueur_ = 0;
        prendre(pilote_);
        noyau::journal.printf("[aventure] cratere pret apres %lu ms\n", (unsigned long)(millis() - finPhase_));
      }
    } else if (tousLesCristaux() && !cratere_.pret()) peindreCratere(BUDGET_PREPARATION_US);
    else if (recherche_.avancer()) chercherLieux(BUDGET_PREPARATION_US);
    else if (!recherche_.trouve()) commencer(pilote_);
    else if (!chercherPostes() && (!tousLesCristaux() || chercherVolcan(BUDGET_PREPARATION_US)))
      commencer(pilote_);
  } else if (phase_ == Phase::Pause) {
    if (c_->reseau->connecte(pilote_)) {
      phase_ = Phase::Course;
      lancerSons();
    }
  } else if (phase_ == Phase::Perdu) {
    if ((int32_t)(millis() - finPhase_) >= 0) repartir();
  } else if (phase_ == Phase::Gagne) {
    partie_.actualiser(dt, Commande());  // la lave s'éteint
    if (tousLesCristaux()) chercherVolcan(BUDGET_RECHERCHE_US);
  }
  if (phase_ == Phase::Descente) {
    lueur_ = fmaxf(0, lueur_ - dt / DUREE_DESCENTE_S);
    if (lueur_ <= 0) {
      peindreCratere(BUDGET_PREPARATION_US);
      if (cratere_.pret()) arriverAuCratere();
    }
  } else {
    lueur_ = fminf(1, lueur_ + dt / DUREE_DESCENTE_S);
  }
  camera_.suivre(partie_.tank(), dt);
  poussiere_.actualiser(dt);
  annonces_.actualiser(dt);
  preparerTuiles();
  journal();
}

// Tuiles visibles finies tout de suite (urgence), puis préparation en avance dans le temps donné
void JeuAventure::preparerTuiles() {
  if (partie_.auCratere()) return;
  const Voiture& v = partie_.tank();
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
void JeuAventure::assembler(int32_t ox, int32_t oy) {
  couleursEau(temps_, eau_);
  if (partie_.auCratere()) return cratere_.copier(image_, L, H, ox, oy);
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

// Les tanks, la lave, les cristaux et les textes sont dessinés après : ils gardent leurs couleurs
void JeuAventure::nuit(int32_t ox, int32_t oy) {
  const float n = aventure::partDeNuit(partie_.duree());
  obscurite_.regler(n);
  if (obscurite_.jour()) return;
  const uint32_t t0 = micros();
  obscurite_.appliquer(image_, L * H);
  for (auto& e : eau_) e = obscurite_.vu(e);  // reconnue par dessinerLave()
  const float force = n * n;  // les lumières s'allument peu à peu
  auto phares = [&](const Voiture& v, float portee) {
    const float x = v.x - ox, y = v.y - oy;
    if (x < -portee || y < -portee || x > L + portee || y > H + portee) return;
    eclairerPhares(image_, L, H, x + sinf(v.angle) * 5.5f, y - cosf(v.angle) * 5.5f, v.angle, portee, force);
  };
  for (int k = 0; k < postes_.nb(); k++) {
    const aventure::Poste& p = postes_.poste(k);
    const int x = (int)floorf(p.x) - ox, y = (int)floorf(p.y) - oy, r = RAYON_LUMIERE_POSTE;
    if (x > -r && y > -r && x < L + r && y < H + r) aventure::eclairerHalo(image_, L, H, x, y, r, 0.65f * force);
  }
  for (int k = 0; k < aventure::MAX_ENNEMIS; k++)
    if (partie_.combat().ennemi(k).actif) phares(partie_.combat().ennemi(k).tank, PORTEE_PHARES_TRAFIC);
  for (int k = 0; k < MAX_POLICE; k++) {
    const Patrouille& p = partie_.police().patrouille(k);
    Voiture v;
    v.x = p.x;
    v.y = p.y;
    v.angle = p.angle;
    if (p.active) phares(v, PORTEE_PHARES_POLICE);
  }
  phares(partie_.tank(), PORTEE_PHARES);
  const uint32_t us = micros() - t0;
  if (us > usNuitMax_) usNuitMax_ = us;
}

void JeuAventure::cadre(int16_t y, int16_t hauteur) {
  toile_.fillRect(6, y, L - 12, hauteur, FOND_CADRE);
  toile_.drawRect(6, y, L - 12, hauteur, GRIS);
}

void JeuAventure::texteCentre(int16_t y, const char* texte, uint16_t couleur) {
  toile_.texteContour((L - toile_.largeurTexte(texte)) / 2, y, texte, couleur, NOIR);
}

void JeuAventure::dessinerFort(int32_t ox, int32_t oy) {
  const int k = partie_.lieuActif();
  if (k < 0 || !partie_.lieu(k).parcours.forteresse) return;
  const aventure::Parcours& p = partie_.lieu(k).parcours;
  const int32_t x = p.i0 * aventure::TAILLE_LAVE - ox, y = p.j0 * aventure::TAILLE_LAVE - oy;
  constexpr int C = aventure::COTE_FORTERESSE;
  if (x > L + 40 || y > H + 40 || x + C < -40 || y + C < -40) return;
  if (p.i0 != iForteresse_ || p.j0 != jForteresse_) {  // juste avant qu'elle entre à l'écran
    iForteresse_ = p.i0;
    jForteresse_ = p.j0;
    aventure::dessinerForteresse(forteresse_, C, C, p.i0 * aventure::TAILLE_LAVE, p.j0 * aventure::TAILLE_LAVE, p);
  }
  aventure::copierForteresse(image_, L, H, ox, oy, p, forteresse_);
}

void JeuAventure::dessiner() {
  if (!image_) return;
  const bool auCratere = partie_.auCratere();
  int32_t ox, oy;
  origine(ox, oy);
  assembler(ox, oy);
  const uint32_t t0 = micros();
  uint16_t deposes[6] = {};  // un emplacement par région
  for (int k = 0; k < aventure::NB_CRISTAUX; k++)
    if (cristaux_ >> k & 1) deposes[k] = COULEURS_REGION[k];
  if (!auCratere) {
    aventure::dessinerBase(image_, L, H, ox, oy, partie_.base(), rgbJoueur(enTour() ? pilote_ : 0), deposes,
                           temps_, partie_.cristalPorte());
    dessinerFort(ox, oy);
    partie_.magasins().dessiner(image_, L, H, ox, oy);
    postes_.dessiner(image_, L, H, ox, oy);
  }
  if (partie_.auVolcan())  // cache tout ce qui est dessous
    aventure::dessinerIle(image_, L, H, (int)floorf(partie_.lieu(0).x) - ox, (int)floorf(partie_.lieu(0).y) - oy, ile_, eau_);
  poussiere_.dessiner(image_, L, H, ox, oy);
  if (!auCratere) nuit(ox, oy);  // toujours clair dans le cratère : la lave l'éclaire
  aventure::dessinerLave(image_, L, H, ox, oy, partie_.lave(), eau_, millis());  // elle brille dans la nuit
  if (partie_.pontLeve()) aventure::dessinerPontLeve(image_, L, H, ox, oy, partie_.lieu(partie_.lieuActif()).parcours);
  if (!auCratere) partie_.butin().dessiner(image_, L, H, ox, oy, temps_);  // avant la lave : elle les recouvre
  if (partie_.auVolcan())
    aventure::dessinerMontagne(image_, L, H, (int)floorf(partie_.lieu(0).x) - ox, (int)floorf(partie_.lieu(0).y) - oy, montagne_,
                               temps_, partie_.grotteOuverte(), partie_.volcanEteint(), obscurite_);
  if (auCratere) dessinerBoss(ox, oy);
  partie_.combat().dessinerSol(image_, L, H, ox, oy);
  for (int k = 0; k < MAX_POLICE; k++) {
    const Patrouille& p = partie_.police().patrouille(k);
    if (p.active && fabsf(p.x - ox - L / 2) < L / 2 + 10 && fabsf(p.y - oy - H / 2) < H / 2 + 10)
      dessinerPatrouille(image_, L, H, p.x - ox, p.y - oy, p.angle, temps_, aventure::partDeNuit(partie_.duree()) > 0.5f);
  }
  const uint32_t us = micros() - t0;
  if (us > usLaveMax_) usLaveMax_ = us;
  const uint8_t j = enTour() ? pilote_ : 0;
  const Voiture& v = partie_.tank();
  // Clignote juste après avoir perdu une vie
  if (!partie_.clignote() || (int)(temps_ * 14) % 2)
    aventure::dessinerTank(image_, L, H, v.x - ox, v.y - oy, v.angle, chenilles_, rgbJoueur(j));
  if (partie_.bouclier())
    toile_.drawCircle((int)floorf(v.x) - ox, (int)floorf(v.y) - oy, 9 + (int)(temps_ * 3) % 2, rgb565(90, 220, 255));
  partie_.combat().dessinerTirs(image_, L, H, ox, oy);
  if (partie_.auVolcan() || auCratere)  // les boules de feu tombent sur les cases annoncées
    partie_.lave().jetsAnnonces([&](float x, float y, float part) {
      aventure::dessinerBouleDeFeu(image_, L, H, (int)floorf(x) - ox, (int)floorf(y) - oy - (int)(56 * fmaxf(0, 1 - part)),
                                   temps_);
    });
  if (enTour()) dessinerCristaux(ox, oy);

  char texte[24];
  toile_.setTextSize(1);
  for (int k = 0; k < annonces_.nombre(); k++) {  // 6 px par lettre, gardé dans l'écran
    const pixelroad::Annonce& a = annonces_.annonce(k);
    const int l = 6 * (int)strlen(a.texte), x = (int)floorf(a.x) - ox - l / 2;
    toile_.texteContour(x < 1 ? 1 : x > L - l - 1 ? L - l - 1 : x, (int)floorf(a.y) - oy, a.texte, a.couleur, NOIR);
  }
  if (enTour()) {
    dessinerMunitions();
    // Les pièces, sous les cristaux (dans la boutique, elles sont au milieu du panneau)
    if (phase_ != Phase::Boutique) {
      snprintf(texte, sizeof(texte), "%d", partie_.pieces());
      arenecombat::remplirRect(image_, L, H, 2, 10, 4, 6, rgb565(255, 205, 40));
      arenecombat::remplirRect(image_, L, H, 1, 11, 6, 4, rgb565(255, 205, 40));
      toile_.texteContour(10, 9, texte, JAUNE, NOIR);
    }
    const int vies = partie_.combat().limites().vies;
    for (int k = 0; k < vies; k++) aventure::dessinerCoeur(image_, L, H, L - 9 * (vies - k), 2, k < partie_.vies());
    if (j) {
      snprintf(texte, sizeof(texte), "J%u", j);
      toile_.texteContour(2, H - 10, texte, teinte(rgbJoueur(j)), NOIR);
    }
  }
  if (phase_ == Phase::Attente) {
    const bool choix = sauvegarde_.aContinuer();
    cadre(30, choix ? 78 : 70);
    toile_.setTextSize(2);
    texteCentre(36, "AVENTURE", ORANGE);
    toile_.setTextSize(1);
    int y = 57;
    auto ligne = [&](uint8_t c, const char* nom) {
      char l[24];
      snprintf(l, sizeof(l), "%s%s", choix_ == c ? "> " : "", nom);
      texteCentre(y, l, choix_ == c ? BLANC : GRIS);
      y += 12;
    };
    if (choix) {
      snprintf(texte, sizeof(texte), "CONTINUER %d/6", aventure::nbCristaux(sauvegarde_.cristaux));
      ligne(CONTINUER, texte);
    }
    ligne(NOUVELLE, choix ? "NOUVELLE" : "JOUER");
    ligne(ESSAI, "ESSAI VOLCAN");
    ligne(ESSAI_BOSS, "ESSAI BOSS");
  } else if (phase_ == Phase::Confirmer) {
    cadre(32, 62);
    texteCentre(38, "NOUVELLE AVENTURE ?", ORANGE);
    texteCentre(51, "l'autre s'efface", BLANC);
    texteCentre(61, "au 1er cristal", BLANC);
    texteCentre(74, "Valider : oui", GRIS);
    texteCentre(84, "fleche : non", GRIS);
  } else if (phase_ == Phase::Preparation) {
    cadre(28, 62);
    toile_.setTextSize(2);
    texteCentre(34, "AVENTURE", ORANGE);
    toile_.setTextSize(1);
    // Les points avancent avec l'heure ; le mot, lui, ne bouge pas
    snprintf(texte, sizeof(texte), "CHARGEMENT%-3.*s", (int)(millis() / 400 % 4), "...");
    texteCentre(54, texte, BLANC);
    for (int k = 0; k < aventure::NB_CRISTAUX && !versBoss_; k++) {
      const bool trouve = !(recherche_.manquent() >> k & 1);
      aventure::dessinerCristal(image_, L, H, 29 + 14 * k, 75, trouve ? COULEURS_REGION[k] : GRIS, 0);
    }
  } else if (phase_ == Phase::Pause) {
    cadre(48, 32);
    snprintf(texte, sizeof(texte), "PAUSE : J%u ?", pilote_);
    texteCentre(54, texte, teinte(rgbJoueur(pilote_)));
    texteCentre(66, "Valider : jouer", GRIS);
  } else if (phase_ == Phase::Perdu) {
    cadre(44, 40);
    toile_.setTextSize(2);
    texteCentre(50, "PERDU", ORANGE);
    toile_.setTextSize(1);
    texteCentre(70, auCratere ? "on recommence !" : "retour a la base", BLANC);
  } else if (phase_ == Phase::Gagne) {
    cadre(38, 54);
    const int region = (int)partie_.cristal().region;
    snprintf(texte, sizeof(texte), "CRISTAL %d SUR 6", aventure::nbCristaux(cristaux_));
    texteCentre(44, texte, COULEURS_REGION[region]);
    texteCentre(60, aventure::nomAmelioration(region), BLANC);
    texteCentre(76, tousLesCristaux() ? "Valider : volcan" : "Valider : suite", GRIS);
  } else if (phase_ == Phase::Boutique) {
    dessinerBoutique();
  } else if (phase_ == Phase::Fini) {
    dessinerFin(ox, oy);
  } else if (partie_.enFuite() && (int)(temps_ * 4) % 2) {
    toile_.setTextSize(2);
    texteCentre(22, "FUIS !", ORANGE);
    toile_.setTextSize(1);
  } else if (phase_ == Phase::Course && nomRegion_ > 0 && !partie_.enFuite()) {
    texteCentre(H - 33, aventure::nomRegion(region_), COULEURS_REGION[region_]);
    texteCentre(H - 22, aventure::nomDanger(region_), BLANC);
  }
  if (lueur_ < 1) aventure::assombrir(image_, L * H, lueur_);
  c_->ecran->envoyerImage(image_);
}

// Les cristaux à leur place, tombé ou au-dessus du tank qui le porte ; flèche vers le but (à la couleur du cristal) ou
// vers la base (à celle du joueur) quand on en porte un, s'il n'est pas à l'écran.
// En haut à gauche : un point par cristal, gris tant qu'il n'est pas gagné
void JeuAventure::dessinerCristaux(int32_t ox, int32_t oy) {
  arenecombat::remplirRect(image_, L, H, 1, 1, 31, 6, FOND_CADRE);
  for (int k = 0; k < aventure::NB_CRISTAUX; k++)
    arenecombat::remplirRect(image_, L, H, 2 + 5 * k, 2, 4, 4, cristaux_ >> k & 1 ? COULEURS_REGION[k] : rgb565(70, 70, 70));
  if (partie_.auCratere()) {
    const aventure::Boss& boss = partie_.boss();
    if (!boss.actif() || phase_ != Phase::Course) return;
    aventure::dessinerBarreBoss(image_, L, H, 16, H - 8, boss);
    const float dx = boss.x() - ox - L / 2.0f, dy = boss.y() - oy - H / 2.0f;
    if (fabsf(dx) > L / 2 + 25 || fabsf(dy) > H / 2 + 25) toile_.flecheBord(dx, dy, ORANGE);
    return;
  }
  if (phase_ == Phase::Gagne || phase_ == Phase::Fini) return;  // il brille dans le château
  if (partie_.auVolcan()) {
    const float dx = partie_.lieu(0).x - ox - L / 2.0f, dy = partie_.lieu(0).y - oy - H / 2.0f;
    if ((fabsf(dx) >= L / 2 || fabsf(dy) >= H / 2) && phase_ == Phase::Course) toile_.flecheBord(dx, dy, ORANGE);
    return;
  }
  auto poser = [&](float x, float y, uint16_t couleur) {
    const int ex = (int)floorf(x) - ox, ey = (int)floorf(y) - oy;
    if (ex > -8 && ex < L + 8 && ey > -8 && ey < H + 8) aventure::dessinerCristal(image_, L, H, ex, ey, couleur, temps_);
  };
  for (int k = 0; k < partie_.nbLieux(); k++)
    if (partie_.enPlace(k)) poser(partie_.lieu(k).x, partie_.lieu(k).y, COULEURS_REGION[(int)partie_.lieu(k).region]);
  const aventure::Lieu& l = partie_.cristal();
  const uint16_t couleur = COULEURS_REGION[(int)l.region];
  const bool porte = partie_.cristalPorte();
  if (porte) poser(partie_.tank().x, partie_.tank().y - 14, couleur);
  else if (partie_.etatCristal() == aventure::EtatCristal::TOMBE) poser(l.x, l.y, couleur);
  const float dx = (porte ? partie_.base().dx : l.x) - ox - L / 2.0f, dy = (porte ? partie_.base().dy : l.y) - oy - H / 2.0f;
  const bool visible = fabsf(dx) < L / 2 && fabsf(dy) < H / 2;
  if (!visible && phase_ == Phase::Course) toile_.flecheBord(dx, dy, porte ? teinte(rgbJoueur(pilote_)) : couleur);
}

void JeuAventure::dessinerFin(int32_t ox, int32_t oy) {
  const int32_t reste = (int32_t)(finPhase_ - millis());
  if (reste > 0) {  // en tournant, de plus en plus près de l'endroit où le boss a explosé
    const float part = (float)reste / DUREE_PLONGEON_MS;
    for (int k = 0; k < aventure::NB_CRISTAUX; k++) {
      const float a = k * 1.0472f + temps_ * 4, r = 34 * part;
      aventure::dessinerCristal(image_, L, H, (int)floorf(partie_.boss().x() + r * cosf(a)) - ox,
                                (int)floorf(partie_.boss().y() + r * sinf(a)) - oy, COULEURS_REGION[k], temps_);
    }
    return;
  }
  cadre(60, 44);
  toile_.setTextSize(2);
  texteCentre(64, "MONDE", ORANGE);
  texteCentre(84, "SAUVE !", ORANGE);
  toile_.setTextSize(1);
  cadre(106, 18);
  texteCentre(111, "Valider : accueil", BLANC);
}

// Sous les cœurs : obus en jaune, mines en cyan (comme leurs voyants)
void JeuAventure::dessinerMunitions() {
  using arenecombat::remplirRect;
  const aventure::Combat& c = partie_.combat();
  const int obus = c.limites().obus, mines = c.limites().mines;
  const int x0 = L - 5 - 4 * (obus > mines ? obus : mines);
  remplirRect(image_, L, H, x0 - 1, 11, L - x0, 9, FOND_CADRE);
  for (int k = 0; k < obus; k++)
    remplirRect(image_, L, H, x0 + 1 + k * 4, 12, 3, 3, k < c.obus() ? JAUNE : rgb565(70, 70, 70));
  for (int k = 0; k < mines; k++)
    remplirRect(image_, L, H, x0 + 1 + k * 4, 16, 3, 3, k < c.mines() ? rgb565(90, 230, 255) : rgb565(70, 70, 70));
  if (c.mega()) {  // prêt : il part au prochain tir
    aventure::dessinerBouleDeFeu(image_, L, H, L - 31, 28, temps_);
    toile_.texteContour(L - 25, 25, "MEGA", ORANGE, NOIR);
  } else if (c.rafale() || c.enRafale()) {
    toile_.texteContour(L - 37, 25, "RAFALE", c.enRafale() && (int)(temps_ * 12) % 2 ? BLANC : JAUNE, NOIR);
  }
}

void JeuAventure::journal() {
  const uint32_t t = millis() - debutMesure_;
  if (t < PERIODE_JOURNAL_MS) return;
  if (phase_ == Phase::Course) {
    const Voiture& v = partie_.tank();
    noyau::journal.printf("[aventure] %.1f s, %d vie(s), lave %d cases, %d ennemi(s) | logique max %.1f ms, dessin lave max %.1f, tuiles max %.1f "
                  "dont urgences %lu, nuit %d %% %.1f ms | x %.0f y %.0f, %.0f px/s, cristal a %.0f px%s\n",
                  partie_.duree(), partie_.vies(), partie_.lave().nbBrulantes(), partie_.combat().nbEnnemis(), usLogiqueMax_ / 1000.0f,
                  usLaveMax_ / 1000.0f, usTuilesMax_ / 1000.0f, (unsigned long)nbUrgences_, (int)(100 * aventure::partDeNuit(partie_.duree())), usNuitMax_ / 1000.0f, v.x, v.y, v.vitesseAvant(),
                  partie_.distanceCristal(), partie_.cristalPorte() ? " (porte)" : "");
  }
  debutMesure_ = millis();
  nbUrgences_ = usLogiqueMax_ = usLaveMax_ = usTuilesMax_ = usNuitMax_ = 0;
}
