#include "lexer.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>

/* ---- Token buffer ------------------------------------------------- */

typedef struct {
    Token *items;
    int    count;
    int    cap;
} TokenBuf;

static int buf_push(TokenBuf *b, Token t) {
    if (b->count >= b->cap) {
        int nc = (b->cap == 0) ? 64 : b->cap * 2;
        Token *tmp = realloc(b->items, (size_t)nc * sizeof(Token));
        if (!tmp) return 0;
        b->items = tmp;
        b->cap = nc;
    }
    b->items[b->count++] = t;
    return 1;
}

/* ---- Keyword table ------------------------------------------------ */

static TokenType keyword_type(const char *s) {
    if (strcmp(s, "int") == 0)    return TK_KW_INT;
    if (strcmp(s, "void") == 0)   return TK_KW_VOID;
    if (strcmp(s, "if") == 0)     return TK_KW_IF;
    if (strcmp(s, "else") == 0)   return TK_KW_ELSE;
    if (strcmp(s, "while") == 0)  return TK_KW_WHILE;
    if (strcmp(s, "for") == 0)    return TK_KW_FOR;
    if (strcmp(s, "return") == 0) return TK_KW_RETURN;
    return TK_IDENT;
}

/* ---- Helpers ------------------------------------------------------ */

static Token make(TokenType type, int line) {
    Token t = {0};
    t.type = type;
    t.line = line;
    return t;
}

static char *dup_range(const char *start, int len) {
    char *s = malloc((size_t)len + 1);
    if (!s) return NULL;
    memcpy(s, start, (size_t)len);
    s[len] = '\0';
    return s;
}

/* ---- Scanner ------------------------------------------------------ */

Token *lexer_scan(const char *source, int length, int *out_count) {
    TokenBuf buf = {0};
    int line = 1;
    int i = 0;

    while (i < length) {
        char c = source[i];

        /* whitespace */
        if (c == '\n') { line++; i++; continue; }
        if (isspace((unsigned char)c)) { i++; continue; }

        /* comments */
        if (c == '/' && i + 1 < length && source[i + 1] == '/') {
            i += 2;
            while (i < length && source[i] != '\n') i++;
            continue;
        }
        if (c == '/' && i + 1 < length && source[i + 1] == '*') {
            i += 2;
            while (i + 1 < length && !(source[i] == '*' && source[i + 1] == '/')) {
                if (source[i] == '\n') line++;
                i++;
            }
            i += 2; /* consume closing */
            continue;
        }

        /* identifiers / keywords */
        if (isalpha((unsigned char)c) || c == '_') {
            int start = i;
            while (i < length && (isalnum((unsigned char)source[i]) || source[i] == '_')) i++;
            char *text = dup_range(source + start, i - start);
            if (!text) { lexer_free_tokens(buf.items, buf.count); return NULL; }
            TokenType kw = keyword_type(text);
            Token t = make(kw, line);
            if (kw == TK_IDENT) t.text = text; else free(text);
            if (!buf_push(&buf, t)) { free(t.text); lexer_free_tokens(buf.items, buf.count); return NULL; }
            continue;
        }

        /* integer literals (decimal or 0x hex) */
        if (isdigit((unsigned char)c)) {
            int start = i;
            long val;
            if (c == '0' && i + 1 < length && (source[i + 1] == 'x' || source[i + 1] == 'X')) {
                i += 2;
                while (i < length && isxdigit((unsigned char)source[i])) i++;
                val = strtol(source + start, NULL, 16);
            } else {
                while (i < length && isdigit((unsigned char)source[i])) i++;
                val = strtol(source + start, NULL, 10);
            }
            Token t = make(TK_INT_LIT, line);
            t.value = val;
            if (!buf_push(&buf, t)) { lexer_free_tokens(buf.items, buf.count); return NULL; }
            continue;
        }

        /* two-character operators */
        if (i + 1 < length) {
            char c2 = source[i + 1];
            TokenType two = TK_EOF; /* sentinel meaning "none" */
            if (c == '<' && c2 == '<') two = TK_SHL;
            else if (c == '>' && c2 == '>') two = TK_SHR;
            else if (c == '<' && c2 == '=') two = TK_LE;
            else if (c == '>' && c2 == '=') two = TK_GE;
            else if (c == '=' && c2 == '=') two = TK_EQ;
            else if (c == '!' && c2 == '=') two = TK_NE;
            else if (c == '&' && c2 == '&') two = TK_AND;
            else if (c == '|' && c2 == '|') two = TK_OR;
            if (two != TK_EOF) {
                if (!buf_push(&buf, make(two, line))) { lexer_free_tokens(buf.items, buf.count); return NULL; }
                i += 2;
                continue;
            }
        }

        /* single-character tokens */
        TokenType one;
        switch (c) {
            case '(': one = TK_LPAREN; break;
            case ')': one = TK_RPAREN; break;
            case '{': one = TK_LBRACE; break;
            case '}': one = TK_RBRACE; break;
            case '[': one = TK_LBRACK; break;
            case ']': one = TK_RBRACK; break;
            case ';': one = TK_SEMI;   break;
            case ',': one = TK_COMMA;  break;
            case '=': one = TK_ASSIGN; break;
            case '+': one = TK_PLUS;   break;
            case '-': one = TK_MINUS;  break;
            case '*': one = TK_STAR;   break;
            case '/': one = TK_SLASH;  break;  /* comments handled above */
            case '%': one = TK_PERCENT;break;
            case '&': one = TK_AMP;    break;
            case '|': one = TK_PIPE;   break;
            case '^': one = TK_CARET;  break;
            case '~': one = TK_TILDE;  break;
            case '<': one = TK_LT;     break;
            case '>': one = TK_GT;     break;
            case '!': one = TK_NOT;    break;
            default: {
                Token t = make(TK_ERROR, line);
                t.text = dup_range(source + i, 1);
                buf_push(&buf, t);
                i++;
                continue;
            }
        }
        if (!buf_push(&buf, make(one, line))) { lexer_free_tokens(buf.items, buf.count); return NULL; }
        i++;
    }

    if (!buf_push(&buf, make(TK_EOF, line))) { lexer_free_tokens(buf.items, buf.count); return NULL; }
    if (out_count) *out_count = buf.count;
    return buf.items;
}

void lexer_free_tokens(Token *tokens, int count) {
    if (!tokens) return;
    for (int i = 0; i < count; i++) {
        if (tokens[i].type == TK_IDENT || tokens[i].type == TK_ERROR) {
            free(tokens[i].text);
        }
    }
    free(tokens);
}

const char *token_type_name(TokenType type) {
    switch (type) {
        case TK_INT_LIT:  return "integer";
        case TK_IDENT:    return "identifier";
        case TK_KW_INT:   return "'int'";
        case TK_KW_VOID:  return "'void'";
        case TK_KW_IF:    return "'if'";
        case TK_KW_ELSE:  return "'else'";
        case TK_KW_WHILE: return "'while'";
        case TK_KW_FOR:   return "'for'";
        case TK_KW_RETURN:return "'return'";
        case TK_LPAREN:   return "'('";
        case TK_RPAREN:   return "')'";
        case TK_LBRACE:   return "'{'";
        case TK_RBRACE:   return "'}'";
        case TK_LBRACK:   return "'['";
        case TK_RBRACK:   return "']'";
        case TK_SEMI:     return "';'";
        case TK_COMMA:    return "','";
        case TK_ASSIGN:   return "'='";
        case TK_PLUS:     return "'+'";
        case TK_MINUS:    return "'-'";
        case TK_STAR:     return "'*'";
        case TK_SLASH:    return "'/'";
        case TK_PERCENT:  return "'%'";
        case TK_AMP:      return "'&'";
        case TK_PIPE:     return "'|'";
        case TK_CARET:    return "'^'";
        case TK_TILDE:    return "'~'";
        case TK_SHL:      return "'<<'";
        case TK_SHR:      return "'>>'";
        case TK_LT:       return "'<'";
        case TK_GT:       return "'>'";
        case TK_LE:       return "'<='";
        case TK_GE:       return "'>='";
        case TK_EQ:       return "'=='";
        case TK_NE:       return "'!='";
        case TK_AND:      return "'&&'";
        case TK_OR:       return "'||'";
        case TK_NOT:      return "'!'";
        case TK_EOF:      return "end of file";
        case TK_ERROR:    return "invalid token";
    }
    return "?";
}
