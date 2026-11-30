// Fill the ENTIRE 320x240 screen with a grid of colored tiles.
//
// The SoC's framebuffer is 320x240 (doubled to 640x480 on the VGA output), and
// `color` command carries full coordinates plus a 12-bit RGB444 color:
//   draw_rect(x, y, w, h, color)  ->  x:0..319  y:0..239  w,h:rect size-1  color:0xRGB
//
// We tile the screen with 20x20 rectangles: 16 columns x 12 rows = 320x240,
// coloring each tile by its position so the whole screen shows a red/green
// gradient. This leaves no pixel unpainted.
void main(void) {
    int cx;
    int cy;
    for (cy = 0; cy < 12; cy = cy + 1) {
        for (cx = 0; cx < 16; cx = cx + 1) {
            // RGB444: red ramps across x, green ramps down y, a little blue.
            int color = (cx << 8) | (cy << 4) | 8;
            draw_rect(cx * 20, cy * 20, 19, 19, color);
        }
    }
}
