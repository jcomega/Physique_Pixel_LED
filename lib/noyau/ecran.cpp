#include "ecran.h"

namespace noyau {

namespace {
constexpr uint16_t PANNEAU_L = 128;  // largeur d'un panneau
constexpr uint16_t PANNEAU_H = 64;   // hauteur d'un panneau
constexpr uint16_t RANGEES = 2;      // panneaux empilés verticalement
constexpr uint16_t COLONNES = 1;
}  // namespace

bool Ecran::demarrer(const HUB75_I2S_CFG::i2s_pins& broches, uint8_t luminosite) {
  if (dma_) return true;  // déjà démarré

  auto cfg = Panneau::makeDMAConfig(PANNEAU_L, PANNEAU_H, RANGEES, COLONNES, broches);
  cfg.clkphase = false;                 // validé sur les panneaux
  cfg.driver = HUB75_I2S_CFG::FM6126A;  // validé sur les panneaux
  cfg.double_buff = true;               // on dessine en coulisse, puis on bascule
  cfg.min_refresh_rate = 120;           // rafraîchissement visé (défaut 60)
  cfg.setPixelColorDepthBits(COULEUR_BITS);

  // Alloués une seule fois, au démarrage
  dma_ = new MatrixPanel_I2S_DMA(cfg);
  if (!dma_->begin()) {
    delete dma_;
    dma_ = nullptr;
    return false;
  }
  dma_->setBrightness8(luminosite);
  panneau_ = new Panneau(*dma_, cfg);
  return true;
}

}  // namespace noyau
