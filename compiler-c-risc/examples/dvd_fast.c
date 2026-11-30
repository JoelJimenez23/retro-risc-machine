// DVD-logo bounce, SOFTWARE-TIMED (for the fast-preview harness).
//
// This version paces itself with a delay loop instead of wait_vsync(), so it
// keeps moving every few thousand cycles. Use it with PRESENT_ON_VSYNC = 0 in
// sim_main.cpp for a smooth, fast preview (tens of fps).
//
// (dvd.c is the vsync-synchronized version — correct on real hardware, but slow
//  in the cycle-accurate simulator. Pick one depending on the harness mode.)
void main(void) {
    int x = 50;
    int y = 40;
    int vx = 2;
    int vy = 2;
    int color = 0x0F0;
    int bg = 0x001;
    int xmax = 290;         // 320 - logo width (30)
    int ymax = 225;         // 240 - logo height (15)

    draw_rect(0, 0, 319, 239, bg);

    while (1) {
        draw_rect(x, y, 29, 14, bg);
        x = x + vx;
        y = y + vy;

        if (x <= 0)    { vx = 2;     color = (color + 273) & 4095; }
        if (x >= xmax) { vx = 0 - 2; color = (color + 273) & 4095; }
        if (y <= 0)    { vy = 2;     color = (color + 273) & 4095; }
        if (y >= ymax) { vy = 0 - 2; color = (color + 273) & 4095; }

        draw_rect(x, y, 29, 14, color);

        // pacing delay (lower = faster motion, higher = slower)
        int d = 0;
        while (d < 3000) { d = d + 1; }
    }
}
