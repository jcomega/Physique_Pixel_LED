#pragma once
// Jeu « Test » : vérifie le matériel (ancienne démonstration du noyau).
//   - Valider (téléphone) ou BOOT : joue le WAV suivant de /sons (lu en continu depuis la SD) ;
//   - secousse : joue /sons/secousse.wav chargé dans l'arène (sinon un bip fabriqué), sur la
//     voix 1 du mélangeur : il se superpose au dé (voix 0) et au moteur ;
//   - ▲ : moteur (/sons/moteur.wav) en boucle sur la voix 2, plus aigu quand on penche la table
//     vers l'avant ou l'arrière (essai du mélangeur ; Valider l'arrête : le fichier joue seul) ;
//   - dé : tiré par la carte, animé sur tous les téléphones ;
//   - chaque commande est renvoyée en texte à tous les téléphones.
// À l'écran : SD, compteurs BOOT / secousses, son en cours (nom + progression) ou niveau des
// 2 micros, les 4 joueurs (dernière commande), inclinaison et dernier dé.
#include "jeu.h"

class JeuTest : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void dessiner() override;
  void fin() override;

 private:
  static constexpr int MAX_SONS = 16;
  static constexpr size_t LONGUEUR_NOM = 48;

  static void ajouterSon(const char* nom, bool estDossier, size_t taille, void* moi);
  void preparerSonSecousse();
  void jouerSuivant();
  void dessinerNiveau(int16_t y, const char* nom, float db);

  noyau::Contexte* c_ = nullptr;
  char sons_[MAX_SONS][LONGUEUR_NOM] = {};
  int nbSons_ = 0, prochainSon_ = 0;
  noyau::Son sonSecousse_, sonDe_, sonMoteur_;
  bool moteur_ = false;
  float vitesseMoteur_ = 1;
  char nomEnCours_[LONGUEUR_NOM] = "";
  uint32_t nbBoutons_ = 0, nbSecousses_ = 0;
  const char* derniereCommande_[noyau::Reseau::MAX_JOUEURS + 1] = {};  // indice = numéro du joueur
  uint8_t valeurDe_ = 0, joueurDe_ = 0;
  uint16_t blanc_, cyan_, jaune_, vert_, rouge_, gris_;
  uint16_t couleursJoueurs_[noyau::Reseau::MAX_JOUEURS];
};
