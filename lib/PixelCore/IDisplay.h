#pragma once
#include "Color.h"
#include <cstdint>

// Surface de dessin 128x128 (origine en haut à gauche, x vers la droite, y vers le bas).
// Implémentée par le matériel (HalEsp32) et par le simulateur PC (sim/).
constexpr int DISPLAY_W = 128;
constexpr int DISPLAY_H = 128;

class IDisplay {
public:
    virtual ~IDisplay() = default;
    virtual void setPixel(int x, int y, Color c) = 0;  // hors écran : ignoré
    virtual void clear(Color c = Color::black()) = 0;
    virtual void present() = 0;                         // affiche le cadre dessiné
    virtual void setBrightness(uint8_t level) = 0;      // 0..255
};
