#pragma once
// Suivi de la connexion au Wi-Fi de la maison (C++ pur, testé en native) : quand tenter de se
// relier, quand réessayer, et refus d'une box qui n'est pas sur le canal des télécommandes.
// La carte garde son propre point d'accès (téléphones) et ESP-NOW (télécommandes) sur un canal
// fixe : reliée à une box sur un autre canal, tout passerait sur ce canal et les télécommandes
// décrocheraient. Une box sur un autre canal est donc quittée tout de suite, sans réessayer
// (jusqu'à une nouvelle configuration).
// Chaque tentative ratée peut parcourir tous les canaux (box introuvable) : les essais
// s'espacent de 5 s à 2 min pour ne pas gêner sans cesse les téléphones et les télécommandes.
#include <cstdint>

namespace wifimaison {

enum class Etat : uint8_t {
  AUCUN,          // pas de réseau enregistré
  CONNEXION,      // tentative en cours
  RELIE,          // relié à la box
  ATTENTE,        // tentative ratée ou liaison perdue : nouvel essai plus tard
  MAUVAIS_CANAL,  // box sur un autre canal : plus d'essai
};

enum class Raison : uint8_t { AUCUNE, INTROUVABLE, MOT_DE_PASSE, AUTRE, DELAI, PERDU };

class Suivi {
 public:
  static constexpr uint32_t DELAI_CONNEXION_MS = 20000;  // tentative sans réponse : ratée
  // Liaison tenue au moins ce temps : sa coupure repart du premier délai. Plus courte : un
  // échec comme un autre (box qui accepte puis coupe aussitôt : les essais s'espacent quand même)
  static constexpr uint32_t DUREE_TENUE_MS = 30000;
  static constexpr uint8_t NB_DELAIS = 5;
  static constexpr uint32_t DELAIS_MS[NB_DELAIS] = {5000, 15000, 30000, 60000, 120000};

  // Nouvelle configuration (ou démarrage) : avec un réseau enregistré, essai tout de suite
  void configurer(bool reseauEnregistre, uint32_t maintenant);
  // true : il faut lancer une tentative maintenant (l'état passe à CONNEXION)
  bool aTenter(uint32_t maintenant);
  // Box trouvée sur ce canal. false : mauvais canal, il faut la quitter (MAUVAIS_CANAL)
  bool relie(uint8_t canalBox, uint8_t canalAttendu, uint32_t maintenant);
  // Liaison coupée ou refusée (sans effet hors CONNEXION et RELIE : déconnexion voulue).
  // Une liaison tenue DUREE_TENUE_MS devient Raison::PERDU, quelle que soit la raison donnée
  void coupe(Raison raison, uint32_t maintenant);

  Etat etat() const { return etat_; }
  Raison raison() const { return raison_; }
  uint8_t canalBox() const { return canalBox_; }  // dernier canal vu (MAUVAIS_CANAL)
  uint32_t prochainEssai() const { return prochain_; }

  // Événements Wi-Fi reçus depuis le dernier entretien (seulement le dernier de chaque sorte).
  // Traités dans l'ordre où ils sont arrivés : une coupure suivie d'une association = essai raté
  // que la puce a refait seule, la carte est reliée (lire association puis coupure faisait croire
  // la carte coupée, et l'essai suivant cassait la vraie liaison : vu le 2026-12-21).
  // Retourne false si la box est sur un autre canal (à quitter). coupureComptee : la coupure a
  // été prise en compte (pour le journal)
  struct Evenements {
    bool relie = false;
    uint8_t canal = 0;
    uint32_t tRelie = 0;
    bool coupe = false;
    Raison raison = Raison::AUTRE;
    uint32_t tCoupe = 0;
  };
  bool traiter(const Evenements& e, uint8_t canalAttendu, uint32_t maintenant, bool& coupureComptee);

  // Raison d'une coupure d'après le code ESP-IDF (wifi_err_reason_t)
  static Raison raisonDuCode(uint8_t code);

 private:
  Etat etat_ = Etat::AUCUN;
  Raison raison_ = Raison::AUCUNE;
  uint8_t canalBox_ = 0;
  uint8_t echecs_ = 0;  // échecs d'affilée (choix du délai)
  uint32_t prochain_ = 0;
  uint32_t debut_ = 0;  // début de la tentative en cours, puis de la liaison
};

}  // namespace wifimaison
