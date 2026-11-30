# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

A from-scratch RISC-V-inspired computer: a C compiler, an assembler, and a
single-cycle SoC in Verilog (CPU + command FIFO + GPU + VRAM + VGA). It runs
both in a Verilator + SDL2 simulator and on two Cyclone V boards, **Terasic
DE1-SoC** and **Arrow SoCKit**, via the Quartus projects in
[processor/boards/](processor/boards/). The output is pixels — in a window, or
on a VGA monitor.

The repo is set up as **teaching material**: students drive everything through
the root [`rrm`](rrm) script, write their own programs in
[`playground/`](playground/), and follow the guide in
[`docs/`](docs/README.md) (one doc per abstraction level, plus exercises).
Keep `rrm`, the docs and the board flow in sync when changing commands or paths.

Student-facing material is in **English**: `rrm` and its tools' output, the
root `README.md`, `PIPELINE.md`, `docs/`, the board and architecture READMEs,
and `playground/`. Comments inside the RTL, `.qsf`/`.sdc` and the compilers'
sources are still a mix of English and Spanish.

**The board is the target; the simulator is the test bench.** Both use the same
`top.v` with the same parameters, so a change verified in simulation is a change
verified for the board — but anything that only works in simulation (async
memory reads, `===`, combinational dividers, `x` in control words) is a bug.

Two subdirectories have their own, more detailed `CLAUDE.md` — read them before
touching either tool: [compiler-c-risc/CLAUDE.md](compiler-c-risc/CLAUDE.md)
(compiler internals) and
[compiler-risc-bin/CLAUDE.md](compiler-risc-bin/CLAUDE.md) (assembler/ISA
encoding). [PIPELINE.md](PIPELINE.md) is the end-to-end narrative and
[processor/docs/architecture/](processor/docs/architecture/README.md) has block
diagrams.

## The pipeline

```
game.c ──ccrisc──▶ game.s ──rrmasm──▶ memfile.dat ──$readmemb──▶ imem
                                                                   │
   CPU (RV32I+M, single-cycle) ──`color` instr──▶ FIFO ──▶ GPU ──▶ VRAM ──▶ VGA ──▶ SDL2 window
        ▲ lw 0x10000 (vsync bit) ──────────────────────────────────┘
```

Build-time (`ccrisc`, `rrmasm`, run once on your PC) and run-time (the Verilog
SoC, looping forever) are separate planes. `make` in [processor/](processor/)
rebuilds the *simulator*; the two compilers rebuild the *program*. Changing a C
program does **not** require rebuilding the simulator, and vice versa.

On the board this is different in one way that matters: the program is baked
into the FPGA's embedded memory at synthesis time, so changing a C program
**does** require re-running Quartus (`./rrm fpga <board> <prog>`, or
`make prog && make build && make program` in `processor/boards/<board>/`).

Program images live in three places, and updating one does not update the
others: `processor/memfile.dat` (tracked; what `make run` in `processor/`
loads), `out/<prog>/memfile.dat` (what `./rrm run` loads — it runs `Vtop` from
that directory, since `imem` reads `memfile.dat` relative to the cwd), and
`processor/boards/<board>/memfile.dat` + `.mif` (gitignored; `make prog`
creates them for the board sim and Quartus).

## Commands

The student-facing entry point wraps everything below (`./rrm help`). `<prog>`
is an example name, a `playground/` name, or a path to a `.c` or hand-written
`.s`; `<board>` is `de1soc` or `sockit`:

```bash
./rrm list                    # programs + instruction count
./rrm asm <prog>              # C -> asm, into out/<prog>/
./rrm bin <prog>              # asm -> memfile.dat, decoded field by field (tools/rrmdis.py)
./rrm run <prog>              # SDL simulator window
./rrm sim <board> <prog>      # pin-level board sim -> out/<prog>/frame_<board>.png
./rrm check <board>           # check_pins.py
./rrm prog|synth|program|fpga <board> [<prog>]   # Quartus flow (QUARTUS_BIN=... if not on PATH)
```

Manual end-to-end run, without the script:

```bash
cd compiler-c-risc     && make && ./build/ccrisc -o /tmp/game.s lib/rrm.c examples/dvd.c
cd ../compiler-risc-bin && make && ./build/rrmasm /tmp/game.s ../processor/memfile.dat
cd ../processor         && make run        # needs verilator + SDL2; opens the VGA window
```

Per-component:

```bash
# compiler (C -> RISC-V asm)
cd compiler-c-risc && make && make test      # `make test` compiles every examples/*.c

# assembler (asm -> 32-bit binary text)
cd compiler-risc-bin && make && make test    # assembles every examples/*.txt
./build/bin2hex ...                          # standalone binary->hex helper
./build/dat2mif memfile.dat memfile.mif 4096 # memfile -> Quartus MIF (make prog runs this)

# simulator
cd processor && make        # verilator builds obj_dir/Vtop
cd processor && make run
cd processor && make clean  # removes obj_dir/

# boards (same targets in processor/boards/de1soc and processor/boards/sockit)
make prog PROG=dvd    # or SRC=/abs/path.{c,s}; compile+assemble into memfile.dat/.mif
make sim              # headless board sim from the pins -> frame.ppm (no Quartus)
make check            # check_pins.py: top-level ports vs .qsf pin assignments
make build            # quartus_sh --flow compile   (QUARTUS_BIN=... optional)
make program          # common/program.sh: finds the FPGA in the JTAG chain, loads the .sof
```

Board layout: each `processor/boards/<board>/` holds only the wrapper
(`<board>_top.v`), `.qsf`/`.sdc`/`.qpf`, a `board.h` mapping its pin names for
the shared test bench, and a 3-line Makefile that includes
[`common/board.mk`](processor/boards/common/board.mk). Shared pieces live in
`common/`: `board.mk`, `tb_board.cpp` (ADV7123 emulator), `check_pins.py`
(expected device per top entity in its `DEVICES` table), `program.sh`. The
`.qsf` files reference the RTL as `../../top.v`.

There is **no unit-test framework anywhere**. `examples/` in each compiler is
the regression corpus and `make test` only checks that they compile/assemble
without error. Say so rather than claiming a change is "tested" because
`make test` passed.

Real verification is end-to-end, in increasing order of confidence:

- Build a program, run the simulator, look at the window.
- `./rrm sim <board> <prog>` (or `make prog && make sim` in a board dir):
  [tb_board.cpp](processor/boards/common/tb_board.cpp) instantiates the board wrapper,
  reconstructs a frame from the board's **VGA pins** rather than peeking at the
  `vram` array, and writes `frame.ppm`. This is the only way to catch VGA timing,
  pixel-doubling and sync-alignment bugs — the SDL harness reads `vram` directly
  and would show a correct picture even with the video output completely broken.
- [compiler-c-risc/examples/selftest_m.c](compiler-c-risc/examples/selftest_m.c)
  is a self-checking program for the RV32M units: it paints one green square per
  passing case, red per failure. Use this pattern for anything CPU-level — the
  machine has no other way to report a result.

## Hardware contracts (the reason the software is shaped this way)

Everything the compiler can emit is bounded by [processor/top.v](processor/top.v),
a single file holding every module (`risc`, `controller`, `datapath`, `alu`,
`regfile`, `instruction_fifo`, `gpu`, `vga_memory_interface`, `vga_controller`,
`dmem`, `imem`). The sizes are `top` **parameters**, defaulting to what fits the
DE1-SoC; the board wrapper passes the same values explicitly. Changing any of
these numbers means changing both sides — nothing checks that they agree:

| Contract | Value | Defined in |
|---|---|---|
| `memfile.dat` format | ASCII, one line per instruction, exactly 32 `'0'`/`'1'` chars, MSB first | `rrmasm` codegen ↔ `imem` `$readmemb` |
| `memfile.mif` | same image as MIF, `DEPTH` = `IMEM_WORDS` | `dat2mif` ↔ `imem` `ram_init_file` |
| Instruction memory | 4096 words | `IMEM_WORDS`, `INSTR_LIMIT` in ccrisc codegen |
| Data memory | 1024 words | `DMEM_WORDS`, `DATA_WORDS` in ccrisc codegen |
| GPU command FIFO | 64 entries; CPU stalls when full | `FIFO_DEPTH` |
| vsync peripheral | `lw` from `0x00010000` returns vsync in bit 0 | `top.v` address decode ↔ `wait_vsync()` intrinsic |
| `color` instruction | opcode `0000111`, 5 register fields (x,y,w,h,color) | `controller` ↔ `rrmasm` `FMT_COLOR` |
| GPU command word | 64-bit: `x[9:0] y[18:10] w[28:19] h[38:29] color[50:39]` | `datapath` ↔ `gpu` FSM |
| Framebuffer | 320×240, 12-bit RGB444 | `SCREEN_W`/`SCREEN_H`; `fill_screen`/clip constants in `lib/rrm.c` |
| VGA scan-out | 640×480@60, pixel clock 25 MHz, 800×525 total | `PIX_SCALE=2`, `vga_controller` |

Decoded ISA is the RV32I subset plus all of RV32M (`mul*`, `div[u]`, `rem[u]`)
plus `color`. There is **no `jalr` and no `auipc`** — hence no call stack, hence
ccrisc inlines every function and rejects recursion.

`rrmasm` accepts more than the hardware implements, and nothing warns about it:
`blt`/`bge`/`bltu`/`bgeu` are never taken (`BranchTaken` only handles `beq`/`bne`),
and `lb`/`lh`/`lbu`/`lhu`/`sb`/`sh` behave as full-word `lw`/`sw` (`dmem` ignores
`funct3`). Hand-written assembly must stick to what the `controller` decodes.

`mul` and `div`/`rem` are multi-cycle (1 and 33 cycles) and freeze the CPU via
`stall`, as does a full GPU command FIFO. `stall` gates the PC register, the
register-file write and the dmem write; `imem` holds its output. If you add
anything with side effects to the datapath, it must be gated by `stall` too.

## FPGA constraints on the RTL

The RTL has to stay synthesizable for Cyclone V, which rules out several things
that simulate fine. When editing `top.v`:

- **No async-read block memory.** Quartus M10K has no asynchronous read, so a
  `assign rd = RAM[a]` array becomes combinational logic. `imem` is synchronous
  and addressed with `PCNext` (not `PC`) so the instruction lands in the same
  cycle the PC takes that value — that is what keeps the CPU single-cycle
  without a fetch stage. `dmem` is deliberately async (a single-cycle `lw` needs
  the data in the same cycle) and therefore small enough to live in MLABs.
- **No `===`/`!==`**, and no `x` in anything that reaches a control signal —
  in hardware the synthesizer picks a value for the don't-care.
- **Quartus cannot read `$readmemb` files.** It only accepts MIF or Intel-HEX
  for memory initialization. `imem` therefore carries both: a
  `(* ram_init_file = "memfile.mif" *)` attribute for synthesis, and a
  `$readmemb` guarded by `` `ifdef RRM_SIM_INIT `` (defined only by the
  simulator makefiles). Keep both in sync — `dat2mif` generates the MIF.
- **Never name a parameter `INIT_FILE`.** Quartus treats that name as special
  and pushes its value as the init file onto *every* inferred memory in the
  module, including ones with no initialization of their own. The error blames
  the wrong memory (`vga_memory_interface|altsyncram` failing to elaborate on a
  file the VRAM never referenced). The program-image parameter is `PROG_FILE`
  for this reason.
- **No combinational multiply/divide in the datapath.** Both are sequential.
- Keep VRAM's read and write in *separate* `always` blocks: that's the simple
  dual-port pattern Quartus maps to M10K.
- The VRAM read is registered, so `rgb` trails its coordinates by one cycle;
  `top` delays `hsync`/`vsync`/`video_on` by one cycle to compensate. Touching
  one side without the other shifts the whole picture.

## Simulator harness notes

[processor/sim_main.cpp](processor/sim_main.cpp) has a compile-time switch
`PRESENT_ON_VSYNC` (currently `0`):

- `0` — fast preview, presents every `SIM_CYCLES_PER_FRAME` cycles; ignores
  real VGA timing, so programs relying on `wait_vsync()` animate at the wrong
  speed but you get tens of fps.
- `1` — accurate, one window frame per real vsync (800×525 = 420,000 simulated
  cycles). Use when validating `wait_vsync()`-paced programs.

The harness reads the `vram` array directly, so its window is *not* proof that
the video output works — see the testing note above.

The `--public-flat-rw` Verilator flag in the makefile is required: the harness
reads internal nets that `-O3` would otherwise inline away.

## Repo hygiene

SoCKit status: pins come from the SoCKit User Manual cross-checked against a
third-party `.qsf` (the clock pin `OSC_50_B3B`→`AF14` only from the latter). It
passes `make check` and the pin-level sim but has **not** been synthesized or
run on a physical board yet — say so rather than implying otherwise.

Build artifacts are ignored per directory
(`compiler-c-risc/`, `compiler-risc-bin/`, `processor/`, each board dir) plus a
small root `.gitignore` for `out/` and root-level `*.s`. A `.s` written to
`processor/` still shows up as untracked — send intermediates to `out/` or
elsewhere. `processor/memfile.dat` is the default program image and
is not ignored.
Code comments are a mix of English and Spanish — match the file you're editing.
Documentation is English.
