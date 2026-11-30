/*
 * ccrisc - a small C-subset compiler for the Retro RISC Machine.
 *
 * Pipeline: source text -> lexer -> parser (AST) -> code generator.
 * The output is RISC-V assembly text for the sibling assembler `rrmasm`,
 * which turns it into the CPU's memfile.dat.
 *
 * Usage: ccrisc [-o out.s] <in1.c> [in2.c ...]     (default output: stdout)
 *
 * Multiple input files are concatenated into one translation unit, which is
 * how libraries work: compile the library sources together with the program,
 * e.g.  ccrisc -o game.s lib/rrm.c game.c
 * Only functions reachable from main() are emitted, so unused library
 * functions cost nothing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "io_utils.h"
#include "lexer.h"
#include "parser.h"
#include "codegen.h"

int main(int argc, char **argv) {
    const char *out_path = NULL;
    const char *inputs[64];
    int n_inputs = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) { fprintf(stderr, "error: -o needs an argument\n"); return 1; }
            out_path = argv[++i];
        } else if (n_inputs < 64) {
            inputs[n_inputs++] = argv[i];
        } else {
            fprintf(stderr, "error: too many input files\n"); return 1;
        }
    }
    if (n_inputs == 0) {
        fprintf(stderr, "usage: %s [-o out.s] <in1.c> [in2.c ...]\n", argv[0]);
        return 1;
    }

    /* Concatenate every input file into one source buffer. */
    char *source = NULL;
    int   total = 0;
    for (int i = 0; i < n_inputs; i++) {
        int len = 0;
        char *part = read_file(inputs[i], &len);
        if (!part) { free(source); return 2; }
        char *tmp = realloc(source, (size_t)total + len + 2);
        if (!tmp) { free(part); free(source); return 2; }
        source = tmp;
        memcpy(source + total, part, (size_t)len);
        total += len;
        source[total++] = '\n';   /* separate files */
        free(part);
    }
    source[total] = '\0';

    int tok_count = 0;
    Token *tokens = lexer_scan(source, total, &tok_count);
    free(source);
    if (!tokens) { fprintf(stderr, "error: tokenization failed\n"); return 3; }

    Program *prog = parser_run(tokens, tok_count);
    lexer_free_tokens(tokens, tok_count);
    if (!prog) return 4;   /* parser reported the error */

    FILE *out = stdout;
    if (out_path) {
        out = fopen(out_path, "w");
        if (!out) { fprintf(stderr, "error: cannot open '%s' for writing\n", out_path); ast_free_program(prog); return 5; }
    }

    int rc = codegen_run(prog, out);

    if (out != stdout) fclose(out);
    ast_free_program(prog);

    if (rc == 0 && out_path) fprintf(stderr, "ccrisc: wrote %s\n", out_path);
    return rc ? 6 : 0;
}
