/*
 * codegen.h - Encodes parsed instructions into 32-bit machine words.
 */
#ifndef CODEGEN_H
#define CODEGEN_H

#include <stdint.h>
#include "ast.h"

/* Two-pass assembler: pass 1 assigns an address (PC) to every label, pass 2
 * encodes each real instruction, resolving branch/jump offsets.
 *
 * On success returns a heap array of the encoded words (one per real
 * instruction, label definitions excluded) and writes the word count to
 * *out_count. On error (undefined label, out-of-range immediate, ...) prints a
 * diagnostic to stderr and returns NULL. The caller must free() the result. */
uint32_t *codegen_run(const Instruction *instructions, int count, int *out_count);

#endif /* CODEGEN_H */
