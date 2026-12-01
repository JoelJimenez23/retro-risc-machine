// Retro RISC Machine - SoC framebuffer simulator harness (Verilator + SDL2).
//
// Two present modes (compile-time PRESENT_ON_VSYNC):
//
//   1 = accurate: present one window frame per real VGA vsync. This matches
//       real hardware and programs that call wait_vsync() (one logo step per
//       frame, perfectly steady). It is SLOW in simulation because one 60 Hz
//       VGA frame is ~1.68M clock cycles to simulate (~1 fps here).
//
//   0 = fast preview: present every SIM_CYCLES_PER_FRAME cycles, decoupled from
//       VGA timing (tens of fps). Use this for software-timed programs (a delay
//       loop paces motion); it does NOT respect wait_vsync().
//
// The bundled dvd.c uses wait_vsync(), so the default is the accurate mode.
#include <cstdio>
#include <cstdint>
#include <cstring>

#include <SDL2/SDL.h>
#include <verilated.h>

#include "Vtop.h"
#include "Vtop___024root.h"

#define PRESENT_ON_VSYNC 0

// SoC framebuffer (320x240) and window (640x480). The SoC does pixel doubling
// towards the VGA; here it's enough to stretch the texture when presenting.
static constexpr int FB_WIDTH  = 320;
static constexpr int FB_HEIGHT = 240;
static constexpr int WIN_WIDTH  = 640;
static constexpr int WIN_HEIGHT = 480;
static constexpr int SIM_CYCLES_PER_FRAME = 60000;   // fast-preview pacing |12k prev
static constexpr long MAX_CYCLES_PER_FRAME = 4000000; // vsync-mode safety cap

static uint32_t rgb12_to_argb32(uint16_t rgb12) {
    uint8_t r4 = (rgb12 >> 8) & 0xF;
    uint8_t g4 = (rgb12 >> 4) & 0xF;
    uint8_t b4 = (rgb12 >> 0) & 0xF;
    uint8_t r8 = (r4 << 4) | r4;
    uint8_t g8 = (g4 << 4) | g4;
    uint8_t b8 = (b4 << 4) | b4;
    return 0xFF000000u | (uint32_t(r8) << 16) | (uint32_t(g8) << 8) | uint32_t(b8);
}

static inline void tick(Vtop* top) {
    top->clk = 0; top->eval();
    top->clk = 1; top->eval();
}

// Advance the simulation by one displayed frame's worth of cycles.
static void advance_one_frame(Vtop* top) {
#if PRESENT_ON_VSYNC
    uint8_t pv = top->vsync;
    for (long g = 0; g < MAX_CYCLES_PER_FRAME; ++g) {
        tick(top);
        uint8_t cv = top->vsync;
        bool rise = cv && !pv;   // low -> high = start of a new VGA frame
        pv = cv;
        if (rise) break;
    }
#else
    for (int i = 0; i < SIM_CYCLES_PER_FRAME; ++i) tick(top);
#endif
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    Vtop* top = new Vtop;

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        delete top; return 1;
    }
    SDL_Window* window = SDL_CreateWindow(
        "Retro RISC Machine - VGA", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        WIN_WIDTH, WIN_HEIGHT, SDL_WINDOW_SHOWN);
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING, FB_WIDTH, FB_HEIGHT);
    if (!window || !renderer || !texture) {
        std::fprintf(stderr, "SDL setup failed: %s\n", SDL_GetError());
        delete top; SDL_Quit(); return 1;
    }

    static uint32_t pixels[FB_WIDTH * FB_HEIGHT];
    std::memset(pixels, 0, sizeof(pixels));

    top->reset = 1;
    for (int i = 0; i < 16; ++i) tick(top);
    top->reset = 0;

    bool running = true;
    uint64_t frames = 0;
    while (running && !Verilated::gotFinish()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev))
            if (ev.type == SDL_QUIT ||
                (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE))
                running = false;

        advance_one_frame(top);

        auto& vram = top->rootp->top__DOT__my_vram__DOT__vram;
        for (int i = 0; i < FB_WIDTH * FB_HEIGHT; ++i)
            pixels[i] = rgb12_to_argb32(vram[i] & 0x0FFF);

        SDL_UpdateTexture(texture, nullptr, pixels, FB_WIDTH * sizeof(uint32_t));
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
        ++frames;
    }

    std::printf("frames presented: %llu\n", (unsigned long long)frames);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    delete top;
    return 0;
}
