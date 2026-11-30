/*
 * isa.h - Instruction Set Architecture tables for the Retro RISC Machine.
 *
 * Single source of truth for the supported mnemonics and the ABI register
 * names. Both the lexer and the code generator consult these tables, so a new
 * instruction only needs an entry here plus (if it uses a novel operand
 * layout) a new InstrFormat handled by the parser/codegen.
 *
 * The target is the RV32I integer subset that the single-cycle Verilog CPU in
 * ../processor/single-cycle can decode, plus one custom instruction (COLOR)
 * used by the VGA/GPU experiment.
 */
#ifndef ISA_H
#define ISA_H

#include <stdint.h>

/* Operand layout of an instruction. Determines how the parser reads operands
 * and how the code generator packs the 32-bit word. */
typedef enum {
    FMT_R,       /* op rd, rs1, rs2                     */
    FMT_I,       /* op rd, rs1, imm   (arithmetic imm)  */
    FMT_ISHIFT,  /* op rd, rs1, shamt (shift imm)       */
    FMT_LOAD,    /* op rd, imm(rs1)                     */
    FMT_S,       /* op rs2, imm(rs1)  (store)           */
    FMT_B,       /* op rs1, rs2, label (branch)         */
    FMT_U,       /* op rd, imm        (lui)             */
    FMT_J,       /* op [rd,] label    (jal / j)         */
    FMT_COLOR    /* color r1, r2, r3, r4, r5 (custom)   */
} InstrFormat;

/* Describes one mnemonic. opcode/funct3/funct7 follow the RISC-V encoding. */
typedef struct {
    const char  *mnemonic;
    InstrFormat  fmt;
    uint8_t      opcode;   /* 7 bits  */
    uint8_t      funct3;   /* 3 bits  */
    uint8_t      funct7;   /* 7 bits (R-type and shift immediates)   */
    int          has_rd;   /* whether the format writes a destination register */
} OpInfo;

/* Look up a mnemonic (case-insensitive). Returns NULL if unknown. */
const OpInfo *isa_lookup(const char *mnemonic);

/* Look up an ABI register name (case-insensitive), e.g. "a0", "sp", "x13".
 * Returns the 5-bit register number 0..31, or -1 if the name is not a
 * register. */
int isa_register(const char *name);

#endif /* ISA_H */
