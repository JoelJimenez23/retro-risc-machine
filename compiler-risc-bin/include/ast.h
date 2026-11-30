/*
 * ast.h - Parsed instruction representation.
 *
 * The parser lowers tokens into a flat array of Instruction values. Register
 * operands are already resolved to numbers and immediates to their integer
 * value; only branch/jump targets remain symbolic (resolved by the code
 * generator once every label address is known).
 */
#ifndef AST_H
#define AST_H

#include "isa.h"

typedef struct {
    /* When op == NULL this entry is a label definition and only `label` and
     * `line` are meaningful; it emits no machine code. Otherwise it is a real
     * instruction and op->fmt selects which fields below are used. */
    const OpInfo *op;

    int   rd;        /* destination register (FMT_R/I/ISHIFT/LOAD/U/J)   */
    int   rs1;       /* first source / base register                    */
    int   rs2;       /* second source / store data register             */
    long  imm;       /* immediate or shift amount                       */
    char *label;     /* label definition name, or branch/jump target    */
    int   creg[5];   /* FMT_COLOR operands                              */

    int   line;      /* source line, for diagnostics                    */
} Instruction;

#endif /* AST_H */
