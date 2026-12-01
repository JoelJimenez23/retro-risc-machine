// Block plasma — color fields flowing across the whole screen.
//
// The demoscene classic, adapted to what this machine does well: instead of
// computing one color per pixel (76,800 per frame, impossible for the CPU), it
// paints 4x4 blocks with a single `color()` command each. That's 80x60 =
// 4,800 commands per frame, and the GPU rasterizes them at 1 pixel/cycle while
// the CPU is already computing the next one.
//
// Measured cost: ~50% of the frame at 60 fps. It covers the full 320x240 and uses
// all 4096 RGB444 colors, which is where the 12-bit framebuffer shines.
//
// Each block's color comes from adding three phase-shifted waves — horizontal,
// vertical and diagonal — and spreading them over R, G and B. Since each channel
// mixes a different pair of waves, the three pulse at different rates and the
// result doesn't visibly repeat.
//
// Compile:  ccrisc -o plasma.s lib/rrm.c examples/plasma.c
void main(void) {
    int tab[256];          // wave table: a 256-entry sine, values 0..15
    int t1; int t2; int t3;
    int x; int y;

    // --- build the table ---
    // No trig functions: it uses the SAME incremental oscillator the cube uses
    // to rotate. (s,c) is a Q14 unit vector that turns 2*pi/256 radians each
    // step, so `s` traces an exact sine.
    // The constants are cos(2*pi/256)*16384 = 16379 and sin(2*pi/256)*16384 = 402.
    //
    // It goes in its own block so s/c/ns free their registers before the
    // main loop, where they're needed.
    {
        int s; int c; int ns; int i;
        s = 0; c = 16384;
        for (i = 0; i < 256; i = i + 1) {
            ns = (s * 16379 + c * 402) >> 14;
            c  = (c * 16379 - s * 402) >> 14;
            s  = ns;
            tab[i] = (s >> 11) + 8;      // -16384..16383 -> 0..15
        }
    }

    // Phases of the three waves. They advance at different rates (1, 2 and 3 per
    // frame): being coprime, the pattern takes a very long time to repeat.
    t1 = 0; t2 = 0; t3 = 0;

    while (1) {
        wait_vsync();                    // one plasma frame per video frame

        for (y = 0; y < 60; y = y + 1) {
            for (x = 0; x < 80; x = x + 1) {
                // Three phase-shifted waves. The multipliers (3, 4, 2) set how many
                // full cycles fit on the screen: raising them gives a tighter plasma,
                // lowering them makes it smoother and wider.
                int a = tab[(x * 3 + t1) & 255];          // horizontal
                int b = tab[(y * 4 + t2) & 255];          // vertical
                int d = tab[(x * 2 + y * 2 + t3) & 255];  // diagonal

                // Each channel mixes a different pair -> the three pulse out of phase.
                color(x << 2, y << 2, 3, 3,
                      (((a + b) >> 1) << 8) |
                      (((b + d) >> 1) << 4) |
                      ((a + d) >> 1));
            }
        }

        t1 = t1 + 1;
        t2 = t2 + 2;
        t3 = t3 + 3;
    }
}
