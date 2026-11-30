// template.c — starting point for your programs.
//
// Copy it under another name (cp template.c my_game.c) and run it with:
//
//   ./rrm run my_game               simulator window (Verilator + SDL2)
//   ./rrm sim de1soc my_game        image rebuilt from the board's VGA pins
//   ./rrm fpga sockit my_game       on the real board
//
// What you have at hand (see compiler-c-risc/README.md for the whole language):
//
//   Intrinsics (provided by the compiler, they touch the hardware directly):
//     color(x, y, w, h, c)   (w+1) x (h+1) pixel rectangle -> the `color` instruction
//     wait_vsync()           waits for the next screen frame (60 per second)
//     halt()                 stops forever
//
//   Library (plain C, in compiler-c-risc/lib/rrm.c):
//     fill_screen(c)  draw_rect(x,y,w,h,c)  pixel(x,y,c)  hline  vline  line  fill_triangle
//
//   Screen: 320 x 240, origin at the top-left corner.
//   Color: 12 bits 0xRGB — 0xF00 red, 0x0F0 green, 0x00F blue, 0xFFF white.
//
//   Limits: only `int`; every function is copied inline (there is no stack,
//   so no recursion); 4096 instructions and 1024 data words.
//
// Your editor may flag color/wait_vsync/draw_rect as undeclared: it is checking
// this as standard C. ccrisc compiles it together with lib/rrm.c, where they live.

void main(void) {
    int x = 10;        // square position
    int y = 10;
    int vx = 2;        // velocity, in pixels per frame
    int vy = 1;
    int side = 16;

    fill_screen(0x013);                       // dark blue background

    while (1) {
        wait_vsync();                         // one step per screen frame

        draw_rect(x, y, side - 1, side - 1, 0x013);   // erase where it was

        x = x + vx;
        y = y + vy;
        if (x <= 0)              vx = 2;      // bounce off the edges
        if (x >= 320 - side)     vx = 0 - 2;
        if (y <= 0)              vy = 1;
        if (y >= 240 - side)     vy = 0 - 1;

        draw_rect(x, y, side - 1, side - 1, 0xFA0);   // draw at the new position
    }
}
