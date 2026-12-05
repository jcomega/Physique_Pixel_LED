#pragma once
#include <cstdint>

// État instantané de toutes les entrées. Le jeu ne lit QUE cette structure.
struct InputState {
    // Accéléromètre en g. Carte posée à plat : az ≈ +1. Inclinaison : ax/ay.
    float ax = 0, ay = 0, az = 1;
    // Gyroscope en °/s.
    float gx = 0, gy = 0, gz = 0;
    // Niveau sonore lissé, 0..1 (0 = silence).
    float micLevel = 0;
    // Boutons : bit n = bouton n enfoncé. Voir Button.
    uint8_t buttons = 0;
    uint8_t pressed = 0;  // fronts montants depuis la dernière mise à jour

    bool down(uint8_t b) const { return buttons & (1u << b); }
    bool justPressed(uint8_t b) const { return pressed & (1u << b); }
};

enum Button : uint8_t { BTN_BOOT = 0, BTN_A = 1, BTN_B = 2 };

class IInputs {
public:
    virtual ~IInputs() = default;
    virtual void begin() = 0;
    virtual void update() = 0;  // à appeler une fois par image
    virtual const InputState& state() const = 0;
};
