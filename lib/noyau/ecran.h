#pragma once
// Écran 128x128 du jeu : 2 panneaux HUB75 128x64 (1/32 scan) chaînés.
// Panneau 1 (relié à la carte) en bas, panneau 2 au-dessus retourné à 180°
// -> CHAIN_BOTTOM_RIGHT_UP, driver FM6126A, clkphase = false, double tampon, 120 Hz
// (configuration validée dans les diagnostics, voir CLAUDE.md).
//
// Un seul réglage pour la configuration (dans build_flags de platformio.ini) :
//   - avec -DSPIRAM_DMA_BUFFER : tampons DMA en PSRAM, couleur 8 bits (configuration retenue)
//   - sans                     : tampons en mémoire interne, couleur 6 bits (repli n° 1 ;
//                                en 8 bits il ne resterait plus assez de mémoire pour le Wi-Fi)
//   - -DECRAN_COULEUR_BITS=6 avec -DSPIRAM_DMA_BUFFER : repli n° 2 (PSRAM, 6 bits)
//
// IMPORTANT : la carte microSD doit être montée AVANT demarrer() (validé ; l'ordre inverse
// n'a pas été testé).
//
// Dessin : passer par gfx() (fonctions Adafruit GFX). Le dessin pixel par pixel est lent
// (~2,3 µs/pixel en PSRAM 8 bits, rectangles pleins compris) ; effacer() est rapide.
// Ne redessiner que ce qui change. Pour un écran entièrement redessiné à chaque image (jeu à
// défilement) : préparer une image 128 x 128 en mémoire et la passer à envoyerImage().
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include <ESP32-HUB75-VirtualMatrixPanel_T.hpp>

#ifndef ECRAN_COULEUR_BITS
#if defined(SPIRAM_DMA_BUFFER)
#define ECRAN_COULEUR_BITS 8
#else
#define ECRAN_COULEUR_BITS 6
#endif
#endif

namespace noyau {

class Ecran {
 public:
  using Panneau = VirtualMatrixPanel_T<CHAIN_BOTTOM_RIGHT_UP>;
  static constexpr int16_t LARGEUR = 128;
  static constexpr int16_t HAUTEUR = 128;
  static constexpr uint8_t COULEUR_BITS = ECRAN_COULEUR_BITS;
#if defined(SPIRAM_DMA_BUFFER)
  static constexpr bool TAMPONS_EN_PSRAM = true;
#else
  static constexpr bool TAMPONS_EN_PSRAM = false;
#endif

  // Initialise les panneaux (à appeler une seule fois, après le montage de la SD).
  // broches : construites par le programme avec les #define HUB75_* de board_pins.h, dans
  // l'ordre R1 G1 B1 R2 G2 B2 A B C D E LAT OE CLK (comme les autres libs de lib/, le noyau
  // ne lit pas board_pins.h lui-même).
  // Retourne false si l'initialisation échoue (mémoire insuffisante, par exemple).
  bool demarrer(const HUB75_I2S_CFG::i2s_pins& broches, uint8_t luminosite);

  // Surface de dessin 128x128 (valide après demarrer())
  Panneau& gfx() { return *panneau_; }

  // Efface le tampon de dessin d'un coup (rapide)
  void effacer() { dma_->clearScreen(); }

  // Affiche le tampon dessiné et donne l'autre pour l'image suivante. Attend la fin de
  // l'image en cours : cale la boucle de rendu sur le rafraîchissement, sans autre attente.
  void afficher() { dma_->flipDMABuffer(); }

  void luminosite(uint8_t valeur) { dma_->setBrightness8(valeur); }

  // Recopie une image entière (LARGEUR x HAUTEUR pixels RGB565, ligne après ligne) dans le
  // tampon de dessin, ligne par ligne (bien plus rapide que gfx().drawPixel()). On peut encore
  // dessiner par-dessus avec gfx() avant afficher().
  void envoyerImage(const uint16_t* image);

 private:
  // Le tampon range ensemble 2 lignes physiques (y et y + 32 : même ligne de balayage) et la
  // chaîne de 2 panneaux fait 256 colonnes physiques : chaque ligne de balayage reçoit 2 blocs
  // de 128 colonnes, chacun alimenté par 2 lignes de l'écran virtuel (haut et bas). Table
  // calculée par demarrer() avec la correspondance de la bibliothèque.
  static constexpr int BALAYAGE = 32;         // lignes de balayage (panneaux 1/32)
  static constexpr int BLOCS = 2;             // blocs de 128 colonnes physiques
  struct Bloc {
    uint16_t x = 0;                           // première colonne physique
    int16_t yHaut = -1, yBas = -1;            // lignes de l'écran virtuel (-1 : aucune)
    int8_t pasHaut = 1, pasBas = 1;           // sens des colonnes (-1 : panneau retourné)
  };

  MatrixPanel_I2S_DMA* dma_ = nullptr;
  Panneau* panneau_ = nullptr;
  Bloc blocs_[BALAYAGE][BLOCS];
  bool parBlocs_ = false;  // false : correspondance inattendue -> repli pixel par pixel
};

}  // namespace noyau
