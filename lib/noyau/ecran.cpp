#include "ecran.h"
#include "journal.h"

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

  // Chaque ligne de l'écran virtuel doit remplir, droite, un bloc de 128 colonnes physiques ;
  // chaque bloc de chaque ligne de balayage doit recevoir une ligne en haut et une en bas
  parBlocs_ = LARGEUR == 128 && dma_->height() == 2 * BALAYAGE && dma_->width() == 128 * BLOCS;
  for (int16_t y = 0; y < HAUTEUR && parBlocs_; y++) {
    const VirtualCoords debut = panneau_->getCoords(0, y);
    const int pas = panneau_->getCoords(1, y).x - debut.x;
    parBlocs_ = debut.x >= 0 && debut.y >= 0 && (pas == 1 || pas == -1);
    for (int16_t x = 2; x < LARGEUR && parBlocs_; x++) {
      const VirtualCoords c = panneau_->getCoords(x, y);
      parBlocs_ = c.y == debut.y && c.x == debut.x + pas * x;
    }
    if (!parBlocs_) break;
    const int xMin = pas > 0 ? debut.x : debut.x - (LARGEUR - 1);
    parBlocs_ = xMin % 128 == 0;
    if (!parBlocs_) break;
    Bloc& bloc = blocs_[debut.y % BALAYAGE][xMin / 128];
    bloc.x = xMin;
    if (debut.y < BALAYAGE) {
      parBlocs_ = bloc.yHaut < 0;
      bloc.yHaut = y;
      bloc.pasHaut = pas;
    } else {
      parBlocs_ = bloc.yBas < 0;
      bloc.yBas = y;
      bloc.pasBas = pas;
    }
  }
  for (int l = 0; l < BALAYAGE && parBlocs_; l++) {
    for (int b = 0; b < BLOCS; b++) parBlocs_ = parBlocs_ && blocs_[l][b].yHaut >= 0 && blocs_[l][b].yBas >= 0;
  }
  if (!parBlocs_) journal.println("[ecran] correspondance inattendue : envoyerImage() pixel par pixel");

  // Aide sur le cœur 0, priorité 1 : sous les entrées (2) et l'audio (3), qui passent avant
  if (parBlocs_) {
    dma_->preparerTablesLignes();  // avant tout appel depuis 2 tâches
    if (xTaskCreatePinnedToCore(tacheAide, "ecran_aide", 4096, this, 1, &aide_, 0) != pdPASS) {
      aide_ = nullptr;
      journal.println("[ecran] tache d'aide impossible : envoyerImage() sur un seul coeur");
    }
  }
  return true;
}

void Ecran::tacheAide(void* ecran) {
  Ecran* e = static_cast<Ecran*>(ecran);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);  // attend une demande
    e->envoyerLignes(e->imageAide_, BALAYAGE / 2, BALAYAGE);
    xTaskNotifyGive(e->demandeur_);           // prévient que c'est fini
  }
}

void Ecran::envoyerLignes(const uint16_t* image, int debut, int fin) {
  for (int l = debut; l < fin; l++) {
    for (int b = 0; b < BLOCS; b++) {
      const Bloc& bloc = blocs_[l][b];
      dma_->writeRowPair565(l, bloc.x, LARGEUR, image + bloc.yHaut * LARGEUR, bloc.pasHaut,
                            image + bloc.yBas * LARGEUR, bloc.pasBas);
    }
  }
}

void Ecran::envoyerImage(const uint16_t* image) {
  if (parBlocs_) {
    if (aide_) {
      imageAide_ = image;
      demandeur_ = xTaskGetCurrentTaskHandle();
      xTaskNotifyGive(aide_);                       // l'aide écrit la 2e moitié…
      envoyerLignes(image, 0, BALAYAGE / 2);        // … pendant qu'on écrit la 1re
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);      // attend la fin de l'aide
    } else {
      envoyerLignes(image, 0, BALAYAGE);
    }
    return;
  }
  for (int16_t y = 0; y < HAUTEUR; y++) {
    for (int16_t x = 0; x < LARGEUR; x++) panneau_->drawPixel(x, y, image[y * LARGEUR + x]);
  }
}

}  // namespace noyau
