#include "parser.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct {
    Token *tok;    /* current token           */
    Token *end;    /* one past the last token */
    int    error;  /* set once a diagnostic has been reported */
} Parser;

/* Reports a syntax error once and marks the parser failed. */
static void perror_at(Parser *p, const Token *at, const char *want) {
    if (p->error) return;  /* only the first error is useful */
    p->error = 1;
    fprintf(stderr, "error: line %d: expected %s but found %s\n",
            at->line, want, token_type_name(at->type));
}

static Token *peek(Parser *p) { return p->tok; }

static Token *advance(Parser *p) {
    Token *t = p->tok;
    if (p->tok->type != TK_EOF) p->tok++;
    return t;
}

/* Consumes a token of the expected type or reports an error. Returns the
 * consumed token on success, NULL on mismatch. */
static Token *expect(Parser *p, TokenType type, const char *want) {
    if (p->tok->type == type) return advance(p);
    perror_at(p, p->tok, want);
    return NULL;
}

static char *dup_str(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

static int push_instr(Instruction **list, int *count, int *cap, Instruction in) {
    if (*count >= *cap) {
        int new_cap = (*cap == 0) ? 16 : (*cap * 2);
        Instruction *tmp = realloc(*list, (size_t)new_cap * sizeof(Instruction));
        if (!tmp) return 0;
        *list = tmp;
        *cap = new_cap;
    }
    (*list)[(*count)++] = in;
    return 1;
}

/* Operand helpers ---------------------------------------------------- */

static int read_reg(Parser *p, int *out) {
    Token *t = expect(p, TK_REG, "a register");
    if (!t) return 0;
    *out = t->reg;
    return 1;
}

static int read_imm(Parser *p, long *out) {
    Token *t = expect(p, TK_NUM, "an immediate");
    if (!t) return 0;
    *out = t->num;
    return 1;
}

static int read_comma(Parser *p) { return expect(p, TK_COMMA, "','") != NULL; }

/* Parses one instruction body given its mnemonic. Returns 1 on success. */
static int parse_instruction(Parser *p, const OpInfo *op, int line, Instruction *out) {
    Instruction in = {0};
    in.op = op;
    in.line = line;
    in.rd = in.rs1 = in.rs2 = 0;

    switch (op->fmt) {
        case FMT_R:  /* op rd, rs1, rs2 */
            if (!read_reg(p, &in.rd) || !read_comma(p) ||
                !read_reg(p, &in.rs1) || !read_comma(p) ||
                !read_reg(p, &in.rs2)) return 0;
            break;

        case FMT_I:       /* op rd, rs1, imm   */
        case FMT_ISHIFT:  /* op rd, rs1, shamt */
            if (!read_reg(p, &in.rd) || !read_comma(p) ||
                !read_reg(p, &in.rs1) || !read_comma(p) ||
                !read_imm(p, &in.imm)) return 0;
            break;

        case FMT_LOAD:  /* op rd, imm(rs1) */
            if (!read_reg(p, &in.rd) || !read_comma(p) ||
                !read_imm(p, &in.imm) ||
                !expect(p, TK_LPAREN, "'('") ||
                !read_reg(p, &in.rs1) ||
                !expect(p, TK_RPAREN, "')'")) return 0;
            break;

        case FMT_S:  /* op rs2, imm(rs1)  (rs2 = data, rs1 = base) */
            if (!read_reg(p, &in.rs2) || !read_comma(p) ||
                !read_imm(p, &in.imm) ||
                !expect(p, TK_LPAREN, "'('") ||
                !read_reg(p, &in.rs1) ||
                !expect(p, TK_RPAREN, "')'")) return 0;
            break;

        case FMT_B: {  /* op rs1, rs2, label */
            if (!read_reg(p, &in.rs1) || !read_comma(p) ||
                !read_reg(p, &in.rs2) || !read_comma(p)) return 0;
            Token *lbl = expect(p, TK_ID, "a label");
            if (!lbl) return 0;
            in.label = dup_str(lbl->text);
            break;
        }

        case FMT_U:  /* op rd, imm */
            if (!read_reg(p, &in.rd) || !read_comma(p) ||
                !read_imm(p, &in.imm)) return 0;
            break;

        case FMT_J: {  /* jal rd, label  |  j label */
            if (op->has_rd) {
                if (!read_reg(p, &in.rd) || !read_comma(p)) return 0;
            } else {
                in.rd = 0;  /* j == jal x0 */
            }
            Token *lbl = expect(p, TK_ID, "a label");
            if (!lbl) return 0;
            in.label = dup_str(lbl->text);
            break;
        }

        case FMT_COLOR:  /* color r1, r2, r3, r4, r5 */
            for (int i = 0; i < 5; i++) {
                if (i > 0 && !read_comma(p)) return 0;
                if (!read_reg(p, &in.creg[i])) return 0;
            }
            break;
    }

    *out = in;
    return 1;
}

Instruction *parser_run(Token *tokens, int count, int *out_count) {
    (void)count;
    Parser p = { tokens, NULL, 0 };
    Instruction *list = NULL;
    int n = 0, cap = 0;

    while (peek(&p)->type != TK_EOF && !p.error) {
        Token *t = peek(&p);

        if (t->type == TK_ID) {
            /* Label definition: `name:` (the colon is conventional but the
             * grammar tolerates its absence). */
            advance(&p);
            Instruction lbl = {0};
            lbl.op = NULL;
            lbl.label = dup_str(t->text);
            lbl.line = t->line;
            if (!push_instr(&list, &n, &cap, lbl)) goto oom;
            if (peek(&p)->type == TK_COLON) advance(&p);
            continue;
        }

        if (t->type == TK_MNEMONIC) {
            const OpInfo *op = t->op;
            int line = t->line;
            advance(&p);
            Instruction in;
            if (!parse_instruction(&p, op, line, &in)) break;  /* error reported */
            if (!push_instr(&list, &n, &cap, in)) goto oom;
            continue;
        }

        perror_at(&p, t, "an instruction or label");
        break;
    }

    if (p.error) {
        parser_free_instructions(list, n);
        return NULL;
    }

    if (out_count) *out_count = n;
    return list;

oom:
    fprintf(stderr, "error: out of memory while parsing\n");
    parser_free_instructions(list, n);
    return NULL;
}

void parser_free_instructions(Instruction *instructions, int count) {
    if (!instructions) return;
    for (int i = 0; i < count; i++) {
        free(instructions[i].label);
    }
    free(instructions);
}
