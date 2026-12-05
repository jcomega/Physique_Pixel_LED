#pragma once
#include "IDisplay.h"

// Primitives de dessin minimales (pas de dépendance à Adafruit_GFX, pour rester portable).
namespace gfx {

inline void fillRect(IDisplay& d, int x, int y, int w, int h, Color c) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) d.setPixel(x + i, y + j, c);
}

inline void fillCircle(IDisplay& d, int cx, int cy, int r, Color c) {
    for (int j = -r; j <= r; ++j)
        for (int i = -r; i <= r; ++i)
            if (i * i + j * j <= r * r) d.setPixel(cx + i, cy + j, c);
}

inline void drawRect(IDisplay& d, int x, int y, int w, int h, Color c) {
    for (int i = 0; i < w; ++i) { d.setPixel(x + i, y, c); d.setPixel(x + i, y + h - 1, c); }
    for (int j = 0; j < h; ++j) { d.setPixel(x, y + j, c); d.setPixel(x + w - 1, y + j, c); }
}

}  // namespace gfx
