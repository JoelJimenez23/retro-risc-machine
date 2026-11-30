# Project pipeline — Retro RISC Machine

How everything flows, end to end: from a C program to pixels on the monitor.
Use it as a map for evaluating the next phases.

Visual diagrams of each block are in
[`processor/docs/architecture/`](processor/docs/architecture/README.md).

---

## Overview: two planes

The system has **two stages** that must not be confused:

```
  BUILD PLANE (on your PC, once)                   RUN PLANE (hardware/sim, in a loop)
  ──────────────────────────────────────────      ──────────────────────────────────────────
  game.c ─ccrisc─▶ game.s ─rrmasm─▶ memfile.dat ─▶ CPU ─▶ GPU ─▶ VRAM ─▶ VGA ─▶ monitor
        (compile)         (assemble)    (image)      └──────── repeats at 60 Hz ─────────┘
```

- **Build**: C tools that translate your program into a binary
  (`memfile.dat`). It happens once, on your machine.
- **Run**: the Verilog SoC runs that binary forever. That's what gets simulated
  with Verilator (or synthesized onto an FPGA / silicon).

`make` (in `processor/`) rebuilds the **simulator**; `ccrisc + rrmasm` rebuild
the **program**. They are different things.

---

## 1. Overall pipeline (end-to-end)

```
┌───────────┐   ccrisc     ┌───────────┐   rrmasm     ┌─────────────┐  $readmemb   ┌──────┐
│  game.c   │ ───────────▶│  game.s   │ ───────────▶│ memfile.dat │ ──────────▶ │ imem │
│ (C subset)│  compiler    │ (RISC-V   │  assembler   │ (binary     │   at startup │      │
└───────────┘              │  asm)     │              │  32b/line)  │              └──┬───┘
                           └───────────┘              └─────────────┘                 │ Instr
                                                                                      ▼
                    ┌──────────────────────────────── SoC (top.v) ──────────────────────────┐
                    │  CPU RV32I ─(color instr)▶ FIFO ─▶ GPU ─▶ VRAM ◀─reads─ VGA ─▶ RGB│
                    │      ▲  lw 0x10000 (vsync)                        └─ hsync/vsync      │
                    └──────┴────────────────────────────────────────────────────────────────┘
                                                                                     ▼
                                                                                  monitor
```

Artifacts and owners:

| Stage | Input | Tool / module | Output |
|-------|-------|---------------|--------|
| Compile | `game.c` | `compiler-c-risc/ccrisc` | `game.s` (RISC-V asm) |
| Assemble | `game.s` | `compiler-risc-bin/rrmasm` | `memfile.dat` (binary) |
| Load | `memfile.dat` | `imem` (`$readmemb`) | instructions in memory |
| Execute | instructions | `risc` (CPU) | writes to `dmem` + `color` commands |
| Draw | `color` commands | `FIFO → GPU → VRAM` | 320×240 framebuffer |
| Display | framebuffer | `VGA controller` | `hsync/vsync/rgb` → monitor |

Visual diagram: [`00_global.png`](processor/docs/architecture/00_global.png).

---

## 2. Internal pipelines

### 2.1 `ccrisc` compiler (C → asm)

```
game.c ─▶ lexer ─▶ parser (AST) ─▶ codegen (+ symbols) ─▶ game.s
          tokens    functions/       expressions →           RISC-V text
                    statements/      registers/labels
                    expressions
```

- **lexer**: characters → tokens.
- **parser**: recursive descent + precedence climbing → tree (functions,
  statements, expressions).
- **symbols**: assigns variables to registers and arrays to data memory (by
  scope).
- **codegen**: walks the AST and emits asm. Functions are *inlined* (there is no
  `jalr`); `* / %` use the hardware RV32M unit. Only 3 intrinsics touch hardware
  (`color`, `wait_vsync`, `halt`); everything else (`draw_rect`, `pixel`,
  `line`, …) lives in the C library [`lib/rrm.c`](compiler-c-risc/lib/rrm.c),
  compiled together with the program.

Details in [`compiler-c-risc/README.md`](compiler-c-risc/README.md).

### 2.2 `rrmasm` assembler (asm → binary)

```
game.s ─▶ lexer ─▶ parser ─▶ codegen (2 passes) ─▶ memfile.dat
                              1) assigns a PC to every label
                              2) encodes every instruction into 32 bits
```

Output format: one instruction per line, 32 `'0'/'1'` characters (what
`$readmemb` reads). Details in [`compiler-risc-bin/README.md`](compiler-risc-bin/README.md).
[`tools/rrmdis.py`](tools/rrmdis.py) goes the other way: it decodes a
`memfile.dat` field by field (`./rrm bin <prog>`).

### 2.3 Single-cycle RV32I CPU (everything in 1 cycle)

It's not a classic pipelined design: **every instruction completes in one
cycle**. The "internal flow" is combinational within the cycle:

```
  PC ─▶ imem ─▶ [decode: controller] ─▶ regfile ─▶ ALU / extend ─▶ dmem ─▶ writeback
   ▲                                                                            │
   └──────────────── PC update (PC+4 or PC+imm, depending on PCSrc) ◀───────────┘
```

- **fetch**: `PC` indexes `imem` → `Instr` (in practice `imem` is synchronous
  and addressed with `PCNext`, so the instruction is ready when the PC changes).
- **decode**: `controller` looks at opcode/funct → control signals.
- **execute**: `regfile` reads rs1/rs2; the `ALU` operates (with `extend` for
  immediates).
- **memory**: `dmem` (or the `0x10000` peripheral) for `lw`/`sw`.
- **writeback**: `mux3` picks ALU / memory / PC+4 and writes `rd`.
- **PC update**: next PC (branch/jump fixed: beq/bne really compare).

Visual diagram: [`01_cpu.png`](processor/docs/architecture/01_cpu.png).

### 2.4 Video pipeline (at run time)

Two concurrent flows over the VRAM:

```
  WRITE (when the program draws):
    CPU (color instr) ─g_instr[63:0]─▶ FIFO ─cmd─▶ GPU (FSM) ─▶ VRAM[y*320+x] = color

  READ (always, 60 times per second):
    VGA (h_count,v_count) ─x,y─▶ VRAM ─rgb─▶ monitor
```

- The **GPU** is an `IDLE→SETUP→PAINT` FSM that rasterizes a rectangle pixel
  by pixel.
- The **FIFO** decouples the CPU (fast, bursty) from the GPU (1 pixel/cycle).
- The **VRAM** is dual-port: the GPU writes, the VGA reads, without colliding.

Diagrams: [`02_gpu.png`](processor/docs/architecture/02_gpu.png),
[`03_fifo.png`](processor/docs/architecture/03_fifo.png),
[`05_vram.png`](processor/docs/architecture/05_vram.png).

### 2.5 Sync loop (vsync)

```
  VGA ─vsync─▶ peripheral 0x10000 ─lw─▶ CPU: wait_vsync()
                                          │
   game loop:  wait_vsync() ─▶ erase ─▶ move ─▶ draw ─▶ (repeat)
               └──────────────── 1 iteration per frame (60 Hz) ─────────┘
```

`wait_vsync()` reads the memory-mapped vsync bit and waits for its edge, so the
loop advances **one step per real frame**. Diagram:
[`04_vga.png`](processor/docs/architecture/04_vga.png).

---

## 3. Numbers and contracts

| Resource | Value |
|----------|-------|
| ISA | RV32I (subset) + **RV32M** (mul/div) + `color` (custom) |
| Instruction memory (`imem`) | 4096 words × 32 bit (parameter `IMEM_WORDS`) |
| Data memory (`dmem`) | 1024 words × 32 bit (parameter `DMEM_WORDS`) |
| vsync peripheral | address `0x00010000` (read only) |
| Framebuffer (`vram`) | 320 × 240 × 12 bit (RGB444) = 76,800 px |
| GPU command (`g_instr`) | 64 bit: `x[9:0] y[18:10] w[28:19] h[38:29] color[50:39]` |
| Drawing range | x:0..319, y:0..239, w/h: size-1, color: `0xRGB` |
| VGA | 640×480@60, 25 MHz pixel clock, 800×525 total (pixel doubling ×2) |
| Command FIFO | 64 × 64 bit, first-word fall-through (the CPU freezes when full) |

Each number lives on both sides (the Verilog parameters and the compiler
constants) and **nothing checks that they agree**: change both.

---

## 4. Current status and next phases (to evaluate)

**Working today (verified in simulation):**
- Complete C → asm → binary toolchain.
- Single-cycle RV32I CPU with fixed branches and `x0` hard-wired to zero.
- GPU + 320×240 VRAM scaled ×2 to 640×480; the whole screen fills without gaps.
- vsync peripheral + `wait_vsync()` → frame-synchronized animation.
- Bouncing DVD example (fast version and synchronized version).
- **Real FPGA target**: Quartus project for the Terasic DE1-SoC in
  [`processor/boards/de1soc/`](processor/boards/de1soc/README.md), ~26% of the
  Cyclone V's embedded memory. The RTL is the same, parameterized.
- **Second board**: Arrow SoCKit in
  [`processor/boards/sockit/`](processor/boards/sockit/README.md), same SoC and
  same flow (verified in pin-level simulation; not yet tested on a board).
- **Student flow**: `./rrm` at the root and the guide in [`docs/`](docs/README.md).

**Known limitations (candidates for next phases):**
- **Input**: no keyboard or buttons yet → next memory-mapped peripheral (same
  pattern as vsync, e.g. `0x10004`). On both boards `KEY` and `SW` already reach
  the board wrapper; only the decoder and the intrinsic are missing.
- **Resolution**: 320×240 is what fits comfortably in M10K. Going back to
  640×480 on real hardware would need either external RAM (the board's SDRAM)
  or a **tiles + sprites + palette** engine (more "retro", fits in BRAM).
- **Real boot**: today the program is initialized inside the embedded memory
  (`$readmemb`/`.mif`), so changing the program means re-synthesizing. A
  **UART/JTAG loader** would avoid that.
- **CPU**: simple single-cycle. `jalr`/`auipc` are missing (hence inlining);
  `blt`/`bge`/`bltu`/`bgeu` are accepted by the assembler but never taken; the
  compiler has no pointers/structs. `mul`/`div` exist but are multi-cycle and
  freeze the CPU (1 and 33 cycles).
- **Sound**: none (another future memory-mapped peripheral).

**Blocks already ready to reuse** in those phases: the memory-mapped peripheral
pattern (address decode + `ReadData` mux), the generic FIFO, and the memory
interface behind modules (lets you change the VRAM implementation without
touching the CPU/GPU).
