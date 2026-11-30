# 3. Simulation with Verilator

Verilator translates Verilog into C++ and compiles it: the result is a program
that behaves, cycle by cycle, like the hardware. There are **two** simulations
here, and they validate different things.

| | `./rrm run <prog>` | `./rrm sim <board> <prog>` |
|---|---|---|
| What it simulates | the SoC (`top`) | the whole board (`de1soc_top` / `sockit_top`) |
| Output | live SDL2 window | an image (PNG/PPM) of one frame |
| How it gets the picture | reads the `vram` array **from the inside** | rebuilds the frame from the **VGA pins** |
| Speed | tens of fps | ~1 minute per frame |
| What for | iterating quickly on your program | validating that the board would show **that** picture |
| Code | [`processor/sim_main.cpp`](../processor/sim_main.cpp) | [`processor/boards/common/tb_board.cpp`](../processor/boards/common/tb_board.cpp) |

## `./rrm run`: the windowed simulator

```bash
./rrm run dvd
```

The first time it builds the simulator (`processor/obj_dir/Vtop`, a minute or
two); after that it only recompiles your program. The simulator reads
`memfile.dat` from the current directory, and `rrm` runs it from
`out/<prog>/`, so each program keeps its own image.

**Changing the program doesn't rebuild the simulator** and changing the Verilog
doesn't recompile the program: they are two different things (the *hardware*
and the *software*). If you touch `top.v`, `rrm run` notices and rebuilds the
simulator by itself.

### Speed can fool you

[`sim_main.cpp`](../processor/sim_main.cpp) has a compile-time switch,
`PRESENT_ON_VSYNC`:

- `0` (default) — **fast preview**: refreshes the window every 60,000 cycles,
  ignoring the real scan. It looks smooth, but programs that use `wait_vsync()`
  move at a different speed than on the board.
- `1` — **accurate**: one window refresh per real `vsync` (800×525 = 420,000
  cycles). Slow (a few fps) but identical in pace to the board.

### This window doesn't prove the video works

The simulator reads the VRAM directly. If you broke the `vga_controller` (wrong
syncs, shifted pixels...), the window would still look perfect. That's what the
next simulation is for.

## `./rrm sim <board>`: the board seen from its pins

```bash
./rrm sim sockit tiles          # -> out/tiles/frame_sockit.png
```

The test bench instantiates the **board wrapper** (the same Verilog that goes
to Quartus), feeds it its 50 MHz clock and presses/releases `KEY[0]` as reset.
Then it **emulates the ADV7123 video DAC**: on every rising edge of `VGA_CLK` it
looks at `VGA_R/G/B` and `VGA_BLANK`, and from that it rebuilds 640×480 pixels.

When it finishes it prints:

```
lines=480  width=640  hsync-low cycles=50400
(expected: 480 lines of 640 px and 50400 hsync-low cycles)
```

50,400 = 525 lines × 96 horizontal-sync pulse cycles. If any of the three
numbers doesn't match, the scan is broken even if the picture looks "almost"
right.

This validates the clock divider, the reset, the RGB444→888 expansion, the sync
polarity and the *pixel doubling*: everything between the VRAM and the
connector. It's the best test there is **before** spending 5–10 minutes on a
synthesis.

`WARMUP` sets how many 50 MHz cycles run before capturing (default 1,500,000 ≈
30 ms ≈ 2 frames). To see an animated program further along in time:

```bash
WARMUP=20000000 ./rrm sim de1soc dvd
```

## Self-checking programs

The machine has no `printf`: the only output is the screen. The pattern for
verifying something in the CPU is a program that **computes, compares and
paints the result**:
[`examples/selftest_m.c`](../compiler-c-risc/examples/selftest_m.c) tests
multiplication and division by painting one green square per passing case and
a red one per failure.

```bash
./rrm sim de1soc selftest_m      # all green = the RV32M unit works
```

Use this pattern whenever you modify the CPU (see the [exercises](05-exercises.md)).

## Looking at the internal signals (waveforms)

Neither simulator dumps waveform files by default (it would slow the simulation
down a lot). To debug a specific module you can turn it on:

1. Add `--trace` to the `verilator` command line (in `processor/makefile`,
   variable `VFLAGS`).
2. In the simulator's `main`, create a `VerilatedVcdC`, attach it with
   `top->trace(tfp, 99)`, open it with `tfp->open("waves.vcd")` and call
   `tfp->dump(t)` after every `eval()`.
3. Limit the capture to a few thousand cycles (a frame is 420,000) and open the
   `.vcd` with **GTKWave**.

The [Verilator guide](https://verilator.org/guide/latest/) has the complete
example.

## Common problems

| Symptom | Likely cause |
|---|---|
| `SDL2 not found` when building | `libsdl2-dev` / `sdl2` or `pkg-config` is missing |
| Black screen in `rrm run` | the program doesn't paint anything yet (an infinite loop before drawing?) or you're seeing the fast preview before its first refresh |
| `rrm sim` says `ERROR: too few lines` | the VGA scan doesn't start: check changes in `vga_controller` or in the board wrapper |
| The `rrm sim` image comes out shifted by one pixel | the one-cycle alignment between the VRAM (registered read) and `hsync`/`vsync`/`video_on` in `top` is broken |
| The program "doesn't fit" | more than 4096 instructions: every function is copied at every call; call fewer times inside big loops, or simplify |
