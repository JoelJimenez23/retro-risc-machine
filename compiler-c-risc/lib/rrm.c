// rrm.c — standard graphics library of the Retro RISC Machine.
//
// Built ON TOP of the only hardware intrinsic, color(x,y,w,h,c), which emits
// the GPU's `color` instruction. Everything here is plain C: it's compiled
// TOGETHER with your program and only what you use gets included.
//
//   ccrisc -o game.s lib/rrm.c game.c
//
// Intrinsics provided by the compiler (not defined here): color(), wait_vsync(), halt().

// -------- utilities --------
int iabs(int v) {
    if (v < 0) return 0 - v;
    return v;
}

// -------- drawing primitives --------

// Filled rectangle at (x,y) of size (w+1) x (h+1), RGB444 color.
void draw_rect(int x, int y, int w, int h, int c) {
    color(x, y, w, h, c);
}

// A single pixel.
void pixel(int x, int y, int c) {
    color(x, y, 0, 0, c);
}

// Horizontal line of `len` pixels.
void hline(int x, int y, int len, int c) {
    color(x, y, len - 1, 0, c);
}

// Vertical line of `len` pixels.
void vline(int x, int y, int len, int c) {
    color(x, y, 0, len - 1, c);
}

// Fills the whole screen (320x240).
void fill_screen(int c) {
    color(0, 0, 319, 239, c);
}

// FILLED triangle, by scanlines.
//
// Key point: each horizontal line of the fill is ONE color() command that the
// GPU paints whole. A triangle of height H = ~H commands (not H*W). That's why
// filling is cheaper than drawing the outline with Bresenham (1 command per pixel).
//
// For each scanline the 3 edges are intersected and it paints from minx to maxx.
void fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, int c) {
    int ymin = y0; if (y1 < ymin) ymin = y1; if (y2 < ymin) ymin = y2;
    int ymax = y0; if (y1 > ymax) ymax = y1; if (y2 > ymax) ymax = y2;
    if (ymin < 0) ymin = 0;
    if (ymax > 239) ymax = 239;

    int y = ymin;
    while (y <= ymax) {
        int minx = 99999;
        int maxx = 0 - 99999;
        int xx;
        // edge 0-1 (skipped if horizontal: it gives no intersection)
        if (y0 != y1 && ((y >= y0 && y <= y1) || (y >= y1 && y <= y0))) {
            xx = x0 + (y - y0) * (x1 - x0) / (y1 - y0);
            if (xx < minx) minx = xx;
            if (xx > maxx) maxx = xx;
        }
        // edge 1-2
        if (y1 != y2 && ((y >= y1 && y <= y2) || (y >= y2 && y <= y1))) {
            xx = x1 + (y - y1) * (x2 - x1) / (y2 - y1);
            if (xx < minx) minx = xx;
            if (xx > maxx) maxx = xx;
        }
        // edge 2-0
        if (y2 != y0 && ((y >= y2 && y <= y0) || (y >= y0 && y <= y2))) {
            xx = x2 + (y - y2) * (x0 - x2) / (y0 - y2);
            if (xx < minx) minx = xx;
            if (xx > maxx) maxx = xx;
        }
        if (minx < 0) minx = 0;
        if (maxx > 319) maxx = 319;
        if (minx <= maxx) color(minx, y, maxx - minx, 0, c);   // span = 1 command
        y = y + 1;
    }
}

// Line at any angle (Bresenham). Paints with color() directly (instead of
// pixel()) to avoid stacking another layer of inlining on a machine with few registers.
void line(int x0, int y0, int x1, int y1, int c) {
    int dx = iabs(x1 - x0);
    int dy = iabs(y1 - y0);
    int sx = 0 - 1;
    if (x0 < x1) sx = 1;
    int sy = 0 - 1;
    if (y0 < y1) sy = 1;
    int err = dx - dy;
    while (1) {
        color(x0, y0, 0, 0, c);
        if (x0 == x1 && y0 == y1) return;
        int e2 = err * 2;
        if (e2 > 0 - dy) { err = err - dy; x0 = x0 + sx; }
        if (e2 < dx)     { err = err + dx; y0 = y0 + sy; }
    }
}
