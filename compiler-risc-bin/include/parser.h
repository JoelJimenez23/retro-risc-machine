/*
 * parser.h - Turns a token stream into an Instruction array.
 */
#ifndef PARSER_H
#define PARSER_H

#include "lexer.h"
#include "ast.h"

/* Parses `tokens` (a TK_EOF-terminated array). On success returns a heap array
 * of Instructions and writes the count to *out_count. On a syntax error prints
 * a diagnostic to stderr and returns NULL. Each Instruction owns its label
 * copy, so the token array may be freed as soon as parsing returns. The caller
 * owns the result; free it with parser_free_instructions(). */
Instruction *parser_run(Token *tokens, int count, int *out_count);

void parser_free_instructions(Instruction *instructions, int count);

#endif /* PARSER_H */
