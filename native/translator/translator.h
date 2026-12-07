/* EarthBound translator: the player's ROM + the code map -> game code.
 *
 * Phase A of the self-building engine (docs/SELF_BUILD.md): the same
 * translation as tools/native/recomp65.py and recomp_spc.py, in C, producing
 * byte-identical C source. It needs no Python, no ebsrc and no assembler:
 * only the ROM and data/codemap.bin (instruction addresses and lengths, no
 * game bytes). Later phases emit machine code directly instead of C.
 */
#ifndef EB_TRANSLATOR_H
#define EB_TRANSLATOR_H

#include <stddef.h>
#include <stdint.h>

typedef struct { const char *mn, *mode; } op65_t;
typedef struct { const char *mn, *mode; int len, cycles; } opspc_t;
extern const op65_t tr_ops65[256];
extern const opspc_t tr_opsspc[256];

/* growable text buffer */
typedef struct { char *p; size_t n, cap; } sbuf_t;
void sb_printf(sbuf_t *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void sb_put(sbuf_t *b, const char *s);
void sb_free(sbuf_t *b);

/* One output file. The translator calls this for each file it produces. */
typedef int (*tr_write_fn)(void *user, const char *name, const char *data, size_t len);
/* Progress / messages (may be NULL). */
typedef void (*tr_log_fn)(void *user, const char *msg);

typedef struct {
    tr_write_fn write;
    tr_log_fn log;
    void *user;
} tr_out_t;

/* rom: headerless ROM image. codemap: contents of codemap.bin.
 * Returns 0 on success; on failure, a message is logged. */
int tr_translate_65816(const uint8_t *rom, size_t rom_len, const uint8_t *codemap, size_t cm_len, const tr_out_t *out);
int tr_translate_spc(const uint8_t *rom, size_t rom_len, const tr_out_t *out);

#endif
