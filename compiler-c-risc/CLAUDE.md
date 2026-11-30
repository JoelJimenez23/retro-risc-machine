# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

This directory (`compiler-c-risc/`) is the **C compiler (`ccrisc`)** of the
Retro RISC Machine project. It lowers a small C subset to RISC-V assembly text,
which the sibling assembler `../compiler-risc-bin/rrmasm` turns into the CPU's
`memfile.dat`. See `README.md` here for the language reference and
`../README.md` for the whole-stack picture. The companion assembler is
documented in `../compiler-risc-bin/CLAUDE.md`.

## Build & run

Modular build via Makefile (C11):

```bash
make                       # -> build/ccrisc
make test                  # compile every examples/*.c to build/<name>.s
make clean
./build/ccrisc <src.c> [out.s]     # default output: stdout
```

There is no unit-test framework — `examples/*.c` are the regression corpus;
`make test` compiles them all. The real check is end-to-end: compile to `.s`,
assemble with `rrmasm`, and run in the `../processor` Verilator SoC simulator.

## Pipeline / architecture

Clean pipeline, one module per stage, headers in `include/`, sources in `src/`:

```
read_file (io_utils) -> lexer_scan (lexer) -> parser_run (parser, AST)
  -> codegen_run (codegen, + symbols allocator) -> assembly text
```

- **`lexer.c`** — hand-written tokenizer; `//` and `/* */` comments, keywords,
  identifiers, integer literals (dec/hex), one/two-char operators.
- **`parser.c`** — recursive descent with **precedence climbing** for
  expressions (`binop_prec`). Produces the `ast.h` tree (functions → statements
  → expressions). Reports the first syntax error with a line number and returns
  NULL.
- **`symbols.c`** — scoped symbol table + storage allocator. Scalars get
  registers from a fixed pool; arrays get data-memory words. Allocation is
  **stack-disciplined**: `sym_scope_enter/leave` save/restore the register and
  memory high-water marks, so inlined functions and blocks reclaim storage.
- **`codegen.c`** — the core. Walks the AST emitting assembly. Key ideas:
  - Expressions return a `Val {reg, is_temp}`; temps come from a small bitset
    pool (`tmp_alloc/tmp_free`) of `t0..t6`.
  - `gen_into(dest, expr)` is the fast path that avoids a temp+move for literals
    and variables (important — instruction memory is small).
  - Comparisons lower to `slt`/`sltu`; conditionals branch with
    `beq …, zero, Ln`. Only `beq`/`j` are used, so control flow needs no other
    branch forms.
  - `* / %` emit hardware `mul` / `div` / `rem` (RV32M). Array-index scaling
    still uses `emit_mul_const` (shift/add) for the constant stride.
  - **Functions are inlined** (`gen_call`): fresh scope, params bound to new
    registers, a unique return label; recursion is detected and rejected.
  - **Intrinsics** in `gen_call` (the only hardware-touching builtins):
    `color(x,y,w,h,c)` emits the `color` instruction, `wait_vsync()` polls the
    memory-mapped vsync bit, `halt()` jumps to the halt loop. Everything else
    (`draw_rect`, `pixel`, `line`, …) is ordinary C in `lib/rrm.c`, compiled
    together with the program (`main.c` accepts multiple input files).

## Target constraints (why the language is small)

The SoC in `../processor` (single file `top.v`) bounds everything:

- **4096 instruction words** (`imem`) — codegen warns past `INSTR_LIMIT`.
- **1024 data words** (`dmem`) — all arrays combined.
- **320×240** framebuffer, 12-bit RGB444 color (the VGA scan-out is 640×480;
  the SoC doubles each pixel). The GPU `color` command is still 64-bit
  (`x[9:0] y[18:10] w[28:19] h[38:29] c[50:39]`) — only the valid coordinate
  range shrank, so the encoding is unchanged.

- **No `jalr`** — no call/return, hence inlining.
- Emit only mnemonics the controller decodes: R-type, `addi`-family, shift-imm,
  `lw`/`sw`, `beq`/`bne`, `lui`, `jal`/`j`, and custom `color`. No `auipc`,
  `jalr`, byte/half memory ops.
- `mul`/`div`/`rem` are **multi-cycle** and stall the CPU (1 and 33 cycles).
  Correctness is unaffected, but a division in an inner loop is expensive.

These are the board numbers (`processor/boards/`, DE1-SoC and SoCKit), and the Verilator sim uses
the same ones. If you retarget a different FPGA, change the `top` parameters in
`../processor/top.v` **and** `DATA_WORDS`/`INSTR_LIMIT` in `src/codegen.c` —
they are two halves of the same contract and nothing checks that they agree.

## Hardware fix this compiler depends on

The SoC's register file already hardwires `x0` to zero (`we3 && ra3 != 0`, plus
`rd = (ra==0)?0:rf[ra]`) and its controller already decodes `color` (`0000111`)
into the GPU (`gpu_instr`/`g_MemWrite`). One conformance fix was applied to
`top.v`'s in-file `controller`: branches subtract and the taken decision is
`Funct3`-aware, so `beq`/`bne` compare correctly (branch `ALUOp` maps to
add/sub, `Sub` forced for the branch opcode, `PCSrc` decodes `beq`/`bne`).

## Adding a feature

- New operator: add a token (`lexer.h`/`lexer.c`), a precedence row
  (`binop_prec` in parser.c), and a case in `gen_binary` (codegen.c).
- New statement: `StmtKind` (ast.h), a `parse_*` (parser.c), a case in
  `gen_stmt` (codegen.c).
- New built-in: a branch in `gen_call` (codegen.c) emitting the right
  instructions.
