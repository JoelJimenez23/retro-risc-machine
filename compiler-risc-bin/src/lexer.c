#include "lexer.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    const char *src;
    int         len;
    int         pos;
    int         line;
} Lexer;

/* Grows the token array as needed and appends `tok`. */
static int push_token(Token **list, int *count, int *cap, Token tok) {
    if (*count >= *cap) {
        int new_cap = (*cap == 0) ? 16 : (*cap * 2);
        Token *tmp = realloc(*list, (size_t)new_cap * sizeof(Token));
        if (!tmp) return 0;
        *list = tmp;
        *cap = new_cap;
    }
    (*list)[(*count)++] = tok;
    return 1;
}

/* Copies source[start,end) into a fresh NUL-terminated string. */
static char *dup_lexeme(const char *src, int start, int end) {
    int len = end - start;
    char *s = malloc((size_t)len + 1);
    if (!s) return NULL;
    memcpy(s, src + start, (size_t)len);
    s[len] = '\0';
    return s;
}

/* Skips spaces, tabs, newlines and line comments ('//' or '#'), keeping the
 * line counter up to date. */
static void skip_trivia(Lexer *lx) {
    while (lx->pos < lx->len) {
        char c = lx->src[lx->pos];
        if (c == '\n') {
            lx->line++;
            lx->pos++;
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            lx->pos++;
        } else if (c == '#' ||
                   (c == '/' && lx->pos + 1 < lx->len && lx->src[lx->pos + 1] == '/')) {
            while (lx->pos < lx->len && lx->src[lx->pos] != '\n') {
                lx->pos++;
            }
        } else {
            break;
        }
    }
}

static int is_ident_start(char c) { return isalpha((unsigned char)c) || c == '_' || c == '.'; }
static int is_ident_part(char c)  { return isalnum((unsigned char)c) || c == '_' || c == '.'; }

static Token next_token(Lexer *lx) {
    skip_trivia(lx);

    Token tok = {0};
    tok.line = lx->line;

    if (lx->pos >= lx->len) {
        tok.type = TK_EOF;
        return tok;
    }

    char c = lx->src[lx->pos];
    int start = lx->pos;

    /* Punctuation. */
    switch (c) {
        case ',': lx->pos++; tok.type = TK_COMMA;  return tok;
        case '(': lx->pos++; tok.type = TK_LPAREN; return tok;
        case ')': lx->pos++; tok.type = TK_RPAREN; return tok;
        case ':': lx->pos++; tok.type = TK_COLON;  return tok;
        default: break;
    }

    /* Numbers: optional '-' sign, decimal or 0x hex. */
    if (c == '-' || isdigit((unsigned char)c)) {
        lx->pos++;  /* consume sign or first digit */
        if (lx->pos + 1 <= lx->len && lx->src[start] == '0' &&
            lx->pos < lx->len && (lx->src[lx->pos] == 'x' || lx->src[lx->pos] == 'X')) {
            lx->pos++;  /* consume 'x' */
            while (lx->pos < lx->len && isxdigit((unsigned char)lx->src[lx->pos])) lx->pos++;
        } else {
            while (lx->pos < lx->len && isdigit((unsigned char)lx->src[lx->pos])) lx->pos++;
        }
        char *lexeme = dup_lexeme(lx->src, start, lx->pos);
        tok.type = TK_NUM;
        tok.num  = lexeme ? strtol(lexeme, NULL, 0) : 0;
        free(lexeme);
        return tok;
    }

    /* Identifiers, register names and mnemonics. */
    if (is_ident_start(c)) {
        lx->pos++;
        while (lx->pos < lx->len && is_ident_part(lx->src[lx->pos])) lx->pos++;
        char *lexeme = dup_lexeme(lx->src, start, lx->pos);
        if (!lexeme) { tok.type = TK_ERROR; return tok; }

        int reg = isa_register(lexeme);
        if (reg >= 0) {
            tok.type = TK_REG;
            tok.reg  = reg;
            free(lexeme);
            return tok;
        }
        const OpInfo *op = isa_lookup(lexeme);
        if (op) {
            tok.type = TK_MNEMONIC;
            tok.op   = op;
            free(lexeme);
            return tok;
        }
        tok.type = TK_ID;
        tok.text = lexeme;  /* ownership transferred to the token */
        return tok;
    }

    /* Anything else is an error token carrying the offending character. */
    lx->pos++;
    tok.type = TK_ERROR;
    tok.text = dup_lexeme(lx->src, start, lx->pos);
    return tok;
}

Token *lexer_scan(const char *source, int length, int *out_count) {
    Lexer lx = { source, length, 0, 1 };
    Token *list = NULL;
    int count = 0, cap = 0;

    for (;;) {
        Token tok = next_token(&lx);
        if (!push_token(&list, &count, &cap, tok)) {
            lexer_free_tokens(list, count);
            return NULL;
        }
        if (tok.type == TK_EOF) break;
    }

    if (out_count) *out_count = count;
    return list;
}

void lexer_free_tokens(Token *tokens, int count) {
    if (!tokens) return;
    for (int i = 0; i < count; i++) {
        if (tokens[i].type == TK_ID || tokens[i].type == TK_ERROR) {
            free(tokens[i].text);
        }
    }
    free(tokens);
}

const char *token_type_name(TokenType type) {
    switch (type) {
        case TK_MNEMONIC: return "instruction";
        case TK_REG:      return "register";
        case TK_NUM:      return "number";
        case TK_ID:       return "identifier";
        case TK_COMMA:    return "','";
        case TK_LPAREN:   return "'('";
        case TK_RPAREN:   return "')'";
        case TK_COLON:    return "':'";
        case TK_EOF:      return "end of file";
        case TK_ERROR:    return "invalid token";
        default:          return "unknown";
    }
}
