/*
 * ast.h - Abstract syntax tree for the ccrisc C subset.
 *
 * A program is a list of function definitions. `main` is the entry point;
 * other functions are inlined at their call sites by the code generator
 * (the target CPU has no `jalr`, so there are no real call/return frames).
 *
 * Types are limited to `int` (32-bit) scalars and `int` arrays / matrices
 * (1-D and 2-D). Everything the parser produces is heap-allocated and owned
 * by the returned Program; free it with ast_free_program().
 */
#ifndef AST_H
#define AST_H

/* ---- Expressions -------------------------------------------------- */

typedef enum {
    EX_INT,       /* integer literal                                  */
    EX_VAR,       /* identifier reference                             */
    EX_INDEX,     /* array/matrix element: name[i] or name[i][j]      */
    EX_UNARY,     /* unary op applied to one operand                  */
    EX_BINARY,    /* binary op applied to two operands                */
    EX_ASSIGN,    /* lvalue = rhs (lvalue is EX_VAR or EX_INDEX)      */
    EX_CALL       /* function / builtin call                          */
} ExprKind;

typedef enum {
    /* unary */
    UOP_NEG,   /* -x  */
    UOP_NOT,   /* !x  */
    UOP_BNOT,  /* ~x  */
    /* binary arithmetic / bitwise */
    BOP_ADD, BOP_SUB, BOP_MUL, BOP_DIV, BOP_MOD,
    BOP_AND, BOP_OR, BOP_XOR, BOP_SHL, BOP_SHR,
    /* comparisons (yield 0/1) */
    BOP_LT, BOP_GT, BOP_LE, BOP_GE, BOP_EQ, BOP_NE,
    /* logical */
    BOP_LAND, BOP_LOR
} OpCode;

typedef struct Expr Expr;

struct Expr {
    ExprKind kind;
    int      line;

    long     ivalue;         /* EX_INT                                */
    char    *name;           /* EX_VAR / EX_INDEX / EX_CALL           */
    OpCode   op;             /* EX_UNARY / EX_BINARY                  */

    Expr    *a;              /* unary operand / binary lhs / assign lvalue */
    Expr    *b;              /* binary rhs / assign rhs               */

    Expr   **index;          /* EX_INDEX: index expressions           */
    int      index_count;    /* 1 (vector) or 2 (matrix)              */

    Expr   **args;           /* EX_CALL arguments                     */
    int      arg_count;
};

/* ---- Statements --------------------------------------------------- */

typedef enum {
    ST_VARDECL,   /* int x; | int x = e; | int a[N]; | int m[H][W];   */
    ST_EXPR,      /* expression statement                             */
    ST_IF,
    ST_WHILE,
    ST_FOR,
    ST_BLOCK,
    ST_RETURN
} StmtKind;

typedef struct Stmt Stmt;

struct Stmt {
    StmtKind kind;
    int      line;

    /* ST_VARDECL */
    char    *var_name;
    int      dim0, dim1;     /* array dims: dim0==0 -> scalar, dim1==0 -> vector */
    Expr    *init;           /* scalar initializer, or NULL           */

    /* ST_EXPR / ST_RETURN */
    Expr    *expr;

    /* ST_IF / ST_WHILE / ST_FOR */
    Expr    *cond;
    Stmt    *then_body;      /* if/while/for body                     */
    Stmt    *else_body;      /* if else                               */
    Stmt    *for_init;       /* for(init; ...)                        */
    Expr    *for_post;       /* for(...; ...; post)                   */

    /* ST_BLOCK */
    Stmt   **items;
    int      item_count;
};

/* ---- Functions & program ------------------------------------------ */

typedef struct {
    char  *name;
    int    is_void;          /* return type: void (1) or int (0)      */
    char **params;           /* parameter names (all int)             */
    int    param_count;
    Stmt  *body;             /* ST_BLOCK                              */
    int    line;
} Func;

typedef struct {
    Func **funcs;
    int    func_count;
} Program;

void ast_free_program(Program *p);

#endif /* AST_H */
