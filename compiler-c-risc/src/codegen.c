#include "codegen.h"
#include "symbols.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

/* ------------------------------------------------------------------ *
 * Target limits (this CPU)
 * ------------------------------------------------------------------ */
#define DATA_WORDS   1024    /* dmem: RAM[0:1023]  (MLAB on the board) */
#define INSTR_LIMIT  4096    /* imem: RAM[0:4095]  (13 M10K)            */
#define MAX_INLINE   16      /* recursion / nesting guard */

/* Temporary registers (evaluation scratch), managed as a small free pool. */
static const int TEMP_REGS[] = { 5, 6, 7, 28, 29, 30, 31 }; /* t0..t2, t3..t6 */
#define TEMP_COUNT ((int)(sizeof(TEMP_REGS) / sizeof(TEMP_REGS[0])))

/* Builtin argument scratch registers for the `color` instruction. */
static const int COLOR_ARGS[5] = { 10, 11, 12, 13, 14 }; /* a0..a4 */

/* ------------------------------------------------------------------ *
 * Code generator state
 * ------------------------------------------------------------------ */
typedef struct {
    FILE     *out;
    SymTable *sym;
    Program  *prog;

    int       temp_used[TEMP_COUNT]; /* free pool bitmap                 */
    int       label_id;              /* next unique label number         */
    int       instr_count;           /* emitted real instructions        */
    int       error;

    /* inline / return context */
    const char *inline_stack[MAX_INLINE]; /* function names being inlined */
    int         inline_depth;
    int         ret_label[MAX_INLINE];    /* return label id per frame    */
    int         ret_reg[MAX_INLINE];      /* result register, -1 if void  */
    int         ret_depth;
    int         halt_label;               /* main's halt loop label       */
} Cg;

/* A computed value: a register plus whether it is a temp the caller frees. */
typedef struct { int reg; int is_temp; } Val;

/* ---- Emission ----------------------------------------------------- */

static void emit(Cg *cg, const char *fmt, ...) {
    fputs("    ", cg->out);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(cg->out, fmt, ap);
    va_end(ap);
    fputc('\n', cg->out);
    cg->instr_count++;
}

static void emit_label(Cg *cg, int id) {
    fprintf(cg->out, "L%d:\n", id);
}

static int new_label(Cg *cg) { return cg->label_id++; }

static void cg_error(Cg *cg, int line, const char *msg) {
    if (!cg->error) fprintf(stderr, "error: line %d: %s\n", line, msg);
    cg->error = 1;
}

/* ---- Temp pool ---------------------------------------------------- */

static int tmp_alloc(Cg *cg) {
    for (int i = 0; i < TEMP_COUNT; i++) {
        if (!cg->temp_used[i]) { cg->temp_used[i] = 1; return TEMP_REGS[i]; }
    }
    cg_error(cg, 0, "expression too complex (out of temporary registers)");
    return TEMP_REGS[0];
}

static void tmp_free(Cg *cg, int reg) {
    for (int i = 0; i < TEMP_COUNT; i++) {
        if (TEMP_REGS[i] == reg) { cg->temp_used[i] = 0; return; }
    }
}

static void val_free(Cg *cg, Val v) {
    if (v.is_temp) tmp_free(cg, v.reg);
}

/* ---- Constant loading --------------------------------------------- */

static int fits12(long v) { return v >= -2048 && v <= 2047; }

static void emit_load_imm(Cg *cg, int dest, long val) {
    if (fits12(val)) {
        emit(cg, "addi %s, zero, %ld", reg_name(dest), val);
        return;
    }
    /* lui high 20 bits + addi low 12 (with sign correction) */
    long upper = (val + 0x800) >> 12;
    long lower = val - (upper << 12);
    emit(cg, "lui %s, %ld", reg_name(dest), upper & 0xFFFFF);
    if (lower != 0) {
        emit(cg, "addi %s, %s, %ld", reg_name(dest), reg_name(dest), lower);
    }
}

/* dest = src * k, using only shifts and adds. dest must differ from src. */
static void emit_mul_const(Cg *cg, int dest, int src, long k) {
    if (k == 0) { emit(cg, "addi %s, zero, 0", reg_name(dest)); return; }
    if (k < 0)  { emit_mul_const(cg, dest, src, -k); emit(cg, "sub %s, zero, %s", reg_name(dest), reg_name(dest)); return; }

    /* power of two -> single shift */
    if ((k & (k - 1)) == 0) {
        int sh = 0;
        while (((long)1 << sh) != k) sh++;
        emit(cg, "slli %s, %s, %d", reg_name(dest), reg_name(src), sh);
        return;
    }

    /* general: sum of shifted copies */
    emit(cg, "addi %s, zero, 0", reg_name(dest));
    int scratch = tmp_alloc(cg);
    for (int b = 0; b < 31; b++) {
        if ((k >> b) & 1) {
            if (b == 0) {
                emit(cg, "add %s, %s, %s", reg_name(dest), reg_name(dest), reg_name(src));
            } else {
                emit(cg, "slli %s, %s, %d", reg_name(scratch), reg_name(src), b);
                emit(cg, "add %s, %s, %s", reg_name(dest), reg_name(dest), reg_name(scratch));
            }
        }
    }
    tmp_free(cg, scratch);
}

/* ---- Forward decls ------------------------------------------------ */

static Val  gen_expr(Cg *cg, Expr *e);
static void gen_stmt(Cg *cg, Stmt *s);
static void gen_block(Cg *cg, Stmt *block);

/* Evaluates `e` directly into `dest`, avoiding a needless temp+move for the
 * common literal and variable cases. */
static void gen_into(Cg *cg, Expr *e, int dest) {
    if (e->kind == EX_INT) {
        emit_load_imm(cg, dest, e->ivalue);
        return;
    }
    if (e->kind == EX_VAR) {
        Symbol *s = sym_lookup(cg->sym, e->name);
        if (s && s->kind == SYM_SCALAR) {
            if (s->reg != dest) emit(cg, "addi %s, %s, 0", reg_name(dest), reg_name(s->reg));
            return;
        }
    }
    Val v = gen_expr(cg, e);
    if (v.reg != dest) emit(cg, "addi %s, %s, 0", reg_name(dest), reg_name(v.reg));
    val_free(cg, v);
}

/* ---- Addressing --------------------------------------------------- */

/* Computes the byte address of an array element into a fresh temp. */
static Val gen_index_addr(Cg *cg, Expr *e, Symbol *arr) {
    int linear;         /* temp holding the linear element index */
    if (arr->dim1 > 0) {
        if (e->index_count != 2) {
            cg_error(cg, e->line, "matrix requires two indices");
            return (Val){ tmp_alloc(cg), 1 };
        }
        Val i = gen_expr(cg, e->index[0]);
        int rowbase = tmp_alloc(cg);
        emit_mul_const(cg, rowbase, i.reg, arr->dim1);   /* i * cols */
        val_free(cg, i);
        Val j = gen_expr(cg, e->index[1]);
        emit(cg, "add %s, %s, %s", reg_name(rowbase), reg_name(rowbase), reg_name(j.reg));
        val_free(cg, j);
        linear = rowbase;
    } else {
        if (e->index_count != 1) {
            cg_error(cg, e->line, "vector requires one index");
            return (Val){ tmp_alloc(cg), 1 };
        }
        Val i = gen_expr(cg, e->index[0]);
        if (i.is_temp) {
            linear = i.reg;
        } else {
            linear = tmp_alloc(cg);
            emit(cg, "addi %s, %s, 0", reg_name(linear), reg_name(i.reg));
        }
    }
    /* byte address = linear*4 + base */
    emit(cg, "slli %s, %s, 2", reg_name(linear), reg_name(linear));
    if (arr->base != 0)
        emit(cg, "addi %s, %s, %d", reg_name(linear), reg_name(linear), arr->base);
    return (Val){ linear, 1 };
}

/* ---- Expression codegen ------------------------------------------- */

static Val gen_call(Cg *cg, Expr *e, int want_result);

static void emit_cmp(Cg *cg, OpCode op, int d, int la, int ra) {
    switch (op) {
        case BOP_LT: emit(cg, "slt %s, %s, %s", reg_name(d), reg_name(la), reg_name(ra)); break;
        case BOP_GT: emit(cg, "slt %s, %s, %s", reg_name(d), reg_name(ra), reg_name(la)); break;
        case BOP_LE: emit(cg, "slt %s, %s, %s", reg_name(d), reg_name(ra), reg_name(la));
                     emit(cg, "xori %s, %s, 1", reg_name(d), reg_name(d)); break;
        case BOP_GE: emit(cg, "slt %s, %s, %s", reg_name(d), reg_name(la), reg_name(ra));
                     emit(cg, "xori %s, %s, 1", reg_name(d), reg_name(d)); break;
        case BOP_EQ: emit(cg, "sub %s, %s, %s", reg_name(d), reg_name(la), reg_name(ra));
                     emit(cg, "sltiu %s, %s, 1", reg_name(d), reg_name(d)); break;
        case BOP_NE: emit(cg, "sub %s, %s, %s", reg_name(d), reg_name(la), reg_name(ra));
                     emit(cg, "sltu %s, zero, %s", reg_name(d), reg_name(d)); break;
        default: break;
    }
}


static Val gen_binary(Cg *cg, Expr *e) {
    OpCode op = e->op;

    Val l = gen_expr(cg, e->a);
    Val r = gen_expr(cg, e->b);
    int d = tmp_alloc(cg);

    switch (op) {
        case BOP_ADD: emit(cg, "add %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_SUB: emit(cg, "sub %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_MUL: emit(cg, "mul %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_DIV: emit(cg, "div %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_MOD: emit(cg, "rem %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_AND: emit(cg, "and %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_OR:  emit(cg, "or %s, %s, %s",  reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_XOR: emit(cg, "xor %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_SHL: emit(cg, "sll %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;
        case BOP_SHR: emit(cg, "sra %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg)); break;  /* signed >> */
        case BOP_LT: case BOP_GT: case BOP_LE:
        case BOP_GE: case BOP_EQ: case BOP_NE:
            emit_cmp(cg, op, d, l.reg, r.reg); break;
        case BOP_LAND: {
            /* d = (l != 0) & (r != 0)  (no short-circuit) */
            int t = tmp_alloc(cg);
            emit(cg, "sltu %s, zero, %s", reg_name(d), reg_name(l.reg));
            emit(cg, "sltu %s, zero, %s", reg_name(t), reg_name(r.reg));
            emit(cg, "and %s, %s, %s", reg_name(d), reg_name(d), reg_name(t));
            tmp_free(cg, t);
            break;
        }
        case BOP_LOR:
            emit(cg, "or %s, %s, %s", reg_name(d), reg_name(l.reg), reg_name(r.reg));
            emit(cg, "sltu %s, zero, %s", reg_name(d), reg_name(d));
            break;
        default: cg_error(cg, e->line, "unsupported binary operator"); break;
    }
    val_free(cg, l); val_free(cg, r);
    return (Val){ d, 1 };
}

static Val gen_unary(Cg *cg, Expr *e) {
    Val a = gen_expr(cg, e->a);
    int d = tmp_alloc(cg);
    switch (e->op) {
        case UOP_NEG:  emit(cg, "sub %s, zero, %s", reg_name(d), reg_name(a.reg)); break;
        case UOP_BNOT: emit(cg, "xori %s, %s, -1", reg_name(d), reg_name(a.reg)); break;
        case UOP_NOT:  emit(cg, "sltiu %s, %s, 1", reg_name(d), reg_name(a.reg)); break;
        default: cg_error(cg, e->line, "unsupported unary operator"); break;
    }
    val_free(cg, a);
    return (Val){ d, 1 };
}

static Val gen_expr(Cg *cg, Expr *e) {
    switch (e->kind) {
        case EX_INT: {
            int d = tmp_alloc(cg);
            emit_load_imm(cg, d, e->ivalue);
            return (Val){ d, 1 };
        }
        case EX_VAR: {
            Symbol *s = sym_lookup(cg->sym, e->name);
            if (!s) { cg_error(cg, e->line, "undeclared variable"); return (Val){ tmp_alloc(cg), 1 }; }
            if (s->kind != SYM_SCALAR) { cg_error(cg, e->line, "array used where a value is expected"); return (Val){ tmp_alloc(cg), 1 }; }
            return (Val){ s->reg, 0 };   /* live variable register, not a temp */
        }
        case EX_INDEX: {
            Symbol *s = sym_lookup(cg->sym, e->name);
            if (!s || s->kind != SYM_ARRAY) { cg_error(cg, e->line, "indexing a non-array"); return (Val){ tmp_alloc(cg), 1 }; }
            Val addr = gen_index_addr(cg, e, s);
            emit(cg, "lw %s, 0(%s)", reg_name(addr.reg), reg_name(addr.reg));
            return addr;  /* value now lives in the same temp */
        }
        case EX_UNARY:  return gen_unary(cg, e);
        case EX_BINARY: return gen_binary(cg, e);
        case EX_ASSIGN: {
            Expr *lv = e->a;
            if (lv->kind == EX_VAR) {
                Symbol *s = sym_lookup(cg->sym, lv->name);
                if (!s || s->kind != SYM_SCALAR) { cg_error(cg, e->line, "assignment to non-variable"); return (Val){ tmp_alloc(cg), 1 }; }
                gen_into(cg, e->b, s->reg);
                return (Val){ s->reg, 0 };
            } else { /* EX_INDEX */
                Symbol *s = sym_lookup(cg->sym, lv->name);
                if (!s || s->kind != SYM_ARRAY) { cg_error(cg, e->line, "assignment to non-array element"); return (Val){ tmp_alloc(cg), 1 }; }
                Val r = gen_expr(cg, e->b);
                Val addr = gen_index_addr(cg, lv, s);
                emit(cg, "sw %s, 0(%s)", reg_name(r.reg), reg_name(addr.reg));
                val_free(cg, addr);
                return r;
            }
        }
        case EX_CALL: return gen_call(cg, e, 1);
    }
    cg_error(cg, e->line, "unhandled expression");
    return (Val){ tmp_alloc(cg), 1 };
}

/* ---- Builtins & inlined calls ------------------------------------- */

/* Emits a `color` instruction from five argument expressions (x,y,w,h,color). */
static void gen_color(Cg *cg, Expr *e, int argc) {
    for (int i = 0; i < 5; i++) {
        if (i < argc) gen_into(cg, e->args[i], COLOR_ARGS[i]);
        else          emit(cg, "addi %s, zero, 0", reg_name(COLOR_ARGS[i]));
    }
    emit(cg, "color a0, a1, a2, a3, a4");
}

static const Func *find_func(Cg *cg, const char *name) {
    for (int i = 0; i < cg->prog->func_count; i++) {
        if (strcmp(cg->prog->funcs[i]->name, name) == 0) return cg->prog->funcs[i];
    }
    return NULL;
}

static Val gen_call(Cg *cg, Expr *e, int want_result) {
    /* --- intrinsics (the only way to reach the hardware) --- */
    /* color(x, y, w, h, c): emits the GPU's `color` instruction. Everything
     * else (draw_rect, pixel, line, ...) is built ON TOP of this, in a C
     * library (lib/rrm.c), not in the compiler. */
    if (strcmp(e->name, "color") == 0) {
        if (e->arg_count != 5) cg_error(cg, e->line, "color(x, y, w, h, c) needs 5 arguments");
        gen_color(cg, e, e->arg_count);
        return (Val){ 0, 0 };
    }
    if (strcmp(e->name, "halt") == 0) {
        emit(cg, "j L%d", cg->halt_label);
        return (Val){ 0, 0 };
    }
    if (strcmp(e->name, "wait_vsync") == 0) {
        /* Block until the VGA starts a new frame. The vsync bit is exposed at
         * memory address 0x00010000; we wait while it is high, then while it
         * is low, so we leave on a rising edge (one rising edge = one frame). */
        if (e->arg_count != 0) cg_error(cg, e->line, "wait_vsync() takes no arguments");
        int a  = tmp_alloc(cg);
        int v  = tmp_alloc(cg);
        int lo = new_label(cg);
        int hi = new_label(cg);
        emit(cg, "lui %s, 16", reg_name(a));               /* a = 0x10000 */
        emit_label(cg, lo);
        emit(cg, "lw %s, 0(%s)", reg_name(v), reg_name(a));
        emit(cg, "bne %s, zero, L%d", reg_name(v), lo);    /* spin while vsync == 1 */
        emit_label(cg, hi);
        emit(cg, "lw %s, 0(%s)", reg_name(v), reg_name(a));
        emit(cg, "beq %s, zero, L%d", reg_name(v), hi);    /* spin while vsync == 0 */
        tmp_free(cg, v);
        tmp_free(cg, a);
        return (Val){ 0, 0 };
    }

    /* --- user function: inline it --- */
    const Func *f = find_func(cg, e->name);
    if (!f) { cg_error(cg, e->line, "call to unknown function"); return (Val){ tmp_alloc(cg), 1 }; }
    if (f->param_count != e->arg_count) { cg_error(cg, e->line, "wrong number of arguments"); return (Val){ tmp_alloc(cg), 1 }; }
    for (int i = 0; i < cg->inline_depth; i++) {
        if (strcmp(cg->inline_stack[i], f->name) == 0) { cg_error(cg, e->line, "recursion is not supported (no call stack on this CPU)"); return (Val){ tmp_alloc(cg), 1 }; }
    }
    if (cg->inline_depth >= MAX_INLINE) { cg_error(cg, e->line, "call nesting too deep"); return (Val){ tmp_alloc(cg), 1 }; }

    /* evaluate arguments first (into temps/vars) */
    Val argvals[MAX_INLINE];
    for (int i = 0; i < e->arg_count; i++) argvals[i] = gen_expr(cg, e->args[i]);

    int result_reg = -1;
    if (want_result && !f->is_void) result_reg = tmp_alloc(cg);

    int ret_lbl = new_label(cg);
    cg->inline_stack[cg->inline_depth++] = f->name;
    cg->ret_label[cg->ret_depth] = ret_lbl;
    cg->ret_reg[cg->ret_depth] = result_reg;
    cg->ret_depth++;

    sym_scope_enter(cg->sym);
    /* bind parameters into fresh variable registers */
    for (int i = 0; i < f->param_count; i++) {
        Symbol *ps = sym_declare_scalar(cg->sym, f->params[i], f->line);
        if (!ps) { cg->error = 1; break; }
        if (ps->reg != argvals[i].reg)
            emit(cg, "addi %s, %s, 0", reg_name(ps->reg), reg_name(argvals[i].reg));
    }
    for (int i = e->arg_count - 1; i >= 0; i--) val_free(cg, argvals[i]);

    gen_block(cg, f->body);

    emit_label(cg, ret_lbl);
    sym_scope_leave(cg->sym);
    cg->ret_depth--;
    cg->inline_depth--;

    if (result_reg >= 0) return (Val){ result_reg, 1 };
    return (Val){ 0, 0 };
}

/* ---- Statement codegen -------------------------------------------- */

/* Evaluates a condition and branches to `false_label` when it is zero. */
static void gen_cond_branch(Cg *cg, Expr *cond, int false_label) {
    Val c = gen_expr(cg, cond);
    emit(cg, "beq %s, zero, L%d", reg_name(c.reg), false_label);
    val_free(cg, c);
}

static void gen_stmt(Cg *cg, Stmt *s) {
    if (cg->error) return;
    switch (s->kind) {
        case ST_VARDECL: {
            if (s->dim0 > 0) {
                sym_declare_array(cg->sym, s->var_name, s->dim0, s->dim1, s->line);
                if (s->init) cg_error(cg, s->line, "array initializers are not supported");
            } else {
                Symbol *sym = sym_declare_scalar(cg->sym, s->var_name, s->line);
                if (sym && s->init) {
                    gen_into(cg, s->init, sym->reg);
                } else if (!sym) {
                    cg->error = 1;
                }
            }
            break;
        }
        case ST_EXPR: {
            Val v = gen_expr(cg, s->expr);
            val_free(cg, v);
            break;
        }
        case ST_BLOCK:
            gen_block(cg, s);
            break;
        case ST_IF: {
            int else_lbl = new_label(cg);
            gen_cond_branch(cg, s->cond, else_lbl);
            gen_stmt(cg, s->then_body);
            if (s->else_body) {
                int end_lbl = new_label(cg);
                emit(cg, "j L%d", end_lbl);
                emit_label(cg, else_lbl);
                gen_stmt(cg, s->else_body);
                emit_label(cg, end_lbl);
            } else {
                emit_label(cg, else_lbl);
            }
            break;
        }
        case ST_WHILE: {
            int top = new_label(cg), end = new_label(cg);
            emit_label(cg, top);
            gen_cond_branch(cg, s->cond, end);
            gen_stmt(cg, s->then_body);
            emit(cg, "j L%d", top);
            emit_label(cg, end);
            break;
        }
        case ST_FOR: {
            sym_scope_enter(cg->sym);
            if (s->for_init) gen_stmt(cg, s->for_init);
            int top = new_label(cg), end = new_label(cg);
            emit_label(cg, top);
            if (s->cond) gen_cond_branch(cg, s->cond, end);
            gen_stmt(cg, s->then_body);
            if (s->for_post) { Val v = gen_expr(cg, s->for_post); val_free(cg, v); }
            emit(cg, "j L%d", top);
            emit_label(cg, end);
            sym_scope_leave(cg->sym);
            break;
        }
        case ST_RETURN: {
            int reg = (cg->ret_depth > 0) ? cg->ret_reg[cg->ret_depth - 1] : -1;
            int lbl = (cg->ret_depth > 0) ? cg->ret_label[cg->ret_depth - 1] : cg->halt_label;
            if (s->expr) {
                if (reg >= 0) {
                    gen_into(cg, s->expr, reg);
                } else {
                    Val v = gen_expr(cg, s->expr);
                    val_free(cg, v);
                }
            }
            emit(cg, "j L%d", lbl);
            break;
        }
    }
}

static void gen_block(Cg *cg, Stmt *block) {
    sym_scope_enter(cg->sym);
    for (int i = 0; i < block->item_count && !cg->error; i++) {
        gen_stmt(cg, block->items[i]);
    }
    sym_scope_leave(cg->sym);
}

/* ---- Driver ------------------------------------------------------- */

int codegen_run(Program *prog, FILE *out) {
    Cg cg = {0};
    cg.out = out;
    cg.prog = prog;
    cg.sym = sym_new(DATA_WORDS);

    const Func *main_fn = find_func(&cg, "main");
    if (!main_fn) {
        fprintf(stderr, "error: no 'main' function defined\n");
        sym_free(cg.sym);
        return 1;
    }
    if (main_fn->param_count != 0) {
        fprintf(stderr, "error: 'main' must take no parameters\n");
        sym_free(cg.sym);
        return 1;
    }

    cg.halt_label = new_label(&cg);
    cg.ret_reg[0] = -1;
    cg.ret_label[0] = cg.halt_label;
    cg.ret_depth = 1;

    fprintf(out, "// generated by ccrisc from the C source\n");
    gen_block(&cg, main_fn->body);

    /* halt loop */
    emit_label(&cg, cg.halt_label);
    emit(&cg, "j L%d", cg.halt_label);

    sym_free(cg.sym);

    if (cg.error) return 1;

    if (cg.instr_count > INSTR_LIMIT) {
        fprintf(stderr,
            "warning: program is %d instructions but the CPU's instruction "
            "memory holds only %d; it will not fit as-is.\n",
            cg.instr_count, INSTR_LIMIT);
    }
    fprintf(stderr, "ccrisc: %d instruction(s) emitted\n", cg.instr_count);
    return 0;
}
