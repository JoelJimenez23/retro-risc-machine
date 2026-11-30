#include "codegen.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ---- Label table --------------------------------------------------- */

typedef struct {
    const char *name;
    int         pc;   /* byte address */
} Label;

typedef struct {
    Label *items;
    int    count;
    int    cap;
} LabelTable;

static int labels_add(LabelTable *t, const char *name, int pc) {
    for (int i = 0; i < t->count; i++) {
        if (strcmp(t->items[i].name, name) == 0) {
            fprintf(stderr, "error: duplicate label '%s'\n", name);
            return 0;
        }
    }
    if (t->count >= t->cap) {
        int nc = (t->cap == 0) ? 8 : t->cap * 2;
        Label *tmp = realloc(t->items, (size_t)nc * sizeof(Label));
        if (!tmp) return 0;
        t->items = tmp;
        t->cap = nc;
    }
    t->items[t->count].name = name;
    t->items[t->count].pc = pc;
    t->count++;
    return 1;
}

static int labels_find(const LabelTable *t, const char *name, int *pc) {
    for (int i = 0; i < t->count; i++) {
        if (strcmp(t->items[i].name, name) == 0) {
            *pc = t->items[i].pc;
            return 1;
        }
    }
    return 0;
}

/* ---- Immediate range checks --------------------------------------- */

/* Returns 1 if `v` fits in a signed field of `bits` bits. */
static int fits_signed(long v, int bits) {
    long min = -(1L << (bits - 1));
    long max = (1L << (bits - 1)) - 1;
    return v >= min && v <= max;
}

static int check_imm(long v, int bits, int line, const char *what) {
    if (!fits_signed(v, bits)) {
        fprintf(stderr, "error: line %d: %s %ld out of range for %d-bit field\n",
                line, what, v, bits);
        return 0;
    }
    return 1;
}

/* ---- Field extraction --------------------------------------------- */

/* Bits [hi:lo] of v (as an unsigned pattern), returned right-aligned. */
static uint32_t bits(long v, int hi, int lo) {
    uint32_t u = (uint32_t)v;
    uint32_t width = (uint32_t)(hi - lo + 1);
    uint32_t mask = (width >= 32) ? 0xFFFFFFFFu : ((1u << width) - 1u);
    return (u >> lo) & mask;
}

#define R(n) ((uint32_t)((n) & 0x1F))
#define OP(o) ((uint32_t)((o) & 0x7F))
#define F3(f) ((uint32_t)((f) & 0x07))
#define F7(f) ((uint32_t)((f) & 0x7F))

/* ---- Per-instruction encoding ------------------------------------- */

/* Encodes one instruction at byte address `pc`. Writes the word to *out and
 * returns 1, or reports a diagnostic and returns 0. */
static int encode(const Instruction *in, int pc, const LabelTable *labels, uint32_t *out) {
    const OpInfo *op = in->op;

    switch (op->fmt) {
        case FMT_R:
            *out = (F7(op->funct7) << 25) | (R(in->rs2) << 20) | (R(in->rs1) << 15) |
                   (F3(op->funct3) << 12) | (R(in->rd) << 7) | OP(op->opcode);
            return 1;

        case FMT_I:
        case FMT_LOAD:
            if (!check_imm(in->imm, 12, in->line, "immediate")) return 0;
            *out = (bits(in->imm, 11, 0) << 20) | (R(in->rs1) << 15) |
                   (F3(op->funct3) << 12) | (R(in->rd) << 7) | OP(op->opcode);
            return 1;

        case FMT_ISHIFT:
            if (in->imm < 0 || in->imm > 31) {
                fprintf(stderr, "error: line %d: shift amount %ld out of range 0..31\n",
                        in->line, in->imm);
                return 0;
            }
            *out = (F7(op->funct7) << 25) | (bits(in->imm, 4, 0) << 20) |
                   (R(in->rs1) << 15) | (F3(op->funct3) << 12) |
                   (R(in->rd) << 7) | OP(op->opcode);
            return 1;

        case FMT_S:
            if (!check_imm(in->imm, 12, in->line, "offset")) return 0;
            *out = (bits(in->imm, 11, 5) << 25) | (R(in->rs2) << 20) |
                   (R(in->rs1) << 15) | (F3(op->funct3) << 12) |
                   (bits(in->imm, 4, 0) << 7) | OP(op->opcode);
            return 1;

        case FMT_B: {
            int target;
            if (!labels_find(labels, in->label, &target)) {
                fprintf(stderr, "error: line %d: undefined label '%s'\n", in->line, in->label);
                return 0;
            }
            long off = target - pc;
            if (!check_imm(off, 13, in->line, "branch offset")) return 0;
            *out = (bits(off, 12, 12) << 31) | (bits(off, 10, 5) << 25) |
                   (R(in->rs2) << 20) | (R(in->rs1) << 15) | (F3(op->funct3) << 12) |
                   (bits(off, 4, 1) << 8) | (bits(off, 11, 11) << 7) | OP(op->opcode);
            return 1;
        }

        case FMT_U:
            if (!check_imm(in->imm, 20, in->line, "immediate")) return 0;
            *out = (bits(in->imm, 19, 0) << 12) | (R(in->rd) << 7) | OP(op->opcode);
            return 1;

        case FMT_J: {
            int target;
            if (!labels_find(labels, in->label, &target)) {
                fprintf(stderr, "error: line %d: undefined label '%s'\n", in->line, in->label);
                return 0;
            }
            long off = target - pc;
            if (!check_imm(off, 21, in->line, "jump offset")) return 0;
            *out = (bits(off, 20, 20) << 31) | (bits(off, 10, 1) << 21) |
                   (bits(off, 11, 11) << 20) | (bits(off, 19, 12) << 12) |
                   (R(in->rd) << 7) | OP(op->opcode);
            return 1;
        }

        case FMT_COLOR:
            *out = (R(in->creg[4]) << 27) | (R(in->creg[3]) << 22) |
                   (R(in->creg[2]) << 17) | (R(in->creg[1]) << 12) |
                   (R(in->creg[0]) << 7) | OP(op->opcode);
            return 1;
    }

    fprintf(stderr, "error: line %d: unhandled instruction format\n", in->line);
    return 0;
}

/* ---- Driver -------------------------------------------------------- */

uint32_t *codegen_run(const Instruction *instructions, int count, int *out_count) {
    LabelTable labels = {0};

    /* Pass 1: assign addresses. Labels do not consume an instruction slot. */
    int pc = 0;
    for (int i = 0; i < count; i++) {
        if (instructions[i].op == NULL) {
            if (!labels_add(&labels, instructions[i].label, pc)) {
                free(labels.items);
                return NULL;
            }
        } else {
            pc += 4;
        }
    }

    int n_words = pc / 4;
    uint32_t *words = malloc((size_t)(n_words > 0 ? n_words : 1) * sizeof(uint32_t));
    if (!words) {
        free(labels.items);
        return NULL;
    }

    /* Pass 2: encode. */
    int w = 0;
    pc = 0;
    for (int i = 0; i < count; i++) {
        if (instructions[i].op == NULL) continue;
        if (!encode(&instructions[i], pc, &labels, &words[w])) {
            free(words);
            free(labels.items);
            return NULL;
        }
        w++;
        pc += 4;
    }

    free(labels.items);
    if (out_count) *out_count = n_words;
    return words;
}
