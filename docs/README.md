# Retro RISC Machine — Guide

A complete computer built from scratch, designed to be **opened up**: a C
compiler, an assembler and a Verilog SoC (RISC-V CPU + GPU + VGA) that runs
both in simulation (Verilator) and on a real FPGA (DE1-SoC or SoCKit). The
result is pixels on a monitor, and every pixel can be traced back to the line
of C that asked for it.

## Where to start

| # | Document | What for |
|---|----------|----------|
| 1 | [Installation](01-installation.md) | Get your PC ready: compilers, Verilator, SDL2, Quartus, USB-Blaster |
| 2 | [Abstraction levels](02-abstraction-levels.md) | **The heart of the guide.** One program followed level by level, from C to pixels |
| 3 | [Simulation with Verilator](03-simulation.md) | The two simulations, what each one validates, how to debug |
| 4 | [FPGA with Quartus](04-fpga.md) | Taking it to the DE1-SoC or the SoCKit |
| 5 | [Exercises](05-exercises.md) | Exercises per level, from "change a color" to "add an instruction" |

References worth keeping at hand:

- [`PIPELINE.md`](../PIPELINE.md) — the whole flow in a single document.
- [Architecture diagrams](../processor/docs/architecture/README.md) — one
  diagram per block (CPU, GPU, FIFO, VGA, VRAM).
- [`ccrisc`'s C language](../compiler-c-risc/README.md) — what C the compiler
  accepts and why.
- [`rrmasm` assembler](../compiler-risc-bin/README.md) — syntax and encoding of
  every instruction.
- Boards: [DE1-SoC](../processor/boards/de1soc/README.md) ·
  [SoCKit](../processor/boards/sockit/README.md).

## The map

```
 LEVEL                    WHAT IT IS                     WHERE IT LIVES                     HOW YOU LOOK AT IT
 ──────────────────────── ────────────────────────────── ────────────────────────────────── ────────────────────────
 C program                game.c                         playground/, compiler-c-risc/examples/   your editor
   │ ccrisc (compiler)    lexer → parser → codegen       compiler-c-risc/src/
 RISC-V assembly          game.s                         out/<prog>/<prog>.s                ./rrm asm <prog>
   │ rrmasm (assembler)   2 passes: labels, bits         compiler-risc-bin/src/
 Machine code             memfile.dat (32 bits/line)     out/<prog>/memfile.dat             ./rrm bin <prog>
   │ $readmemb / .mif
 Microarchitecture        single-cycle CPU, GPU, VGA     processor/top.v                    ./rrm run <prog>
   │ Verilator / Quartus
 Board                    pins, clocks, video DAC        processor/boards/<board>/          ./rrm sim <board> <prog>
   │ USB-Blaster
 FPGA + monitor           the same design, in silicon    —                                  ./rrm fpga <board> <prog>
```

Everything is driven by a single script, [`rrm`](../rrm), at the root of the
repository (`./rrm help`).

## Repository layout

```
retro-risc-machine/
├── rrm                      ← the students' command (./rrm help)
├── playground/              ← YOUR programs (.c or .s); template.c to get started
├── docs/                    ← this guide
├── compiler-c-risc/         ← level 1→2: C → assembly compiler (ccrisc)
│   ├── examples/            ←   example programs (and regression corpus)
│   └── lib/rrm.c            ←   graphics library: draw_rect, line, fill_triangle...
├── compiler-risc-bin/       ← level 2→3: assembly → binary (rrmasm, dat2mif)
├── tools/rrmdis.py          ← level 3→2: teaching disassembler (field by field)
├── processor/               ← level 4: the hardware
│   ├── top.v                ←   the WHOLE SoC in one file: CPU, GPU, FIFO, VRAM, VGA
│   ├── sim_main.cpp         ←   windowed simulator (Verilator + SDL2)
│   ├── docs/architecture/   ←   diagrams
│   └── boards/              ← level 5: one folder per board
│       ├── common/          ←   shared flow (Makefile, test bench, pin checker)
│       ├── de1soc/          ←   Terasic DE1-SoC
│       └── sockit/          ←   Arrow SoCKit
└── out/                     ← what ./rrm generates (not committed)
```

The three pieces are independent and can be studied separately: the compiler
knows nothing about Verilog, and the hardware only sees a file of bits. The
**contract** between them is written down in
[PIPELINE.md §3](../PIPELINE.md#3-numbers-and-contracts): if you change a
number on one side (a memory size, an instruction format) you have to change it
on the other, because nothing checks it automatically.
