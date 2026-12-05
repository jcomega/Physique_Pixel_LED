// Simulateur PC : exécute les mêmes jeux (lib/Games) que l'ESP32.
//   Fenêtre SDL2 : flèches = inclinaison, Espace = BOOT, M = bruit (micro), Échap = quitter
//   Headless     : ./pixel_sim --headless N   -> écrit frame_000.ppm ... après N images
#include <IGame.h>
#include <TiltBall.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <memory>
#ifdef HAVE_SDL2
#include <SDL.h>
#endif

class SimDisplay : public IDisplay {
public:
    SimDisplay() : px_(DISPLAY_W * DISPLAY_H) {}
    void setPixel(int x, int y, Color c) override {
        if (x < 0 || y < 0 || x >= DISPLAY_W || y >= DISPLAY_H) return;
        px_[y * DISPLAY_W + x] = c;
    }
    void clear(Color c) override { for (auto& p : px_) p = c; }
    void present() override {}
    void setBrightness(uint8_t) override {}
    const std::vector<Color>& pixels() const { return px_; }
private:
    std::vector<Color> px_;
};

static void writePpm(const SimDisplay& d, const char* path) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", DISPLAY_W, DISPLAY_H);
    for (const auto& c : d.pixels()) { unsigned char rgb[3] = {c.r, c.g, c.b}; std::fwrite(rgb, 1, 3, f); }
    std::fclose(f);
}

static std::unique_ptr<IGame> makeGame() { return std::make_unique<TiltBall>(); }

int main(int argc, char** argv) {
    SimDisplay display;
    auto game = makeGame();
    game->reset();
    InputState in;

    if (argc >= 3 && !std::strcmp(argv[1], "--headless")) {
        const int frames = std::atoi(argv[2]);
        in.ax = 0.5f; in.ay = 0.3f;                    // inclinaison constante pour le test
        for (int i = 0; i < frames; ++i) { game->update(16, in); game->draw(display); }
        writePpm(display, "frame_last.ppm");
        std::printf("headless: %d images simulées -> frame_last.ppm\n", frames);
        return 0;
    }
#ifdef HAVE_SDL2
    const int scale = 5;
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window* win = SDL_CreateWindow(game->name(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       DISPLAY_W * scale, DISPLAY_H * scale, 0);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
    Uint32 last = SDL_GetTicks();
    bool run = true, prevSpace = false;
    while (run) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT) run = false;
        const Uint8* k = SDL_GetKeyboardState(nullptr);
        if (k[SDL_SCANCODE_ESCAPE]) run = false;
        in.ax = (k[SDL_SCANCODE_RIGHT] - k[SDL_SCANCODE_LEFT]) * 0.6f;
        in.ay = (k[SDL_SCANCODE_DOWN] - k[SDL_SCANCODE_UP]) * 0.6f;
        in.micLevel = k[SDL_SCANCODE_M] ? 1.0f : 0.0f;
        const bool space = k[SDL_SCANCODE_SPACE];
        in.buttons = space ? 1 : 0;
        in.pressed = (space && !prevSpace) ? 1 : 0;
        prevSpace = space;
        const Uint32 now = SDL_GetTicks();
        game->update(now - last, in);
        last = now;
        game->draw(display);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        for (int y = 0; y < DISPLAY_H; ++y)
            for (int x = 0; x < DISPLAY_W; ++x) {
                const Color c = display.pixels()[y * DISPLAY_W + x];
                SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
                SDL_Rect r{x * scale, y * scale, scale - 1, scale - 1};  // petit espace = effet LED
                SDL_RenderFillRect(ren, &r);
            }
        SDL_RenderPresent(ren);
    }
    SDL_Quit();
#else
    std::fprintf(stderr, "SDL2 non disponible : utiliser --headless N\n");
    return 1;
#endif
    return 0;
}
