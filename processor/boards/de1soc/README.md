# Retro RISC Machine on the DE1-SoC

Port of the SoC to the **Terasic DE1-SoC** (Cyclone V `5CSEMA5F31C6`). It only
uses the FPGA side: no HPS, no SDRAM, no DDR3. Everything fits in embedded
memory.

The RTL is the same [`../../top.v`](../../top.v); this folder only holds the pin
wrapper, the constraints and the Quartus project. The build logic (compiling the
program, simulating, checking pins, programming) is the shared one in
[`../common/`](../common/), shared with the [SoCKit](../sockit/README.md).

---

## Getting started

From the root of the repository:

```bash
./rrm sim   de1soc dvd   # (optional) frame from the pins -> out/dvd/frame_de1soc.png
./rrm check de1soc       # pins / device / revision
./rrm fpga  de1soc dvd   # compiles the program, synthesizes and programs
```

Or, from this folder, with make:

```bash
make prog PROG=dvd     # compiles the program and leaves memfile.dat/.mif here
make sim               # (optional) simulates the board and dumps frame.ppm
make build             # synthesizes (quartus_sh --flow compile)
make program           # loads the .sof over USB-Blaster II
```

Plug a monitor into the board's VGA port. `KEY[0]` is reset. `LEDR[7:0]` count
frames: if they blink, the VGA scan is running even if the screen stays black —
that separates "no video" from "the program doesn't draw".

Available programs: `./rrm list` (or any `.c`/`.s` with `make prog SRC=path`).

> Changing the program means re-synthesizing: the image is initialized
> **inside** the FPGA's embedded memory. `make prog && make build && make program`.

### `make sim` — validate before spending a synthesis

[`tb_board.cpp`](../common/tb_board.cpp) instantiates `de1soc_top` in
Verilator, drives `CLOCK_50` and `KEY` like the board does, and **emulates the
ADV7123 DAC**: it samples `VGA_R/G/B` on the rising edge of `VGA_CLK` and uses
`VGA_BLANK_N` to know which pixel is visible. It rebuilds a full frame from the
*pins* and dumps it to `frame.ppm`.

This is different from the SDL simulator in `processor/`, which reads the
`vram` array from the inside: that one would show a correct picture even with
the VGA scan broken. The one here validates timing, pixel doubling, sync
polarity and the RGB444→888 expansion. A good frame gives 480 lines of 640 px
and 50,400 cycles of `hsync` low (525 lines × 96).

---

## The resulting machine

| Resource | Value | FPGA cost |
|---|---|---|
| Framebuffer | 320×240, RGB444 | 921,600 b → ~90 M10K |
| VGA output | 640×480@60 (pixel doubling ×2) | — |
| Instruction memory | 4096 words × 32 b | 131,072 b → ~13 M10K |
| Data memory | 1024 words × 32 b | 32,768 b → MLAB |
| GPU command FIFO | 64 × 64 b | 4,096 b → ~1 M10K |
| System clock | 25 MHz (CLOCK_50 / 2) | — |
| **Total embedded memory** | | **1,055,936 b = 26%** (132 of 397 M10K) |

Measured with Quartus 18.0 Standard on the 5CSEMA5F31C6 (Fitter, without the
board wrapper, which adds ~20 registers):

```
Logic utilization (ALMs)  :  3,123 / 32,070  ( 10 % )
Total registers           :  1,422
Total block memory bits   :  1,055,936 / 4,065,280  ( 26 % )
Total RAM Blocks          :  132 / 397  ( 33 % )
Total DSP Blocks          :  3 / 87  (  3 % )
Total PLLs                :  0 / 6
Fmax (Slow 1100mV 85C)    :  58.49 MHz
```

**Fmax 58.49 MHz against the 25 MHz the design needs: 2.3× margin** (critical
path 17.1 ns out of the 40 ns available).

The `color` instruction and the `memfile.dat` format are unchanged from the
simulator: the only difference is that the screen is 320×240 instead of
640×480.

---

## What had to change from the original design

The design was originally meant for simulation, and several things that work
there are not synthesizable or don't fit. The changes are in `../../top.v` and
also apply to the simulator, so both are the same machine:

**Memory (it didn't fit: ~6.9 Mbit against 3.97 available)**

- The 640×480×12 framebuffer (3.69 Mbit) becomes 320×240×12 (0.92 Mbit) and is
  scaled ×2 when scanning out. The *scan* resolution is still 640×480.
- `imem` goes from 65536 down to 4096 words and, above all, becomes
  **synchronous-read**: the Cyclone V M10K has no asynchronous read, so the
  previous version wouldn't have mapped to block RAM and would have ended up as
  combinational logic. It's addressed with `PCNext` instead of `PC`, so the
  instruction is valid in the same cycle the PC takes that value and the CPU
  **stays single-cycle** (no pipeline stage was added).
- `dmem` goes down to 1024 words and deliberately keeps its asynchronous read
  (the single-cycle CPU needs the data in the same cycle): Quartus maps it to
  MLAB.
- The command FIFO goes from 16384 down to 64 entries.

**Timing**

- The 32-bit divider was **combinational** (`a / b` in a single pass), which on
  an FPGA expands to 32 chained levels of subtract+mux. It is now sequential:
  33 cycles, freezing the CPU with `stall`.
- The multiplier instantiated **three** 64-bit products (ss, uu, su). It's now
  a single 33×33 product with an output register: 1 stall cycle, and the
  critical path no longer goes through the DSP.

**Correctness on real hardware**

- `assign Up = (ImmSrc === 3'b011)` used `===`, which is **not synthesizable**.
  `lui` is now decoded from the opcode.
- The decoder's `default` assigned `12'bxxxx…`. In simulation that doesn't
  matter, but on the FPGA it lets synthesis choose `RegWrite`/`MemWrite`: a
  garbage word could write memory. It is now an explicit NOP.
- GPU commands were **silently lost** when the FIFO filled up
  (`fifo_wr_en = is_video_cmd && !full`). Now the CPU freezes and retries,
  which is exactly what allows shrinking the FIFO to 64 entries without losing
  drawings.
- The VRAM read is registered (mandatory for M10K), so the color comes out one
  cycle after its coordinates: `hsync`/`vsync`/`video_on` are delayed by the
  same amount so the DAC receives everything aligned.

---

## Clocks

640×480@60 asks for 25.175 MHz. Here **25.000 MHz are generated by dividing
CLOCK_50 by 2 with a flip-flop** — 0.7% error, within any VGA monitor's
tolerance, and it avoids having to generate Quartus IP for the project to
compile as is.

If you want exactness, replace `clk25` in [`de1soc_top.v`](de1soc_top.v) with
the output of an ALTPLL at 25.175 MHz. Nothing else needs to change: the SoC
only needs its clock to *be* the pixel clock (`VGA_DIV=1`).

`VGA_CLK` is output inverted so that the ADV7123's sampling edge falls in the
middle of the pixel instead of on the data transition.

---

## If timing doesn't close

With the configuration here it **shouldn't happen**: measured, there's 2.3×
margin.

If you see negative slack, the first thing to rule out is a **missing `.sdc`**:
without constraints Quartus assumes a 1 GHz clock and everything fails by
~16 ns. Check that the `.qsf` has its `set_global_assignment -name SDC_FILE`
and that the Timing Analyzer report lists `clk25` with a 40 ns period, not a
1.000 ns clock.

If the problem is real (because you raised the resolution or the clock), in
order of payoff:

1. **`dmem` down to 512 words.** It's an asynchronous read on MLAB; its output
   mux grows with depth and is usually the worst path. Also adjust
   `DATA_WORDS` in `compiler-c-risc/src/codegen.c`.
2. **Remove `mulh`/`mulhsu`/`mulhu`** from the `multiplier` in `../../top.v` and
   keep only the low 32 bits: the compiler never emits them (`*` generates a
   plain `mul`) and the product goes from 33×33 to 32×32.
3. **Drop to 12.5 MHz** by dividing CLOCK_50 by 4 and setting `VGA_DIV=2`. The
   pixel clock stays 25 MHz; only the CPU gets slower.

---

## Memory initialization

**Quartus can't read the `$readmemb` format.** It only accepts MIF or
Intel-HEX; if you give it the text binary it answers:

```
Error (113025): Missing syntax END in the Memory Initialization File "memfile.dat"
Critical Warning (127002): Can't read Memory Initialization File or
                           Hexadecimal (Intel-Format) File memfile.dat
```

That's why `imem` in [`../../top.v`](../../top.v) loads the image through **two
paths**, one per tool:

```verilog
(* ram_init_file = "memfile.mif" *) reg [31:0] RAM [0:WORDS-1];  // Quartus

`ifdef RRM_SIM_INIT
    initial $readmemb(PROG_FILE, RAM);                           // Verilator/ModelSim
`endif
```

`RRM_SIM_INIT` is defined only by the simulator (`-DRRM_SIM_INIT` in the
makefiles), never by Quartus, so each tool only sees its own path. `make prog`
generates both files (`memfile.dat` and `memfile.mif`) from the same binary.

### Don't name a parameter `INIT_FILE`

This took four compilations to rule out, so it's written down:

**Quartus treats a parameter named `INIT_FILE` as special and propagates its
value as the initialization file to EVERY memory inferred inside the module** —
including those with no initialization of their own. The symptom doesn't point
to the cause:

```
Error (113025): Missing syntax END in the Memory Initialization File "memfile.dat"
Error (12154): Can't elaborate inferred hierarchy
  "top:soc|vga_memory_interface:my_vram|altsyncram:vram_rtl_0|..."
```

Look at who fails: the **VRAM**, which has no `$readmemb` nor any attribute.
Quartus was feeding it the `memfile.dat` from `top`'s `INIT_FILE` parameter.
That's why the parameter is now called `PROG_FILE`: removing the `$readmemb`,
clearing the `db/` cache and removing the `TEXT_FILE` from the `.qsf` changed
nothing; renaming the parameter did.

The `.mif` `DEPTH` must match `IMEM_WORDS`, or Quartus rejects the
initialization. If you change one, change the other (`IMEM_WORDS` in
[`../common/board.mk`](../common/board.mk)).

---

## The pins

The assignments in [`de1soc.qsf`](de1soc.qsf) are those of Terasic's *golden
top* for the DE1-SoC. **Compare them against the `DE1_SoC.qsf` from your board
revision's System CD before programming**: if any of them doesn't match,
Terasic's wins. The VGA, `KEY`, `SW`, `LEDR` and `CLOCK_50` pins are stable
across revisions, but checking takes a minute and avoids a short circuit.

`make check` ([`check_pins.py`](../common/check_pins.py)) checks that the
`.qsf` and the top level agree and, after synthesizing, that the Fitter put
every signal on its pin.

Unused pins are left high-impedance
(`RESERVE_ALL_UNUSED_PINS "AS INPUT TRI-STATED"`) because the DE1-SoC shares
banks with the HPS and other peripherals.
