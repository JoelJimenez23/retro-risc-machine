#include "ast.h"

#include <stdlib.h>

static void free_expr(Expr *e) {
    if (!e) return;
    free(e->name);
    free_expr(e->a);
    free_expr(e->b);
    for (int i = 0; i < e->index_count; i++) free_expr(e->index[i]);
    free(e->index);
    for (int i = 0; i < e->arg_count; i++) free_expr(e->args[i]);
    free(e->args);
    free(e);
}

static void free_stmt(Stmt *s) {
    if (!s) return;
    free(s->var_name);
    free_expr(s->init);
    free_expr(s->expr);
    free_expr(s->cond);
    free_expr(s->for_post);
    free_stmt(s->for_init);
    free_stmt(s->then_body);
    free_stmt(s->else_body);
    for (int i = 0; i < s->item_count; i++) free_stmt(s->items[i]);
    free(s->items);
    free(s);
}

static void free_func(Func *f) {
    if (!f) return;
    free(f->name);
    for (int i = 0; i < f->param_count; i++) free(f->params[i]);
    free(f->params);
    free_stmt(f->body);
    free(f);
}

void ast_free_program(Program *p) {
    if (!p) return;
    for (int i = 0; i < p->func_count; i++) free_func(p->funcs[i]);
    free(p->funcs);
    free(p);
}
