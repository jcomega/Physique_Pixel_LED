#include "mise_a_jour.h"

#include <ArduinoOTA.h>

#include "audio.h"
#include "ecran.h"
#include "journal.h"

namespace noyau {

namespace {
Ecran* ecranMaj = nullptr;
Audio* audioMaj = nullptr;
int dernierPourcent = -1;

// Écran de mise à jour : titre et barre d'avancement (pourcent < 0 : barre vide)
void dessiner(int pourcent, const char* texte) {
  auto& g = ecranMaj->gfx();
  ecranMaj->effacer();
  g.setTextSize(1);
  g.setTextColor(g.color565(255, 200, 0));
  g.setCursor(28, 40);
  g.print("MISE A JOUR");
  g.drawRect(14, 60, 100, 10, g.color565(255, 255, 255));
  if (pourcent > 0) g.fillRect(16, 62, pourcent * 96 / 100, 6, g.color565(64, 160, 255));
  g.setTextColor(g.color565(255, 255, 255));
  g.setCursor((128 - (int)strlen(texte) * 6) / 2, 80);
  g.print(texte);
  ecranMaj->afficher();
}

const char* nomErreur(ota_error_t e) {
  switch (e) {
    case OTA_AUTH_ERROR: return "mot de passe refuse";
    case OTA_BEGIN_ERROR: return "debut refuse (place ?)";
    case OTA_CONNECT_ERROR: return "connexion au Mac impossible";
    case OTA_RECEIVE_ERROR: return "reception interrompue";
    case OTA_END_ERROR: return "fin refusee (programme invalide ?)";
  }
  return "erreur inconnue";
}
}  // namespace

void MiseAJour::demarrer(const char* motDePasse, Ecran& ecran, Audio& audio) {
  if (!motDePasse || !motDePasse[0]) {
    journal.println("Mise a jour : pas de mot de passe, mise a jour par le Wi-Fi desactivee");
    return;
  }
  ecranMaj = &ecran;
  audioMaj = &audio;
  ArduinoOTA.setHostname("pixelled");
  ArduinoOTA.setPassword(motDePasse);
  ArduinoOTA.setMdnsEnabled(false);  // mDNS déjà démarré par ConnexionMaison (pixelled.local)
  ArduinoOTA.onStart([]() {
    audioMaj->arreter();
    dernierPourcent = -1;
    journal.println("Mise a jour : debut de la reception");
    dessiner(-1, "reception...");
  });
  ArduinoOTA.onProgress([](unsigned int recu, unsigned int total) {
    const int pourcent = total ? (int)((uint64_t)recu * 100 / total) : 0;
    if (pourcent / 10 == dernierPourcent / 10) return;  // écran et journal tous les 10 %
    dernierPourcent = pourcent;
    char texte[24];
    snprintf(texte, sizeof(texte), "%d %%", pourcent);
    dessiner(pourcent, texte);
    journal.printf("Mise a jour : %d %% (%u / %u octets)\n", pourcent, recu, total);
  });
  ArduinoOTA.onEnd([]() {
    journal.println("Mise a jour : terminee, redemarrage");
    dessiner(100, "redemarrage");
  });
  ArduinoOTA.onError([](ota_error_t e) {
    journal.printf("Mise a jour : ECHEC (%s), l'ancien programme continue\n", nomErreur(e));
    dessiner(0, "echec");
    delay(1500);
  });
  ArduinoOTA.begin();
  demarree_ = true;
  journal.println("Mise a jour : par le Wi-Fi possible (pio run -e pixel_ota -t upload)");
}

void MiseAJour::entretien() {
  if (demarree_) ArduinoOTA.handle();
}

}  // namespace noyau
