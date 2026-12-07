/* jittest: runs the game headless and prints a fingerprint of work RAM and
 * the picture after every frame, so the C-compiled game code and the
 * machine-code game code (self-building engine) can be compared frame by
 * frame. Development only; needs the player's ROM.
 *
 *   jittest <rom.sfc> <save.srm|-> <frames> <script> [codemap.bin]
 *
 * Built twice: with the generated C (EB_NATIVE_GEN) and with -DJIT, where
 * the game code is built in memory from the ROM and codemap.bin instead.
 * script: as widetest ("frames:buttons" steps, "pulse:N:B").
 */
#include "snes_hw.h"
#include "cpu65.h"
#include "eb_game.h"
#include "rominfo.h"

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef JIT
#include "translator.h"
#include "mc.h"
#include "jit_rt.h"
#include <sys/mman.h>
#ifdef JIT_PPC
#include "ppcsim.h"
static uint32_t a32(mc_buf_t *b, const void *p) { (void)b; return ppcsim_addr32(p); }
/* host-callable stubs: mov edi, ppc address; mov rax, ppcsim_call; jmp rax */
static uint8_t *stubs;
static size_t nstub;
static void *stub(uint32_t ppc)
{
    uint8_t *p = stubs + 32 * nstub++;
    p[0] = 0xBF; memcpy(p + 1, &ppc, 4);
    p[5] = 0x48; p[6] = 0xB8; uint64_t f = (uint64_t)(uintptr_t)ppcsim_call; memcpy(p + 7, &f, 8);
    p[15] = 0xFF; p[16] = 0xE0;
    return p;
}
#endif
static mc_buf_t mb;
static void spc_code(void *u, unsigned pc, uint32_t label)
{
    (void)u;
    (void)label;
    int64_t off = mc_find_label(&mb, pc);
#ifdef JIT_PPC
    jit_spc_set_code(pc, off >= 0 ? (void *)(uintptr_t)ppcsim_code_addr((uint32_t)off) : NULL);
#else
    jit_spc_set_code(pc, off >= 0 ? mb.code + off : NULL);
#endif
}
#endif

static jmp_buf stop_jmp;
typedef struct { int frames; uint16_t pad; int pulse; } step_t;
static step_t steps[256];
static int nsteps, cur, cur_frame, max_frames;

void hw_log(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n"); }
void hw_fatal(void) { longjmp(stop_jmp, 2); }

static uint16_t parse_buttons(const char *s)
{
    uint16_t b = 0;
    for (; *s && *s != ':' && *s != ','; s++) switch (*s) {
        case 'U': b |= 0x0800; break; case 'D': b |= 0x0400; break; case 'L': b |= 0x0200; break;
        case 'R': b |= 0x0100; break; case 'A': b |= 0x0080; break; case 'B': b |= 0x8000; break;
        case 'X': b |= 0x0040; break; case 'Y': b |= 0x4000; break; case 'S': b |= 0x1000; break;
        case 's': b |= 0x2000; break; default: break;
    }
    return b;
}

static uint64_t fnv(const void *p, size_t n, uint64_t h)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001b3ull; }
    return h;
}

void hw_frame_hook(void)
{
    uint64_t h = fnv(g_wram, sizeof g_wram, 0xcbf29ce484222325ull);
    uint64_t f = fnv(g_frame, 256 * 224 * 2, 0xcbf29ce484222325ull);
    static uint64_t snd = 0xcbf29ce484222325ull;
    printf("frame %u wram %016llx picture %016llx sound %016llx\n", g_hw.frame, (unsigned long long)h, (unsigned long long)f,
           (unsigned long long)snd);
    if ((int)g_hw.frame >= max_frames) longjmp(stop_jmp, 1);
    uint16_t pad = 0;
    if (cur < nsteps) {
        step_t *s = &steps[cur];
        pad = s->pulse ? ((cur_frame % 30) < 6 ? s->pad : 0) : s->pad;
        if (++cur_frame >= s->frames) { cur++; cur_frame = 0; }
    }
    g_hw.pad[0] = pad;
    static int16_t abuf[8192 * 2];
    size_t got = hw_audio_read(abuf, 8192);
    snd = fnv(abuf, got * 4, snd);
}

static uint8_t *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint8_t *b = malloc((size_t)n);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); return NULL; }
    fclose(f);
    *len = (size_t)n;
    return b;
}

#ifdef JIT
static void log_line(void *u, const char *m) { (void)u; fprintf(stderr, "%s\n", m); }

static int build_jit(const uint8_t *rom, size_t rl, const char *cm_path)
{
    size_t cl;
    uint8_t *cm = slurp(cm_path, &cl);
    if (!cm) { fprintf(stderr, "no code map\n"); return -1; }
    mc_buf_t *b = &mb;
    b->cap = 64u << 20;
    b->code = mmap(NULL, b->cap, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (b->code == MAP_FAILED) return -1;
    b->cpu_p = jit_cpu_p();
    mc_backend_t be;
#ifdef JIT_PPC
    b->addr32 = a32;
    ppcsim_init(b->code, 0, jit_cpu_p());
    mc_ppc_backend(b, &be);
    stubs = mmap(NULL, 1 << 20, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#else
    mc_x64_backend(b, &be);
#endif
    tr_out_t out = { NULL, log_line, NULL };
    tr_mc_result_t res;
    clock_t t0 = clock();
    if (tr_build_65816_mc(rom, rl, cm, cl, &be, jit_helper, &out, &res) != 0) { fprintf(stderr, "build failed\n"); return -1; }
    if (tr_build_spc_mc(rom, rl, &be, jit_helper, &out, spc_code, NULL) != 0) { fprintf(stderr, "sound driver build failed\n"); return -1; }
    if (mc_link(b) != 0) { fprintf(stderr, "link failed\n"); return -1; }
    fprintf(stderr, "machine code: %d routines + sound driver, %zu bytes, %.2f s\n", res.functions, b->len, (double)(clock() - t0) / CLOCKS_PER_SEC);
    size_t nf = b->nfuncs - 1;                       /* the last one is the sound driver */
    eb_func_entry_t *tab = malloc(nf * sizeof *tab);
#ifdef JIT_PPC
    ppcsim_init(b->code, b->len, jit_cpu_p());
    for (size_t i = 0; i < nf; i++) { tab[i].addr = b->funcs[i].addr; tab[i].fn = (eb_fn_t)stub(ppcsim_code_addr(b->funcs[i].off)); }
#else
    for (size_t i = 0; i < nf; i++) { tab[i].addr = b->funcs[i].addr; tab[i].fn = (eb_fn_t)(void *)(b->code + b->funcs[i].off); }
#endif
    static eb_game_t g;
    g.magic = EB_GAME_MAGIC; g.abi = EB_ABI_HASH; g.functions = tab; g.function_count = nf;
    g.vec_nmi = res.vec_nmi; g.vec_irq = res.vec_irq; g.vec_reset = res.vec_reset;
#ifdef JIT_PPC
    g.spc_exec = (void (*)(void))stub(ppcsim_code_addr(b->funcs[nf].off));
#else
    g.spc_exec = (void (*)(void))(void *)(b->code + b->funcs[nf].off);
#endif
    g.built = "in memory";
    g_game = &g;
    return 0;
}
#endif

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "usage: jittest rom save frames script [codemap]\n"); return 2; }
    size_t n;
    uint8_t *rom = slurp(argv[1], &n);
    if (!rom) return 1;
    eb_rom_info info;
    if (!eb_rom_identify(rom, n, &info)) return 1;
    max_frames = atoi(argv[3]);
    for (char *p = argv[4]; *p && nsteps < 256;) {
        step_t *s = &steps[nsteps++];
        memset(s, 0, sizeof *s);
        if (strncmp(p, "pulse:", 6) == 0) { s->pulse = 1; p += 6; }
        s->frames = atoi(p);
        p = strchr(p, ':'); if (!p) break; p++;
        s->pad = parse_buttons(p);
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
    }
#ifdef JIT
    if (argc < 6 || build_jit(rom + info.offset, info.size, argv[5]) != 0) return 1;
#endif
    hw_reset(rom + info.offset);
    if (strcmp(argv[2], "-") != 0) {
        FILE *sf = fopen(argv[2], "rb");
        if (sf) { size_t got = fread(g_sram, 1, sizeof g_sram, sf); fclose(sf); (void)got; }
    }
    clock_t t0 = clock();
    int r = setjmp(stop_jmp);
    if (r == 0) hw_run();
    fprintf(stderr, "stopped %s at frame %u after %.2f s\n", r == 1 ? "normally" : "on an error", g_hw.frame,
            (double)(clock() - t0) / CLOCKS_PER_SEC);
    return r == 1 ? 0 : 1;
}
