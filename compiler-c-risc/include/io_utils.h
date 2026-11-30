/*
 * io_utils.h - File reading helper.
 */
#ifndef IO_UTILS_H
#define IO_UTILS_H

/* Reads the whole file at `path` into a heap-allocated NUL-terminated string,
 * writing its length (excluding the NUL) to *out_length. Returns NULL on
 * failure (a message is printed to stderr). The caller must free() it. */
char *read_file(const char *path, int *out_length);

#endif /* IO_UTILS_H */
