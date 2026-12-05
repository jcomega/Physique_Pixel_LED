#pragma once
#include <cstdint>

// Couleur RGB 8 bits par canal. Indépendant du matériel.
struct Color {
    uint8_t r = 0, g = 0, b = 0;
    constexpr Color() = default;
    constexpr Color(uint8_t r_, uint8_t g_, uint8_t b_) : r(r_), g(g_), b(b_) {}
    static constexpr Color black()   { return {0, 0, 0}; }
    static constexpr Color white()   { return {255, 255, 255}; }
    static constexpr Color red()     { return {255, 0, 0}; }
    static constexpr Color green()   { return {0, 255, 0}; }
    static constexpr Color blue()    { return {0, 0, 255}; }
    static constexpr Color yellow()  { return {255, 220, 0}; }
};
