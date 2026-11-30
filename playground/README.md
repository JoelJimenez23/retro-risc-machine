# playground/ — your programs

This folder is yours. Whatever you put here doesn't clash with the project's
examples, and `./rrm` finds it by name:

```bash
cp playground/template.c playground/my_game.c
./rrm run my_game                  # simulator window
./rrm asm my_game                  # what assembly does my C turn into?
./rrm bin my_game                  # and what bits?
./rrm sim sockit my_game           # image from the board's VGA pins
./rrm fpga sockit my_game          # onto the FPGA
```

Everything generated (`.s`, `memfile.dat`, images) goes to `out/<name>/`,
which is not committed to git.

- [`template.c`](template.c) is a square bouncing in sync with the screen; it
  documents the available API in its comments.
- [`hello_asm.s`](hello_asm.s) is a program written straight in assembly (no C),
  to work at the instruction level.

Your editor will probably flag `color`, `wait_vsync` or `draw_rect` as
undeclared: it checks the file as standard C, but `ccrisc` compiles it together
with `lib/rrm.c` and knows its intrinsics.

For more ideas, see the examples in
[`compiler-c-risc/examples/`](../compiler-c-risc/examples/) and the exercises in
[`docs/05-exercises.md`](../docs/05-exercises.md).
