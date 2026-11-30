/*
 * bin2hex - converts a binary text image ('0'/'1' characters) into hex.
 *
 * Reads the file given on the command line (default: memfile.dat), groups the
 * bits into nibbles and prints 8 hex digits per line to stdout. Whitespace is
 * ignored. Useful for loading the program image into tools that expect $readmemh
 * instead of $readmemb.
 *
 * Usage: bin2hex [input.dat]
 */
#include <stdio.h>
#include <ctype.h>

int main(int argc, char **argv) {
    const char *path = (argc >= 2) ? argv[1] : "memfile.dat";
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "error: cannot open '%s'\n", path);
        return 1;
    }

    int c;
    int bits = 0;          /* bits accumulated into the current nibble (0..4) */
    unsigned nibble = 0;
    int hex_on_line = 0;   /* hex digits emitted on the current line (0..8)   */

    while ((c = fgetc(f)) != EOF) {
        if (c == '0' || c == '1') {
            nibble = (nibble << 1) | (unsigned)(c - '0');
            if (++bits == 4) {
                putchar(nibble < 10 ? (char)('0' + nibble)
                                    : (char)('A' + (nibble - 10)));
                nibble = 0;
                bits = 0;
                if (++hex_on_line == 8) {
                    putchar('\n');
                    hex_on_line = 0;
                }
            }
        } else if (isspace((unsigned char)c)) {
            continue;
        } else {
            fprintf(stderr, "error: invalid character '%c' in '%s'\n", c, path);
            fclose(f);
            return 1;
        }
    }
    fclose(f);

    if (bits != 0) {
        fprintf(stderr, "warning: input ended with %d leftover bit(s)\n", bits);
    }
    if (hex_on_line != 0) {
        putchar('\n');
    }
    return 0;
}
