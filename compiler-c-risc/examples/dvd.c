// DVD-logo bounce, synchronized to the display frame.
//
// wait_vsync() blocks until the VGA begins a new frame, so the loop runs
// exactly once per real display frame: the logo advances one fixed step per
// frame -> perfectly smooth motion, independent of how fast the CPU runs.
// (wait_vsync reads the memory-mapped vsync bit at address 0x00010000.)
void main(void) {
    int x = 50;
    int y = 40;
    int vx = 2;
    int vy = 2;
    int color = 0x0F0;      // start green
    int bg = 0x001;         // near-black background
    int xmax = 290;         // 320 - logo width (30)
    int ymax = 225;         // 240 - logo height (15)

    // clear the whole screen once
    draw_rect(0, 0, 319, 239, bg);

    while (1) {
        wait_vsync();                        // one iteration per display frame

        draw_rect(x, y, 29, 14, bg);         // erase at old position
        x = x + vx;
        y = y + vy;

        if (x <= 0)    { vx = 2;     color = (color + 273) & 4095; }
        if (x >= xmax) { vx = 0 - 2; color = (color + 273) & 4095; }
        if (y <= 0)    { vy = 2;     color = (color + 273) & 4095; }
        if (y >= ymax) { vy = 0 - 2; color = (color + 273) & 4095; }

        draw_rect(x, y, 29, 14, color);      // draw at new position
    }
}
