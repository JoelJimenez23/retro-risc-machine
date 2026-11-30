/*
 * io_utils.h - File reading and machine-word output helpers.
 */
#ifndef IO_UTILS_H
#define IO_UTILS_H

#include <stdint.h>
#include <stdio.h>

/* Reads the whole file at `path` into a heap-allocated NUL-terminated string,
 * writing its length (excluding the NUL) to *out_length. Returns NULL on
 * failure (a message is printed to stderr). The caller must free() it. */
char *read_file(const char *path, int *out_length);

/* Writes the encoded program to `path` as text: one instruction per line,
 * each a 32-character string of '0'/'1' (MSB first). This is the exact format
 * the single-cycle CPU's instruction memory expects. Returns 0 on success. */
int write_memfile(const char *path, const uint32_t *words, int count);

/* Formats a 32-bit word into `out` (must hold at least 33 bytes) as MSB-first
 * binary text. */
void word_to_binary(uint32_t word, char out[33]);

#endif /* IO_UTILS_H */
