#pragma once
#include "IDisplay.h"
#include "Inputs.h"
#include <cstdint>

// Interface commune de tous les mini-jeux. Chaque jeu a sa fiche dans docs/games/.
class IGame {
public:
    virtual ~IGame() = default;
    virtual const char* name() const = 0;
    virtual void reset() = 0;                                  // (ré)initialise la partie
    virtual void update(uint32_t dtMs, const InputState& in) = 0;  // logique, sans dessin
    virtual void draw(IDisplay& d) = 0;                        // dessin, sans logique
};
