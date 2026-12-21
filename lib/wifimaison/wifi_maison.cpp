#include "wifi_maison.h"

namespace wifimaison {

constexpr uint32_t Suivi::DELAIS_MS[Suivi::NB_DELAIS];

void Suivi::configurer(bool reseauEnregistre, uint32_t maintenant) {
  etat_ = reseauEnregistre ? Etat::ATTENTE : Etat::AUCUN;
  raison_ = Raison::AUCUNE;
  canalBox_ = 0;
  echecs_ = 0;
  prochain_ = maintenant;
}

bool Suivi::aTenter(uint32_t maintenant) {
  if (etat_ == Etat::CONNEXION && (int32_t)(maintenant - debut_) >= (int32_t)DELAI_CONNEXION_MS)
    coupe(Raison::DELAI, maintenant);
  if (etat_ != Etat::ATTENTE || (int32_t)(maintenant - prochain_) < 0) return false;
  etat_ = Etat::CONNEXION;
  debut_ = maintenant;
  return true;
}

bool Suivi::relie(uint8_t canalBox, uint8_t canalAttendu, uint32_t maintenant) {
  if (etat_ != Etat::CONNEXION && etat_ != Etat::RELIE) return true;
  if (etat_ == Etat::CONNEXION) debut_ = maintenant;
  canalBox_ = canalBox;
  if (canalBox != canalAttendu) {
    etat_ = Etat::MAUVAIS_CANAL;
    return false;
  }
  etat_ = Etat::RELIE;
  raison_ = Raison::AUCUNE;
  return true;
}

void Suivi::coupe(Raison raison, uint32_t maintenant) {
  if (etat_ != Etat::CONNEXION && etat_ != Etat::RELIE) return;
  // Liaison perdue après avoir tenu : premier délai (la box redémarre, sans doute)
  if (etat_ == Etat::RELIE && (int32_t)(maintenant - debut_) >= (int32_t)DUREE_TENUE_MS) {
    echecs_ = 0;
    raison = Raison::PERDU;
  }
  etat_ = Etat::ATTENTE;
  raison_ = raison;
  prochain_ = maintenant + DELAIS_MS[echecs_];
  if (echecs_ < NB_DELAIS - 1) echecs_++;
}

bool Suivi::traiter(const Evenements& e, uint8_t canalAttendu, uint32_t maintenant, bool& coupureComptee) {
  coupureComptee = false;
  // Coupure arrivée avant l'association : essai raté puis refait, seule l'association compte
  const bool coupe = e.coupe && !(e.relie && (int32_t)(e.tCoupe - e.tRelie) < 0);
  bool ok = true;
  if (e.relie) ok = relie(e.canal, canalAttendu, maintenant);
  if (coupe) {
    coupureComptee = etat_ == Etat::CONNEXION || etat_ == Etat::RELIE;
    this->coupe(e.raison, maintenant);
  }
  return ok;
}

Raison Suivi::raisonDuCode(uint8_t code) {
  switch (code) {
    case 201:  // WIFI_REASON_NO_AP_FOUND
      return Raison::INTROUVABLE;
    case 2:    // WIFI_REASON_AUTH_EXPIRE
    case 15:   // WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT
    case 202:  // WIFI_REASON_AUTH_FAIL
    case 204:  // WIFI_REASON_HANDSHAKE_TIMEOUT
      return Raison::MOT_DE_PASSE;
    default:
      return Raison::AUTRE;
  }
}

}  // namespace wifimaison
