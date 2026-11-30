// A tiny "game loop": a ball moves across the screen and bounces off the left
// and right edges. Each iteration redraws the ball at its new position.
//
// Note: this CPU has no frame timing or screen-clear, so on real hardware the
// trail persists; the point is to show if/else game logic (velocity flip)
// compiling to branch instructions and running in an endless loop.
void main(void) {
    int x = 0;
    int vx = 2;

    while (1) {
        draw_rect(x, 30, 6, 6, 240);   // draw the ball (6x6, color 240)

        if (x >= 300) {
            vx = 0 - 2;                // hit right edge -> move left
        }
        if (x <= 0) {
            vx = 2;                    // hit left edge -> move right
        }

        x = x + vx;
    }
}
