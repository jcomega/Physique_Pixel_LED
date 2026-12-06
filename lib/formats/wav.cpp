#include "wav.h"

#include <cstring>

namespace formats {

namespace {
uint16_t lire16(const uint8_t* p) { return p[0] | (p[1] << 8); }
uint32_t lire32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
}  // namespace

bool analyserWav(FonctionLecture lire, void* contexte, InfoWav& info) {
  info = InfoWav{};
  uint8_t tampon[16];
  if (!lire || lire(0, tampon, 12, contexte) != 12) return false;
  if (memcmp(tampon, "RIFF", 4) != 0 || memcmp(tampon + 8, "WAVE", 4) != 0) return false;

  bool formatLu = false;
  uint64_t pos = 12;  // 64 bits : une taille de bloc aberrante ne peut pas faire reboucler
  while (pos + 8 <= UINT32_MAX && lire((uint32_t)pos, tampon, 8, contexte) == 8) {
    const uint32_t tailleBloc = lire32(tampon + 4);
    if (memcmp(tampon, "fmt ", 4) == 0) {
      if (tailleBloc < 16 || lire((uint32_t)pos + 8, tampon, 16, contexte) != 16) return false;
      const uint16_t format = lire16(tampon);  // 1 = PCM, 0xFFFE = extensible (PCM dedans)
      if (format != 1 && format != 0xFFFE) return false;
      info.canaux = lire16(tampon + 2);
      info.frequence = lire32(tampon + 4);
      info.bits = lire16(tampon + 14);
      formatLu = true;
    } else if (memcmp(tampon, "data", 4) == 0) {
      if (!formatLu) return false;  // « fmt » doit précéder « data »
      info.debutDonnees = (uint32_t)pos + 8;
      info.tailleDonnees = tailleBloc;
      const bool valide = info.bits == 16 && (info.canaux == 1 || info.canaux == 2) &&
                          info.frequence >= 8000 && info.frequence <= 48000;
      return valide;
    }
    pos += 8ull + tailleBloc + (tailleBloc & 1);  // blocs alignés sur 2 octets
  }
  return false;  // pas de bloc « data »
}

namespace {
struct Memoire {
  const uint8_t* debut;
  size_t taille;
};
size_t lireMemoire(uint32_t position, uint8_t* destination, size_t taille, void* contexte) {
  const Memoire* m = static_cast<const Memoire*>(contexte);
  if (position >= m->taille) return 0;
  const size_t n = taille < m->taille - position ? taille : m->taille - position;
  memcpy(destination, m->debut + position, n);
  return n;
}
}  // namespace

bool analyserWav(const uint8_t* debut, size_t taille, InfoWav& info) {
  if (!debut) {
    info = InfoWav{};
    return false;
  }
  Memoire m{debut, taille};
  return analyserWav(lireMemoire, &m, info);
}

void Reechantillonneur::configurer(uint32_t freqEntree, uint16_t canauxEntree, uint32_t freqSortie) {
  canaux_ = canauxEntree == 2 ? 2 : 1;
  pas_ = freqSortie ? (uint32_t)(((uint64_t)freqEntree << 16) / freqSortie) : (1u << 16);
  if (pas_ == 0) pas_ = 1;
  position_ = 1u << 16;  // la première sortie est exactement la première trame d'entrée
  precedent_[0] = precedent_[1] = 0;
}

size_t Reechantillonneur::tramesSortieMax(size_t tramesEntree) const {
  return (size_t)(((uint64_t)(tramesEntree + 1) << 16) / pas_) + 2;
}

size_t Reechantillonneur::convertir(const int16_t* entree, size_t tramesEntree, int16_t* sortie, size_t sortieMax) {
  if (tramesEntree == 0) return 0;
  // Trame j du tableau virtuel : j = 0 -> précédent, j >= 1 -> entree[j - 1]
  auto echantillon = [&](size_t j, int canal) -> int32_t {
    if (j == 0) return precedent_[canal];
    return entree[(j - 1) * canaux_ + (canaux_ == 2 ? canal : 0)];
  };

  size_t produites = 0;
  while (true) {
    const size_t i = position_ >> 16;
    if (i + 1 > tramesEntree) break;  // il faut les trames i et i + 1
    const int32_t fraction = position_ & 0xFFFF;
    if (produites < sortieMax) {
      for (int c = 0; c < 2; c++) {
        const int32_t a = echantillon(i, c), b = echantillon(i + 1, c);
        sortie[produites * 2 + c] = (int16_t)(a + (((b - a) * fraction) >> 16));
      }
      produites++;
    }
    position_ += pas_;
  }
  // La dernière trame du bloc devient le « précédent » du bloc suivant
  precedent_[0] = entree[(tramesEntree - 1) * canaux_];
  precedent_[1] = entree[(tramesEntree - 1) * canaux_ + (canaux_ == 2 ? 1 : 0)];
  position_ -= (uint32_t)tramesEntree << 16;
  return produites;
}

}  // namespace formats
