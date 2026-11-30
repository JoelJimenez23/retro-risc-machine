# Retro RISC Machine — C compiler (`ccrisc`)

A small compiler, written in C, that translates a **C subset** into RISC‑V
assembly text for the sibling assembler
[`rrmasm`](../compiler-risc-bin/README.md). It is meant for writing games and
graphics demos for the project's Verilog SoC (`../processor`, a Verilator +
SDL2 build with CPU + GPU + VGA) and its `color` GPU instruction.

```
  game.c  ──ccrisc──▶  game.s  ──rrmasm──▶  memfile.dat  ──▶  SoC (CPU/GPU/VGA)
```

The language is deliberately shaped by what the hardware can do: **≤ 4096
instructions** of program memory, **1024 words** of data memory, and no `jalr`
(so functions are *inlined*, not called). Multiply and divide use the hardware
RV32M unit.

---

## Build

Requires a C11 compiler and `make`.

```bash
make            # builds build/ccrisc
make test       # compiles every examples/*.c to build/<name>.s
make clean
```

## Usage

```bash
./build/ccrisc [-o out.s] <in1.c> [in2.c ...]     # default output: stdout
```

Multiple input files are compiled as **one translation unit** — that is how
libraries work: compile the standard library `lib/rrm.c` (which defines
`draw_rect`, `pixel`, `line`, …) together with your program. Only functions
reachable from `main()` are emitted, so unused library functions cost nothing.

End‑to‑end, from C to real pixels on the SoC (needs `verilator` + SDL2):

```bash
./build/ccrisc -o tiles.s lib/rrm.c examples/tiles.c
../compiler-risc-bin/build/rrmasm tiles.s ../processor/memfile.dat
cd ../processor && make run          # Verilator + SDL2 VGA window
```

---

## The language

A pragmatic subset of C — enough for real programs, nothing the CPU can't run.

### Types & storage

| Kind                | Where it lives            | Notes                              |
|---------------------|---------------------------|------------------------------------|
| `int` scalar        | a register                | up to 14 live scalars at once      |
| `int a[N];`         | data memory (vector)      | row of `N` words                   |
| `int m[H][W];`      | data memory (matrix)      | row‑major, `m[y][x]`               |

All arrays together must fit in the 1024‑word data memory.

### Functions

```c
int add(int a, int b) { return a + b; }
void main(void) { ... }
```

`main` is the entry point. Every other function is **inlined** at its call
site (the CPU has no call stack), so recursion is rejected. Both `int`‑ and
`void`‑returning functions are supported, with value parameters.

### Statements & expressions

- Declarations, assignment, `{ }` blocks.
- `if` / `else`, `while`, `for`.
- `return [expr];`
- Operators: `+ - * / %`, `& | ^ ~`, `<< >>`, `< > <= >= == !=`, `&& || !`,
  unary `-`. `* / %` use the hardware RV32M unit; comparisons yield `0`/`1`.
- Integer literals in decimal or `0x` hex.

### Intrinsics vs. library

Only three things are built into the compiler — the ones that touch hardware
directly and can't be written in plain C:

```c
color(x, y, w, h, c);   // emits the GPU `color` instruction (the raw primitive)
wait_vsync();           // syscall-like: blocks until the next display frame
halt();                 // jump into the program's endless halt loop
```

The `color` primitive drives the 320×240 framebuffer (scanned out as
640×480 VGA, each pixel doubled):

- `x`: 0…319, `y`: 0…239 (top‑left origin)
- `w`, `h`: rectangle size minus one (so `w=39` paints 40 px wide); up to 1023
- `c`: 12‑bit **RGB444**, i.e. `0xRGB` (e.g. `0xF00` red, `0x0F0` green)

Everything else is an ordinary C function in the **standard library**
[`lib/rrm.c`](lib/rrm.c) — `draw_rect`, `pixel`, `hline`, `vline`,
`fill_screen`, `line` (Bresenham), `iabs` — or a function you write yourself.
Compile the library together with your program (see *Usage*).

Falling off the end of `main` also drops into the halt loop, so a program that
just paints and stops needs no explicit `halt()`.

---

## Example

```c
// examples/tiles.c — a 2x4 tile map drives which color each cell is painted.
void main(void) {
    int map[2][4];
    int r; int c;

    for (r = 0; r < 2; r = r + 1)
        for (c = 0; c < 4; c = c + 1)
            map[r][c] = ((r + c) & 1) * 200 + 36;     // checkerboard

    for (r = 0; r < 2; r = r + 1)
        for (c = 0; c < 4; c = c + 1)
            draw_rect(c * 16, r * 16, 15, 15, map[r][c]);
}
```

More under [`examples/`](examples/): `rect.c`, `gradient.c`, `tiles.c`,
`bounce.c`.

---

## How it maps to the machine

| C construct            | Emitted RISC‑V                                        |
|------------------------|-------------------------------------------------------|
| scalar variable        | a saved/temp register                                 |
| `a[i]` / `m[y][x]`      | address = `base + (y*W + x)*4`, then `lw`/`sw`         |
| `x < y` (in `if`/loop) | `slt` into a temp, then `beq …, zero, …`               |
| `if/else`, `while`,`for`| `beq`/`j` with generated `Ln:` labels                 |
| `draw_rect(...)`        | load 5 args into `a0..a4`, then `color a0,…,a4`        |
| calling `f(...)`        | inline `f`'s body with fresh registers                |

The compiler reports the instruction count and warns if a program exceeds the
SoC's 4096‑instruction memory.

### Registers

- `t0..t6` — expression temporaries (evaluation scratch).
- `a0..a4` — argument scratch for the `color` instruction.
- `s1`, `a5..a7`, `s2..s11` — the 14 scalar‑variable slots.
- `zero`, `ra`, `sp`, `gp`, `tp`, `fp` — reserved.

---

## Project layout

```
compiler-c-risc/
├── Makefile
├── include/            # public headers
│   ├── lexer.h         # tokenizer
│   ├── ast.h           # syntax tree + Program
│   ├── parser.h        # tokens -> AST
│   ├── symbols.h       # scoped symbol table + storage allocator
│   ├── codegen.h       # AST -> assembly text
│   └── io_utils.h      # file reading
├── src/
│   ├── main.c          # CLI driver (ccrisc)
│   ├── lexer.c
│   ├── parser.c        # recursive descent + precedence climbing
│   ├── ast.c           # AST teardown
│   ├── symbols.c
│   ├── codegen.c       # the core: expression/statement/inline lowering
│   └── io_utils.c
├── examples/           # sample C programs
└── build/              # compiler output (git-ignored)
```

### Pipeline

```
source text
   │  read_file()          io_utils.c
   ▼
tokens                     lexer_scan()   lexer.c
   ▼
AST (functions/stmts/exprs) parser_run()  parser.c
   ▼
assembly text              codegen_run()  codegen.c   (+ symbols.c allocator)
```

---

## Hardware note

The target is the SoC in [`../processor`](../processor) (single Verilog file
`top.v`: CPU + instruction FIFO + GPU + VGA, simulated with Verilator + SDL2).
Its register file already hardwires `x0` to zero and its controller already
decodes the custom `color` opcode into the GPU. One **conformance fix** was
needed for compiled C to run: the controller's branch path now subtracts
(`rs1 - rs2`) and the taken decision is `Funct3`‑aware, so `beq`/`bne` actually
compare. `ccrisc` lowers every comparison to `slt`/`sltu` + `beq …, zero`, so
only that one branch form is relied upon.

`color` is the real GPU primitive: `draw_rect`/`pixel` feed it and the pixels
appear in the VGA window. For headless **logic** testing you can also simulate
`top.v` with `iverilog` and read the register file / data memory directly.
