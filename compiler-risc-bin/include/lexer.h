/*
 * lexer.h - Tokenizer for the Retro RISC assembly language.
 *
 * Turns a NUL-terminated source string into a flat array of tokens, tracking
 * source line numbers for diagnostics. Line comments start with '//' or '#'.
 */
#ifndef LEXER_H
#define LEXER_H

#include "isa.h"

typedef enum {
    TK_MNEMONIC,  /* instruction; .op is set                     */
    TK_REG,       /* register; .reg holds 0..31                  */
    TK_NUM,       /* integer literal; .num holds the value       */
    TK_ID,        /* identifier (label definition or reference)  */
    TK_COMMA,
    TK_LPAREN,
    TK_RPAREN,
    TK_COLON,
    TK_EOF,
    TK_ERROR      /* unrecognized input; .text holds the lexeme  */
} TokenType;

typedef struct {
    TokenType     type;
    const OpInfo *op;    /* TK_MNEMONIC          */
    int           reg;   /* TK_REG               */
    long          num;   /* TK_NUM               */
    char         *text;  /* TK_ID / TK_ERROR (owned copy of lexeme) */
    int           line;  /* 1-based source line  */
} Token;

/* Tokenizes `source` (length `length`). On success returns a heap array of
 * Tokens terminated by a TK_EOF token and writes the token count (including
 * the EOF) to *out_count. The caller owns the array; free it with
 * lexer_free_tokens(). Returns NULL only on allocation failure. */
Token *lexer_scan(const char *source, int length, int *out_count);

/* Frees a token array returned by lexer_scan (including owned lexemes). */
void lexer_free_tokens(Token *tokens, int count);

/* Human-readable name for a token type (for error messages). */
const char *token_type_name(TokenType type);

#endif /* LEXER_H */
