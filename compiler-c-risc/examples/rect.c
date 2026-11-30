// Draw a single filled rectangle, then halt.
// draw_rect(x, y, w, h, color) maps directly to the CPU's `color` instruction:
// the runtime values of x, y, width-offset, height-offset and color.
void main(void) {
    int x = 50;
    int y = 50;
    int c = 333;
    draw_rect(x, y, 0, 0, c);
}
