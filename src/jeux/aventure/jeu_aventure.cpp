#include "jeu_aventure.h"

#include <math.h>
#include <string.h>

#include "dessin_armes.h"
#include "aventure_dessin_lave.h"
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
const char* const SON_VAPEUR = "/sons/vapeur.wav";          // un cœur perdu dans la lave (avec la brûlure)
const char* const SON_PERDU = "/sons/perdu.wav";            // dernière vie perdue
constexpr uint8_t VOIX_ARME = 0, VOIX_MOTEUR = 1, VOIX_EFFET = 2, VOIX_LAVE = 3;  // tirs ennemis : VOIX_EFFET
constexpr float LAVE_AUDIBLE = 64;  // px : grondement de la lave à partir de cette distance
// Inclinaison : mêmes réglages que Pixel Road
constexpr float ANGLE_MAX = 15.0f, ZONE_MORTE = 2.0f, ECART_BRAQUAGE = 0.5f;
constexpr float PI_F = 3.14159265f;
constexpr uint32_t BUDGET_TUILES_US = 6000;
constexpr float AVANCE_S = 0.8f;
constexpr uint32_t PERIODE_JOURNAL_MS = 2000;
constexpr uint32_t DUREE_PERDU_MS = 2500;
constexpr int NB_GARDIENS = 2;  // autour du premier cristal
constexpr uint32_t BUDGET_RECHERCHE_US = 5000;  // par image, écran d'accueil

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
  if (!image_ || !memoireTuiles) {
    noyau::journal.println("[aventure] arene pleine : retour au menu");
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
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_PERDU, sonPerdu_);
  creerSonVide();
  nouveauMonde();
  c_->reseau->texteTous("AVENTURE : trouve le cristal et ramène-le à ta base. Valider = jouer");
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

void JeuAventure::fin() { c_->audio->arreter(); }  // les sons viennent de l'arène

// Grondement de plus en plus fort près de la lave (au carré de la proximité, lissé)
void JeuAventure::sonsDeLaLave(float dt) {
  const Voiture& v = partie_.tank();
  const aventure::Lave& lave = partie_.lave();
  const float d = lave.distance(v.x, v.y, aventure::Lave::BRULANTE, (int)(LAVE_AUDIBLE / aventure::TAILLE_LAVE) + 1);
  const float proche = d < 0 ? 0 : fmaxf(0, 1 - d / LAVE_AUDIBLE);
  const float voulu = proche > 0 ? 0.08f + 0.82f * proche * proche : 0;  // 0,9 au plus près
  volumeLave_ += (voulu - volumeLave_) * fminf(1, dt * 4);
  c_->audio->regler(VOIX_LAVE, volumeLave_, 1);
}

// ---------- Déroulement ----------
void JeuAventure::nouveauMonde() {
  phase_ = Phase::Attente;
  graine_ = esp_random();
  monde_.initialiser(graine_);
  tuiles_.vider();
  const uint32_t t0 = millis();
  aventure::Base base;
  const bool placee = aventure::placerBase(monde_, base);
  recherche_.commencer(monde_, Region::CAMPAGNE, base.dx, base.dy);
  partie_.commencer(monde_, graine_, aventure::Lieu(), base);
  noyau::journal.printf("[aventure] monde %lu, base en x %.0f y %.0f%s (%lu ms)\n", (unsigned long)graine_, base.x, base.y,
                        placee ? "" : " (faute de place)", (unsigned long)(millis() - t0));
  poussiere_.vider();
  traces_.oublier();
  annonces_.vider();
  preparerDepart();
}

void JeuAventure::chercherCristal(uint32_t budgetUs) {
  const uint32_t t0 = micros();
  while (micros() - t0 < budgetUs && recherche_.avancer()) {
  }
}

// Tuiles autour du départ d'un coup, écran fixe (comme Pixel Road)
void JeuAventure::preparerDepart() {
  const Voiture& v = partie_.tank();
  camera_.centrer(v);
  const int32_t ci = caseDe((int32_t)floorf(v.x)), cj = caseDe((int32_t)floorf(v.y));
  tuiles_.fenetre(ci, cj);
  for (int32_t j = cj - 2; j <= cj + 1; j++)
    for (int32_t i = ci - 1; i <= ci + 1; i++) tuiles_.exiger(i, j);
}

void JeuAventure::commencer(uint8_t pilote) {
  const uint32_t t0 = millis();
  if (!recherche_.terminer()) {  // jamais vu en simulation (200 mondes)
    noyau::journal.println("[aventure] pas de lieu pour le cristal : autre monde");
    return nouveauMonde();
  }
  const aventure::Lieu& l = recherche_.lieu();
  partie_.commencer(monde_, graine_, l, aventure::Base(partie_.base()), NB_GARDIENS);
  noyau::journal.printf("[aventure] cristal en x %.0f y %.0f, a %.0f px, parcours de %d cases, %d gardien(s) (fin de la recherche %lu ms)\n", l.x,
                        l.y, partie_.distanceCristal(), l.parcours.longueur, NB_GARDIENS, (unsigned long)(millis() - t0));
  phase_ = Phase::Course;
  lancerSons();
  prendre(pilote);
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
  if (sonMoteur_.donnees) c_->audio->jouer(sonMoteur_, VOIX_MOTEUR, 0.3f, true);
  if (sonLave_.donnees) c_->audio->jouer(sonLave_, VOIX_LAVE, 0, true);
  volumeLave_ = 0;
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
}

void JeuAventure::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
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
  if (e.type != TypeEvenement::Valider && e.type != TypeEvenement::Bouton) return;
  const uint8_t j = e.type == TypeEvenement::Valider ? e.joueur : 0;  // BOOT : à l'inclinaison
  switch (phase_) {
    case Phase::Attente: commencer(j); break;
    case Phase::Pause:
      phase_ = Phase::Course;
      lancerSons();
      prendre(j);
      break;
    case Phase::Perdu: finPhase_ = millis(); break;
    case Phase::Gagne: nouveauMonde(); break;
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
  // Un seul son d'effet à la fois : le plus important
  if (!effetPris) {
    if (evt & EVT_MEGA) jouerSon(sonMine_, VOIX_EFFET, 1.0f);
    else if (evt & EVT_DETRUIT) jouerSon(sonMort_, VOIX_EFFET, 0.9f);
    else if (evt & EVT_MINE) jouerSon(sonMine_, VOIX_EFFET, 1.0f);
    else if (evt & (EVT_COUP | EVT_TOUCHE)) jouerSon(sonImpact_, VOIX_EFFET, evt & EVT_COUP ? 1.0f : 0.8f);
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
      const Voiture& v = partie_.tank();
      const float vitesse = v.vitesseAvant();
      chenilles_ = fmodf(chenilles_ + vitesse * dt, 1000);
      poussiere_.emettre(v, partie_.sol(), false, dt);
      traces_.avancer(v, partie_.sol(), dt,
                      [this](float x, float y, pixelroad::GenreTrace g) { tuiles_.marquer(x, y, g); });
      partie_.combatModifiable().traces([this](float x, float y, int r) { tuiles_.noircir(x, y, r); });
      partie_.ecrases([this](float x, float y) { tuiles_.ecraser(x, y); });
      const uint8_t evt = partie_.evenements();
      if (evt & aventure::EVT_BRULE) {
        camera_.secouer();
        jouerSon(sonBrulure_, VOIX_EFFET, 1.0f);
        jouerSon(sonVapeur_, VOIX_ARME, 0.9f);
        noyau::journal.printf("[aventure] brule a %.1f s : %d vie(s), %d cases de lave\n", partie_.duree(), partie_.vies(),
                      partie_.lave().nbBrulantes());
      }
      if (evt & aventure::EVT_DEPART || partie_.etat() != aventure::Etat::ATTENTE)
        sonsDuCombat(partie_.combat().evenements(), evt & aventure::EVT_BRULE);
      sonsDeLaLave(dt);
      // Moteur plus grave que celui des voitures
      const float regime = fminf(1, fabsf(vitesse) / 54);
      c_->audio->regler(VOIX_MOTEUR, 0.3f + 0.3f * regime, 0.45f + 0.4f * regime);
      if (evt & aventure::EVT_CRISTAL_PRIS) {
        camera_.secouer();
        jouerSon(sonCoeur_, VOIX_ARME, 1.0f);
        noyau::journal.printf("[aventure] cristal pris a %.1f s, %d vie(s)\n", partie_.duree(), partie_.vies());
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
        c_->audio->arreterVoix(VOIX_MOTEUR);
        c_->audio->arreterVoix(VOIX_LAVE);
        if (gagne) noyau::sons::jouer(*c_->audio, sonVictoire_);
        else jouerSon(sonPerdu_, VOIX_EFFET, 1.0f);
        c_->reseau->texteTous(gagne ? "Cristal ramené à la base ! Valider = nouveau monde" : "Perdu ! Retour à la base");
        noyau::journal.printf("[aventure] %s a %.1f s : %d vie(s), %d ennemi(s) detruit(s), %d retour(s) a la base, cristal %s, a %.0f px\n",
                              gagne ? "cristal gagne" : "perdu", partie_.duree(), partie_.vies(),
                              partie_.combat().detruits(), partie_.retours(),
                              gagne ? "depose" : partie_.cristalPorte() ? "porte" : "a prendre", partie_.distanceCristal());
      }
    }
  } else if (phase_ == Phase::Attente) {
    chercherCristal(BUDGET_RECHERCHE_US);
  } else if (phase_ == Phase::Pause) {
    if (c_->reseau->connecte(pilote_)) {
      phase_ = Phase::Course;
      lancerSons();
    }
  } else if (phase_ == Phase::Perdu) {
    if ((int32_t)(millis() - finPhase_) >= 0) repartir();
  } else if (phase_ == Phase::Gagne) {
    partie_.actualiser(dt, Commande());  // la lave s'éteint
  }
  camera_.suivre(partie_.tank(), dt);
  poussiere_.actualiser(dt);
  annonces_.actualiser(dt);
  preparerTuiles();
  journal();
}

// Tuiles visibles finies tout de suite (urgence), puis préparation en avance dans le temps donné
void JeuAventure::preparerTuiles() {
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

void JeuAventure::cadre(int16_t y, int16_t hauteur) {
  toile_.fillRect(6, y, L - 12, hauteur, FOND_CADRE);
  toile_.drawRect(6, y, L - 12, hauteur, GRIS);
}

void JeuAventure::texteCentre(int16_t y, const char* texte, uint16_t couleur) {
  toile_.texteContour((L - toile_.largeurTexte(texte)) / 2, y, texte, couleur, NOIR);
}

void JeuAventure::dessiner() {
  if (!image_) return;
  const int32_t ox = (int32_t)floorf(camera_.x()) - L / 2, oy = (int32_t)floorf(camera_.y()) - H / 2;
  assembler(ox, oy);
  const uint32_t t0 = micros();
  aventure::dessinerLave(image_, L, H, ox, oy, partie_.lave(), eau_, millis());
  uint16_t deposes[6] = {};  // un emplacement par région
  if (phase_ == Phase::Gagne) deposes[(int)partie_.cristal().region] = COULEURS_REGION[(int)partie_.cristal().region];
  aventure::dessinerBase(image_, L, H, ox, oy, partie_.base(), rgbJoueur(phase_ == Phase::Attente ? 0 : pilote_), deposes,
                         temps_, partie_.cristalPorte());
  partie_.combat().dessinerSol(image_, L, H, ox, oy);
  const uint32_t us = micros() - t0;
  if (us > usLaveMax_) usLaveMax_ = us;
  poussiere_.dessiner(image_, L, H, ox, oy);
  const bool enTour = phase_ != Phase::Attente;
  const uint8_t j = enTour ? pilote_ : 0;
  const Voiture& v = partie_.tank();
  // Clignote juste après avoir perdu une vie
  if (!partie_.clignote() || (int)(temps_ * 14) % 2)
    aventure::dessinerTank(image_, L, H, v.x - ox, v.y - oy, v.angle, chenilles_, rgbJoueur(j));
  partie_.combat().dessinerTirs(image_, L, H, ox, oy);
  if (enTour) dessinerCristaux(ox, oy);

  char texte[24];
  toile_.setTextSize(1);
  for (int k = 0; k < annonces_.nombre(); k++) {  // 6 px par lettre, gardé dans l'écran
    const pixelroad::Annonce& a = annonces_.annonce(k);
    const int l = 6 * (int)strlen(a.texte), x = (int)floorf(a.x) - ox - l / 2;
    toile_.texteContour(x < 1 ? 1 : x > L - l - 1 ? L - l - 1 : x, (int)floorf(a.y) - oy, a.texte, a.couleur, NOIR);
  }
  if (enTour) {
    dessinerMunitions();
    for (int k = 0; k < aventure::VIES; k++)
      aventure::dessinerCoeur(image_, L, H, L - 9 * (aventure::VIES - k), 2, k < partie_.vies());
    if (j) {
      snprintf(texte, sizeof(texte), "J%u", j);
      toile_.texteContour(2, H - 10, texte, teinte(rgbJoueur(j)), NOIR);
    }
  }
  if (phase_ == Phase::Attente) {
    cadre(40, 48);
    toile_.setTextSize(2);
    texteCentre(48, "AVENTURE", ORANGE);
    toile_.setTextSize(1);
    texteCentre(72, "Valider : jouer", GRIS);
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
    texteCentre(70, "retour a la base", BLANC);
  } else if (phase_ == Phase::Gagne) {
    cadre(38, 54);
    texteCentre(44, "CRISTAL GAGNE !", COULEURS_REGION[(int)partie_.cristal().region]);
    ecrireDuree(texte, sizeof(texte), partie_.duree());
    texteCentre(60, texte, BLANC);
    texteCentre(76, "Valider : rejouer", GRIS);
  } else if (partie_.enFuite() && (int)(temps_ * 4) % 2) {
    toile_.setTextSize(2);
    texteCentre(16, "FUIS !", ORANGE);
    toile_.setTextSize(1);
  }
  c_->ecran->envoyerImage(image_);
}

// Le cristal là où il est, ou au-dessus du tank qui le porte ; flèche vers lui (à sa couleur) ou vers la base (à
// celle du joueur) quand on le porte, si le but n'est pas à l'écran.
// En haut à gauche : le cristal, gris tant qu'il n'est pas gagné
void JeuAventure::dessinerCristaux(int32_t ox, int32_t oy) {
  const aventure::Lieu& l = partie_.cristal();
  const uint16_t couleur = COULEURS_REGION[(int)l.region];
  const bool gagne = phase_ == Phase::Gagne;
  aventure::dessinerCristal(image_, L, H, 6, 8, gagne ? couleur : GRIS, gagne ? temps_ : 0);
  if (gagne) return;  // il brille dans le château
  const bool porte = partie_.cristalPorte();
  const float dx = (porte ? partie_.base().dx : l.x) - ox - L / 2.0f, dy = (porte ? partie_.base().dy : l.y) - oy - H / 2.0f;
  const bool visible = fabsf(dx) < L / 2 && fabsf(dy) < H / 2;
  if (porte)
    aventure::dessinerCristal(image_, L, H, (int)floorf(partie_.tank().x) - ox, (int)floorf(partie_.tank().y) - oy - 14, couleur, temps_);
  else if (visible)
    aventure::dessinerCristal(image_, L, H, (int)floorf(l.x) - ox, (int)floorf(l.y) - oy, couleur, temps_);
  if (!visible && phase_ == Phase::Course) toile_.flecheBord(dx, dy, porte ? teinte(rgbJoueur(pilote_)) : couleur);
}

// Sous les cœurs : obus en jaune, mines en cyan (comme leurs voyants)
void JeuAventure::dessinerMunitions() {
  using arenecombat::remplirRect;
  const aventure::Combat& c = partie_.combat();
  const int x0 = L - 25;
  remplirRect(image_, L, H, x0 - 1, 11, 25, 9, FOND_CADRE);
  for (int k = 0; k < aventure::OBUS_MAX; k++)
    remplirRect(image_, L, H, x0 + 1 + k * 4, 12, 3, 3, k < c.obus() ? JAUNE : rgb565(70, 70, 70));
  for (int k = 0; k < aventure::MINES_MAX; k++)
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
                  "dont urgences %lu | x %.0f y %.0f, %.0f px/s, cristal a %.0f px%s\n",
                  partie_.duree(), partie_.vies(), partie_.lave().nbBrulantes(), partie_.combat().nbEnnemis(), usLogiqueMax_ / 1000.0f,
                  usLaveMax_ / 1000.0f, usTuilesMax_ / 1000.0f, (unsigned long)nbUrgences_, v.x, v.y, v.vitesseAvant(),
                  partie_.distanceCristal(), partie_.cristalPorte() ? " (porte)" : "");
  }
  debutMesure_ = millis();
  nbUrgences_ = usLogiqueMax_ = usLaveMax_ = usTuilesMax_ = 0;
}
