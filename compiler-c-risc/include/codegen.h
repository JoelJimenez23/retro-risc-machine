/*
 * codegen.h - Lowers the AST to RISC-V assembly text.
 *
 * The output is the assembly language accepted by the sibling assembler
 * (../compiler-risc-bin/rrmasm): standard RV32I mnemonics plus the custom
 * `color` instruction, one per line, with `Ln:` labels for control flow.
 */
#ifndef CODEGEN_H
#define CODEGEN_H

#include <stdio.h>
#include "ast.h"

/* Generates assembly for `prog` (which must define `main`) to `out`.
 * Returns 0 on success, non-zero on error (a diagnostic is printed). */
int codegen_run(Program *prog, FILE *out);

#endif /* CODEGEN_H */
