#pragma once
// Calculs purs, sans dépendance Arduino : testables sur le Mac (env native)
// comme sur la carte. Tout ce qui est « logique » du jeu peut venir ici.
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace calculs {

// Convertit un octet BCD (format des registres RTC) en décimal : 0x59 -> 59
inline uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

// Inverse : 59 -> 0x59 (utile pour régler l'heure de la RTC)
inline uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

// ---------- Date et heure ----------

struct DateHeure {
  uint16_t annee;       // 2000..2099 (limite de la RTC)
  uint8_t mois;         // 1..12
  uint8_t jour;         // 1..31
  uint8_t heure;        // 0..23
  uint8_t minute;       // 0..59
  uint8_t seconde;      // 0..59
};

inline bool estBissextile(uint16_t a) { return (a % 4 == 0 && a % 100 != 0) || a % 400 == 0; }

inline uint8_t joursDansMois(uint16_t a, uint8_t m) {
  static const uint8_t jours[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m < 1 || m > 12) return 0;
  return (m == 2 && estBissextile(a)) ? 29 : jours[m - 1];
}

inline bool dateValide(const DateHeure &d) {
  return d.annee >= 2000 && d.annee <= 2099 && d.mois >= 1 && d.mois <= 12 &&
         d.jour >= 1 && d.jour <= joursDansMois(d.annee, d.mois) &&
         d.heure <= 23 && d.minute <= 59 && d.seconde <= 59;
}

// Jour de la semaine (méthode de Sakamoto) : 0 = dimanche … 6 = samedi
inline uint8_t jourSemaine(uint16_t a, uint8_t m, uint8_t j) {
  static const uint8_t t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) a -= 1;
  return (a + a / 4 - a / 100 + a / 400 + t[m - 1] + j) % 7;
}

// Lit exactement "AAAA-MM-JJ HH:MM:SS" ; renvoie false si le format ou la date est faux
inline bool analyserDateHeure(const char *txt, DateHeure &d) {
  // Positions des chiffres et des séparateurs attendus
  static const char gabarit[] = "0000-00-00 00:00:00";
  for (int i = 0; gabarit[i]; i++) {
    const char c = txt[i];
    if (gabarit[i] == '0' ? (c < '0' || c > '9') : c != gabarit[i]) return false;
  }
  auto nb = [&](int pos, int n) {
    int v = 0;
    for (int i = 0; i < n; i++) v = v * 10 + (txt[pos + i] - '0');
    return v;
  };
  d.annee = nb(0, 4);
  d.mois = nb(5, 2);
  d.jour = nb(8, 2);
  d.heure = nb(11, 2);
  d.minute = nb(14, 2);
  d.seconde = nb(17, 2);
  return dateValide(d);
}

constexpr float RAD_VERS_DEG = 57.29578f;

// Inclinaison en degrés à partir de l'accélération (en g), carte posée à plat = 0
inline float roulis(float ax, float ay, float az) {
  (void)ax;
  return atan2f(ay, az) * RAD_VERS_DEG;
}

inline float tangage(float ax, float ay, float az) {
  return atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_VERS_DEG;
}

// Inclinaison par rapport à une position de référence (« à plat » = position au démarrage).
// Si le capteur est monté à l'envers (pesanteur vers -Z au repos), les mesures sont
// retournées (rotation de 180° autour de X) : sinon le roulis tournerait autour de ±180°.
struct ReferenceInclinaison {
  float roulis0 = 0;
  float tangage0 = 0;
  bool retourne = false;  // capteur monté à l'envers
};

inline ReferenceInclinaison referenceInclinaison(float ax, float ay, float az) {
  ReferenceInclinaison r;
  r.retourne = az < 0;
  if (r.retourne) {
    ay = -ay;
    az = -az;
  }
  r.roulis0 = roulis(ax, ay, az);
  r.tangage0 = tangage(ax, ay, az);
  return r;
}

inline void inclinaisonRelative(const ReferenceInclinaison &r, float ax, float ay, float az, float &roulisRel,
                                float &tangageRel) {
  if (r.retourne) {
    ay = -ay;
    az = -az;
  }
  roulisRel = roulis(ax, ay, az) - r.roulis0;
  tangageRel = tangage(ax, ay, az) - r.tangage0;
}

// Moyenne de mesures prises carte immobile, pour la position de référence. Une mesure dont
// le total s'écarte trop de 1 g est rejetée et la moyenne recommence ; si un axe varie de
// plus de 2 x ecartMax (en g) depuis le début, la moyenne recommence à partir de cette mesure.
// ajouter() renvoie true quand `nombre` mesures stables sont réunies (lire alors x(), y(), z()).
struct MoyenneStable {
  int nombre = 25;          // 0,5 s à 50 mesures par seconde
  float ecartMax = 0.02f;   // g (bruit au repos mesuré : ~0,002 g)
  float totalMin = 0.9f, totalMax = 1.1f;

  int n = 0;
  float somme[3] = {0, 0, 0};
  float mini[3] = {0, 0, 0};
  float maxi[3] = {0, 0, 0};

  void recommencer() { n = 0; }

  bool ajouter(float ax, float ay, float az) {
    const float v[3] = {ax, ay, az};
    const float total = std::sqrt(ax * ax + ay * ay + az * az);
    if (total < totalMin || total > totalMax) {
      n = 0;
      return false;
    }
    bool stable = n > 0;
    for (int i = 0; i < 3 && stable; i++) {
      const float lo = v[i] < mini[i] ? v[i] : mini[i];
      const float hi = v[i] > maxi[i] ? v[i] : maxi[i];
      if (hi - lo > 2 * ecartMax) stable = false;
    }
    if (!stable) n = 0;  // première mesure, ou la carte a bougé : on repart d'ici
    for (int i = 0; i < 3; i++) {
      if (n == 0) {
        somme[i] = mini[i] = maxi[i] = v[i];
      } else {
        somme[i] += v[i];
        if (v[i] < mini[i]) mini[i] = v[i];
        if (v[i] > maxi[i]) maxi[i] = v[i];
      }
    }
    n++;
    return n >= nombre;
  }

  float x() const { return n ? somme[0] / n : 0; }
  float y() const { return n ? somme[1] / n : 0; }
  float z() const { return n ? somme[2] / n : 0; }
};

// ---------- Balles qui rebondissent ----------

struct Balle {
  float x, y;    // centre, en pixels
  float vx, vy;  // vitesse, en pixels par image
  float r;       // rayon
};

// Avance d'une image et fait rebondir la balle sur les bords du rectangle
// [xmin, xmax] x [ymin, ymax] (coordonnées de pixels incluses) : elle n'en sort jamais.
inline void avancerBalle(Balle &b, float xmin, float ymin, float xmax, float ymax) {
  b.x += b.vx;
  b.y += b.vy;
  if (b.x - b.r < xmin) { b.x = xmin + b.r; b.vx = std::fabs(b.vx); }
  if (b.x + b.r > xmax) { b.x = xmax - b.r; b.vx = -std::fabs(b.vx); }
  if (b.y - b.r < ymin) { b.y = ymin + b.r; b.vy = std::fabs(b.vy); }
  if (b.y + b.r > ymax) { b.y = ymax - b.r; b.vy = -std::fabs(b.vy); }
}

// ---------- Audio ----------

// Valeur efficace (RMS) d'un canal dans un tampon entrelacé (ex. stéréo : G D G D…)
inline float rmsCanal(const int16_t *ech, size_t nbTrames, size_t nbCanaux, size_t canal) {
  if (nbTrames == 0) return 0.0f;
  double somme = 0;
  for (size_t i = 0; i < nbTrames; i++) {
    const double v = ech[i * nbCanaux + canal];
    somme += v * v;
  }
  return (float)std::sqrt(somme / nbTrames);
}

// Micros 48 kHz stéréo -> voix 16 kHz mono : moyenne des 2 micros sur 3 trames. Retourne le nombre
// d'échantillons écrits (nbTrames / 3 ; les trames en trop sont ignorées)
inline size_t voixDepuisMicros(const int16_t *ech, size_t nbTrames, int16_t *voix) {
  const size_t n = nbTrames / 3;
  for (size_t i = 0; i < n; i++) {
    int32_t somme = 0;
    for (size_t k = 0; k < 6; k++) somme += ech[i * 6 + k];
    voix[i] = (int16_t)(somme / 6);
  }
  return n;
}

// Fin d'une question parlée : on donne le niveau (dBFS) de chaque bloc de 100 ms. La voix commence
// après 2 blocs au-dessus du seuil (bruit de fond + 8 dB), la question est finie après 1,5 s sous
// le seuil, ou à 10 s ; personne n'a parlé après 5 s : RIEN.
struct DetecteurParole {
  static constexpr int BLOCS_VOIX = 2, BLOCS_SILENCE = 15, BLOCS_ATTENTE = 50, BLOCS_MAX = 100;
  static constexpr float MARGE_DB = 8, FOND_MIN = -70, FOND_MAX = -55;
  enum class Etat : uint8_t { Continue, Fini, Rien };

  float fond = FOND_MAX;  // le plus bas niveau entendu, borné (on peut parler dès le début)
  int blocs = 0, forts = 0, faibles = 0;
  bool parole = false;

  float seuil() const { return fond + MARGE_DB; }

  Etat ajouter(float db) {
    blocs++;
    if (db < fond) fond = db < FOND_MIN ? FOND_MIN : db;
    if (db > seuil()) {
      faibles = 0;
      if (++forts >= BLOCS_VOIX) parole = true;
    } else {
      forts = 0;
      faibles++;
    }
    if (parole && (faibles >= BLOCS_SILENCE || blocs >= BLOCS_MAX)) return Etat::Fini;
    if (!parole && blocs >= BLOCS_ATTENTE) return Etat::Rien;
    return Etat::Continue;
  }
};

// Niveau en dBFS : 0 = pleine échelle 16 bits, -96 = silence numérique
constexpr float DBFS_MIN = -96.0f;
inline float enDbfs(float rms) {
  if (rms < 1.0f) return DBFS_MIN;
  const float db = 20.0f * log10f(rms / 32768.0f);
  return db < DBFS_MIN ? DBFS_MIN : db;
}

// Bouche de l'assistant (jeu ASSISTANT) : volume de la voix sur 40 ms autour de l'échantillon
// joué (Audio::positionFlux), coupé aux bords du son ; DBFS_MIN si pos n'est pas encore arrivé
inline float volumeAutour(const int16_t *ech, uint32_t nb, uint32_t pos, uint32_t frequence) {
  if (pos >= nb) return DBFS_MIN;
  const uint32_t demi = frequence / 50;  // 20 ms de chaque côté
  const uint32_t debut = pos > demi ? pos - demi : 0;
  const uint32_t fin = pos + demi < nb ? pos + demi : nb;
  return enDbfs(rmsCanal(ech + debut, fin - debut, 1, 0));
}

// Ouverture de la bouche, 0 (fermée) à 3, une fois par image : s'ouvre d'un coup, se referme
// d'un cran par image (pas de tremblement). Seuils réglés sur la voix Marie (prototype validé)
struct Bouche {
  static constexpr float SEUIL_1 = -35, SEUIL_2 = -26, SEUIL_3 = -19;  // dBFS
  uint8_t ouverture = 0;

  uint8_t avancer(float db) {
    const uint8_t voulue = (db >= SEUIL_1) + (db >= SEUIL_2) + (db >= SEUIL_3);
    if (voulue > ouverture) ouverture = voulue;
    else if (ouverture > voulue) ouverture--;
    return ouverture;
  }
  void fermer() { ouverture = 0; }
};

// ---------- Secousse (accéléromètre) ----------
// Détecte un choc ou une secousse : l'accélération totale (en g) s'écarte de 1 g (pesanteur
// au repos) de plus de `seuil`. Après une détection, plus rien pendant `pauseMs` (un seul
// événement par secousse). Mesures fournies à intervalle régulier (ex. 50 par seconde).
struct DetecteurSecousse {
  float seuil = 0.6f;       // écart à 1 g, en g
  uint32_t pauseMs = 500;   // délai minimal entre deux secousses
  uint32_t derniere = 0;    // instant de la dernière secousse (ms)
  bool dejaVue = false;
};

inline bool detecterSecousse(DetecteurSecousse &d, float ax, float ay, float az, uint32_t maintenantMs) {
  const float total = std::sqrt(ax * ax + ay * ay + az * az);
  if (std::fabs(total - 1.0f) <= d.seuil) return false;
  if (d.dejaVue && maintenantMs - d.derniere < d.pauseMs) return false;
  d.derniere = maintenantMs;
  d.dejaVue = true;
  return true;
}

}  // namespace calculs
