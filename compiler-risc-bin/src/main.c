/*
 * rrmasm - the Retro RISC Machine assembler.
 *
 * Pipeline: source text -> lexer -> parser -> code generator -> memfile.
 * The output is an ASCII "0"/"1" image (32 chars per line) ready to be loaded
 * by the single-cycle Verilog CPU.
 *
 * Usage: rrmasm <source.txt> [output.dat]     (default output: memfile.dat)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "io_utils.h"
#include "lexer.h"
#include "parser.h"
#include "codegen.h"

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "usage: %s <source> [output.dat]\n", argv[0]);
        return 1;
    }
    const char *in_path  = argv[1];
    const char *out_path = (argc == 3) ? argv[2] : "memfile.dat";

    int length = 0;
    char *source = read_file(in_path, &length);
    if (!source) return 2;

    int tok_count = 0;
    Token *tokens = lexer_scan(source, length, &tok_count);
    free(source);
    if (!tokens) {
        fprintf(stderr, "error: tokenization failed\n");
        return 3;
    }

    int instr_count = 0;
    Instruction *program = parser_run(tokens, tok_count, &instr_count);
    lexer_free_tokens(tokens, tok_count);
    if (!program) return 4;  /* parser already reported the error */

    int word_count = 0;
    uint32_t *words = codegen_run(program, instr_count, &word_count);
    parser_free_instructions(program, instr_count);
    if (!words) return 5;    /* codegen already reported the error */

    int rc = write_memfile(out_path, words, word_count);
    free(words);
    if (rc != 0) return 6;

    printf("assembled %d instruction(s) -> %s\n", word_count, out_path);
    return 0;
}
