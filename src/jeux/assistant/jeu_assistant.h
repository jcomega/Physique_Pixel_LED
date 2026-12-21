#pragma once
// ASSISTANT (assistant vocal, PLAN.md étape 16).
// Valider (téléphone, télécommande) ou BOOT : enregistre 5 s de voix en mémoire, puis les envoie au
// programme du Mac (tools/assistant.py), qui demande la réponse à Mistral et renvoie la voix : la
// table la dit sur son haut-parleur. Valider pendant la réponse : nouvelle question.
// C'est le Mac qui se connecte à la carte (port PORT) : aucune adresse à régler sur la carte.
//   Mac   -> carte : « PIXELLED <mot de passe>\n » (ota_mdp de secrets.ini)
//   carte -> Mac   : « OK\n », puis « VOIX <fréquence> <octets>\n » + échantillons 16 bits mono
//   Mac   -> carte : « VOIX <fréquence> <octets>\n » + échantillons 16 bits mono, ou
//                    « ERREUR <texte court sans accent>\n »
// Sans le bon mot de passe, rien n'est envoyé. Le port n'est ouvert que sur cet écran.
#include <Network.h>

#include "jeu.h"

class JeuAssistant : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;

 private:
  static constexpr uint16_t PORT = 8124;
  static constexpr uint32_t DUREE_S = 5;
  static constexpr uint32_t ECHANTILLONS = DUREE_S * noyau::Audio::FREQUENCE_VOIX;
  static constexpr uint32_t OCTETS_PAR_IMAGE = 8192;  // envoi en morceaux : l'écran reste fluide
  static constexpr uint32_t REPONSE_MAX = 30 * 24000 * 2;  // octets : 30 s de voix à 24 kHz
  static constexpr uint32_t RECEPTION_PAR_IMAGE = 48 * 1024;
  static constexpr uint32_t DELAI_REPONSE_MS = 30000;
  static constexpr uint32_t DEPART_SON_MS = 500;  // le temps que la tâche audio commence à jouer
  enum class Etat : uint8_t { Attente, Enregistre, Envoie, Reflechit, Recoit, Parle, Erreur, SansMac, Echec };

  void ecouterMac();
  void traiterLigne();
  void recevoirVoix();
  void envoyerVoix();
  void centrer(int16_t y, const char* texte, uint16_t couleur);

  noyau::Contexte* c_ = nullptr;
  NetworkServer serveur_{PORT, 1};
  NetworkClient mac_;
  bool macAccepte_ = false;  // mot de passe reçu
  uint32_t connexion_ = 0;   // millis() de la connexion du Mac
  char ligne_[80] = "";    // ligne reçue du Mac
  size_t longueurLigne_ = 0;
  int16_t* voix_ = nullptr;  // dans l'arène
  uint32_t envoyes_ = 0;     // octets
  Etat etat_ = Etat::Attente;
  uint32_t depuis_ = 0;  // millis() : début de l'attente ou de la réponse dite
  uint8_t* reponse_ = nullptr;  // voix reçue, dans l'arène
  uint32_t taille_ = 0, recus_ = 0, frequence_ = 0;  // octets attendus, octets reçus
  char erreur_[22] = "";
};
