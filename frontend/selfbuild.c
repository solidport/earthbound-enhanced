/* Self-building engine (docs/SELF_BUILD.md, phase B): when there is no
 * game.elf (or it was made for an older engine), make the game code from the
 * player's ROM at start-up, as machine code, and run that. Takes about a
 * second; nothing is written to the SD card. */
#include "selfbuild.h"
#include "platform.h"
#include "eb_game.h"
#include "translator.h"
#include "mc.h"
#include "jit_rt.h"

#include <stdlib.h>
#include <string.h>

#ifdef __WIIU__
#include <coreinit/time.h>
/* launcher 6 and later: copies code into the codegen area */
extern void *eb_codegen_place(const void *src, uint32_t size) __attribute__((weak));
#endif

const int eb_engine_selfbuild = 1;            /* tells the launcher this engine can */
extern const unsigned char eb_codemap[];      /* data/codemap.bin, built in */
extern const unsigned int eb_codemap_size;

int eb_selfbuild_possible(void)
{
#ifdef __WIIU__
    return eb_codegen_place != NULL;
#else
    return 0;
#endif
}

static void log_line(void *u, const char *m) { (void)u; eb_log("build: %s", m); }

static uint32_t *spc_off;
static void spc_code(void *user, unsigned pc, uint32_t label)
{
    (void)label;
    int64_t off = mc_find_label((mc_buf_t *)user, pc);
    spc_off[pc] = off >= 0 ? (uint32_t)off + 1 : 0;
}

int eb_selfbuild(const uint8_t *rom, size_t rom_len)
{
#ifdef __WIIU__
    if (!eb_codegen_place) { eb_log("build: this launcher can't run code built here (needs launcher 6)"); return -1; }
    OSTime t0 = OSGetTime();
    static mc_buf_t b;
    memset(&b, 0, sizeof b);
    b.cap = 16u << 20;
    b.code = malloc(b.cap);
    spc_off = malloc(0x10000 * sizeof *spc_off);
    if (!b.code || !spc_off) { eb_log("build: out of memory"); return -1; }
    memset(spc_off, 0, 0x10000 * sizeof *spc_off);
    b.cpu_p = jit_cpu_p();
    mc_backend_t be;
    mc_ppc_backend(&b, &be);
    tr_out_t out = { NULL, log_line, NULL };
    tr_mc_result_t res;
    if (tr_build_65816_mc(rom, rom_len, eb_codemap, eb_codemap_size, &be, jit_helper, &out, &res) != 0 ||
        tr_build_spc_mc(rom, rom_len, &be, jit_helper, &out, spc_code, &b) != 0 || mc_link(&b) != 0) {
        eb_log("build: failed");
        return -1;
    }
    uint8_t *run = eb_codegen_place(b.code, (uint32_t)b.len);
    if (!run) { eb_log("build: no room for %u bytes of code", (unsigned)b.len); return -1; }
    size_t nf = b.nfuncs - 1;                         /* the last routine is the sound driver */
    eb_func_entry_t *tab = malloc(nf * sizeof *tab);
    if (!tab) return -1;
    for (size_t i = 0; i < nf; i++) { tab[i].addr = b.funcs[i].addr; tab[i].fn = (eb_fn_t)(void *)(run + b.funcs[i].off); }
    for (unsigned pc = 0; pc < 0x10000; pc++) if (spc_off[pc]) jit_spc_set_code(pc, run + spc_off[pc] - 1);
    static eb_game_t g;
    g.magic = EB_GAME_MAGIC;
    g.abi = EB_ABI_HASH;
    g.functions = tab;
    g.function_count = nf;
    g.vec_nmi = res.vec_nmi; g.vec_irq = res.vec_irq; g.vec_reset = res.vec_reset;
    g.spc_exec = (void (*)(void))(void *)(run + b.funcs[nf].off);
    g.built = "on this console";
    g_game = &g;
    eb_log("build: game code made from your ROM: %d routines + sound driver, %u KB, %llu ms",
           res.functions, (unsigned)(b.len / 1024), (unsigned long long)OSTicksToMilliseconds(OSGetTime() - t0));
    free(b.code);
    free(spc_off);
    mc_free(&b);
    return 0;
#else
    (void)rom; (void)rom_len;
    return -1;
#endif
}
