/* Self-building engine (docs/SELF_BUILD.md, phase B): when there is no
 * game.elf (or it was made for an older engine), make the game code from the
 * player's ROM at start-up, as machine code, and run that. Takes about a
 * second and a half; the result is saved to the SD card (cache/) and reused
 * until the engine or ROM changes, so later starts take a fraction of that. */
#include "selfbuild.h"
#include "platform.h"
#include "version.h"
#include "eb_game.h"
#include "translator.h"
#include "mc.h"
#include "jit_rt.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef __WIIU__
#include <coreinit/time.h>
/* launcher 6 and later: copies code into the codegen area */
extern void *eb_codegen_place(const void *src, uint32_t size) __attribute__((weak));
#define SB_CAN 1
static uint64_t now_ms(void) { return (uint64_t)OSTicksToMilliseconds(OSGetTime()); }
static uint8_t *place(const void *src, uint32_t size) { return eb_codegen_place ? eb_codegen_place(src, size) : NULL; }
#define BACKEND mc_ppc_backend
#elif defined(__x86_64__) || defined(_M_X64)
/* PC: executable memory from the system; built fresh at every start (a
 * tenth of a second), so nothing is saved */
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif
#define SB_CAN 1
static uint64_t now_ms(void) { return (uint64_t)SDL_GetTicks64(); }
static uint8_t *place(const void *src, uint32_t size)
{
#ifdef _WIN32
    uint8_t *p = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!p) return NULL;
    memcpy(p, src, size);
    DWORD old;
    if (!VirtualProtect(p, size, PAGE_EXECUTE_READ, &old)) return NULL;
    FlushInstructionCache(GetCurrentProcess(), p, size);
    return p;
#else
    uint8_t *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return NULL;
    memcpy(p, src, size);
    if (mprotect(p, size, PROT_READ | PROT_EXEC) != 0) return NULL;
    return p;
#endif
}
#define BACKEND mc_x64_backend
#else
#define SB_CAN 0
#endif

const int eb_engine_selfbuild = 1;            /* tells the launcher this engine can */
extern const unsigned char eb_codemap[];      /* data/codemap.bin, built in */
extern const unsigned int eb_codemap_size;

int eb_selfbuild_possible(void)
{
#ifdef __WIIU__
    return eb_codegen_place != NULL;
#else
    return SB_CAN;
#endif
}

#if SB_CAN
static void log_line(void *u, const char *m) { (void)u; eb_log("build: %s", m); }

#ifdef __WIIU__
/* ---------------------------------------------------------------- cache
 * The built code is saved to the SD card and reused at the next start, as
 * long as it was made by this exact engine at the same place in memory from
 * the same ROM (the code calls the engine's helpers by address). Any update
 * changes the key, so the code is simply built again once. */
#define CACHE_DIR  EB_DATA_ROOT "/cache"
#define CACHE_FILE CACHE_DIR "/game-code.bin"

typedef struct {
    char magic[4];
    uint32_t version, engine, helpers, cpu_p, rom;
    uint32_t code_len, nfuncs, nspc, vec_nmi, vec_irq, vec_reset;
} cache_hdr_t;

static uint32_t fnv32(const void *p, size_t n, uint32_t h)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static void cache_key(cache_hdr_t *h, const uint8_t *rom, size_t rom_len)
{
    static const char build[] = EB_VERSION_STRING " " __DATE__ " " __TIME__;
    memcpy(h->magic, "EBGC", 4);
    h->version = 1;
    h->engine = fnv32(build, sizeof build, fnv32(eb_codemap, eb_codemap_size, 2166136261u));
    h->helpers = (uint32_t)(uintptr_t)jit_helper("s_tick");
    h->cpu_p = (uint32_t)(uintptr_t)jit_cpu_p();
    h->rom = fnv32(rom, rom_len, 2166136261u);
}

#endif   /* __WIIU__ cache key */

static eb_game_t game;

static int install(uint8_t *code, uint32_t len, const uint32_t *funcs, uint32_t nfuncs, const uint32_t *spc, uint32_t nspc,
                   uint32_t vn, uint32_t vi, uint32_t vr, uint32_t spc_entry, const char *how)
{
    uint8_t *run = place(code, len);
    if (!run) { eb_log("build: no room for %u bytes of code", (unsigned)len); return -1; }
    eb_func_entry_t *tab = malloc(nfuncs * sizeof *tab);
    if (!tab) return -1;
    for (uint32_t i = 0; i < nfuncs; i++) { tab[i].addr = funcs[2 * i]; tab[i].fn = (eb_fn_t)(void *)(run + funcs[2 * i + 1]); }
    for (uint32_t i = 0; i < nspc; i++) jit_spc_set_code(spc[2 * i], run + spc[2 * i + 1]);
    game.magic = EB_GAME_MAGIC;
    game.abi = EB_ABI_HASH;
    game.functions = tab;
    game.function_count = nfuncs;
    game.vec_nmi = vn; game.vec_irq = vi; game.vec_reset = vr;
    game.spc_exec = (void (*)(void))(void *)(run + spc_entry);
    game.built = how;
    g_game = &game;
    return 0;
}

#ifdef __WIIU__
/* 0 if the cache was valid and is now running */
static int cache_load(const uint8_t *rom, size_t rom_len)
{
    uint64_t t0 = now_ms();
    FILE *f = fopen(CACHE_FILE, "rb");
    if (!f) return -1;
    cache_hdr_t want, h;
    cache_key(&want, rom, rom_len);
    int rc = -1;
    uint32_t *funcs = NULL, *spc = NULL;
    uint8_t *code = NULL;
    if (fread(&h, sizeof h, 1, f) != 1 || memcmp(&h, &want, offsetof(cache_hdr_t, code_len)) != 0) goto done;
    if (h.nfuncs < 2 || h.nfuncs > 65536 || h.nspc > 0x10000 || h.code_len > (32u << 20)) goto done;
    funcs = malloc(h.nfuncs * 8); spc = malloc(h.nspc * 8 + 8); code = malloc(h.code_len);
    if (!funcs || !spc || !code) goto done;
    if (fread(funcs, 8, h.nfuncs, f) != h.nfuncs || fread(spc, 8, h.nspc, f) != h.nspc ||
        fread(code, 1, h.code_len, f) != h.code_len) goto done;
    /* the last routine is the sound driver */
    eb_log("build: read the saved game code in %llu ms", (unsigned long long)(now_ms() - t0));
    rc = install(code, h.code_len, funcs, h.nfuncs - 1, spc, h.nspc, h.vec_nmi, h.vec_irq, h.vec_reset,
                 funcs[2 * (h.nfuncs - 1) + 1], "on this console (saved)");
done:
    fclose(f);
    free(funcs); free(spc); free(code);
    if (rc != 0) eb_log("build: saved game code is from another version; making it again");
    return rc;
}

static void cache_save(const uint8_t *rom, size_t rom_len, const mc_buf_t *b, const uint32_t *spc_pairs, uint32_t nspc,
                       const tr_mc_result_t *res)
{
    cache_hdr_t h;
    cache_key(&h, rom, rom_len);
    h.code_len = (uint32_t)b->len;
    h.nfuncs = (uint32_t)b->nfuncs;
    h.nspc = nspc;
    h.vec_nmi = res->vec_nmi; h.vec_irq = res->vec_irq; h.vec_reset = res->vec_reset;
#ifdef _WIN32
    _mkdir(CACHE_DIR);
#else
    mkdir(CACHE_DIR, 0777);
#endif
    uint64_t t0 = now_ms();
    /* one buffer, one write: many small writes are slow on the Wii U's SD card */
    size_t total = sizeof h + b->nfuncs * 8 + (size_t)nspc * 8 + b->len;
    uint8_t *all = malloc(total);
    if (!all) { eb_log("build: not enough memory to save the game code"); return; }
    size_t k = 0;
    memcpy(all, &h, sizeof h); k += sizeof h;
    for (size_t i = 0; i < b->nfuncs; i++) {
        uint32_t pair[2] = { b->funcs[i].addr, b->funcs[i].off };
        memcpy(all + k, pair, 8); k += 8;
    }
    memcpy(all + k, spc_pairs, (size_t)nspc * 8); k += (size_t)nspc * 8;
    memcpy(all + k, b->code, b->len);
    FILE *f = fopen(CACHE_FILE ".tmp", "wb");
    if (!f) { free(all); eb_log("build: couldn't save the game code (SD card write-locked?)"); return; }
    int ok = fwrite(all, 1, total, f) == total;
    if (fclose(f) != 0) ok = 0;
    free(all);
    remove(CACHE_FILE);
    if (!ok || rename(CACHE_FILE ".tmp", CACHE_FILE) != 0) { remove(CACHE_FILE ".tmp"); eb_log("build: couldn't save the game code"); return; }
    eb_log("build: saved for the next start (%s, %llu ms)", CACHE_FILE, (unsigned long long)(now_ms() - t0));
}
#endif   /* __WIIU__ cache */

static uint32_t *spc_off;
static void spc_code(void *user, unsigned pc, uint32_t label)
{
    (void)label;
    int64_t off = mc_find_label((mc_buf_t *)user, pc);
    spc_off[pc] = off >= 0 ? (uint32_t)off + 1 : 0;
}

#endif

int eb_selfbuild(const uint8_t *rom, size_t rom_len)
{
#if SB_CAN
    if (!eb_selfbuild_possible()) { eb_log("build: this launcher can't run code built here (needs launcher 6)"); return -1; }
    uint64_t t0 = now_ms();
#ifdef __WIIU__
    if (cache_load(rom, rom_len) == 0) {
        eb_log("build: using the game code saved earlier (%llu ms)", (unsigned long long)(now_ms() - t0));
        return 0;
    }
#endif
    static mc_buf_t b;
    memset(&b, 0, sizeof b);
    b.cap = 16u << 20;
    b.code = malloc(b.cap);
    spc_off = malloc(0x10000 * sizeof *spc_off);
    if (!b.code || !spc_off) { eb_log("build: out of memory"); return -1; }
    memset(spc_off, 0, 0x10000 * sizeof *spc_off);
    b.cpu_p = jit_cpu_p();
    mc_backend_t be;
    BACKEND(&b, &be);
    tr_out_t out = { NULL, log_line, NULL };
    tr_mc_result_t res;
    if (tr_build_65816_mc(rom, rom_len, eb_codemap, eb_codemap_size, &be, jit_helper, &out, &res) != 0 ||
        tr_build_spc_mc(rom, rom_len, &be, jit_helper, &out, spc_code, &b) != 0 || mc_link(&b) != 0) {
        eb_log("build: failed");
        return -1;
    }
    /* tables as (address, offset) pairs, the same form the cache keeps */
    uint32_t *funcs = malloc(b.nfuncs * 8), *spc = malloc(0x10000 * 8), nspc = 0;
    if (!funcs || !spc) return -1;
    for (size_t i = 0; i < b.nfuncs; i++) { funcs[2 * i] = b.funcs[i].addr; funcs[2 * i + 1] = b.funcs[i].off; }
    for (unsigned pc = 0; pc < 0x10000; pc++) if (spc_off[pc]) { spc[2 * nspc] = pc; spc[2 * nspc + 1] = spc_off[pc] - 1; nspc++; }
    size_t nf = b.nfuncs - 1;                         /* the last routine is the sound driver */
    if (install(b.code, (uint32_t)b.len, funcs, (uint32_t)nf, spc, nspc, res.vec_nmi, res.vec_irq, res.vec_reset,
                b.funcs[nf].off, "on this machine") != 0) return -1;
    eb_log("build: game code made from your ROM: %d routines + sound driver, %u KB, %llu ms",
           res.functions, (unsigned)(b.len / 1024), (unsigned long long)(now_ms() - t0));
#ifdef __WIIU__
    cache_save(rom, rom_len, &b, spc, nspc, &res);
#endif
    free(b.code);
    free(spc_off);
    free(funcs);
    free(spc);
    mc_free(&b);
    return 0;
#else
    (void)rom; (void)rom_len;
    eb_log("build: making the game code is not available on this processor yet");
    return -1;
#endif
}
