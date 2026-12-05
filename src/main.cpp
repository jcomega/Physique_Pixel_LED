// Point d'entrée ESP32-S3. La logique des jeux est dans lib/Games (portable, testée via sim/).
#include <Arduino.h>
#include <TiltBall.h>
#include "DisplayHub75.h"
#include "InputsEsp32.h"

static DisplayHub75 display;
static InputsEsp32 inputs;
static TiltBall game;
static uint32_t lastMs = 0;

void setup() {
    Serial.begin(115200);
    display.begin();
    inputs.begin();
    game.reset();
    lastMs = millis();
    Serial.printf("Pixel LED: jeu '%s' démarré\n", game.name());
}

void loop() {
    const uint32_t now = millis();
    const uint32_t dt = now - lastMs;
    lastMs = now;
    inputs.update();
    game.update(dt, inputs.state());
    game.draw(display);
    display.present();
    delay(1);  // le rafraîchissement HUB75 tourne en DMA, pas besoin de plus
}
