/* Smoke test for the translator without a ROM: a blank 4 MB image with the
 * real code map must translate without crashing, and a damaged code map must
 * be refused. (Byte-for-byte checks against the Python translator need the
 * player's ROM: tools/native/check_translator.sh.) */
#include "translator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t total;
static int files;
static int count(void *u, const char *name, const char *data, size_t len) { (void)u; (void)name; (void)data; total += len; files++; return 0; }
static void quiet(void *u, const char *m) { (void)u; (void)m; }

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { fprintf(stderr, "no code map\n"); return 1; }
    static uint8_t cm[1 << 20];
    size_t cl = fread(cm, 1, sizeof cm, f);
    fclose(f);
    uint8_t *rom = calloc(4 << 20, 1);
    tr_out_t out = { count, quiet, NULL };
    if (tr_translate_65816(rom, 4 << 20, cm, cl, &out) != 0) { fprintf(stderr, "FAILED: blank ROM\n"); return 1; }
    printf("blank ROM: %d files, %zu bytes\n", files, total);
    if (files < 3 || total < 100000) { fprintf(stderr, "FAILED: too little output\n"); return 1; }
    cm[cl / 2] ^= 0xFF;                       /* damage it: must not crash */
    memcpy(cm, "XXXX", 4);
    if (tr_translate_65816(rom, 4 << 20, cm, cl, &out) == 0) { fprintf(stderr, "FAILED: damaged map accepted\n"); return 1; }
    puts("translator: all passed");
    return 0;
}
