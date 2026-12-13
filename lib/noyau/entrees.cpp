#include "entrees.h"

#include <SensorQMI8658.hpp>
#include <Wire.h>

#include "calculs.h"

namespace noyau {

namespace {
constexpr uint8_t ADRESSE_QMI8658 = 0x6B;  // ADDR_QMI8658 de board_pins.h
constexpr uint32_t PERIODE_MS = 20;        // 50 lectures par seconde
constexpr int TAILLE_FILE = 32;
constexpr int APPUIS_STABLES = 2;          // anti-rebond : 2 lectures identiques (40 ms)
constexpr int MESURES_REFERENCE = 25;      // 0,5 s de mesures stables pour la position « à plat »
constexpr uint32_t PRECHAUFFAGE_MS = 500;  // mesures ignorées après la mise en route du capteur

// Orientation du capteur par rapport à l'écran (fixée par le montage, réglée à l'essai le
// 2026-12-06) : le roulis est déjà dans le bon sens, le tangage est inversé
constexpr float SENS_ROULIS = 1.0f;
constexpr float SENS_TANGAGE = -1.0f;

SensorQMI8658 accelerometre;  // une seule instance (une seule carte)
}  // namespace

bool Entrees::demarrer(int brocheSda, int brocheScl, int brocheBouton) {
  if (file_) return true;  // déjà démarré

  brocheBouton_ = brocheBouton;
  pinMode(brocheBouton_, INPUT_PULLUP);

  // Réglages de diag_capteurs (validés). Wire déjà démarré ici : ne pas repasser SDA/SCL à
  // la bibliothèque du capteur (sinon « bus already initialized »).
  Wire.begin(brocheSda, brocheScl, 400000);
  accelerometreOk_ = accelerometre.begin(Wire, ADRESSE_QMI8658);
  if (accelerometreOk_) {
    accelerometre.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_250Hz,
                                      SensorQMI8658::LPF_MODE_0);
    accelerometre.enableAccelerometer();
  }

  file_ = xQueueCreate(TAILLE_FILE, sizeof(Evenement));  // créée une seule fois
  if (!file_) return false;
  if (xTaskCreatePinnedToCore(tache, "entrees", 4096, this, 2, nullptr, 0) != pdPASS) return false;
  return true;
}

bool Entrees::prochain(Evenement& evenement) {
  return file_ && xQueueReceive(static_cast<QueueHandle_t>(file_), &evenement, 0) == pdTRUE;
}

uint8_t Entrees::maintenus(uint8_t joueur) const {
  if (joueur < 1 || joueur > MAX_JOUEURS) return 0;
  portENTER_CRITICAL(&verrou_);
  const uint8_t bits = maintenus_[joueur];
  portEXIT_CRITICAL(&verrou_);
  return bits;
}

void Entrees::maintenir(uint8_t joueur, uint8_t bits, bool appuye) {
  if (joueur < 1 || joueur > MAX_JOUEURS) return;
  portENTER_CRITICAL(&verrou_);
  maintenus_[joueur] = appuye ? (maintenus_[joueur] | bits) : (maintenus_[joueur] & ~bits);
  portEXIT_CRITICAL(&verrou_);
}

void Entrees::relacherTout(uint8_t joueur) {
  if (joueur < 1 || joueur > MAX_JOUEURS) return;
  portENTER_CRITICAL(&verrou_);
  maintenus_[joueur] = 0;
  analogiqueValide_[joueur] = false;
  portEXIT_CRITICAL(&verrou_);
}

bool Entrees::analogique(uint8_t joueur, telecommande::Analogique& axes) const {
  if (joueur < 1 || joueur > MAX_JOUEURS) return false;
  portENTER_CRITICAL(&verrou_);
  const bool valide = analogiqueValide_[joueur];
  if (valide) axes = analogiques_[joueur];
  portEXIT_CRITICAL(&verrou_);
  return valide;
}

void Entrees::fixerAnalogique(uint8_t joueur, const telecommande::Analogique& axes) {
  if (joueur < 1 || joueur > MAX_JOUEURS) return;
  portENTER_CRITICAL(&verrou_);
  analogiques_[joueur] = axes;
  analogiqueValide_[joueur] = true;
  portEXIT_CRITICAL(&verrou_);
}

bool Entrees::envoyer(const Evenement& evenement) {
  if (file_ && xQueueSend(static_cast<QueueHandle_t>(file_), &evenement, 0) == pdTRUE) return true;
  perdus_ = perdus_ + 1;
  return false;
}

Inclinaison Entrees::inclinaison() const {
  portENTER_CRITICAL(&verrou_);
  const Inclinaison copie = inclinaison_;
  portEXIT_CRITICAL(&verrou_);
  return copie;
}

const char* Entrees::nom(TypeEvenement type) {
  switch (type) {
    case TypeEvenement::Haut: return "Haut";
    case TypeEvenement::Bas: return "Bas";
    case TypeEvenement::Gauche: return "Gauche";
    case TypeEvenement::Droite: return "Droite";
    case TypeEvenement::Valider: return "Valider";
    case TypeEvenement::De: return "De";
    case TypeEvenement::Connexion: return "Connexion";
    case TypeEvenement::Deconnexion: return "Deconnexion";
    case TypeEvenement::Bouton: return "Bouton";
    case TypeEvenement::Secousse: return "Secousse";
    case TypeEvenement::Menu: return "Menu";
  }
  return "?";
}

void Entrees::tache(void* moi) { static_cast<Entrees*>(moi)->boucle(); }

// Tâche du cœur 0 : 50 lectures par seconde, à intervalle régulier
void Entrees::boucle() {
  calculs::DetecteurSecousse secousse;
  calculs::ReferenceInclinaison reference;
  calculs::MoyenneStable moyenne;
  moyenne.nombre = MESURES_REFERENCE;
  bool referencePrise = false;
  const uint32_t debut = millis();
  bool boutonAppuye = false;
  int lecturesStables = 0;
  bool derniereLecture = false;
  TickType_t reveil = xTaskGetTickCount();

  while (true) {
    vTaskDelayUntil(&reveil, pdMS_TO_TICKS(PERIODE_MS));
    const uint32_t maintenant = millis();

    // Accéléromètre : inclinaison + secousse
    float ax, ay, az;
    if (accelerometreOk_ && accelerometre.getAccelerometer(ax, ay, az)) {
      const float total = sqrtf(ax * ax + ay * ay + az * az);

      // Démarrage : l'accéléromètre oscille pendant ~0,4 s après sa mise en route (mesuré le
      // 2026-12-06 : jusqu'à 2,5 g carte immobile) -> mesures ignorées pendant PRECHAUFFAGE_MS,
      // puis position « à plat » = moyenne de 0,5 s de mesures stables (recommencée si la carte
      // bouge). Pas d'inclinaison publiée avant ; le bouton reste lu.
      if (recalibrage_) {  // demandé par recalibrer() : nouvelle position « à plat »
        recalibrage_ = false;
        referencePrise = false;
        moyenne.recommencer();
        portENTER_CRITICAL(&verrou_);
        inclinaison_.valide = false;
        portEXIT_CRITICAL(&verrou_);
      }
      if (!referencePrise) {
        if (maintenant - debut >= PRECHAUFFAGE_MS && moyenne.ajouter(ax, ay, az)) {
          reference = calculs::referenceInclinaison(moyenne.x(), moyenne.y(), moyenne.z());
          referencePrise = true;
        }
      } else {
        Inclinaison mesure;
        calculs::inclinaisonRelative(reference, ax, ay, az, mesure.roulis, mesure.tangage);
        mesure.roulis *= SENS_ROULIS;
        mesure.tangage *= SENS_TANGAGE;
        mesure.total = total;
        mesure.valide = true;
        portENTER_CRITICAL(&verrou_);
        inclinaison_ = mesure;
        portEXIT_CRITICAL(&verrou_);
        secousse.seuil = seuilSecousse_;  // réglable (écran Réglages)
        if (calculs::detecterSecousse(secousse, ax, ay, az, maintenant)) {
          envoyer({TypeEvenement::Secousse, 0});
        }
      }
    }

    // Bouton BOOT (appuyé = LOW) : un événement à l'appui, après 2 lectures identiques
    const bool lecture = digitalRead(brocheBouton_) == LOW;
    lecturesStables = (lecture == derniereLecture) ? lecturesStables + 1 : 1;
    derniereLecture = lecture;
    if (lecturesStables >= APPUIS_STABLES && lecture != boutonAppuye) {
      boutonAppuye = lecture;
      if (boutonAppuye) envoyer({TypeEvenement::Bouton, 0});
    }
  }
}

}  // namespace noyau
