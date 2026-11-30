#include "isa.h"

#include <strings.h>  /* strcasecmp */
#include <stdlib.h>
#include <ctype.h>

/* ------------------------------------------------------------------ *
 * Instruction table
 *
 * Opcodes (RV32I):
 *   0110011 R-type      0010011 I-type / shift-imm
 *   0000011 loads       0100011 stores
 *   1100011 branches    1101111 jal
 *   0110111 lui         0000111 color (custom)
 * ------------------------------------------------------------------ */
static const OpInfo OPS[] = {
    /* mnemonic  format      opcode  f3    f7      has_rd */
    /* --- R-type --- */
    { "add",  FMT_R,      0x33, 0x0, 0x00, 1 },
    { "sub",  FMT_R,      0x33, 0x0, 0x20, 1 },
    { "sll",  FMT_R,      0x33, 0x1, 0x00, 1 },
    { "slt",  FMT_R,      0x33, 0x2, 0x00, 1 },
    { "sltu", FMT_R,      0x33, 0x3, 0x00, 1 },
    { "xor",  FMT_R,      0x33, 0x4, 0x00, 1 },
    { "srl",  FMT_R,      0x33, 0x5, 0x00, 1 },
    { "sra",  FMT_R,      0x33, 0x5, 0x20, 1 },
    { "or",   FMT_R,      0x33, 0x6, 0x00, 1 },
    { "and",  FMT_R,      0x33, 0x7, 0x00, 1 },
    /* --- M extension: multiply (funct7 0x01, funct3 0..3) --- */
    { "mul",    FMT_R,    0x33, 0x0, 0x01, 1 },
    { "mulh",   FMT_R,    0x33, 0x1, 0x01, 1 },
    { "mulhsu", FMT_R,    0x33, 0x2, 0x01, 1 },
    { "mulhu",  FMT_R,    0x33, 0x3, 0x01, 1 },
    /* --- M extension: divide/remainder (funct7 0x01, funct3 4..7) --- */
    { "div",    FMT_R,    0x33, 0x4, 0x01, 1 },
    { "divu",   FMT_R,    0x33, 0x5, 0x01, 1 },
    { "rem",    FMT_R,    0x33, 0x6, 0x01, 1 },
    { "remu",   FMT_R,    0x33, 0x7, 0x01, 1 },
    /* --- I-type (arithmetic immediate) --- */
    { "addi", FMT_I,      0x13, 0x0, 0x00, 1 },
    { "slti", FMT_I,      0x13, 0x2, 0x00, 1 },
    { "sltiu",FMT_I,      0x13, 0x3, 0x00, 1 },
    { "xori", FMT_I,      0x13, 0x4, 0x00, 1 },
    { "ori",  FMT_I,      0x13, 0x6, 0x00, 1 },
    { "andi", FMT_I,      0x13, 0x7, 0x00, 1 },
    /* --- I-type (shift immediate): funct7 distinguishes logical/arith --- */
    { "slli", FMT_ISHIFT, 0x13, 0x1, 0x00, 1 },
    { "srli", FMT_ISHIFT, 0x13, 0x5, 0x00, 1 },
    { "srai", FMT_ISHIFT, 0x13, 0x5, 0x20, 1 },
    /* --- Loads --- */
    { "lb",   FMT_LOAD,   0x03, 0x0, 0x00, 1 },
    { "lh",   FMT_LOAD,   0x03, 0x1, 0x00, 1 },
    { "lw",   FMT_LOAD,   0x03, 0x2, 0x00, 1 },
    { "lbu",  FMT_LOAD,   0x03, 0x4, 0x00, 1 },
    { "lhu",  FMT_LOAD,   0x03, 0x5, 0x00, 1 },
    /* --- Stores --- */
    { "sb",   FMT_S,      0x23, 0x0, 0x00, 0 },
    { "sh",   FMT_S,      0x23, 0x1, 0x00, 0 },
    { "sw",   FMT_S,      0x23, 0x2, 0x00, 0 },
    /* --- Branches --- */
    { "beq",  FMT_B,      0x63, 0x0, 0x00, 0 },
    { "bne",  FMT_B,      0x63, 0x1, 0x00, 0 },
    { "blt",  FMT_B,      0x63, 0x4, 0x00, 0 },
    { "bge",  FMT_B,      0x63, 0x5, 0x00, 0 },
    { "bltu", FMT_B,      0x63, 0x6, 0x00, 0 },
    { "bgeu", FMT_B,      0x63, 0x7, 0x00, 0 },
    /* --- Upper immediate --- */
    { "lui",  FMT_U,      0x37, 0x0, 0x00, 1 },
    /* --- Jumps --- */
    { "jal",  FMT_J,      0x6F, 0x0, 0x00, 1 },
    { "j",    FMT_J,      0x6F, 0x0, 0x00, 0 },  /* pseudo: jal x0, label */
    /* --- Custom VGA/GPU instruction --- */
    { "color",FMT_COLOR,  0x07, 0x0, 0x00, 0 },
};

static const int OPS_COUNT = (int)(sizeof(OPS) / sizeof(OPS[0]));

const OpInfo *isa_lookup(const char *mnemonic) {
    for (int i = 0; i < OPS_COUNT; i++) {
        if (strcasecmp(mnemonic, OPS[i].mnemonic) == 0) {
            return &OPS[i];
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ *
 * Register table: ABI name -> number. The numeric xN form is also
 * accepted (x0..x31).
 * ------------------------------------------------------------------ */
static const char *REG_ABI[32] = {
    "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
    "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
    "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
    "s8",   "s9", "s10","s11","t3", "t4", "t5", "t6"
};

int isa_register(const char *name) {
    /* "fp" is an alias for s0 (x8). */
    if (strcasecmp(name, "fp") == 0) {
        return 8;
    }
    for (int i = 0; i < 32; i++) {
        if (strcasecmp(name, REG_ABI[i]) == 0) {
            return i;
        }
    }
    /* Numeric form xN. */
    if ((name[0] == 'x' || name[0] == 'X') && name[1] != '\0') {
        char *end = NULL;
        long n = strtol(name + 1, &end, 10);
        if (*end == '\0' && n >= 0 && n <= 31) {
            return (int)n;
        }
    }
    return -1;
}
