/* ebtranslate: command-line front end for the translator.
 *   ebtranslate <rom.sfc> <codemap.bin> <out-dir>
 * Writes the game code (C) for the player's ROM into out-dir. */
#include "translator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    uint8_t *b = n > 0 ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    *len = (size_t)n;
    return b;
}

static int write_file(void *user, const char *name, const char *data, size_t len)
{
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", (const char *)user, name);
    FILE *f = fopen(p, "wb");
    if (!f) { fprintf(stderr, "can't write %s\n", p); return -1; }
    int ok = fwrite(data, 1, len, f) == len;
    return (fclose(f) == 0 && ok) ? 0 : -1;
}

static void log_line(void *user, const char *msg) { (void)user; puts(msg); }

#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir((p), 0777)
#endif

/* the first .sfc/.smc in rom/ (the release ZIP's rom folder) */
static int find_rom(char *out, size_t cap)
{
    DIR *d = opendir("rom");
    if (!d) return 0;
    struct dirent *e;
    int found = 0;
    while (!found && (e = readdir(d))) {
        size_t l = strlen(e->d_name);
        const char *x = l > 4 ? e->d_name + l - 4 : "";
        if (!strcmp(x, ".sfc") || !strcmp(x, ".SFC") || !strcmp(x, ".smc") || !strcmp(x, ".SMC")) {
            snprintf(out, cap, "rom/%s", e->d_name);
            found = 1;
        }
    }
    closedir(d);
    return found;
}

int main(int argc, char **argv)
{
    char rom_found[512];
    char *defaults[4];
    if (argc == 1 && find_rom(rom_found, sizeof rom_found)) {
        /* no arguments: rom/<your rom> + codemap.bin -> game-code/ */
        MKDIR("game-code");
        defaults[0] = argv[0]; defaults[1] = rom_found; defaults[2] = "codemap.bin"; defaults[3] = "game-code";
        printf("using %s, writing game-code/\n", rom_found);
        argc = 4;
        argv = defaults;
    }
    if (argc == 3 && !strcmp(argv[1], "--spc-helpers")) {      /* developers: regenerate native/runtime/jit_spc.c */
        sbuf_t b = { 0 };
        if (tr_gen_spc_helpers(&b) != 0) return 1;
        return write_file(".", argv[2], b.p, b.n);
    }
    if (argc != 4) { fprintf(stderr, "usage: ebtranslate <rom.sfc> <codemap.bin> <out-dir>\n"); return 2; }
    size_t rl, cl;
    uint8_t *rom = slurp(argv[1], &rl), *cm = slurp(argv[2], &cl);
    if (!rom) { fprintf(stderr, "can't read %s\n", argv[1]); return 1; }
    if (!cm) { fprintf(stderr, "can't read %s\n", argv[2]); return 1; }
    const uint8_t *r = rom;
    if (rl % 1024 == 512) { r += 512; rl -= 512; }         /* copier header */
    tr_out_t out = { write_file, log_line, argv[3] };
    if (tr_translate_65816(r, rl, cm, cl, &out) != 0) return 1;
    if (tr_translate_spc(r, rl, &out) != 0) return 1;
    return 0;
}
