# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

This directory (`compiler/`) is the C assembler (`rrmasm`) of the **Retro RISC Machine** project — a from-scratch RISC-V-inspired stack. It turns RISC-V-style assembly text into `memfile.dat`, which is loaded by the Verilog SoC in `../processor` (a Verilator + SDL2 build with CPU + GPU + VGA). See `README.md` here for the full instruction reference and `../README.md` for the whole-stack picture.

## Build & run

Modular build via Makefile (C11):

```bash
make                       # -> build/rrmasm and build/bin2hex
make test                  # assemble every examples/*.txt into build/
make clean
./build/rrmasm <src> [out.dat]     # default output: memfile.dat
```

`bin2hex` is a separate standalone tool (`src/bin2hex.c`, its own `main`) that converts a binary image to hex; build with `make bin2hex`.

There is no unit-test framework — `examples/*.txt` are the regression corpus; `make test` assembles them all and fails on the first error.

## Output format (contract with the CPU)

`memfile.dat` is **ASCII text**: one line per instruction, each exactly 32 characters of `'0'`/`'1'`, MSB first. `imem.v` reads it with `$readmemb`. Do not change this format without updating the Verilog. (`bin2hex` produces a separate hex representation and is not part of this contract.)

## Architecture

Clean pipeline, one module per stage, headers in `include/`, sources in `src/`:

```
read_file (io_utils) -> lexer_scan (lexer) -> parser_run (parser)
  -> codegen_run (codegen) -> write_memfile (io_utils)
```

- **`isa.c` / `isa.h` is the single source of truth.** One `OPS[]` table maps each mnemonic to its `InstrFormat` + opcode/funct3/funct7. Both the lexer (classifying a word as a mnemonic) and the code generator (picking encoding bits) consult it. The register ABI table lives here too (`isa_register`, accepts ABI names, `fp`, and `xN`).
- **`lexer.c`** — table-driven tokenizer with source line tracking; supports `//` and `#` line comments. Emits typed `Token`s (mnemonic carries an `OpInfo*`, register carries a number, number carries a parsed `long`).
- **`parser.c`** — dispatches on `op->fmt` to read operands; resolves registers/immediates immediately, leaves branch/jump targets symbolic. Reports the **first** syntax error with a line number and returns NULL.
- **`codegen.c`** — two passes: pass 1 assigns a byte PC to every label (labels emit no word), pass 2 encodes each instruction as a `uint32_t`, resolving `FMT_B`/`FMT_J` offsets (`target_pc - current_pc`) and range-checking immediates. Encoding is done with bitfield shifts, not string concatenation.

The three layers — `TokenType` (lexer), `Instruction`/`InstrFormat` (ast/isa), and the opcode bits (isa) — are distinct. **Adding an instruction is normally a one-line row in `OPS[]`**; only a genuinely new operand layout needs a new `InstrFormat` handled in `parse_instruction` (parser.c) and `encode` (codegen.c). See the "Adding an instruction" section of `README.md`.

## ISA notes

Target is the RV32I subset the CPU's `controller.v` decodes (opcodes `0110011`, `0010011`, `0000011`, `0100011`, `1100011`, `1101111`, `0110111`) plus the custom **`color`** instruction (opcode `0000111`, `FMT_COLOR`) for the VGA/GPU path. The processor decodes standard RISC-V via `Funct3`/`Funct7[5]`, so encodings here must stay standard-conformant. Do not add instructions the CPU can't decode (e.g. `auipc`, `jalr`) without also extending the controller.

This is a rewrite of an earlier header-only version; the previous implementation had encoding bugs (`sw` swapped rs1/rs2, `srai`/shift-immediates used a 12-bit imm instead of shamt+funct7) that are fixed here and verified against hand-computed RISC-V encodings and end-to-end in the simulator.
