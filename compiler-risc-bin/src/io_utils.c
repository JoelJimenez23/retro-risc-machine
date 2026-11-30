#include "io_utils.h"

#include <stdlib.h>

char *read_file(const char *path, int *out_length) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        fprintf(stderr, "error: cannot open '%s'\n", path);
        return NULL;
    }

    size_t cap = 1024, len = 0;
    char *buf = malloc(cap);
    if (!buf) { fclose(fp); return NULL; }

    int c;
    while ((c = fgetc(fp)) != EOF) {
        if (len + 1 >= cap) {
            cap *= 2;
            char *tmp = realloc(buf, cap);
            if (!tmp) { free(buf); fclose(fp); return NULL; }
            buf = tmp;
        }
        buf[len++] = (char)c;
    }
    buf[len] = '\0';
    fclose(fp);

    if (out_length) *out_length = (int)len;
    return buf;
}

void word_to_binary(uint32_t word, char out[33]) {
    for (int i = 0; i < 32; i++) {
        out[i] = (word & (1u << (31 - i))) ? '1' : '0';
    }
    out[32] = '\0';
}

int write_memfile(const char *path, const uint32_t *words, int count) {
    FILE *out = fopen(path, "w");
    if (!out) {
        fprintf(stderr, "error: cannot create '%s'\n", path);
        return 1;
    }
    char line[33];
    for (int i = 0; i < count; i++) {
        word_to_binary(words[i], line);
        fprintf(out, "%s\n", line);
    }
    fclose(out);
    return 0;
}
