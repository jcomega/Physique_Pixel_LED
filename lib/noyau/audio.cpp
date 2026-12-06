#include "audio.h"

#include <ESP_I2S.h>

#include "arene.h"
#include "calculs.h"
#include "es7210.h"
#include "es8311.h"
#include "wav.h"

namespace noyau {

namespace {
constexpr uint32_t FREQUENCE = 48000;   // Hz, imposée aux codecs (MCLK = 256 x 48 kHz)
constexpr float GAIN_MICROS_DB = 30.0f; // réglage de diag_audio
constexpr size_t TRAMES_ENTREE = 512;   // bloc lu dans le son (≈ 10 ms à 48 kHz)
// 8 kHz -> 48 kHz : 6 trames de sortie par trame d'entrée (+ marge)
constexpr size_t TRAMES_SORTIE = (TRAMES_ENTREE + 1) * 6 + 8;
constexpr size_t TRAMES_ECOUTE = 480;   // 10 ms de micros par mesure
constexpr size_t TRAMES_VIDAGE = 6 * 240;  // tampons DMA de ESP_I2S : joués avant de couper l'ampli
constexpr uint32_t DELAI_AMPLI_MS = 50;    // ampli allumé avant le son (valeur de diag_audio)
constexpr int TAILLE_FILE = 8;
constexpr size_t LONGUEUR_CHEMIN = 128;

enum class Ordre : uint8_t { JouerFichier, JouerSon, Arreter, Volume, Ecoute };

struct Commande {
  Ordre ordre;
  uint8_t valeur;  // volume ou écoute (0/1)
  Son son;
  char chemin[LONGUEUR_CHEMIN];
};

// Une seule instance : objets et tampons communs (statiques, rien n'est alloué en jouant)
I2SClass i2s;
ES8311* hautParleur = nullptr;
ES7210* micros = nullptr;
int16_t tamponEntree[TRAMES_ENTREE * 2];
int16_t tamponSortie[TRAMES_SORTIE * 2];

// État de la lecture, utilisé seulement par la tâche
fs::File fichier;
Son sonMemoire;
uint32_t positionSon = 0;      // trames déjà lues dans sonMemoire
uint32_t octetsRestants = 0;   // dans le fichier
uint16_t canauxSource = 1;
formats::Reechantillonneur reechantillonneur;
bool ecouteDemandee = false;

// Lecture à une position du fichier, pour formats::analyserWav (contexte = fs::File*)
size_t lireFichier(uint32_t position, uint8_t* destination, size_t taille, void* contexte) {
  fs::File& f = *static_cast<fs::File*>(contexte);
  if (!f.seek(position)) return 0;
  return f.read(destination, taille);
}

bool analyserFichier(fs::File& f, formats::InfoWav& info) {
  return f && formats::analyserWav(lireFichier, &f, info) && f.seek(info.debutDonnees);
}
}  // namespace

bool Audio::demarrer(const BrochesAudio& broches, uint8_t adresseHp, uint8_t adresseMicros,
                     const Stockage& stockage, uint8_t volume) {
  if (file_) return true;  // déjà démarré
  stockage_ = &stockage;
  brochePa_ = broches.pa;
  pinMode(brochePa_, OUTPUT);
  digitalWrite(brochePa_, LOW);  // ampli coupé au repos

  // I2S d'abord : les codecs ont besoin de MCLK pour fonctionner
  i2s.setPins(broches.bclk, broches.ws, broches.dout, broches.din, broches.mclk);
  if (!i2s.begin(I2S_MODE_STD, FREQUENCE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;

  static ES8311 instanceHp(adresseHp);
  static ES7210 instanceMicros(adresseMicros);
  hautParleur = &instanceHp;
  micros = &instanceMicros;
  hautParleurOk_ = hautParleur->begin() && hautParleur->setVolume(volume > 100 ? 100 : volume);
  microsOk_ = micros->begin(GAIN_MICROS_DB);

  file_ = xQueueCreate(TAILLE_FILE, sizeof(Commande));
  if (!file_) return false;
  // Pile de 6 Ko (tampons statiques, mais lectures FAT sur la pile) ; priorité 3 (au-dessus
  // des entrées) : le son ne doit pas saccader
  if (xTaskCreatePinnedToCore(tache, "audio", 6144, this, 3, nullptr, 0) != pdPASS) return false;
  return true;
}

bool Audio::envoyer(const void* commande) {
  return file_ && xQueueSend(static_cast<QueueHandle_t>(file_), commande, 0) == pdTRUE;
}

bool Audio::jouer(const char* chemin) {
  if (!chemin) return false;
  Commande c{};
  c.ordre = Ordre::JouerFichier;
  strlcpy(c.chemin, chemin, sizeof(c.chemin));
  return envoyer(&c);
}

bool Audio::jouer(const Son& son) {
  Commande c{};
  c.ordre = Ordre::JouerSon;
  c.son = son;
  return envoyer(&c);
}

bool Audio::arreter() {
  Commande c{};
  c.ordre = Ordre::Arreter;
  return envoyer(&c);
}

bool Audio::volume(uint8_t volume) {
  Commande c{};
  c.ordre = Ordre::Volume;
  c.valeur = volume > 100 ? 100 : volume;
  return envoyer(&c);
}

bool Audio::ecouter(bool actif) {
  Commande c{};
  c.ordre = Ordre::Ecoute;
  c.valeur = actif ? 1 : 0;
  return envoyer(&c);
}

float Audio::progression() const {
  const uint32_t total = tramesTotal_;
  return total ? (float)tramesLues_ / total : 0.0f;
}

void Audio::niveaux(float& gauche, float& droite) const {
  portENTER_CRITICAL(&verrou_);
  gauche = niveauGauche_;
  droite = niveauDroite_;
  portEXIT_CRITICAL(&verrou_);
}

bool Audio::chargerSon(const Stockage& stockage, Arene& arene, const char* chemin, Son& son) {
  son = Son{};
  fs::File f = stockage.ouvrir(chemin);
  if (!f) return false;
  formats::InfoWav info;
  if (!analyserFichier(f, info)) {
    f.close();
    return false;
  }
  // Fichier tronqué : on garde ce qui existe vraiment
  const uint32_t octetsFichier = f.size() > info.debutDonnees ? f.size() - info.debutDonnees : 0;
  const uint32_t octets = min(info.tailleDonnees, octetsFichier) / (2u * info.canaux) * (2u * info.canaux);
  int16_t* donnees = arene.allouer<int16_t>(octets / 2);
  if (!donnees || octets == 0) {
    f.close();
    return false;
  }
  const size_t octetsLus = f.read(reinterpret_cast<uint8_t*>(donnees), octets);
  f.close();
  son.donnees = donnees;
  son.trames = octetsLus / (2u * info.canaux);
  son.frequence = info.frequence;
  son.canaux = info.canaux;
  return son.trames > 0;
}

void Audio::tache(void* moi) { static_cast<Audio*>(moi)->boucle(); }

// Tâche du cœur 0 : exécute les ordres, puis joue un bloc de son ou mesure les micros.
// i2s.write / readBytes attendent que le DMA ait de la place : c'est ce qui cadence la boucle.
void Audio::boucle() {
  // Fin de lecture : on laisse le DMA jouer ce qui reste (silence ensuite) puis ampli coupé
  auto terminerLecture = [&](bool couperAmpli) {
    if (fichier) fichier.close();
    sonMemoire = Son{};
    if (couperAmpli && lecture_) {
      memset(tamponSortie, 0, TRAMES_VIDAGE * 4);
      i2s.write(reinterpret_cast<const uint8_t*>(tamponSortie), TRAMES_VIDAGE * 4);
      digitalWrite(brochePa_, LOW);
    }
    lecture_ = false;
  };

  auto commencerLecture = [&](uint32_t frequence, uint16_t canaux, uint32_t trames) {
    canauxSource = canaux;
    reechantillonneur.configurer(frequence, canaux, FREQUENCE);
    tramesLues_ = 0;
    tramesTotal_ = trames;
    ecoute_ = false;
    if (!lecture_) {
      digitalWrite(brochePa_, HIGH);
      vTaskDelay(pdMS_TO_TICKS(DELAI_AMPLI_MS));
    }
    lecture_ = true;
  };

  auto ouvrirFichier = [&](const char* chemin) {
    fs::File f = stockage_->ouvrir(chemin);
    formats::InfoWav info;
    if (!analyserFichier(f, info)) {
      Serial.printf("Audio : %s absent ou format non pris en charge (WAV PCM 16 bits attendu)\n", chemin);
      if (f) f.close();
      terminerLecture(true);
      return;
    }
    terminerLecture(false);  // son précédent remplacé, ampli laissé allumé
    fichier = f;
    const uint32_t octetsFichier = f.size() > info.debutDonnees ? f.size() - info.debutDonnees : 0;
    octetsRestants = min(info.tailleDonnees, octetsFichier);
    commencerLecture(info.frequence, info.canaux, octetsRestants / (2u * info.canaux));
  };

  auto executer = [&](const Commande& c) {
    switch (c.ordre) {
      case Ordre::JouerFichier:
        ouvrirFichier(c.chemin);
        break;
      case Ordre::JouerSon:
        if (!c.son.donnees || c.son.trames == 0 || c.son.canaux < 1 || c.son.canaux > 2) break;
        terminerLecture(false);
        sonMemoire = c.son;
        positionSon = 0;
        commencerLecture(c.son.frequence, c.son.canaux, c.son.trames);
        break;
      case Ordre::Arreter:
        terminerLecture(true);
        ecouteDemandee = false;
        ecoute_ = false;
        break;
      case Ordre::Volume:
        if (hautParleurOk_) hautParleur->setVolume(c.valeur);
        break;
      case Ordre::Ecoute:
        ecouteDemandee = c.valeur != 0;
        if (!ecouteDemandee) ecoute_ = false;
        break;
    }
  };

  // Un bloc de son : lu (SD ou mémoire), converti en 48 kHz stéréo, envoyé à l'I2S
  auto jouerBloc = [&]() {
    const int16_t* source = nullptr;
    size_t trames = 0;
    if (fichier) {
      const size_t octets = min((size_t)octetsRestants, TRAMES_ENTREE * canauxSource * 2);
      const size_t lus = fichier.read(reinterpret_cast<uint8_t*>(tamponEntree), octets);
      octetsRestants -= lus;
      trames = lus / (2u * canauxSource);
      source = tamponEntree;
    } else if (sonMemoire.donnees) {
      trames = min((size_t)(sonMemoire.trames - positionSon), TRAMES_ENTREE);
      source = sonMemoire.donnees + (size_t)positionSon * canauxSource;
      positionSon += trames;
    }
    if (trames == 0) {  // fin du son (ou erreur de lecture)
      tramesLues_ = tramesTotal_;
      terminerLecture(true);
      return;
    }
    const size_t n = reechantillonneur.convertir(source, trames, tamponSortie, TRAMES_SORTIE);
    i2s.write(reinterpret_cast<const uint8_t*>(tamponSortie), n * 4);
    tramesLues_ = tramesLues_ + trames;
  };

  // 10 ms de micros : niveau de chaque micro (gauche = MIC1, droite = MIC2)
  auto ecouterBloc = [&]() {
    ecoute_ = true;
    const size_t taille = TRAMES_ECOUTE * 4;
    if (i2s.readBytes(reinterpret_cast<char*>(tamponSortie), taille) != taille) return;
    const float g = calculs::enDbfs(calculs::rmsCanal(tamponSortie, TRAMES_ECOUTE, 2, 0));
    const float d = calculs::enDbfs(calculs::rmsCanal(tamponSortie, TRAMES_ECOUTE, 2, 1));
    portENTER_CRITICAL(&verrou_);
    niveauGauche_ = g;
    niveauDroite_ = d;
    portEXIT_CRITICAL(&verrou_);
  };

  Commande c;
  while (true) {
    // Au repos : on dort jusqu'au prochain ordre. Sinon : ordres en attente d'abord, puis un bloc
    const bool occupe = lecture_ || ecouteDemandee;
    if (xQueueReceive(static_cast<QueueHandle_t>(file_), &c, occupe ? 0 : portMAX_DELAY) == pdTRUE) {
      executer(c);
      continue;
    }
    if (lecture_) {
      jouerBloc();
    } else if (ecouteDemandee) {
      ecouterBloc();
    }
  }
}

}  // namespace noyau
