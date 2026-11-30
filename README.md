# Retro RISC Machine

A complete computer built from scratch, to **see how every level of
abstraction works on the inside**: from a C program to the pixels on a VGA
monitor, through assembly, machine code, the CPU microarchitecture and the pins
of an FPGA.

- **`ccrisc`** — compiler from a C subset to RISC-V assembly.
- **`rrmasm`** — assembler to 32-bit machine code.
- **Verilog SoC** — single-cycle RV32I + RV32M CPU, command FIFO, GPU, 320×240
  VRAM and 640×480 VGA output, all in one file
  ([`processor/top.v`](processor/top.v)).
- **Two ways to run it** with the same Verilog: simulated with **Verilator**, or
  synthesized with **Quartus** onto a **DE1-SoC** or a **SoCKit** (Cyclone V).

```
 game.c ─ccrisc─▶ game.s ─rrmasm─▶ memfile.dat ─▶ CPU ─color─▶ FIFO ─▶ GPU ─▶ VRAM ─▶ VGA ─▶ monitor
                                                  ▲                                    │
                                                  └──────────── vsync ─────────────────┘
```

## Get started in 5 minutes

You need `gcc`, `make`, `python3`, Verilator and SDL2
([installation](docs/01-installation.md)).

```bash
./rrm list                  # available programs
./rrm run dvd               # simulator window: a bouncing logo
./rrm asm rect              # the assembly generated from examples/rect.c
./rrm bin rect              # the same program in bits, field by field
./rrm sim sockit tiles      # simulates the BOARD and rebuilds the picture from its pins
./rrm fpga sockit dvd       # onto the FPGA (needs Quartus and the board)
```

Your code goes in [`playground/`](playground/README.md): copy `template.c` and
run it by name (`./rrm run my_game`). Hand-written assembly (`.s`) works too.

## Documentation

| | |
|---|---|
| [**Guide (`docs/`)**](docs/README.md) | Entry point: project map and learning path |
| [1. Installation](docs/01-installation.md) | Tools, Quartus, USB-Blaster permissions |
| [2. Abstraction levels](docs/02-abstraction-levels.md) | One pixel followed from the line of C to the VGA pins |
| [3. Simulation](docs/03-simulation.md) | The two simulations and what each one validates |
| [4. FPGA](docs/04-fpga.md) | DE1-SoC and SoCKit with Quartus |
| [5. Exercises](docs/05-exercises.md) | Exercises per level, from C to Verilog |
| [PIPELINE.md](PIPELINE.md) | The whole flow and the contracts between the pieces |
| [Diagrams](processor/docs/architecture/README.md) | CPU, GPU, FIFO, VGA, VRAM |
| [Compiler](compiler-c-risc/README.md) · [Assembler](compiler-risc-bin/README.md) | Language and ISA reference |
| [DE1-SoC](processor/boards/de1soc/README.md) · [SoCKit](processor/boards/sockit/README.md) | Board details |

## Layout

```
rrm                     the command for everything (./rrm help)
playground/             your programs
docs/                   the guide
compiler-c-risc/        C → assembly          (examples/, lib/rrm.c)
compiler-risc-bin/      assembly → binary     (rrmasm, dat2mif, bin2hex)
tools/rrmdis.py         binary → assembly, field by field
processor/top.v         the whole SoC
processor/sim_main.cpp  windowed simulator (Verilator + SDL2)
processor/boards/       one folder per board + shared flow (Quartus, test bench, pins)
out/                    what ./rrm generates (ignored by git)
```

## The machine

| | |
|---|---|
| ISA | RV32I (subset) + RV32M + `color` (custom GPU instruction) |
| CPU | single-cycle, 25 MHz; `mul` 1 stall cycle, `div`/`rem` 33 |
| Memory | 4096 instructions, 1024 data words |
| Video | 320×240 RGB444 framebuffer, 640×480@60 VGA scan (each pixel ×2) |
| I/O | `lw 0x00010000` → vsync bit |

There is no `jalr`: the compiler copies every function at its call site (no
stack, no recursion). The limits and the reasons behind them are in
[PIPELINE.md](PIPELINE.md#3-numbers-and-contracts).

## References

- Harris & Harris — *Digital Design and Computer Architecture: RISC-V Edition*
- Patterson & Hennessy — *Computer Organization and Design: RISC-V Edition*
- *The RISC-V Instruction Set Manual, Volume I: Unprivileged ISA*

## Author

Joel Jimenez — Computer Science @ UTEC
