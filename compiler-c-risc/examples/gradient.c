// Paint a horizontal strip of colored rectangles with a for-loop, then spin.
// Each rectangle is 10 wide (w-offset 10) and 15 tall; color increases per step.
void main(void) {
    int x;
    int color = 1;
    for (x = 0; x < 300; x = x + 20) {
        draw_rect(x, 0, 10, 15, color);
        color = color + 1;
    }
    // main falls through into the halt loop the compiler appends.
}
