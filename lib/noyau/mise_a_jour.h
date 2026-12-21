#pragma once
// Mise à jour du programme par le Wi-Fi (ArduinoOTA), depuis le Mac :
//   pio run -e pixel_ota -t upload      (mot de passe dans secrets.ini, voir platformio.ini)
// Le programme reçu va dans l'autre emplacement (app0 / app1 de partitions_32MB.csv), puis la
// carte redémarre dessus. Pendant l'envoi (~30 s), le jeu est figé : son arrêté, « MISE A JOUR »
// et une barre d'avancement à l'écran, étapes écrites dans le journal.
// Pas de retour automatique à l'ancienne version : un programme qui plante au démarrage, ou qui
// n'a plus la mise à jour par le Wi-Fi, se remplace par le câble USB (pio run -e pixel -t upload).
#include <Arduino.h>

namespace noyau {

class Ecran;
class Audio;

class MiseAJour {
 public:
  // Après le démarrage du Wi-Fi (Reseau). motDePasse vide : pas de mise à jour par le Wi-Fi
  void demarrer(const char* motDePasse, Ecran& ecran, Audio& audio);
  // À chaque image (boucle principale) : regarde si le Mac propose une mise à jour. Pendant
  // une mise à jour, ne rend la main qu'à la fin (redémarrage) ou en cas d'erreur
  void entretien();

 private:
  bool demarree_ = false;
};

}  // namespace noyau
