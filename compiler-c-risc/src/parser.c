#include "parser.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ------------------------------------------------------------------ *
 * Parser state
 *
 * Straightforward recursive descent with precedence climbing for
 * expressions. On the first syntax error we set `error`, print a
 * diagnostic, and let every parse function short-circuit back to the top
 * (returning NULL). The process exits shortly after, so we do not attempt
 * to free the partial tree on the error path.
 * ------------------------------------------------------------------ */

typedef struct {
    Token *toks;
    int    count;
    int    pos;
    int    error;
} Parser;

static Token *peek(Parser *p)  { return &p->toks[p->pos]; }
static Token *advance(Parser *p) { return &p->toks[p->pos++]; }
static int check(Parser *p, TokenType t) { return peek(p)->type == t; }

static void perror_at(Parser *p, int line, const char *msg) {
    if (p->error) return;         /* report only the first error */
    p->error = 1;
    fprintf(stderr, "error: line %d: %s\n", line, msg);
}

static int match(Parser *p, TokenType t) {
    if (check(p, t)) { p->pos++; return 1; }
    return 0;
}

static int expect(Parser *p, TokenType t) {
    if (check(p, t)) { p->pos++; return 1; }
    char msg[96];
    snprintf(msg, sizeof msg, "expected %s but found %s",
             token_type_name(t), token_type_name(peek(p)->type));
    perror_at(p, peek(p)->line, msg);
    return 0;
}

/* ---- Allocation helpers ------------------------------------------- */

static Expr *new_expr(ExprKind kind, int line) {
    Expr *e = calloc(1, sizeof(Expr));
    e->kind = kind;
    e->line = line;
    return e;
}

static Stmt *new_stmt(StmtKind kind, int line) {
    Stmt *s = calloc(1, sizeof(Stmt));
    s->kind = kind;
    s->line = line;
    return s;
}

/* ---- Forward decls ------------------------------------------------ */

static Expr *parse_expr(Parser *p);
static Stmt *parse_stmt(Parser *p);
static Stmt *parse_block(Parser *p);

/* ---- Expressions -------------------------------------------------- */

/* primary := INT | IDENT | IDENT '(' args ')' | IDENT index | '(' expr ')' */
static Expr *parse_primary(Parser *p) {
    Token *t = peek(p);

    if (t->type == TK_INT_LIT) {
        advance(p);
        Expr *e = new_expr(EX_INT, t->line);
        e->ivalue = t->value;
        return e;
    }

    if (t->type == TK_LPAREN) {
        advance(p);
        Expr *e = parse_expr(p);
        if (!expect(p, TK_RPAREN)) return e;
        return e;
    }

    if (t->type == TK_IDENT) {
        advance(p);
        char *name = strdup(t->text);

        /* call */
        if (check(p, TK_LPAREN)) {
            advance(p);
            Expr *e = new_expr(EX_CALL, t->line);
            e->name = name;
            if (!check(p, TK_RPAREN)) {
                do {
                    Expr *arg = parse_expr(p);
                    e->args = realloc(e->args, (size_t)(e->arg_count + 1) * sizeof(Expr *));
                    e->args[e->arg_count++] = arg;
                } while (match(p, TK_COMMA));
            }
            expect(p, TK_RPAREN);
            return e;
        }

        /* array / matrix index */
        if (check(p, TK_LBRACK)) {
            Expr *e = new_expr(EX_INDEX, t->line);
            e->name = name;
            while (match(p, TK_LBRACK)) {
                Expr *idx = parse_expr(p);
                expect(p, TK_RBRACK);
                e->index = realloc(e->index, (size_t)(e->index_count + 1) * sizeof(Expr *));
                e->index[e->index_count++] = idx;
                if (e->index_count > 2) {
                    perror_at(p, t->line, "only 1-D and 2-D arrays are supported");
                    return e;
                }
            }
            return e;
        }

        /* plain variable */
        Expr *e = new_expr(EX_VAR, t->line);
        e->name = name;
        return e;
    }

    char msg[96];
    snprintf(msg, sizeof msg, "expected an expression but found %s",
             token_type_name(t->type));
    perror_at(p, t->line, msg);
    /* return a dummy so callers don't dereference NULL */
    return new_expr(EX_INT, t->line);
}

/* unary := ('-' | '!' | '~') unary | primary */
static Expr *parse_unary(Parser *p) {
    Token *t = peek(p);
    OpCode op;
    if      (t->type == TK_MINUS) op = UOP_NEG;
    else if (t->type == TK_NOT)   op = UOP_NOT;
    else if (t->type == TK_TILDE) op = UOP_BNOT;
    else return parse_primary(p);

    advance(p);
    Expr *e = new_expr(EX_UNARY, t->line);
    e->op = op;
    e->a = parse_unary(p);
    return e;
}

/* Binary operator precedence. Higher binds tighter. 0 => not a binary op. */
static int binop_prec(TokenType t, OpCode *op) {
    switch (t) {
        case TK_STAR:    *op = BOP_MUL; return 11;
        case TK_SLASH:   *op = BOP_DIV; return 11;
        case TK_PERCENT: *op = BOP_MOD; return 11;
        case TK_PLUS:  *op = BOP_ADD; return 10;
        case TK_MINUS: *op = BOP_SUB; return 10;
        case TK_SHL:   *op = BOP_SHL; return 9;
        case TK_SHR:   *op = BOP_SHR; return 9;
        case TK_LT:    *op = BOP_LT;  return 8;
        case TK_GT:    *op = BOP_GT;  return 8;
        case TK_LE:    *op = BOP_LE;  return 8;
        case TK_GE:    *op = BOP_GE;  return 8;
        case TK_EQ:    *op = BOP_EQ;  return 7;
        case TK_NE:    *op = BOP_NE;  return 7;
        case TK_AMP:   *op = BOP_AND; return 6;
        case TK_CARET: *op = BOP_XOR; return 5;
        case TK_PIPE:  *op = BOP_OR;  return 4;
        case TK_AND:   *op = BOP_LAND;return 3;
        case TK_OR:    *op = BOP_LOR; return 2;
        default: return 0;
    }
}

/* precedence-climbing binary expression parser */
static Expr *parse_binary(Parser *p, int min_prec) {
    Expr *lhs = parse_unary(p);
    for (;;) {
        OpCode op;
        int prec = binop_prec(peek(p)->type, &op);
        if (prec == 0 || prec < min_prec) break;
        Token *t = advance(p);
        Expr *rhs = parse_binary(p, prec + 1);  /* left-associative */
        Expr *e = new_expr(EX_BINARY, t->line);
        e->op = op;
        e->a = lhs;
        e->b = rhs;
        lhs = e;
    }
    return lhs;
}

/* expr := binary ('=' expr)?     (assignment, right-associative) */
static Expr *parse_expr(Parser *p) {
    Expr *lhs = parse_binary(p, 1);
    if (check(p, TK_ASSIGN)) {
        Token *t = advance(p);
        if (lhs->kind != EX_VAR && lhs->kind != EX_INDEX) {
            perror_at(p, t->line, "assignment target must be a variable or array element");
        }
        Expr *rhs = parse_expr(p);
        Expr *e = new_expr(EX_ASSIGN, t->line);
        e->a = lhs;
        e->b = rhs;
        return e;
    }
    return lhs;
}

/* ---- Statements --------------------------------------------------- */

/* vardecl := 'int' IDENT ( '[' INT ']' ('[' INT ']')? | ('=' expr)? ) ';' */
static Stmt *parse_vardecl(Parser *p) {
    Token *kw = advance(p);  /* 'int' */
    if (!check(p, TK_IDENT)) {
        perror_at(p, peek(p)->line, "expected a variable name after 'int'");
        return new_stmt(ST_VARDECL, kw->line);
    }
    Token *name = advance(p);
    Stmt *s = new_stmt(ST_VARDECL, kw->line);
    s->var_name = strdup(name->text);

    if (match(p, TK_LBRACK)) {
        if (!check(p, TK_INT_LIT)) {
            perror_at(p, peek(p)->line, "array size must be an integer literal");
        }
        s->dim0 = (int)advance(p)->value;
        expect(p, TK_RBRACK);
        if (match(p, TK_LBRACK)) {
            if (!check(p, TK_INT_LIT)) {
                perror_at(p, peek(p)->line, "array size must be an integer literal");
            }
            s->dim1 = (int)advance(p)->value;
            expect(p, TK_RBRACK);
        }
    } else if (match(p, TK_ASSIGN)) {
        s->init = parse_expr(p);
    }

    expect(p, TK_SEMI);
    return s;
}

/* if := 'if' '(' expr ')' stmt ('else' stmt)? */
static Stmt *parse_if(Parser *p) {
    Token *kw = advance(p);
    Stmt *s = new_stmt(ST_IF, kw->line);
    expect(p, TK_LPAREN);
    s->cond = parse_expr(p);
    expect(p, TK_RPAREN);
    s->then_body = parse_stmt(p);
    if (match(p, TK_KW_ELSE)) {
        s->else_body = parse_stmt(p);
    }
    return s;
}

/* while := 'while' '(' expr ')' stmt */
static Stmt *parse_while(Parser *p) {
    Token *kw = advance(p);
    Stmt *s = new_stmt(ST_WHILE, kw->line);
    expect(p, TK_LPAREN);
    s->cond = parse_expr(p);
    expect(p, TK_RPAREN);
    s->then_body = parse_stmt(p);
    return s;
}

/* for := 'for' '(' (vardecl | expr ';' | ';') expr? ';' expr? ')' stmt */
static Stmt *parse_for(Parser *p) {
    Token *kw = advance(p);
    Stmt *s = new_stmt(ST_FOR, kw->line);
    expect(p, TK_LPAREN);

    /* init clause */
    if (check(p, TK_SEMI)) {
        advance(p);
    } else if (check(p, TK_KW_INT)) {
        s->for_init = parse_vardecl(p);   /* consumes its own ';' */
    } else {
        Stmt *es = new_stmt(ST_EXPR, peek(p)->line);
        es->expr = parse_expr(p);
        expect(p, TK_SEMI);
        s->for_init = es;
    }

    /* condition */
    if (!check(p, TK_SEMI)) s->cond = parse_expr(p);
    expect(p, TK_SEMI);

    /* post */
    if (!check(p, TK_RPAREN)) s->for_post = parse_expr(p);
    expect(p, TK_RPAREN);

    s->then_body = parse_stmt(p);
    return s;
}

/* return := 'return' expr? ';' */
static Stmt *parse_return(Parser *p) {
    Token *kw = advance(p);
    Stmt *s = new_stmt(ST_RETURN, kw->line);
    if (!check(p, TK_SEMI)) s->expr = parse_expr(p);
    expect(p, TK_SEMI);
    return s;
}

/* block := '{' stmt* '}' */
static Stmt *parse_block(Parser *p) {
    Token *lb = peek(p);
    expect(p, TK_LBRACE);
    Stmt *s = new_stmt(ST_BLOCK, lb->line);
    while (!check(p, TK_RBRACE) && !check(p, TK_EOF) && !p->error) {
        Stmt *item = parse_stmt(p);
        s->items = realloc(s->items, (size_t)(s->item_count + 1) * sizeof(Stmt *));
        s->items[s->item_count++] = item;
    }
    expect(p, TK_RBRACE);
    return s;
}

static Stmt *parse_stmt(Parser *p) {
    switch (peek(p)->type) {
        case TK_KW_INT:    return parse_vardecl(p);
        case TK_KW_IF:     return parse_if(p);
        case TK_KW_WHILE:  return parse_while(p);
        case TK_KW_FOR:    return parse_for(p);
        case TK_KW_RETURN: return parse_return(p);
        case TK_LBRACE:    return parse_block(p);
        case TK_SEMI: {
            Token *t = advance(p);   /* empty statement */
            return new_stmt(ST_BLOCK, t->line);
        }
        default: {
            Stmt *s = new_stmt(ST_EXPR, peek(p)->line);
            s->expr = parse_expr(p);
            expect(p, TK_SEMI);
            return s;
        }
    }
}

/* ---- Functions & program ------------------------------------------ */

/* func := ('int'|'void') IDENT '(' params? ')' block */
static Func *parse_func(Parser *p) {
    Token *rt = peek(p);
    int is_void;
    if (rt->type == TK_KW_VOID)      is_void = 1;
    else if (rt->type == TK_KW_INT)  is_void = 0;
    else {
        perror_at(p, rt->line, "expected 'int' or 'void' at top level");
        return NULL;
    }
    advance(p);

    if (!check(p, TK_IDENT)) {
        perror_at(p, peek(p)->line, "expected a function name");
        return NULL;
    }
    Token *name = advance(p);
    Func *f = calloc(1, sizeof(Func));
    f->name = strdup(name->text);
    f->is_void = is_void;
    f->line = rt->line;

    expect(p, TK_LPAREN);
    /* params: (void) or int a, int b, ... */
    if (check(p, TK_KW_VOID) && p->toks[p->pos + 1].type == TK_RPAREN) {
        advance(p); /* void */
    } else if (!check(p, TK_RPAREN)) {
        do {
            if (!expect(p, TK_KW_INT)) break;
            if (!check(p, TK_IDENT)) {
                perror_at(p, peek(p)->line, "expected a parameter name");
                break;
            }
            Token *pn = advance(p);
            f->params = realloc(f->params, (size_t)(f->param_count + 1) * sizeof(char *));
            f->params[f->param_count++] = strdup(pn->text);
        } while (match(p, TK_COMMA));
    }
    expect(p, TK_RPAREN);

    f->body = parse_block(p);
    return f;
}

Program *parser_run(Token *tokens, int count) {
    Parser p = { tokens, count, 0, 0 };
    Program *prog = calloc(1, sizeof(Program));

    while (!check(&p, TK_EOF) && !p.error) {
        Func *f = parse_func(&p);
        if (!f) break;
        prog->funcs = realloc(prog->funcs, (size_t)(prog->func_count + 1) * sizeof(Func *));
        prog->funcs[prog->func_count++] = f;
    }

    if (p.error) {
        ast_free_program(prog);
        return NULL;
    }
    return prog;
}
