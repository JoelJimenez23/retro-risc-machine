#include "symbols.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ------------------------------------------------------------------ *
 * Register budget
 *
 * The variable pool holds scalars. Temporaries (t0..t6) and the builtin
 * argument scratch (a0..a4) are managed by the code generator and are NOT in
 * this pool, so they never collide with a live variable.
 *
 *   reserved : x0 zero, x1 ra, x2 sp, x3 gp, x4 tp, x8 fp
 *   temps    : x5..x7  (t0..t2), x28..x31 (t3..t6)   -> codegen
 *   scratch  : x10..x14 (a0..a4)                     -> codegen (color args)
 *   vars     : x9 (s1), x15..x17 (a5..a7), x18..x27 (s2..s11)
 * ------------------------------------------------------------------ */
static const int VAR_REGS[] = {
    9,               /* s1              */
    15, 16, 17,      /* a5, a6, a7      */
    18, 19, 20, 21, 22, 23, 24, 25, 26, 27, /* s2..s11 */
    1, 3, 4, 8       /* ra, gp, tp, fp: unused by this compiler (no jalr/gp/tp) */
};
static const int VAR_REG_COUNT = (int)(sizeof(VAR_REGS) / sizeof(VAR_REGS[0]));

/* ---- Table -------------------------------------------------------- */

struct SymTable {
    Symbol *syms;
    int     count;
    int     cap;

    int     var_used;     /* how many VAR_REGS are taken               */
    int     mem_next;     /* next free data-memory word                */
    int     data_words;   /* total data-memory words                   */

    int    *scope_syms;   /* saved symbol counts per open scope         */
    int    *scope_vars;   /* saved var_used per open scope              */
    int    *scope_mem;    /* saved mem_next per open scope              */
    int     scope_depth;
    int     scope_cap;
};

SymTable *sym_new(int data_words) {
    SymTable *t = calloc(1, sizeof(SymTable));
    t->data_words = data_words;
    return t;
}

void sym_free(SymTable *t) {
    if (!t) return;
    for (int i = 0; i < t->count; i++) free(t->syms[i].name);
    free(t->syms);
    free(t->scope_syms);
    free(t->scope_vars);
    free(t->scope_mem);
    free(t);
}

void sym_scope_enter(SymTable *t) {
    if (t->scope_depth >= t->scope_cap) {
        int nc = (t->scope_cap == 0) ? 8 : t->scope_cap * 2;
        t->scope_syms = realloc(t->scope_syms, (size_t)nc * sizeof(int));
        t->scope_vars = realloc(t->scope_vars, (size_t)nc * sizeof(int));
        t->scope_mem  = realloc(t->scope_mem,  (size_t)nc * sizeof(int));
        t->scope_cap = nc;
    }
    t->scope_syms[t->scope_depth] = t->count;
    t->scope_vars[t->scope_depth] = t->var_used;
    t->scope_mem[t->scope_depth]  = t->mem_next;
    t->scope_depth++;
}

void sym_scope_leave(SymTable *t) {
    if (t->scope_depth == 0) return;
    t->scope_depth--;
    int keep = t->scope_syms[t->scope_depth];
    for (int i = keep; i < t->count; i++) free(t->syms[i].name);
    t->count    = keep;
    t->var_used = t->scope_vars[t->scope_depth];
    t->mem_next = t->scope_mem[t->scope_depth];
}

static Symbol *push_sym(SymTable *t) {
    if (t->count >= t->cap) {
        int nc = (t->cap == 0) ? 16 : t->cap * 2;
        t->syms = realloc(t->syms, (size_t)nc * sizeof(Symbol));
        t->cap = nc;
    }
    Symbol *s = &t->syms[t->count++];
    memset(s, 0, sizeof(*s));
    return s;
}

static int declared_in_current_scope(SymTable *t, const char *name) {
    int start = (t->scope_depth > 0) ? t->scope_syms[t->scope_depth - 1] : 0;
    for (int i = start; i < t->count; i++) {
        if (strcmp(t->syms[i].name, name) == 0) return 1;
    }
    return 0;
}

Symbol *sym_declare_scalar(SymTable *t, const char *name, int line) {
    if (declared_in_current_scope(t, name)) {
        fprintf(stderr, "error: line %d: redeclaration of '%s'\n", line, name);
        return NULL;
    }
    if (t->var_used >= VAR_REG_COUNT) {
        fprintf(stderr, "error: line %d: out of variable registers declaring '%s' "
                        "(max %d live scalars)\n", line, name, VAR_REG_COUNT);
        return NULL;
    }
    Symbol *s = push_sym(t);
    s->name = strdup(name);
    s->kind = SYM_SCALAR;
    s->reg  = VAR_REGS[t->var_used++];
    return s;
}

Symbol *sym_declare_scalar_reg(SymTable *t, const char *name, int reg) {
    Symbol *s = push_sym(t);
    s->name = strdup(name);
    s->kind = SYM_SCALAR;
    s->reg  = reg;
    return s;
}

Symbol *sym_declare_array(SymTable *t, const char *name, int dim0, int dim1, int line) {
    if (declared_in_current_scope(t, name)) {
        fprintf(stderr, "error: line %d: redeclaration of '%s'\n", line, name);
        return NULL;
    }
    int cells = dim0 * (dim1 > 0 ? dim1 : 1);
    if (cells <= 0) {
        fprintf(stderr, "error: line %d: array '%s' has non-positive size\n", line, name);
        return NULL;
    }
    if (t->mem_next + cells > t->data_words) {
        fprintf(stderr, "error: line %d: out of data memory for '%s' "
                        "(need %d words, %d of %d free)\n",
                line, name, cells, t->data_words - t->mem_next, t->data_words);
        return NULL;
    }
    Symbol *s = push_sym(t);
    s->name = strdup(name);
    s->kind = SYM_ARRAY;
    s->base = t->mem_next * 4;   /* byte address */
    s->dim0 = dim0;
    s->dim1 = dim1;
    t->mem_next += cells;
    return s;
}

Symbol *sym_lookup(SymTable *t, const char *name) {
    for (int i = t->count - 1; i >= 0; i--) {
        if (strcmp(t->syms[i].name, name) == 0) return &t->syms[i];
    }
    return NULL;
}

/* ---- Register names ----------------------------------------------- */

static const char *REG_ABI[32] = {
    "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
    "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
    "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
    "s8",   "s9", "s10","s11","t3", "t4", "t5", "t6"
};

const char *reg_name(int reg) {
    if (reg < 0 || reg > 31) return "?";
    return REG_ABI[reg];
}
