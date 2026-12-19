#pragma once
// Court-Circuit : musiques originales, calculées en mémoire (aucun fichier sur la carte SD).
// Deux morceaux de début de manche et un de fin. 16 kHz, 16 bits, mono, boucles sans couture.
// C++ pur, sans allocation, testé en native. Un morceau demande trop de calcul pour une image :
// PreparationMusique l'écrit par petits bouts, mesure après mesure : on peut commencer à le jouer
// avant la fin du calcul (sur la carte, environ 2 fois plus rapide que la lecture). Son doux : tables d'ondes, vibrato, écho.
#include <cstdint>

namespace courtcircuit {

constexpr uint32_t FREQUENCE_MUSIQUE = 16000;

enum class Morceau : uint8_t { RETRO, NEON, COURSE, NB };  // COURSE : la fin de manche

uint32_t tramesMesure(Morceau morceau);
uint32_t tramesMorceau(Morceau morceau);  // nombre entier de mesures

// Écrit un morceau petit à petit
class PreparationMusique {
 public:
  void commencer(Morceau morceau, int16_t* sortie);  // tramesMorceau(morceau) échantillons
  bool avancer();  // un petit bout (256 échantillons d'une note au plus) ; true : morceau fini
  bool enCours() const { return sortie_ != nullptr; }
  uint32_t pretes() const { return finition_; }  // échantillons du début déjà jouables

  // Vérification des partitions (tests) : chaque mesure de chant fait la bonne durée, et il y
  // a autant de mesures que d'accords
  static bool partitionJuste(Morceau morceau);

 private:
  enum Timbre : uint8_t { PUCE, FLUTE, CORDE, CLOCHE, NAPPE, BASSE, NB_TIMBRES, GROSSE = NB_TIMBRES, CLAIRE, CHARLEY };
  struct Enveloppe { float attaque, baisse, tenue, relache, vibrato; };  // s, s, 0..1, s, demi-tons
  struct Note {
    Timbre timbre;
    uint8_t midi;
    uint32_t debut, duree;  // échantillons (duree : tenue, sans le relâchement)
    float volume;
    bool echo;
  };
  static constexpr int MAX_NOTES = 112;  // par mesure
  static constexpr int TABLE = 512, BLOC = 32;
  static const Enveloppe ENVELOPPES[NB_TIMBRES];

  void preparerTables();
  void ecrireMesure();  // remplit notes_ avec la mesure suivante
  void ajouter(Timbre timbre, int midi, float croche, float duree, float volume, bool echo);
  uint32_t longueur(const Note& n) const;
  float enveloppe(const Note& n, uint32_t i);
  void jouerBloc(const Note& n, int nombre);
  void melanger(const int32_t* bloc, int nombre, uint32_t position, int32_t gain);

  Morceau morceau_ = Morceau::RETRO;
  int16_t* sortie_ = nullptr;
  uint32_t trames_ = 0, croche_ = 0, retard_ = 0;
  int16_t tables_[NB_TIMBRES][TABLE];
  bool tablesPretes_ = false;
  // Lecture de la partition
  int partie_ = 0, mesure_ = 0, mesurePartie_ = 0;
  const char* accords_ = nullptr;
  const char* chant_ = nullptr;
  // Notes de la mesure, et où en est celle en cours
  Note notes_[MAX_NOTES];
  int nb_ = 0, note_ = 0;
  uint32_t fait_ = 0, phase_ = 0, hasard_ = 1;
  float env_ = 0, tenu_ = 0, filtre_ = 0;
  uint32_t efface_ = 0, finition_ = 0;
};

// Déroulement pendant une manche : le morceau du début en boucle, puis COURSE jusqu'à la fin, dès
// la mesure suivante quand la fin de partie approche
class Deroulement {
 public:
  void commencer(Morceau debut);
  void reprendre() { temps_ = 0; }  // le morceau en cours repart à son début (après une pause)
  // true : il faut passer à COURSE maintenant. coursePrete : déjà calculé (sinon on attend)
  bool actualiser(float dt, bool finProche, bool coursePrete);
  Morceau morceau() const { return morceau_; }

 private:
  Morceau morceau_ = Morceau::RETRO;
  float temps_ = 0;
  bool finProche_ = false;
};

}  // namespace courtcircuit
