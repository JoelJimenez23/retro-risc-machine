/*
 * lexer.h - Tokenizer for the ccrisc C subset.
 *
 * Turns a NUL-terminated source string into a flat array of tokens, tracking
 * source line numbers for diagnostics. Line comments start with '//', block
 * comments are delimited by C-style begin/end markers.
 */
#ifndef LEXER_H
#define LEXER_H

typedef enum {
    /* literals / names */
    TK_INT_LIT,   /* integer literal; .value holds the parsed number  */
    TK_IDENT,     /* identifier; .text holds an owned copy            */
    /* keywords */
    TK_KW_INT,
    TK_KW_VOID,
    TK_KW_IF,
    TK_KW_ELSE,
    TK_KW_WHILE,
    TK_KW_FOR,
    TK_KW_RETURN,
    /* punctuation */
    TK_LPAREN, TK_RPAREN,
    TK_LBRACE, TK_RBRACE,
    TK_LBRACK, TK_RBRACK,
    TK_SEMI, TK_COMMA,
    TK_ASSIGN,               /* =                                     */
    /* operators */
    TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH, TK_PERCENT,
    TK_AMP, TK_PIPE, TK_CARET, TK_TILDE,
    TK_SHL, TK_SHR,          /* << >>                                 */
    TK_LT, TK_GT, TK_LE, TK_GE, TK_EQ, TK_NE,
    TK_AND, TK_OR, TK_NOT,   /* && || !                               */
    /* end / error */
    TK_EOF,
    TK_ERROR                 /* unrecognized input; .text holds lexeme */
} TokenType;

typedef struct {
    TokenType type;
    long      value;  /* TK_INT_LIT                                   */
    char     *text;   /* TK_IDENT / TK_ERROR (owned copy of lexeme)   */
    int       line;   /* 1-based source line                          */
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
