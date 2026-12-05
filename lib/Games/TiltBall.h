#pragma once
#include <IGame.h>
#include <Gfx.h>

// Exemple minimal : une balle roule selon l'inclinaison. Fiche : docs/games/tilt-ball.md
class TiltBall : public IGame {
public:
    const char* name() const override { return "TiltBall"; }
    void reset() override { x_ = DISPLAY_W / 2.0f; y_ = DISPLAY_H / 2.0f; vx_ = vy_ = 0; }
    void update(uint32_t dtMs, const InputState& in) override {
        if (in.justPressed(BTN_BOOT)) reset();
        const float dt = dtMs / 1000.0f;
        vx_ += in.ax * kAccel * dt;
        vy_ += in.ay * kAccel * dt;
        vx_ *= kFriction; vy_ *= kFriction;
        x_ += vx_ * dt; y_ += vy_ * dt;
        bounce(x_, vx_, DISPLAY_W);
        bounce(y_, vy_, DISPLAY_H);
        glow_ = in.micLevel;  // le son éclaire la balle
    }
    void draw(IDisplay& d) override {
        d.clear();
        const uint8_t g = static_cast<uint8_t>(80 + 175 * (glow_ > 1 ? 1 : glow_));
        gfx::fillCircle(d, static_cast<int>(x_), static_cast<int>(y_), kR, Color(255, g, 0));
        gfx::drawRect(d, 0, 0, DISPLAY_W, DISPLAY_H, Color(0, 0, 80));
    }
private:
    static constexpr int kR = 6;
    static constexpr float kAccel = 600.0f;   // px/s² par g
    static constexpr float kFriction = 0.995f;
    float x_ = 64, y_ = 64, vx_ = 0, vy_ = 0, glow_ = 0;
    static void bounce(float& p, float& v, int size) {
        if (p < kR) { p = kR; v = -v * 0.6f; }
        if (p > size - 1 - kR) { p = size - 1 - kR; v = -v * 0.6f; }
    }
};
