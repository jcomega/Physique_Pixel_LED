// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "musique.h"

#include <cmath>
#include <cstring>

namespace courtcircuit {

namespace {
constexpr float F = FREQUENCE_MUSIQUE;
constexpr int CROCHES = 8;  // par mesure
constexpr int32_t CRETE = 30000;  // des morceaux finis
constexpr float PI2 = 6.2831853f;

// ---------- Partitions ----------
// Accords séparés par un espace ; chant : mesures séparées par |, notes « nom octave - croches »,
// r = silence. relief : 0 introduction, 1 couplet, 2 partie contrastée, 3 reprise à deux voix
struct Section {
  const char* accords;
  const char* chant;
  int relief;
};
struct Partition {
  float tempo;   // noires par minute
  float niveau;  // règle la force du mélange : les trois morceaux s'entendent pareil
  const Section* sections;
  int nb;
};

const Section RETRO[] = {
    {"C Am F G", "r-8|r-8|r-8|r-4 D5-2 G5-2", 0},
    {"C Em F G Am Em F G",
     "E5-2 G5-2 C6-3 B5-1|B5-2 G5-2 E5-4|F5-2 A5-2 C6-3 A5-1|G5-4 D5-2 G5-2|"
     "A5-3 B5-1 C6-2 A5-2|G5-3 E5-1 B4-2 E5-2|F5-2 E5-2 F5-2 A5-2|G5-6 r-2", 1},
    {"C Em F G Am F G C",
     "E5-2 G5-2 C6-3 D6-1|B5-2 G5-2 E5-2 G5-2|A5-3 G5-1 F5-2 A5-2|B5-3 A5-1 G5-2 D5-2|"
     "C6-3 B5-1 A5-2 E5-2|F5-2 A5-2 C6-2 A5-2|B5-2 D6-2 B5-2 G5-2|C6-6 r-2", 3},
    {"F G Em Am Dm G C G",
     "A5-3 C6-3 A5-2|B5-3 D6-3 B5-2|G5-4 E5-2 G5-2|A5-6 E5-2|"
     "F5-3 A5-3 F5-2|G5-3 B5-3 G5-2|E5-2 G5-2 C6-2 G5-2|D6-4 B5-2 G5-2", 2},
    {"C Em F G Am F G C",
     "E6-3 D6-1 C6-2 G5-2|B5-3 G5-1 E5-2 G5-2|A5-2 C6-2 F6-2 C6-2|D6-4 B5-2 G5-2|"
     "E6-3 C6-1 A5-2 C6-2|A5-2 C6-2 F5-2 A5-2|B5-2 G5-2 D6-2 B5-2|C6-6 r-2", 3}};
const Section NEON[] = {
    {"Am Am F G", "r-8|r-8|r-8|r-8", 0},
    {"Am F C G Am F C G",
     "A4-3 C5-1 E5-4|F5-3 E5-1 C5-4|E5-3 D5-1 C5-2 G4-2|B4-6 D5-2|"
     "A4-3 C5-1 E5-2 A5-2|A5-3 G5-1 F5-2 C5-2|G5-4 E5-4|D5-6 r-2", 1},
    {"F G Am C F G E E",
     "C6-4 A5-4|B5-3 A5-1 G5-4|A5-3 B5-1 C6-2 E6-2|G5-6 E5-2|"
     "A5-3 G5-1 F5-2 A5-2|B5-4 D6-4|B5-4 G#5-4|E5-6 r-2", 2},
    {"Am F C G Am F G Am",
     "E5-3 A5-1 C6-4|A5-3 C6-1 F5-4|G5-3 E5-1 C5-2 E5-2|D5-4 G5-4|"
     "A5-3 B5-1 C6-2 E6-2|C6-3 A5-1 F5-2 A5-2|B5-3 A5-1 G5-2 B5-2|A5-6 r-2", 3}};
const Section COURSE[] = {
    {"Dm Dm Bb A", "r-8|r-8|r-8|r-8", 0},
    {"Dm Bb C A Dm Bb Gm A",
     "D5-1 r-1 D5-1 F5-1 A5-2 F5-2|D5-1 r-1 D5-1 F5-1 Bb5-2 F5-2|C5-1 r-1 E5-1 G5-1 C6-2 G5-2|"
     "C#5-2 E5-2 A5-4|D6-3 C6-1 A5-2 F5-2|D6-3 C6-1 Bb5-2 F5-2|Bb5-2 A5-2 G5-2 D5-2|A5-6 r-2", 1},
    {"Bb C Dm Dm Gm C F A",
     "F5-3 Bb5-3 D6-2|E5-3 G5-3 C6-2|F6-4 E6-2 D6-2|A5-6 F5-2|"
     "G5-3 Bb5-3 D6-2|C6-3 Bb5-1 G5-2 E5-2|F5-2 A5-2 C6-2 F6-2|E6-4 C#6-2 A5-2", 2},
    {"Dm Bb C A Dm Bb Gm A",
     "A5-1 r-1 A5-1 D6-1 F6-2 D6-2|Bb5-1 r-1 Bb5-1 D6-1 F6-2 D6-2|G5-1 r-1 G5-1 C6-1 E6-2 C6-2|"
     "C#6-2 A5-2 E6-4|F6-3 E6-1 D6-2 A5-2|D6-3 C6-1 Bb5-2 F5-2|G5-2 Bb5-2 D6-2 G5-2|A5-4 C#6-4", 3},
    {"Gm A Dm Dm Gm A Dm Dm",
     "Bb5-4 D6-4|C#6-4 E6-4|D6-3 A5-1 F5-2 A5-2|D5-6 r-2|G5-2 Bb5-2 D6-4|E6-2 C#6-2 A5-4|D6-8|r-8", 2}};

#define PARTITION(tempo, niveau, s) {tempo, niveau, s, (int)(sizeof(s) / sizeof(s[0]))}
const Partition PARTITIONS[(int)Morceau::NB] = {PARTITION(132, 1.08f, RETRO), PARTITION(104, 0.90f, NEON),
                                                PARTITION(152, 1.03f, COURSE)};
#undef PARTITION
const Partition& partition(Morceau m) { return PARTITIONS[(int)m]; }
uint32_t tramesCroche(Morceau m) { return (uint32_t)(F * 30 / partition(m).tempo); }

// Nom de note (C à B, # ou b) -> 0 à 11 ; avance le curseur
int lireNom(const char*& c) {
  static const int8_t DEGRES[7] = {9, 11, 0, 2, 4, 5, 7};  // A à G
  int n = DEGRES[*c++ - 'A'];
  if (*c == '#') n++, c++;
  else if (*c == 'b') n--, c++;
  return (n + 12) % 12;
}

// Une note du chant : midi (0 = silence) et croches ; s'arrête sur | ou la fin
bool lireNote(const char*& c, int& midi, int& duree) {
  while (*c == ' ') c++;
  if (!*c || *c == '|') return false;
  midi = 0;
  if (*c == 'r') {
    c++;
  } else {
    midi = lireNom(c);
    midi += 12 * (*c++ - '0' + 1);
  }
  c++;  // tiret
  duree = *c++ - '0';
  return true;
}

struct Accord {
  int fondamentale, tierce;  // quinte toujours juste
  int degre(int k) const { return k == 0 ? 0 : k == 1 ? tierce : 7; }
  bool contient(int midi) const {
    const int d = (midi - fondamentale + 120) % 12;
    return d == 0 || d == tierce || d == 7;
  }
};
Accord lireAccord(const char*& c) {
  while (*c == ' ') c++;
  Accord a{lireNom(c), 4};
  if (*c == 'm') a.tierce = 3, c++;
  return a;
}
}  // namespace

uint32_t tramesMesure(Morceau m) { return tramesCroche(m) * CROCHES; }

uint32_t tramesMorceau(Morceau m) {
  uint32_t mesures = 0;
  for (int k = 0; k < partition(m).nb; k++) {
    mesures++;
    for (const char* c = partition(m).sections[k].accords; *c; c++) mesures += *c == ' ';
  }
  return mesures * tramesMesure(m);
}

bool PreparationMusique::partitionJuste(Morceau m) {
  for (int k = 0; k < partition(m).nb; k++) {
    const Section& s = partition(m).sections[k];
    const char* a = s.accords;
    const char* c = s.chant;
    while (*a) {
      lireAccord(a);
      int somme = 0, midi, duree;
      while (lireNote(c, midi, duree)) somme += duree;
      if (somme != CROCHES || (*c == '|') != (*a == ' ')) return false;
      if (*c) c++;
    }
  }
  return true;
}

// ---------- Timbres ----------
const PreparationMusique::Enveloppe PreparationMusique::ENVELOPPES[NB_TIMBRES] = {
    {0.008f, 0.18f, 0.6f, 0.06f, 0.14f},  // PUCE
    {0.03f, 0.25f, 0.75f, 0.09f, 0.18f},  // FLUTE
    {0.003f, 0.28f, 0, 0.05f, 0},         // CORDE
    {0.002f, 0.8f, 0, 0.3f, 0},           // CLOCHE
    {0.18f, 0.5f, 0.8f, 0.3f, 0.05f},     // NAPPE
    {0.006f, 0.35f, 0.55f, 0.04f, 0}};    // BASSE : des harmoniques, le petit haut-parleur n'a pas de graves

void PreparationMusique::preparerTables() {
  static const float HARMONIQUES[NB_TIMBRES][7] = {
      {1, 0.55f, 0.28f, 0, 0.14f, 0.12f, 0.08f}, {1, 0.12f, 0.22f, 0.04f, 0.06f, 0, 0},
      {1, 0.5f, 0.33f, 0.2f, 0.14f, 0.08f, 0},   {1, 0.05f, 0, 0.4f, 0, 0, 0.12f},
      {1, 0.4f, 0.3f, 0.15f, 0.1f, 0.06f, 0},    {1, 0.75f, 0.45f, 0.28f, 0.14f, 0.07f, 0}};
  for (int t = 0; t < NB_TIMBRES; t++) {
    float v[TABLE], crete = 0;
    for (int i = 0; i < TABLE; i++) {
      v[i] = 0;
      for (int h = 0; h < 7; h++)
        if (HARMONIQUES[t][h] > 0) v[i] += HARMONIQUES[t][h] * sinf(PI2 * (h + 1) * i / TABLE);
      crete = fmaxf(crete, fabsf(v[i]));
    }
    for (int i = 0; i < TABLE; i++) tables_[t][i] = (int16_t)(v[i] / crete * 32767);
  }
  tablesPretes_ = true;
}

void PreparationMusique::commencer(Morceau morceau, int16_t* sortie) {
  if (!tablesPretes_) preparerTables();
  morceau_ = morceau;
  sortie_ = sortie;
  trames_ = tramesMorceau(morceau);
  croche_ = tramesCroche(morceau);
  retard_ = croche_ * 3 / 2;  // écho sur la croche pointée
  partie_ = mesure_ = mesurePartie_ = 0;
  accords_ = partition(morceau).sections[0].accords;
  chant_ = partition(morceau).sections[0].chant;
  nb_ = note_ = 0;
  fait_ = efface_ = finition_ = 0;
  hasard_ = 0x1234567u;
}

void PreparationMusique::ajouter(Timbre timbre, int midi, float croche, float duree, float volume, bool echo) {
  if (nb_ >= MAX_NOTES) return;
  notes_[nb_++] = {timbre, (uint8_t)midi, (uint32_t)((mesure_ * CROCHES + croche) * croche_),
                   (uint32_t)(duree * croche_), volume, echo};
}

// ---------- Arrangement d'une mesure ----------
void PreparationMusique::ecrireMesure() {
  const Section& s = partition(morceau_).sections[partie_];
  const int relief = s.relief;
  const Accord a = lireAccord(accords_);
  const bool paire = mesurePartie_ % 2, derniere = !*accords_;
  nb_ = note_ = 0;

  // Chant ; à la reprise, une seconde voix dessous, sur une note de l'accord
  const Timbre chant = morceau_ == Morceau::NEON ? FLUTE : PUCE;
  const Timbre seconde = morceau_ == Morceau::NEON ? FLUTE : CLOCHE;
  int k = 0, midi, duree;
  while (lireNote(chant_, midi, duree)) {
    if (midi) {
      ajouter(chant, midi, k, duree * 0.93f, k % 4 == 0 ? 0.30f : 0.264f, true);
      if (relief == 3 && duree >= 2) {
        int h = midi - 3;
        while (!a.contient(h)) h--;
        ajouter(seconde, h, k, duree * 0.9f, 0.12f, true);
      }
    }
    k += duree;
  }
  if (*chant_) chant_++;

  const int basse = a.fondamentale + (a.fondamentale < 4 ? 48 : 36);
  const int milieu = a.fondamentale + (a.fondamentale > 6 ? 48 : 60);
  auto accord = [&](Timbre t, float croche, float tenue, float volume, bool echo) {
    for (int g = 0; g < 3; g++) ajouter(t, milieu + a.degre(g), croche + g * 0.02f, tenue, volume, echo);
  };
  auto arpege = [&](int nombre, float volume, const uint8_t* ordre) {
    for (int i = 0; i < nombre; i++)
      ajouter(CORDE, milieu + a.degre(ordre[i % 8] % 3) + 12 * (ordre[i % 8] / 3), (float)i * CROCHES / nombre, 0.9f,
              volume, true);
  };
  auto frappe = [&](Timbre t, float croche, float volume) { ajouter(t, 0, croche, 0, volume, false); };
  static const uint8_t SAUTE[8] = {0, 2, 1, 2, 3, 2, 1, 2}, MONTE[8] = {0, 1, 2, 3, 4, 3, 2, 1};

  switch (morceau_) {
    case Morceau::RETRO:
      for (int i = 0; i < 8; i++)
        if (relief > 0 || i % 4 == 0) ajouter(BASSE, basse + (i % 2 ? 12 : i >= 4 ? 7 : 0), i, 0.75f, 0.30f, false);
      if (relief != 2) arpege(8, 0.10f, SAUTE);
      else for (int i = 1; i < 8; i += 2) accord(CORDE, i, 1, 0.09f, false);
      if (relief > 0) {
        frappe(GROSSE, 0, 0.42f), frappe(GROSSE, 4, 0.42f);
        if (relief > 1 && paire) frappe(GROSSE, 5, 0.3f);
        frappe(CLAIRE, 2, 0.28f), frappe(CLAIRE, 6, 0.28f);
      }
      for (int i = 1; i < 8; i += 2) frappe(CHARLEY, i, 0.16f);
      break;
    case Morceau::NEON:
      accord(NAPPE, 0, 8, 0.065f, true);
      arpege(16, relief == 0 ? 0.11f : 0.075f, MONTE);
      if (relief == 0) break;
      for (int i = 0; i < 8; i++) ajouter(BASSE, basse + (i == 7 ? 12 : 0), i, 0.8f, 0.27f, false);
      frappe(GROSSE, 0, 0.45f), frappe(GROSSE, 4, 0.45f);
      frappe(CLAIRE, 2, 0.32f), frappe(CLAIRE, 6, 0.32f);
      if (relief > 1)
        for (int i = 0; i < 8; i++) frappe(CHARLEY, i, i % 2 ? 0.15f : 0.08f);
      break;
    default:  // COURSE
      for (int i = 0; i < 8; i++)
        ajouter(BASSE, basse + (i == 3 || i == 6 ? 12 : i == 7 ? 7 : 0), i, 0.6f, 0.30f, false);
      arpege(16, 0.065f, SAUTE);
      if (relief >= 2) accord(NAPPE, 0, 8, 0.05f, true);
      frappe(GROSSE, 0, 0.45f), frappe(GROSSE, 4, 0.45f);
      if (relief == 0) break;
      frappe(GROSSE, 3, 0.32f);
      frappe(CLAIRE, 2, 0.32f), frappe(CLAIRE, 6, 0.32f);
      for (int i = 0; i < 16; i++) frappe(CHARLEY, i * 0.5f, i % 2 ? 0.07f : 0.13f);
      if (derniere)  // roulement avant la partie suivante
        for (int i = 0; i < 4; i++) frappe(CLAIRE, 6 + i * 0.5f, 0.16f + 0.05f * i);
      break;
  }
  mesure_++;
  mesurePartie_++;
  if (derniere && ++partie_ < partition(morceau_).nb) {
    mesurePartie_ = 0;
    accords_ = partition(morceau_).sections[partie_].accords;
    chant_ = partition(morceau_).sections[partie_].chant;
  }
}

// ---------- Synthèse ----------
uint32_t PreparationMusique::longueur(const Note& n) const {
  if (n.timbre == CHARLEY) return (uint32_t)(F * 0.08f);
  if (n.timbre >= NB_TIMBRES) return (uint32_t)(F * 0.16f);
  return n.duree + (uint32_t)(ENVELOPPES[n.timbre].relache * F);
}

// Volume de la note à l'échantillon i (0 à 1)
float PreparationMusique::enveloppe(const Note& n, uint32_t i) {
  const float x = i / F;
  if (n.timbre == GROSSE) return expf(-x * 18);
  if (n.timbre == CLAIRE) return expf(-x * 24);
  if (n.timbre == CHARLEY) return expf(-x * 70);
  const Enveloppe& e = ENVELOPPES[n.timbre];
  if (i < n.duree) {
    tenu_ = x < e.attaque ? x / e.attaque : e.tenue + (1 - e.tenue) * expf(-(x - e.attaque) * 3 / e.baisse);
    return tenu_;
  }
  const float reste = 1 - (i - n.duree) / (e.relache * F);
  return reste > 0 ? tenu_ * reste : 0;
}

// Le bloc suivant (BLOC échantillons au plus) : enveloppe et hauteur fixées par bloc, volume interpolé
void PreparationMusique::jouerBloc(const Note& n, int nombre) {
  const float x = fait_ / F;
  if (fait_ == 0) {
    phase_ = 0;
    filtre_ = 0;
    env_ = enveloppe(n, 0);
  }
  const float suivante = enveloppe(n, fait_ + nombre);
  int32_t env = (int32_t)(env_ * 32767 * 256);
  const int32_t pente = ((int32_t)(suivante * 32767 * 256) - env) / nombre;
  env_ = suivante;
  int32_t bloc[BLOC];
  if (n.timbre == CLAIRE || n.timbre == CHARLEY) {
    const float corps = 0.5f * expf(-x * 8);  // caisse claire : un peu de peau sous le bruit
    for (int i = 0; i < nombre; i++, env += pente) {
      hasard_ = hasard_ * 1664525u + 1013904223u;
      const float b = (int32_t)hasard_ * (1.0f / 2147483648.0f);
      float v;
      if (n.timbre == CLAIRE) {
        filtre_ += 0.55f * (b - filtre_);
        v = filtre_ + corps * sinf(PI2 * 190 * (fait_ + i) / F);
      } else {
        v = (b - filtre_) * 0.5f;
        filtre_ = b;
      }
      bloc[i] = (int32_t)(v * (env >> 8));
    }
  } else {
    const int16_t* table = tables_[n.timbre == GROSSE ? FLUTE : n.timbre];
    float hertz;
    if (n.timbre == GROSSE) {
      hertz = 55 + 130 * expf(-x * 28);
    } else {
      hertz = 440 * exp2f((n.midi - 69) / 12.0f);
      const float vibrato = ENVELOPPES[n.timbre].vibrato;
      if (vibrato > 0 && x > 0.2f) hertz *= 1 + vibrato * 0.0578f * fminf(1, (x - 0.2f) * 4) * sinf(PI2 * 5.2f * x);
    }
    const uint32_t pas = (uint32_t)(hertz * (4294967296.0f / F));
    for (int i = 0; i < nombre; i++, env += pente, phase_ += pas) bloc[i] = (table[phase_ >> 23] * (env >> 8)) >> 15;
  }
  // Mélange à mi-échelle : de la marge pour les crêtes, arrondies à la finition
  const int32_t gain = (int32_t)(n.volume * partition(morceau_).niveau * 16384);
  const uint32_t position = n.debut + fait_;
  melanger(bloc, nombre, position, gain);
  if (n.echo) {
    melanger(bloc, nombre, position + retard_, gain * 34 / 100);
    melanger(bloc, nombre, position + 2 * retard_, gain * 12 / 100);
  }
}

// Ce qui dépasse la fin du morceau continue sur son début : boucle sans couture. Ce début est déjà
// fini (et peut-être en train de jouer) : même force que la finition, à faible volume
void PreparationMusique::melanger(const int32_t* bloc, int nombre, uint32_t position, int32_t gain) {
  if (position >= trames_) {
    position -= trames_;
    gain = gain * (CRETE / 16) / 1024;
  }
  for (int i = 0; i < nombre; i++) {
    const int32_t v = sortie_[position] + ((bloc[i] * gain) >> 15);
    sortie_[position] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    if (++position == trames_) position = 0;
  }
}

bool PreparationMusique::avancer() {
  if (!sortie_) return true;
  constexpr uint32_t EFFACE = 4096, FINI = 256;
  const uint32_t mesure = croche_ * CROCHES;
  if (note_ < nb_) {
    const Note& n = notes_[note_];
    const uint32_t total = longueur(n);
    for (int b = 0; b < 8 && fait_ < total; b++) {
      const int nombre = total - fait_ < (uint32_t)BLOC ? (int)(total - fait_) : BLOC;
      jouerBloc(n, nombre);
      fait_ += nombre;
    }
    if (fait_ >= total) {
      note_++;
      fait_ = 0;
    }
    return false;
  }
  // Les mesures écrites ne changeront plus. Finition : crêtes arrondies (proche de tanh) au lieu
  // d'être coupées
  if (finition_ < mesure_ * mesure) {
    for (uint32_t k = 0; k < FINI && finition_ < mesure_ * mesure; k++, finition_++) {
      const float v = sortie_[finition_] * (1.0f / 16384), c = v * v;
      sortie_[finition_] = (int16_t)(CRETE * v * (27 + c) / (27 + 9 * c));
    }
    return false;
  }
  if (partie_ < partition(morceau_).nb) {
    // Effacer d'abord la mesure à écrire et la suivante (fins de notes et écho y débordent)
    const uint32_t voulu = (mesure_ + 2) * mesure < trames_ ? (mesure_ + 2) * mesure : trames_;
    if (efface_ < voulu) {
      const uint32_t n = voulu - efface_ < EFFACE ? voulu - efface_ : EFFACE;
      memset(sortie_ + efface_, 0, n * sizeof(int16_t));
      efface_ += n;
      return false;
    }
    ecrireMesure();
    return false;
  }
  sortie_ = nullptr;
  return true;
}

// ---------- Déroulement ----------
void Deroulement::commencer(Morceau debut) {
  morceau_ = debut;
  temps_ = 0;
  finProche_ = false;
}

bool Deroulement::actualiser(float dt, bool finProche, bool coursePrete) {
  const float mesure = tramesMesure(morceau_) / F;
  const int avant = (int)(temps_ / mesure);
  temps_ += dt;
  if (morceau_ == Morceau::COURSE) return false;
  finProche_ |= finProche;  // même si le danger s'éloigne avant la fin de la mesure
  if ((int)(temps_ / mesure) == avant) return false;  // seulement entre deux mesures
  if (!coursePrete || !finProche_) return false;
  morceau_ = Morceau::COURSE;
  temps_ = 0;
  return true;
}

}  // namespace courtcircuit
