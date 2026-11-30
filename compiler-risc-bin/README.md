# Retro RISC Machine — Assembler (`rrmasm`)

A small assembler, written in C, for the [Retro RISC Machine](../README.md). It
translates RISC‑V–style assembly text into the binary program image
(`memfile.dat`) loaded by the project's Verilog SoC (`../processor`, a
Verilator + SDL2 build with CPU + GPU + VGA).

The target ISA is the **RV32I integer subset** the CPU can decode, plus one
custom instruction (`color`) that drives the VGA/GPU experiment.

---

## Build

Requires a C11 compiler and `make`.

```bash
make            # builds build/rrmasm and build/bin2hex
make test       # assembles every program under examples/
make clean
```

## Usage

```bash
./build/rrmasm <source.txt> [output.dat]     # default output: memfile.dat
```

Example — assemble a program and run it on the CPU:

```bash
./build/rrmasm examples/test1.txt ../processor/memfile.dat
cd ../processor && make run          # Verilator + SDL2 VGA window
```

### Output format

One instruction per line, each a **32‑character string of `0`/`1`** (most
significant bit first). This is exactly what the CPU's instruction memory reads
via `$readmemb`. For example, `addi a0, a0, 0` becomes:

```
00000000000001010000010100010011
```

### `bin2hex` helper

Converts a binary image into hexadecimal (8 hex digits per line), for tools that
prefer `$readmemh`:

```bash
./build/bin2hex memfile.dat > memfile.hex
```

---

## Language

- **One instruction per statement**; whitespace and line breaks are free‑form.
- **Comments** run to end of line and start with `//` or `#`.
- **Labels** are defined as `name:` (the colon is optional) and referenced by
  branches and jumps. Branch/jump offsets are computed automatically.
- **Immediates** may be decimal (`-4`, `42`) or hexadecimal (`0x1F`). Register
  names are case‑insensitive.

```asm
start:
    addi a0, a0, 0
    addi a1, a0, 1
    bne  a0, a1, condition   // taken when a0 != a1
    j    exit
condition:
    lui  a2, 3
exit:
    lui  a2, 2
```

### Registers

Both ABI names and the numeric `x0`–`x31` form are accepted. `fp` is an alias
for `s0`.

| Reg | ABI  | Reg | ABI | Reg | ABI | Reg  | ABI |
|-----|------|-----|-----|-----|-----|------|-----|
| x0  | zero | x8  | s0/fp | x16 | a6  | x24  | s8  |
| x1  | ra   | x9  | s1  | x17 | a7  | x25  | s9  |
| x2  | sp   | x10 | a0  | x18 | s2  | x26  | s10 |
| x3  | gp   | x11 | a1  | x19 | s3  | x27  | s11 |
| x4  | tp   | x12 | a2  | x20 | s4  | x28  | t3  |
| x5  | t0   | x13 | a3  | x21 | s5  | x29  | t4  |
| x6  | t1   | x14 | a4  | x22 | s6  | x30  | t5  |
| x7  | t2   | x15 | a5  | x23 | s7  | x31  | t6  |

---

## Supported instructions

Encodings follow the RISC‑V specification. Immediate ranges are the standard
RV32I limits; the assembler reports an error when an operand is out of range,
an offset does not reach its label, or a label is undefined/duplicated.

### R‑type — `op rd, rs1, rs2`
`rd = rs1 (op) rs2`

| Mnemonic | Operation                       |
|----------|---------------------------------|
| `add`    | addition                        |
| `sub`    | subtraction                     |
| `sll`    | shift left logical              |
| `slt`    | set less than (signed)          |
| `sltu`   | set less than (unsigned)        |
| `xor`    | bitwise XOR                     |
| `srl`    | shift right logical             |
| `sra`    | shift right arithmetic          |
| `or`     | bitwise OR                      |
| `and`    | bitwise AND                     |

### R‑type — M extension (`funct7 = 0000001`)
`rd = rs1 (op) rs2`

| Mnemonic | Operation                          |
|----------|------------------------------------|
| `mul`    | multiply, low 32 bits              |
| `mulh`   | multiply high, signed × signed     |
| `mulhsu` | multiply high, signed × unsigned   |
| `mulhu`  | multiply high, unsigned × unsigned |
| `div`    | divide (signed)                    |
| `divu`   | divide (unsigned)                  |
| `rem`    | remainder (signed)                 |
| `remu`   | remainder (unsigned)               |

### I‑type (arithmetic immediate) — `op rd, rs1, imm`
12‑bit signed immediate, range **−2048 … 2047**.

| Mnemonic | Operation                          |
|----------|------------------------------------|
| `addi`   | add immediate                      |
| `slti`   | set less than immediate (signed)   |
| `sltiu`  | set less than immediate (unsigned) |
| `xori`   | XOR immediate                      |
| `ori`    | OR immediate                       |
| `andi`   | AND immediate                      |

### Shift immediate — `op rd, rs1, shamt`
Shift amount **0 … 31**.

| Mnemonic | Operation                 |
|----------|---------------------------|
| `slli`   | shift left logical imm    |
| `srli`   | shift right logical imm   |
| `srai`   | shift right arithmetic imm|

### Loads — `op rd, imm(rs1)`
`rd = mem[rs1 + imm]`. 12‑bit signed offset.

| Mnemonic | Width / extension            |
|----------|------------------------------|
| `lb`     | byte, sign‑extended          |
| `lh`     | half‑word, sign‑extended     |
| `lw`     | word                         |
| `lbu`    | byte, zero‑extended          |
| `lhu`    | half‑word, zero‑extended     |

### Stores — `op rs2, imm(rs1)`
`mem[rs1 + imm] = rs2`. 12‑bit signed offset.

| Mnemonic | Width      |
|----------|------------|
| `sb`     | byte       |
| `sh`     | half‑word  |
| `sw`     | word       |

### Branches — `op rs1, rs2, label`
PC‑relative; offset range **−4096 … 4094** (even).

| Mnemonic | Taken when              |
|----------|-------------------------|
| `beq`    | `rs1 == rs2`            |
| `bne`    | `rs1 != rs2`            |
| `blt`    | `rs1 < rs2` (signed)    |
| `bge`    | `rs1 >= rs2` (signed)   |
| `bltu`   | `rs1 < rs2` (unsigned)  |
| `bgeu`   | `rs1 >= rs2` (unsigned) |

### Upper immediate — `lui rd, imm`
`rd = imm << 12`. 20‑bit immediate.

### Jumps
| Form               | Meaning                              |
|--------------------|--------------------------------------|
| `jal rd, label`    | `rd = pc + 4; jump to label`         |
| `j label`          | pseudo for `jal x0, label`           |

PC‑relative offset range **−1 MiB … +1 MiB** (even).

### Custom — `color r1, r2, r3, r4, r5`
Non‑standard instruction (opcode `0000111`) used by the VGA/GPU pipeline. Packs
five register indices into one word (interpreted as x, y, w, h, color):

```
[31:27] r5 (color) [26:22] r4 (h) [21:17] r3 (w) [16:12] r2 (y) [11:7] r1 (x) [6:0] 0000111
```

---

## Project layout

```
compiler/
├── Makefile
├── include/            # public headers
│   ├── isa.h           # instruction + register tables (single source of truth)
│   ├── lexer.h         # tokenizer
│   ├── ast.h           # parsed instruction representation
│   ├── parser.h        # token stream -> instructions
│   ├── codegen.h       # instructions -> 32-bit words
│   └── io_utils.h      # file I/O + binary formatting
├── src/                # implementations
│   ├── main.c          # CLI driver (rrmasm)
│   ├── isa.c
│   ├── lexer.c
│   ├── parser.c
│   ├── codegen.c
│   ├── io_utils.c
│   └── bin2hex.c       # standalone binary->hex tool
├── examples/           # sample assembly programs
└── build/              # compiler output (git-ignored)
```

### Compilation pipeline

```
source text
   │  read_file()                        io_utils.c
   ▼
tokens          lexer_scan()             lexer.c   (line tracking, // and # comments)
   ▼
instructions    parser_run()             parser.c  (resolves registers/immediates)
   ▼
machine words   codegen_run()            codegen.c (two-pass: assign label PCs, then encode)
   ▼
memfile.dat     write_memfile()          io_utils.c
```

`isa.c` holds the one instruction table consulted by both the lexer (to classify
mnemonics) and the code generator (to pick opcode/funct bits), so adding an
instruction is a one‑line change there unless it needs a brand‑new operand
layout.

---

## Adding an instruction

1. Add a row to the `OPS[]` table in [`src/isa.c`](src/isa.c) with its
   mnemonic, format, and opcode/funct bits.
2. If it uses an existing `InstrFormat`, you're done — the parser and code
   generator already handle it.
3. Otherwise add a new `InstrFormat` value in [`include/isa.h`](include/isa.h)
   and a case for it in both [`src/parser.c`](src/parser.c) (`parse_instruction`)
   and [`src/codegen.c`](src/codegen.c) (`encode`).
