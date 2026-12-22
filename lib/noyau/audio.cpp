#include "audio.h"

#include <ESP_I2S.h>

#include "arene.h"
#include "calculs.h"
#include "es7210.h"
#include "es8311.h"
#include "melangeur.h"
#include "wav.h"
#include "journal.h"

namespace noyau {

namespace {
constexpr uint32_t FREQUENCE = 48000;   // Hz, imposée aux codecs (MCLK = 256 x 48 kHz)
constexpr float GAIN_MICROS_DB = 30.0f; // réglage de diag_audio
constexpr float GAIN_ENREGISTREMENT_DB = 37.5f;  // maximum de la puce, le temps d'un enregistrement
constexpr size_t TRAMES_ENTREE = 512;   // bloc lu dans le son (≈ 10 ms à 48 kHz)
// 8 kHz -> 48 kHz : 6 trames de sortie par trame d'entrée (+ marge)
constexpr size_t TRAMES_SORTIE = (TRAMES_ENTREE + 1) * 6 + 8;
constexpr size_t TRAMES_ECOUTE = 480;   // 10 ms de micros par mesure
constexpr int BLOCS_IGNORES = 10;       // début d'un enregistrement : vieux tampons DMA, fin du dernier son
constexpr size_t TRAMES_MELANGE = 480;  // 10 ms de sons en mémoire mélangés par bloc
constexpr size_t TRAMES_VIDAGE = 6 * 240;  // tampons DMA de ESP_I2S : joués avant de couper l'ampli
constexpr uint32_t DELAI_AMPLI_MS = 50;    // ampli allumé avant le son (valeur de diag_audio)
constexpr uint32_t PERIODE_SURVEILLANCE_MS = 1000;  // réglages du codec vérifiés pendant les sons
constexpr uint32_t ATTENTE_REPARATION_MAX_MS = 30000;
constexpr int TAILLE_FILE = 8;
constexpr size_t LONGUEUR_CHEMIN = 128;

enum class Ordre : uint8_t { JouerFichier, JouerSon, ArreterVoix, Arreter, Volume, Ecoute, Enregistrer };

struct Commande {
  Ordre ordre;
  uint8_t valeur;  // volume, écoute (0/1) ou voix
  bool boucle;
  bool flux;  // voix 0 : la suite arrive
  Son son;
  char chemin[LONGUEUR_CHEMIN];
  int16_t* destination;  // enregistrement
  uint32_t echantillons;
};

// Une seule instance : objets et tampons communs (statiques, rien n'est alloué en jouant)
I2SClass i2s;
ES8311* hautParleur = nullptr;
ES7210* micros = nullptr;
int16_t tamponEntree[TRAMES_ENTREE * 2];
int16_t tamponSortie[TRAMES_SORTIE * 2];

// État de la lecture, utilisé seulement par la tâche
fs::File fichier;
formats::Melangeur melangeur;  // sons en mémoire (voix)
uint32_t octetsRestants = 0;   // dans le fichier
uint16_t canauxSource = 1;
formats::Reechantillonneur reechantillonneur;
bool ecouteDemandee = false;
bool fluxEnCours = false;  // voix 0 alimentée au fil de l'eau
int16_t* destinationVoix = nullptr;  // enregistrement en cours
uint32_t voixVoulue = 0;
int blocsIgnores = 0;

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
  instanceHp.sortie(journal);  // messages de surveillance aussi par le Wi-Fi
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

bool Audio::jouer(const Son& son) { return jouer(son, 0, 1.0f, false); }

bool Audio::jouer(const Son& son, uint8_t voix, float volume, bool boucle) {
  if (voix >= NB_VOIX) return false;
  regler(voix, volume, 1.0f);  // réglages de départ, avant que la tâche démarre la voix
  Commande c{};
  c.ordre = Ordre::JouerSon;
  c.valeur = voix;
  c.boucle = boucle;
  c.son = son;
  return envoyer(&c);
}

bool Audio::jouerFlux(const Son& son) {
  regler(0, 1.0f, 1.0f);
  fluxTrames_ = son.trames;
  fluxFini_ = false;
  Commande c{};
  c.ordre = Ordre::JouerSon;
  c.flux = true;
  c.son = son;
  return envoyer(&c);
}

void Audio::allongerFlux(uint32_t trames, bool fini) {
  fluxTrames_ = trames;  // avant fini : la tâche lit fini d'abord
  fluxFini_ = fini;
}

void Audio::regler(uint8_t voix, float volume, float vitesse) {
  if (voix >= NB_VOIX) return;
  portENTER_CRITICAL(&verrou_);
  volumeVoix_[voix] = volume;
  vitesseVoix_[voix] = vitesse;
  portEXIT_CRITICAL(&verrou_);
}

bool Audio::arreterVoix(uint8_t voix) {
  Commande c{};
  c.ordre = Ordre::ArreterVoix;
  c.valeur = voix;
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

bool Audio::enregistrer(int16_t* destination, uint32_t echantillons) {
  if (!destination || !echantillons || !microsOk_ || enregistrement_) return false;
  Commande c{};
  c.ordre = Ordre::Enregistrer;
  c.destination = destination;
  c.echantillons = echantillons;
  enregistres_ = 0;
  enregistrement_ = true;  // avant l'envoi : la tâche (cœur 0) le remet à false à la fin
  if (envoyer(&c)) return true;
  enregistrement_ = false;
  return false;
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
    melangeur.arreterTout();
    fluxEnCours = false;
    positionFlux_ = 0;
    if (couperAmpli && lecture_) {
      memset(tamponSortie, 0, TRAMES_VIDAGE * 4);
      i2s.write(reinterpret_cast<const uint8_t*>(tamponSortie), TRAMES_VIDAGE * 4);
      digitalWrite(brochePa_, LOW);
    }
    lecture_ = false;
  };

  // Ampli allumé (s'il ne l'était pas) ; progression remise à zéro
  auto commencerLecture = [&](uint32_t trames) {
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
      journal.printf("Audio : %s absent ou format non pris en charge (WAV PCM 16 bits attendu)\n", chemin);
      if (f) f.close();
      terminerLecture(true);
      return;
    }
    terminerLecture(false);  // sons précédents remplacés, ampli laissé allumé
    fichier = f;
    const uint32_t octetsFichier = f.size() > info.debutDonnees ? f.size() - info.debutDonnees : 0;
    octetsRestants = min(info.tailleDonnees, octetsFichier);
    canauxSource = info.canaux;
    reechantillonneur.configurer(info.frequence, info.canaux, FREQUENCE);
    commencerLecture(octetsRestants / (2u * info.canaux));
  };

  auto executer = [&](const Commande& c) {
    switch (c.ordre) {
      case Ordre::JouerFichier:
        ouvrirFichier(c.chemin);
        break;
      case Ordre::JouerSon:
        if (!c.son.donnees || c.son.trames == 0 || c.son.canaux < 1 || c.son.canaux > 2) break;
        if (fichier) fichier.close();  // le fichier en continu joue seul
        melangeur.jouer(c.valeur, c.son.donnees, c.son.trames, c.son.frequence, c.son.canaux, 1.0f, c.boucle);
        if (c.valeur == 0) {
          fluxEnCours = c.flux;
          if (c.flux) melangeur.allonger(0, c.son.trames, true);
        }
        if (c.valeur == 0 || !lecture_) commencerLecture(c.valeur == 0 ? c.son.trames : 0);
        break;
      case Ordre::ArreterVoix:
        melangeur.arreter(c.valeur);
        break;
      case Ordre::Arreter:
        terminerLecture(true);
        ecouteDemandee = false;
        ecoute_ = false;
        if (destinationVoix) micros->setGain(GAIN_MICROS_DB);
        destinationVoix = nullptr;
        enregistrement_ = false;
        break;
      case Ordre::Volume:
        if (hautParleurOk_) hautParleur->setVolume(c.valeur);
        break;
      case Ordre::Ecoute:
        ecouteDemandee = c.valeur != 0;
        if (!ecouteDemandee) ecoute_ = false;
        break;
      case Ordre::Enregistrer:
        terminerLecture(true);
        destinationVoix = c.destination;
        voixVoulue = c.echantillons;
        blocsIgnores = BLOCS_IGNORES;
        micros->setGain(GAIN_ENREGISTREMENT_DB);
        break;
    }
  };

  // Un bloc de son : fichier lu sur la SD et converti, ou voix en mémoire mélangées ; en
  // 48 kHz stéréo vers l'I2S
  auto jouerBloc = [&]() {
    if (fichier) {
      const size_t octets = min((size_t)octetsRestants, TRAMES_ENTREE * canauxSource * 2);
      const size_t lus = fichier.read(reinterpret_cast<uint8_t*>(tamponEntree), octets);
      octetsRestants -= lus;
      const size_t trames = lus / (2u * canauxSource);
      if (trames == 0) {  // fin du fichier (ou erreur de lecture)
        tramesLues_ = tramesTotal_;
        terminerLecture(true);
        return;
      }
      const size_t n = reechantillonneur.convertir(tamponEntree, trames, tamponSortie, TRAMES_SORTIE);
      i2s.write(reinterpret_cast<const uint8_t*>(tamponSortie), n * 4);
      tramesLues_ = tramesLues_ + trames;
      return;
    }
    if (!melangeur.actif()) {  // toutes les voix ont fini
      tramesLues_ = tramesTotal_;
      terminerLecture(true);
      return;
    }
    float volumes[NB_VOIX], vitesses[NB_VOIX];
    portENTER_CRITICAL(&verrou_);
    for (int v = 0; v < NB_VOIX; v++) {
      volumes[v] = volumeVoix_[v];
      vitesses[v] = vitesseVoix_[v];
    }
    portEXIT_CRITICAL(&verrou_);
    for (int v = 0; v < NB_VOIX; v++) melangeur.regler(v, volumes[v], vitesses[v]);
    if (fluxEnCours) {
      const bool fini = fluxFini_;
      melangeur.allonger(0, fluxTrames_, !fini);
      if (fini) fluxEnCours = false;
    }
    melangeur.remplir(tamponSortie, TRAMES_MELANGE);
    positionFlux_ = melangeur.position(0);
    i2s.write(reinterpret_cast<const uint8_t*>(tamponSortie), TRAMES_MELANGE * 4);
    tramesLues_ = melangeur.active(0) ? (uint32_t)(melangeur.progression(0) * tramesTotal_) : tramesTotal_;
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
    if (!destinationVoix) return;
    if (blocsIgnores > 0) {
      blocsIgnores--;
      return;
    }
    const size_t trames = min((size_t)(voixVoulue - enregistres_) * 3, TRAMES_ECOUTE);
    enregistres_ = enregistres_ + calculs::voixDepuisMicros(tamponSortie, trames, destinationVoix + enregistres_);
    if (enregistres_ >= voixVoulue) {
      destinationVoix = nullptr;
      micros->setGain(GAIN_MICROS_DB);
      if (!ecouteDemandee) ecoute_ = false;
      enregistrement_ = false;
    }
  };

  // Réglages du codec du haut-parleur : vérifiés, et réécrits s'ils sont perdus
  // Réparation ratée : essais espacés de 2 s à 30 s, car chacun coupe le son ~35 ms (« battements » entendus dans le
  // labyrinthe le 2026-12-22, un essai raté par seconde)
  uint32_t dernierControle = 0, attente = PERIODE_SURVEILLANCE_MS;
  auto derniereReponse = ES8311::Controle::INTACT;
  auto surveillerCodec = [&]() {
    if (!hautParleurOk_ || millis() - dernierControle < attente) return;
    dernierControle = millis();
    const auto reponse = hautParleur->surveiller();
    if (reponse == ES8311::Controle::REPARE) journal.printf("Audio : codec repare en %lu ms\n", (unsigned long)(millis() - dernierControle));
    else if (reponse != derniereReponse && reponse == ES8311::Controle::ECHEC) journal.println("Audio : codec muet ou reparation ratee");
    derniereReponse = reponse;
    attente = reponse == ES8311::Controle::ECHEC ? min<uint32_t>(attente * 2, ATTENTE_REPARATION_MAX_MS) : PERIODE_SURVEILLANCE_MS;
  };

  Commande c;
  while (true) {
    // Au repos : on dort jusqu'au prochain ordre. Sinon : ordres en attente d'abord, puis un bloc
    const bool occupe = lecture_ || ecouteDemandee || destinationVoix;
    if (xQueueReceive(static_cast<QueueHandle_t>(file_), &c, occupe ? 0 : portMAX_DELAY) == pdTRUE) {
      executer(c);
      continue;
    }
    if (lecture_) {
      surveillerCodec();
      jouerBloc();
    } else if (ecouteDemandee || destinationVoix) {
      ecouterBloc();
    }
  }
}

}  // namespace noyau
