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

/* allocation with only malloc/free (the engine runs on launchers whose
 * symbol tables have no calloc/realloc/strdup) */
void *tr_zalloc(size_t n);
void *tr_grow(void *p, size_t old_bytes, size_t new_bytes);
char *tr_strdup(const char *s);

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


/* ---------------------------------------------------- machine code (phase B)
 * The same translation, written as machine code through a back end
 * (mc_x64.c, mc_ppc.c). Each game instruction becomes calls to the engine's
 * helpers (native/runtime/jit_rt.c) plus native branches and calls. */
typedef struct mc_backend {
    void *ctx;
    void (*func_begin)(void *ctx, uint32_t entry);
    void (*insn)(void *ctx, uint32_t addr);                   /* code for this 65816 address starts here */
    void (*call)(void *ctx, const void *fn, uint32_t a, uint32_t b, uint32_t c);
    void (*call_routine)(void *ctx, uint32_t entry);          /* another generated routine */
    void (*branch_p)(void *ctx, uint8_t mask, int if_set, uint32_t target);
    void (*jump)(void *ctx, uint32_t target);
    void (*return_if)(void *ctx);                             /* return if the last call gave nonzero */
    void (*branch_result)(void *ctx, int if_nonzero, uint32_t target);  /* on the last call's result */
    void (*jump_to_result)(void *ctx);                        /* jump to the code address the last call returned; 0 = return */
    void (*ret)(void *ctx);
    int  (*func_end)(void *ctx);                              /* nonzero = error */
} mc_backend_t;

typedef struct {
    uint32_t vec_nmi, vec_irq, vec_reset;
    int functions;
} tr_mc_result_t;

/* helper lookup (the engine's jit_helper) */
typedef const void *(*tr_helper_fn)(const char *name);
int tr_gen_spc_helpers(sbuf_t *b);   /* writes native/runtime/jit_spc.c */
/* The sound driver as one machine-code routine (label 0xFF000000). After
 * linking, spc_code(user, pc, offset) is called for every driver address
 * so the engine can fill its address -> code table. */
#define TR_SPC_ROUTINE 0xFF000000u
int tr_build_spc_mc(const uint8_t *rom, size_t rom_len, const mc_backend_t *be, tr_helper_fn helper, const tr_out_t *out,
                    void (*spc_code)(void *user, unsigned pc, uint32_t label), void *user);
int tr_build_65816_mc(const uint8_t *rom, size_t rom_len, const uint8_t *codemap, size_t cm_len,
                      const mc_backend_t *be, tr_helper_fn helper, const tr_out_t *out, tr_mc_result_t *res);

#endif
