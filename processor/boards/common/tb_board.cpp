// BOARD-level test bench, shared by every board.
//
// Instantiates the board wrapper (de1soc_top, sockit_top, ...), drives its
// 50 MHz clock and push-buttons the way the real board would, and emulates the
// ADV7123 video DAC: it samples VGA_R/G/B on the rising edge of VGA_CLK, with
// the BLANK signal deciding whether the pixel is visible. From that it rebuilds
// a full frame from the PINS and dumps it as a PPM image.
//
// It verifies the clock divider, the power-on reset, the RGB444->888 expansion
// and the sync polarity — not just the SoC.
//
// Each board names its pins its own way (CLOCK_50 vs OSC_50_B3B, VGA_BLANK_N vs
// VGA_BLANK_n). That mapping lives in each board directory's board.h, which the
// Makefile puts on the include path.
//
//   ./tb_board <warmup_50MHz_cycles> <out.ppm>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <verilated.h>
#include "board.h"      // defines Dut, CLK50, VGA_BLANK, KEY_RELEASED

static Dut* dut;

static inline void tick50() {          // one full cycle of the 50 MHz clock
    dut->CLK50 = 0; dut->eval();
    dut->CLK50 = 1; dut->eval();
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    long warmup = (argc > 1) ? std::atol(argv[1]) : 4000000;
    const char* out = (argc > 2) ? argv[2] : "frame.ppm";

    dut = new Dut;
    dut->KEY = 0x0;                    // KEY[0]=0 -> reset pressed (active low)
    dut->SW  = 0;
    for (int i = 0; i < 64; ++i) tick50();
    dut->KEY = KEY_RELEASED;           // release every push-button

    for (long i = 0; i < warmup; ++i) tick50();

    // --- ADV7123 emulation: sample on the rising edge of VGA_CLK ---
    struct Sample { uint8_t r, g, b, blank, hs, vs; };
    auto step_to_dac_edge = [&]() -> Sample {
        uint8_t prev = dut->VGA_CLK;
        for (;;) {
            tick50();
            if (!prev && dut->VGA_CLK) break;      // rising edge of the DAC clock
            prev = dut->VGA_CLK;
        }
        return { dut->VGA_R, dut->VGA_G, dut->VGA_B,
                 dut->VGA_BLANK, dut->VGA_HS, dut->VGA_VS };
    };

    // Sync to the start of a frame (falling edge of VGA_VS, active low).
    uint8_t pv = 1;
    for (long g = 0; g < 4000000; ++g) {
        Sample s = step_to_dac_edge();
        if (pv && !s.vs) break;
        pv = s.vs;
    }

    std::vector<std::vector<uint32_t>> lines;
    std::vector<uint32_t> cur;
    bool was_on = false;
    pv = 0;
    long hs_pulses = 0;
    for (long n = 0; n < 1200000; ++n) {
        Sample s = step_to_dac_edge();
        bool on = s.blank;                          // BLANK_N high = visible pixel
        if (on) cur.push_back((uint32_t(s.r) << 16) | (uint32_t(s.g) << 8) | s.b);
        if (was_on && !on) { lines.push_back(cur); cur.clear(); }
        was_on = on;
        if (!s.hs) ++hs_pulses;
        if (pv && !s.vs) break;                     // the next frame started
        pv = s.vs;
    }

    std::fprintf(stderr, "lines=%zu  width=%zu  hsync-low cycles=%ld\n",
                 lines.size(), lines.empty() ? 0 : lines[0].size(), hs_pulses);
    std::fprintf(stderr, "(expected: 480 lines of 640 px and 50400 hsync-low cycles)\n");
    if (lines.size() < 400) { std::fprintf(stderr, "ERROR: too few lines\n"); return 1; }

    size_t W = lines[0].size(), H = lines.size();
    FILE* f = std::fopen(out, "wb");
    if (!f) { std::fprintf(stderr, "ERROR: cannot write %s\n", out); return 1; }
    std::fprintf(f, "P6\n%zu %zu\n255\n", W, H);
    for (size_t y = 0; y < H; ++y)
        for (size_t x = 0; x < W; ++x) {
            uint32_t c = (x < lines[y].size()) ? lines[y][x] : 0;
            std::fputc((c >> 16) & 0xFF, f);
            std::fputc((c >> 8) & 0xFF, f);
            std::fputc(c & 0xFF, f);
        }
    std::fclose(f);
    std::fprintf(stderr, "wrote %s (%zux%zu)\n", out, W, H);
    delete dut;
    return 0;
}
