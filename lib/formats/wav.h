#pragma once
// Fichiers WAV : analyse de l'en-tête et conversion vers le format des codecs
// (48 kHz, stéréo, 16 bits). C++ pur, sans Arduino : testé sur le Mac (pio test -e native).
#include <cstddef>
#include <cstdint>

namespace formats {

// ---------- En-tête ----------
struct InfoWav {
  uint32_t frequence = 0;      // Hz
  uint16_t canaux = 0;         // 1 = mono, 2 = stéréo
  uint16_t bits = 0;           // bits par échantillon (seul 16 est accepté)
  uint32_t debutDonnees = 0;   // position des échantillons dans le fichier (octets)
  uint32_t tailleDonnees = 0;  // taille des échantillons (octets)
  uint32_t trames() const { return canaux ? tailleDonnees / (2u * canaux) : 0; }
};

// Lit `taille` octets à partir de `position` dans le fichier ; retourne le nombre d'octets lus
using FonctionLecture = size_t (*)(uint32_t position, uint8_t* destination, size_t taille, void* contexte);

// Analyse l'en-tête d'un fichier WAV en parcourant ses blocs, lus à la demande (seulement
// leurs 8 octets d'en-tête et le contenu de « fmt ») : les blocs inconnus (LIST, FLLR de
// remplissage ajouté par les logiciels Apple…) peuvent être aussi gros que l'on veut.
// Accepte seulement le PCM 16 bits, mono ou stéréo, de 8 000 à 48 000 Hz. Retourne false sinon.
bool analyserWav(FonctionLecture lire, void* contexte, InfoWav& info);

// Même analyse sur un fichier (ou son début) déjà en mémoire
bool analyserWav(const uint8_t* debut, size_t taille, InfoWav& info);

// ---------- Conversion de fréquence ----------
// Interpolation linéaire, en continu sur des blocs successifs. Entrée mono ou stéréo
// (échantillons entrelacés G D G D…), sortie toujours stéréo à freqSortie.
class Reechantillonneur {
 public:
  void configurer(uint32_t freqEntree, uint16_t canauxEntree, uint32_t freqSortie = 48000);

  // Nombre maximal de trames produites pour `tramesEntree` trames d'entrée (taille du
  // tampon de sortie à prévoir).
  size_t tramesSortieMax(size_t tramesEntree) const;

  // Convertit tout le bloc d'entrée ; retourne le nombre de trames stéréo écrites dans
  // `sortie` (au plus `sortieMax` : prévoir tramesSortieMax(), sinon la fin est perdue).
  size_t convertir(const int16_t* entree, size_t tramesEntree, int16_t* sortie, size_t sortieMax);

 private:
  uint32_t pas_ = 1u << 16;          // freqEntree / freqSortie, virgule fixe 16.16
  uint32_t position_ = 1u << 16;     // position dans [précédent, bloc...], 16.16
  uint16_t canaux_ = 1;
  int16_t precedent_[2] = {0, 0};    // dernière trame du bloc précédent
};

}  // namespace formats
