/*
 * parser.h - Recursive-descent parser: tokens -> AST Program.
 */
#ifndef PARSER_H
#define PARSER_H

#include "lexer.h"
#include "ast.h"

/* Parses a TK_EOF-terminated token array into a Program. On a syntax error
 * prints a diagnostic to stderr and returns NULL. The caller owns the result;
 * free it with ast_free_program(). */
Program *parser_run(Token *tokens, int count);

#endif /* PARSER_H */
