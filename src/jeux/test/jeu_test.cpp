#include "jeu_test.h"

#include "calculs.h"
#include "sons.h"
#include "journal.h"

namespace {
const char* const DOSSIER_SONS = "/sons";
const char* const SON_SECOUSSE = "/sons/secousse.wav";
const char* const SON_MOTEUR = "/sons/moteur.wav";
constexpr uint8_t VOIX_SECOUSSE = 1, VOIX_MOTEUR = 2;
constexpr float VOLUME_MOTEUR = 0.6f;
}  // namespace

void JeuTest::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  auto& g = c_->ecran->gfx();
  blanc_ = g.color565(255, 255, 255);
  cyan_ = g.color565(0, 255, 255);
  jaune_ = g.color565(255, 200, 0);
  vert_ = g.color565(0, 255, 0);
  rouge_ = g.color565(255, 0, 0);
  gris_ = g.color565(70, 70, 70);
  couleursJoueurs_[0] = g.color565(255, 64, 64);   // les mêmes que data/index.html
  couleursJoueurs_[1] = g.color565(64, 160, 255);
  couleursJoueurs_[2] = g.color565(64, 255, 64);
  couleursJoueurs_[3] = g.color565(255, 208, 0);

  noyau::journal.printf("Test : sons de %s :\n", DOSSIER_SONS);
  if (c_->stockage->lister(DOSSIER_SONS, ajouterSon, this) < 0) noyau::journal.printf("  (dossier absent)\n");
  preparerSonSecousse();
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::DE, sonDe_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_MOTEUR, sonMoteur_);
  c_->audio->ecouter(true);  // micros mesurés dès qu'aucun son ne joue
  c_->reseau->texteTous("Test : Valider = son suivant, secouer la table = bip, dé, ▲ = moteur");
}

void JeuTest::fin() { c_->audio->arreter(); }  // le son en cours vient de l'arène : à couper

// Garde les .wav du dossier (sauf les fichiers « ._… » que macOS ajoute sur les cartes)
void JeuTest::ajouterSon(const char* nom, bool estDossier, size_t taille, void* moi) {
  JeuTest* jeu = static_cast<JeuTest*>(moi);
  const size_t n = strlen(nom);
  if (estDossier || jeu->nbSons_ >= MAX_SONS || nom[0] == '.' || n < 5 || n >= LONGUEUR_NOM) return;
  if (strcasecmp(nom + n - 4, ".wav") != 0) return;
  strlcpy(jeu->sons_[jeu->nbSons_++], nom, LONGUEUR_NOM);
  noyau::journal.printf("  %-30s %u o\n", nom, (unsigned)taille);
}

// Son de secousse dans l'arène : le fichier de la SD, sinon un bip de 150 ms fabriqué ici
void JeuTest::preparerSonSecousse() {
  if (c_->stockage->estMontee() &&
      noyau::Audio::chargerSon(*c_->stockage, *c_->arene, SON_SECOUSSE, sonSecousse_)) {
    return;
  }
  constexpr uint32_t FREQ = 48000, TRAMES = FREQ * 150 / 1000, RAMPE = FREQ / 200;  // fondu 5 ms
  int16_t* bip = c_->arene->allouer<int16_t>(TRAMES);
  if (!bip) return;
  for (uint32_t i = 0; i < TRAMES; i++) {
    float env = 1.0f;
    if (i < RAMPE) env = (float)i / RAMPE;
    else if (i > TRAMES - RAMPE) env = (float)(TRAMES - i) / RAMPE;
    bip[i] = (int16_t)(sinf(2.0f * PI * 880.0f * i / FREQ) * 0.25f * env * 32767.0f);
  }
  sonSecousse_.donnees = bip;
  sonSecousse_.trames = TRAMES;
  sonSecousse_.frequence = FREQ;
  sonSecousse_.canaux = 1;
}

void JeuTest::jouerSuivant() {
  if (nbSons_ == 0) return;
  char chemin[LONGUEUR_NOM + 8];
  snprintf(chemin, sizeof(chemin), "%s/%s", DOSSIER_SONS, sons_[prochainSon_]);
  strlcpy(nomEnCours_, sons_[prochainSon_], sizeof(nomEnCours_));
  c_->audio->jouer(chemin);
  prochainSon_ = (prochainSon_ + 1) % nbSons_;
}

void JeuTest::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  if (e.joueur >= 1 && e.joueur <= noyau::Reseau::MAX_JOUEURS) {
    derniereCommande_[e.joueur] = noyau::Entrees::nom(e.type);
    char texte[64];
    if (e.type == TypeEvenement::De) {
      valeurDe_ = 1 + esp_random() % 6;
      joueurDe_ = e.joueur;
      c_->reseau->deTous(valeurDe_);  // tous les téléphones animent le dé
      noyau::sons::jouer(*c_->audio, sonDe_, noyau::sons::DUREE_DE_MS);
      snprintf(texte, sizeof(texte), "Joueur %u a fait %u", e.joueur, valeurDe_);
    } else {
      snprintf(texte, sizeof(texte), "Joueur %u : %s", e.joueur, noyau::Entrees::nom(e.type));
    }
    c_->reseau->texteTous(texte);
  }
  if (e.type == TypeEvenement::Bouton) nbBoutons_++;
  if (e.type == TypeEvenement::Bouton || e.type == TypeEvenement::Valider) {
    moteur_ = false;  // le fichier joue seul : il arrête les voix
    jouerSuivant();
  }
  if (e.type == TypeEvenement::Haut && sonMoteur_.donnees) {  // moteur en boucle : marche / arrêt
    moteur_ = !moteur_;
    if (moteur_) c_->audio->jouer(sonMoteur_, VOIX_MOTEUR, VOLUME_MOTEUR, true);
    else c_->audio->arreterVoix(VOIX_MOTEUR);
  }
  if (e.type == TypeEvenement::Secousse) {
    nbSecousses_++;
    if (sonSecousse_.donnees) {
      strlcpy(nomEnCours_, "SECOUSSE", sizeof(nomEnCours_));
      c_->audio->jouer(sonSecousse_, VOIX_SECOUSSE, 1.0f);
    }
  }
}

// Vu-mètre horizontal entre -80 et -10 dBFS : vert, puis jaune, puis rouge
void JeuTest::dessinerNiveau(int16_t y, const char* nom, float db) {
  auto& g = c_->ecran->gfx();
  constexpr int16_t X = 34, L = 88, H = 6;
  int16_t n = (int16_t)((db + 80.0f) * L / 70.0f);
  n = n < 0 ? 0 : (n > L ? L : n);
  g.setTextColor(blanc_);
  g.setCursor(4, y);
  g.print(nom);
  g.drawRect(X - 1, y - 1, L + 2, H + 2, gris_);
  if (n > 0) g.fillRect(X, y, n, H, n > L * 6 / 7 ? rouge_ : (n > L * 4 / 7 ? jaune_ : vert_));
}

void JeuTest::dessiner() {
  auto& g = c_->ecran->gfx();
  noyau::Audio& audio = *c_->audio;
  const noyau::Inclinaison incl = c_->entrees->inclinaison();
  // Moteur : vitesse de lecture selon l'inclinaison avant / arrière (0,7 à 1,65, comme Pixel Road 192)
  if (moteur_) {
    const float t = incl.valide ? fminf(fabsf(incl.tangage) / 15.0f, 1.0f) : 0;
    vitesseMoteur_ = 0.7f + 0.95f * t;
    audio.regler(VOIX_MOTEUR, VOLUME_MOTEUR, vitesseMoteur_);
  }

  g.drawRect(0, 0, noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR, blanc_);
  g.setTextSize(1);
  g.setTextColor(jaune_);
  g.setCursor(49, 4);
  g.print("TEST");
  const bool sdOk = c_->stockage->estMontee();
  g.setTextColor(sdOk ? vert_ : rouge_);
  g.setCursor(4, 14);
  g.printf("SD %s  %d SON(S)", sdOk ? "OK" : "ABSENTE", nbSons_);
  g.setTextColor(blanc_);
  g.setCursor(4, 24);
  g.printf("BOOT %lu  SECOUSSE %lu", (unsigned long)nbBoutons_, (unsigned long)nbSecousses_);

  // Zone audio : son en cours (nom + progression) ou niveau des micros
  g.drawFastHLine(4, 34, noyau::Ecran::LARGEUR - 8, gris_);
  g.setTextColor(audio.hautParleurOk() && audio.microsOk() ? vert_ : rouge_);
  g.setCursor(4, 38);
  g.printf("HP %s  MICROS %s", audio.hautParleurOk() ? "OK" : "--", audio.microsOk() ? "OK" : "--");
  if (audio.enLecture()) {
    char court[21];
    if (moteur_) snprintf(court, sizeof(court), "MOTEUR x%.2f", vitesseMoteur_);
    else strlcpy(court, nomEnCours_, sizeof(court));  // 20 caractères tiennent sur une ligne
    g.setTextColor(jaune_);
    g.setCursor(4, 49);
    g.print(court);
    const int16_t largeur = (int16_t)(audio.progression() * 118);
    g.drawRect(4, 60, 120, 8, gris_);
    if (largeur > 0) g.fillRect(5, 61, largeur > 118 ? 118 : largeur, 6, cyan_);
  } else {
    float gauche, droite;
    audio.niveaux(gauche, droite);
    dessinerNiveau(49, "MIC1", audio.enEcoute() ? gauche : calculs::DBFS_MIN);
    dessinerNiveau(61, "MIC2", audio.enEcoute() ? droite : calculs::DBFS_MIN);
  }

  // Joueurs : pastille de couleur (pleine = connecté), dernière commande
  g.drawFastHLine(4, 72, noyau::Ecran::LARGEUR - 8, gris_);
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++) {
    const int16_t y = 66 + 10 * j;
    const uint16_t couleur = couleursJoueurs_[j - 1];
    const bool present = c_->reseau->connecte(j);
    if (present) {
      g.fillRect(4, y, 7, 7, couleur);
    } else {
      g.drawRect(4, y, 7, 7, couleur);
    }
    g.setTextColor(present ? blanc_ : gris_);
    g.setCursor(14, y);
    g.printf("J%u %s", j, present ? (derniereCommande_[j] ? derniereCommande_[j] : "connecte") : "--");
  }

  // Dernière ligne : inclinaison (roulis / tangage, en degrés) et dernier dé
  g.setCursor(4, 118);
  if (incl.valide) {
    g.setTextColor(cyan_);
    g.printf("INCL %ld/%ld", lroundf(incl.roulis), lroundf(incl.tangage));
  } else {
    g.setTextColor(rouge_);
    g.print("INCL ...");  // pas d'accéléromètre, ou recalibrage en cours
  }
  if (valeurDe_) {
    g.setTextColor(couleursJoueurs_[joueurDe_ - 1]);
    g.setCursor(94, 118);
    g.printf("DE %u", valeurDe_);
  }
}
