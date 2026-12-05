#pragma once
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <ESP32-VirtualMatrixPanel-I2S-DMA.h>
#include <IDisplay.h>

// 2 panneaux 128x64 chaînés => écran logique 128x128 (un panneau au-dessus de l'autre).
// ⚠ Non testé sur matériel : l'ordre du chaînage et le pilote (FM6126A ou SHIFTREG)
// sont à valider avec les vrais panneaux (voir docs/hardware.md).
class DisplayHub75 : public IDisplay {
public:
    void begin() {
        HUB75_I2S_CFG cfg(128, 64, 2);          // largeur, hauteur d'un panneau, nb de panneaux chaînés
        // cfg.driver = HUB75_I2S_CFG::FM6126A; // à activer si le panneau reste noir/instable
        cfg.double_buff = true;
        panel_ = new MatrixPanel_I2S_DMA(cfg);
        panel_->begin();
        panel_->setBrightness8(90);
        // 2 lignes x 1 colonne de panneaux 128x64
        virt_ = new VirtualMatrixPanel((*panel_), 2, 1, 128, 64, CHAIN_TOP_LEFT_DOWN);
        panel_->clearScreen();
    }
    void setPixel(int x, int y, Color c) override {
        if (x < 0 || y < 0 || x >= DISPLAY_W || y >= DISPLAY_H) return;
        virt_->drawPixelRGB888(x, y, c.r, c.g, c.b);
    }
    void clear(Color c = Color::black()) override {
        if (c.r == 0 && c.g == 0 && c.b == 0) panel_->clearScreen();
        else virt_->fillScreenRGB888(c.r, c.g, c.b);
    }
    void present() override { panel_->flipDMABuffer(); }
    void setBrightness(uint8_t level) override { panel_->setBrightness8(level); }
private:
    MatrixPanel_I2S_DMA* panel_ = nullptr;
    VirtualMatrixPanel* virt_ = nullptr;
};
