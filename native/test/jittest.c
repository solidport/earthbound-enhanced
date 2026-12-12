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
 *
 * Playing back a player's session (tools/native/replay.py does all this):
 *   EB_REPLAY=events.txt   lines "frame pad margin" from the game's log;
 *                          replaces the script. Also "frame page N file"
 *                          (save page flip), "frame rando spec" and
 *                          "frame splash" (the splash after the logos skipped)
 *                          (needs -DJT_RANDO)
 *   EB_DUMP_DIR, EB_DUMP_FROM, EB_DUMP_EVERY   write pictures (PPM) there
 *   EB_QUIET=1             no per-frame fingerprints
 *   EB_SLOG=from,to        (built with -DJT_SLOG) the 65816 stack pointer, its
 *                          lowest point and the DMA queue's indices each frame
 *   EB_WATCH=from,to       (built with -DJT_SLOG) every write to the DMA queue's
 *                          first entries (7E0400-043F), with the calls leading to it
 *   EB_WATCH_AT=lo,hi      (with EB_WATCH) watch 7E:lo-hi (hex) instead
 *   EB_PARTYLOG=from,to    the party's entities (23-25) and the camera, when they change
 * Built with -DJT_WIDTH: every immediate whose width (from the code map)
 * isn't the register width it runs at is reported once ("WIDTH ...").
 *   EB_V3=n                3D view mode (view3d.c)
 *   EB_FTIME=1             print how long each frame took (stderr)
 *   EB_AUDIO_OUT=file      write the sound (32 kHz stereo, 16-bit raw)
 * Built with -DJT_RANDO (and common/randomizer.c): EB_RANDO=mode,seed,g,s,d
 */
#include "snes_hw.h"
#include "record.h"
#include "rematch.h"
#include "v3scene.h"
#include "cpu65.h"
#include "eb_game.h"
#include "rominfo.h"
#include "levels.h"
#include "remote.h"
#ifdef JT_RANDO
#include "randomizer.h"
#include "eb_items.h"
#include "ngplus.h"
#endif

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

unsigned g_s_lowest = 0xFFFF;
unsigned g_jt_watch_lo = 0x0400, g_jt_watch_hi = 0x0440;
void jt_watch(uint32_t a, uint8_t v)
{
    static unsigned from, to; static int init;
    if (!init) { init = 1; if (getenv("EB_WATCH")) sscanf(getenv("EB_WATCH"), "%u,%u", &from, &to); }
    if (g_hw.frame < from || g_hw.frame > to) return;
    fprintf(stderr, "W F%u %06X <- %02X  D %04X S %04X |", g_hw.frame, a, v, cpu.D, cpu.S);
    for (int k = g_shadow_sp - 1; k >= 0 && k >= g_shadow_sp - 6; k--) fprintf(stderr, " %06X", g_shadow[k]);
    fprintf(stderr, "\n");
}
typedef struct { unsigned frame; uint16_t pad; int margin; int kind; int page; char arg[160]; } replay_ev;
enum { EV_PAD, EV_PAGE, EV_RANDO, EV_SPLASH, EV_GOODS_PAGES, EV_GOODS_FLIP, EV_GOODS_OLD };
/* the frontend's splash after the logos is not shown here; a player's skip
 * of it ("frame splash") takes the game on to the title, as in their game */
static ei_pages_t jt_goods;              /* the second page of goods (replays) */
static int jt_goods_hook(int what, int a, int x)
{
    int mv, mc, r = ei_bag_hook(g_rom, g_wram, &jt_goods, what, a, x, &mv, &mc);
    if (mv && (!getenv("EB_QUIET") || getenv("EB_GOODS_LOG"))) fprintf(stderr, "replay: goods %s %d (char %d) at %u\n", mc < 0 ? "taken from the bag" : "into the bag", mv, mc < 0 ? -mc : mc, g_hw.frame);
    return r;
}
static unsigned splash_skips[8];
static int nsplash_skips;
static int jt_splash(int logos_skipped)
{
    if (!getenv("EB_QUIET") || getenv("EB_SPLASHLOG")) fprintf(stderr, "splash: logos done at frame %u (%s)\n", g_hw.frame, logos_skipped ? "skipped" : "shown");
    if (logos_skipped) return 0;
    for (int i = 0; i < nsplash_skips; i++) if (splash_skips[i] == g_hw.frame) return 1;
    return 0;
}
static const uint8_t *orig_rom_p;
static size_t orig_len_v, orig_img_len_v;   /* the ROM; the whole image (levels.h) */
static uint8_t *pages_sram[16];
static int cur_page_v = 1;

static void ev_page(int page, const char *file)
{
    if (page < 1 || page > 15) return;
    if (!pages_sram[cur_page_v]) pages_sram[cur_page_v] = malloc(sizeof g_sram);
    memcpy(pages_sram[cur_page_v], g_sram, sizeof g_sram);      /* what the game saved there */
    if (pages_sram[page]) memcpy(g_sram, pages_sram[page], sizeof g_sram);
    else {
        memset(g_sram, 0, sizeof g_sram);
        FILE *f = fopen(file, "rb");
        if (f) { size_t got = fread(g_sram, 1, sizeof g_sram, f); fclose(f); (void)got; }
        else fprintf(stderr, "replay: no %s (page %d starts empty)\n", file, page);
    }
    cur_page_v = page;
}

static void ev_rando(const char *spec)
{
#ifdef JT_RANDO
    static uint8_t *copy;
    int m, g, sh, d, ng = 0; unsigned seed;
    if (sscanf(spec, "%d,%x,%d,%d,%d,%d", &m, &seed, &g, &sh, &d, &ng) < 5) return;
    g_eb_max_level = getenv("EB_MAXLEVEL") ? atoi(getenv("EB_MAXLEVEL")) : ng ? EB_LEVEL_LIMIT_NGPLUS : EB_LEVEL_LIMIT_ORIGINAL;
    if (!m && !ng) { g_rom = orig_rom_p; return; }
    if (!copy) copy = malloc(orig_img_len_v);
    memcpy(copy, orig_rom_p, orig_img_len_v);
    if (m) {
        eb_rando_settings rs; eb_rando_result rr;
        eb_rando_defaults(&rs, seed);
        rs.mode = (eb_rando_mode)m; rs.gift_boxes = (uint8_t)g; rs.shops = (uint8_t)sh; rs.enemy_drops = (uint8_t)d;
        if (eb_rando_apply(copy, orig_len_v, &rs, &rr) != 0) memcpy(copy, orig_rom_p, orig_img_len_v);
    }
    if (ng) eb_ngplus_scale_enemies(copy, orig_len_v, ng);
    g_rom = copy;
#else
    (void)spec;
    fprintf(stderr, "replay: randomizer event ignored (build with -DJT_RANDO)\n");
#endif
}
static replay_ev *rev;
static size_t nrev, irev;
static int replaying;

static void dump_frame(void)
{
    static const char *dir; static unsigned from, every; static int init;
    if (!init) {
        init = 1; dir = getenv("EB_DUMP_DIR");
        from = getenv("EB_DUMP_FROM") ? (unsigned)atoi(getenv("EB_DUMP_FROM")) : 0;
        every = getenv("EB_DUMP_EVERY") ? (unsigned)atoi(getenv("EB_DUMP_EVERY")) : 1;
        if (!every) every = 1;
    }
    if (!dir || g_hw.frame < from || (g_hw.frame - from) % every) return;
    if (getenv("EB_DUMP_ONLY")) {                       /* only these frames (comma list) */
        int hit = 0;
        for (const char *q = getenv("EB_DUMP_ONLY"); *q; ) {
            if ((unsigned)atoi(q) == g_hw.frame) hit = 1;
            while (*q && *q != ',') q++;
            if (*q) q++;
        }
        if (!hit) return;
    }
    char fn[512];
    snprintf(fn, sizeof fn, "%s/f%06u.ppm", dir, g_hw.frame);
    FILE *o = fopen(fn, "wb");
    if (!o) return;
    int w = g_wide_margin ? 256 + 2 * g_wide_margin : 256;
    const uint16_t *src = g_v3_ready ? g_v3_frame : g_wide_margin ? g_frame_wide : g_frame;   /* the 3D view when it is on */
    if (g_v3_ready && g_v3_hw && g_v3_scene.ready) {
        /* the scene as the GPU would draw it (at 2x), the overlay on top */
        extern void v3soft_draw(const v3scene *s, float *rgb, int W, int H);
        int W2 = w * 2, H2 = 448;
        static float rgb[PPU_WIDE_MAX * 2 * 448 * 3];
        memset(rgb, 0, sizeof(float) * (size_t)W2 * H2 * 3);
        v3soft_draw(&g_v3_scene, rgb, W2, H2);
        fprintf(o, "P6 %d %d 255\n", W2, H2);
        for (int y = 0; y < H2; y++)
            for (int x = 0; x < W2; x++) {
                uint16_t c = src[(y / 2) * w + x / 2];
                uint8_t px[3];
                if (c != V3_SEE_THROUGH) { px[0] = (uint8_t)((c >> 11) << 3); px[1] = (uint8_t)(((c >> 5) & 63) << 2); px[2] = (uint8_t)((c & 31) << 3); }
                else {
                    for (int k = 0; k < 3; k++) { float f = rgb[(y * W2 + x) * 3 + k]; px[k] = (uint8_t)(f < 0 ? 0 : f > 1 ? 255 : f * 255); }
                    uint32_t e = g_v3_fxrow[y / 2] ? g_v3_fx[(y / 2) * w + x / 2] : 0;   /* as the frontend blends it */
                    if (e && V3_FX_IS_EXACT(e)) { for (int k = 0; k < 3; k++) px[k] = (uint8_t)fx_exact8(px[k], (int)(e >> (24 - 8 * k)) & 255, e); }
                    else if (e) { int a = (int)(e & 255); for (int k = 0; k < 3; k++) { int fc = (int)(e >> (24 - 8 * k)) & 255; px[k] = (uint8_t)((px[k] * (255 - a) + fc * a) / 255); } }
                }
                fwrite(px, 1, 3, o);
            }
        fclose(o);
        return;
    }
    fprintf(o, "P6 %d 224 255\n", w);
    for (int i = 0; i < w * 224; i++) {
        uint16_t c = src[i];
        uint8_t px[3] = { (uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3) };
        fwrite(px, 1, 3, o);
    }
    fclose(o);
}

#include "dsp.h"
#include "dsp_hw.h"
extern const hws_backend ax_model;
void ax_model_render(int16_t *out, int n);
void ax_model_stats(void);
/* EB_WAV=file: the game's sound (raw 32 kHz stereo 16-bit); with EB_SNDHW
 * set, played through the sound chip path's software model instead */
static void sound_hook(void)
{
    static FILE *wav;
    static int init, hw;
    static uint32_t last;
    if (!init) {
        init = 1;
        if (getenv("EB_WAV")) wav = fopen(getenv("EB_WAV"), "wb");
        hw = getenv("EB_SNDHW") != NULL;
        if (hw) { g_dsp_hw = 1; g_hws = &ax_model; }
        last = dsp_sample_count();
    }
    static int16_t buf[8192 * 2];
    if (hw) {
        dsp_hw_frame(256);
        uint32_t now = dsp_sample_count(), n = now - last;
        last = now;
        if (n > 8192) n = 8192;
        ax_model_render(buf, (int)n);
        if (wav) fwrite(buf, 4, n, wav);
        if (g_hw.frame % 600 == 0) { char st[128]; dsp_hw_stats(st, sizeof st); fprintf(stderr, "sound chip: %s\n", st); ax_model_stats(); }
    } else {
        size_t n;
        while ((n = dsp_audio_read(buf, 8192)) > 0) if (wav) fwrite(buf, 4, n, wav);
    }
    if (wav) fflush(wav);
}

void hw_frame_hook(void)
{
    if (getenv("EB_WAV") || getenv("EB_SNDHW")) sound_hook();
    /* tests: draw only one frame in n (as the frontend does behind its menu
     * while online): the game must play the same */
    if (getenv("EB_SKIPRENDER")) { int n = atoi(getenv("EB_SKIPRENDER")); g_hw.skip_render = n > 1 && (g_hw.frame % (unsigned)n) != 0; }
    /* tests: another player (online play) near the party leader, from a
     * frame on: "from,dx,dy,sprite,dir,step,prio" (-1: the leader's own) */
    if (getenv("EB_REMOTE")) {
        int from, dx, dy, sp, d, st, pr;
        if (sscanf(getenv("EB_REMOTE"), "%d,%d,%d,%d,%d,%d,%d", &from, &dx, &dy, &sp, &d, &st, &pr) == 7 && (int)g_hw.frame >= from) {
            int e = g_wram[0x97F5 + 162] | g_wram[0x97F5 + 163] << 8;
            eb_remote_t *r = &g_remote[0];
            r->x = (int16_t)((g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8) + dx);
            r->y = (int16_t)((g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8) + dy);
            r->sprite = (uint16_t)(sp >= 0 ? sp : sp == -2 ? g_hw.frame % 470 : (g_wram[0x2CD6 + e * 2] | g_wram[0x2CD7 + e * 2] << 8));   /* -2: every group in turn (and a few past the end) */
            r->dir = (uint8_t)(d >= 0 ? d : sp == -2 ? (g_hw.frame / 470) & 7 : g_wram[0x2AF6 + e * 2] & 7);
            r->step = (uint8_t)(st >= 0 ? st : (g_wram[0x10F2 + e * 2] | g_wram[0x10F3 + e * 2] << 8) == 2);
            r->prio = (uint8_t)(pr >= 0 ? pr : 3);
            r->shown = 1;
            g_nremote = 1;
            if (getenv("EB_REMOTE_TRACE")) fprintf(stderr, "pos %u %d %d ow %d\n", g_hw.frame, r->x - dx, r->y - dy, g_wide_overworld);
            if (getenv("EB_REMOTE_DBG") && (int)g_hw.frame == atoi(getenv("EB_REMOTE_DBG"))) {
                int ex = g_wram[0x0B8E + e * 2] | g_wram[0x0B8F + e * 2] << 8, ey = g_wram[0x0BCA + e * 2] | g_wram[0x0BCB + e * 2] << 8;
                int bx = g_wram[0x31] | g_wram[0x32] << 8, by = g_wram[0x33] | g_wram[0x34] << 8;
                int hofs, vofs;
                remote_screen_origin(&hofs, &vofs);
                fprintf(stderr, "dbg F%u leader %d,%d entity %d at %d,%d bg1pos %d,%d ppu %d,%d origin %d,%d\n", g_hw.frame,
                        r->x - dx, r->y - dy, e, ex, ey, bx, by, g_ppu.hofs[0], g_ppu.vofs[0], hofs, vofs);
                { static uint8_t pic[64 * 80]; int w, h, mx, my, ok = remote_picture(r->sprite, r->dir, r->step, pic, sizeof pic, &w, &h, &mx, &my);
                  fprintf(stderr, "  sprite %d dir %d step %d ok %d %dx%d min %d,%d margin %d; drawn %d:", r->sprite, r->dir, r->step, ok, w, h, mx, my, g_wide_margin, g_nremote_spr);
                  for (int i = 0; i < g_nremote_spr; i++) fprintf(stderr, " (%d,%d %dx%d prio %d)", g_remote_spr[i].x, g_remote_spr[i].y, g_remote_spr[i].w, g_remote_spr[i].h, g_remote_spr[i].prio);
                  fprintf(stderr, "\n"); }
                fprintf(stderr, "  tag drawn %d at %d,%d (3d %d)\n", g_remote_tag[0].drawn, g_remote_tag[0].x, g_remote_tag[0].y, g_remote_tags_3d);
                for (int i = 0; i < 128; i++) {
                    const uint8_t *o = &g_ppu.oam[i * 4];
                    if (o[1] < 224 && o[1] != 0xE0) fprintf(stderr, "  oam %d x %d y %d tile %02x attr %02x\n", i, o[0] | ((g_ppu.oam[0x200 + i / 4] >> ((i & 3) * 2)) & 1) << 8, o[1], o[2], o[3]);
                }
            }
        }
    }
    /* tests: EB_CALL=frame:address[:A] calls one of the game's routines from
     * here (the credits, the cast scene, a scripted battle), the game's own
     * frames running on inside it; the registers are put back after */
    if (getenv("EB_CALL")) {
        static int busy;
        unsigned fr = 0, addr = 0, av = 0;
        sscanf(getenv("EB_CALL"), "%u:%x:%x", &fr, &addr, &av);
        if (!busy && g_hw.frame == fr) {
            busy = 1;
            cpu_t save = cpu;
            cpu.A = (uint16_t)av; cpu.P &= (uint8_t)~0x30;          /* 16-bit A and X/Y, as the C-style routines expect */
            fprintf(stderr, "call %06X (A=%04X) at frame %u\n", addr, av, g_hw.frame);
            rt_dispatch(addr);
            fprintf(stderr, "call %06X returned at frame %u\n", addr, g_hw.frame);
            cpu = save;
            busy = 0;
        }
    }
    { extern int g_dma_log; g_dma_log = getenv("EB_DMALOG") && g_hw.frame >= (unsigned)atoi(getenv("EB_DMALOG")); }
    if (getenv("EB_DEBUGFLAG")) { g_wram[0x436C] = 1; g_wram[0x436D] = 0; }   /* tests: the game's own debug menus (B/Select + R) */
    if (getenv("EB_SETCHAR")) {                /* tests: "frame,char(1-4),level,exp,stats,maxhp,maxpp" */
        unsigned fr = 0, ch = 1, lv = 1, ex = 0, st = 0, hp = 0, pp = 0;
        sscanf(getenv("EB_SETCHAR"), "%u,%u,%u,%u,%u,%u,%u", &fr, &ch, &lv, &ex, &st, &hp, &pp);
        if (g_hw.frame == fr && ch >= 1 && ch <= 4) {
            uint8_t *c = g_wram + 0x99CE + (ch - 1) * 0x5F;
            c[5] = (uint8_t)lv;
            c[6] = (uint8_t)ex; c[7] = (uint8_t)(ex >> 8); c[8] = (uint8_t)(ex >> 16); c[9] = (uint8_t)(ex >> 24);
            for (int k = 0; k < 7; k++) { c[21 + k] = (uint8_t)st; c[28 + k] = (uint8_t)st; }
            c[10] = (uint8_t)hp; c[11] = (uint8_t)(hp >> 8); c[12] = (uint8_t)pp; c[13] = (uint8_t)(pp >> 8);
            c[69] = c[71] = (uint8_t)hp; c[70] = c[72] = (uint8_t)(hp >> 8);
            c[75] = c[77] = (uint8_t)pp; c[76] = c[78] = (uint8_t)(pp >> 8);
            fprintf(stderr, "setchar: %u level %u exp %u stats %u hp %u pp %u at frame %u\n", ch, lv, ex, st, hp, pp, fr);
        }
    }
    if (getenv("EB_SWIRLFX")) {                /* tests: another battle swirl colour, "r,g,b,half" (BATTLE_SWIRL_SEQUENCE's) */
        int r = 0, g = 0, b = 0, half = 0;
        sscanf(getenv("EB_SWIRLFX"), "%d,%d,%d,%d", &r, &g, &b, &half);
        if ((g_ppu.reg[0x31] & 0x80) && (g_ppu.coldata[0] | g_ppu.coldata[1] | g_ppu.coldata[2])) {
            g_ppu.coldata[0] = (uint8_t)r; g_ppu.coldata[1] = (uint8_t)g; g_ppu.coldata[2] = (uint8_t)b;
            g_ppu.reg[0x31] = (uint8_t)((g_ppu.reg[0x31] & ~0x40) | (half ? 0x40 : 0));
        }
    }
    if (getenv("EB_FOCUS")) {                  /* tests: a story scene's camera (FOCUS_CAMERA_ON_NPC_ID): "from,entity,to" */
        unsigned from = 0, to = 0; int ent = -1;
        sscanf(getenv("EB_FOCUS"), "%u,%d,%u", &from, &ent, &to);
        if (g_hw.frame == from) {
            int lx = g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8, ly = g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8, best = 1 << 30;
            for (int e = 0; e < 30; e++) {
                int sc = g_wram[0x0A62 + e * 2] | g_wram[0x0A63 + e * 2] << 8;
                int x = (int16_t)(g_wram[0x0B8E + e * 2] | g_wram[0x0B8F + e * 2] << 8), y = (int16_t)(g_wram[0x0BCA + e * 2] | g_wram[0x0BCB + e * 2] << 8);
                int npc = g_wram[0x2C9A + e * 2] | g_wram[0x2C9B + e * 2] << 8, spr = g_wram[0x2CD6 + e * 2] | g_wram[0x2CD7 + e * 2] << 8;
                if (sc == 0xFFFF) continue;
                fprintf(stderr, "focus: entity %d at %d,%d npc %d sprite %d\n", e, x, y, npc, spr);
                int d = (x - lx) * (x - lx) + (y - ly) * (y - ly);
                if (ent < 0 && npc != 0xFFFF && npc != 0 && d > 64 && d < best) { best = d; ent = e; }
            }
            if (ent >= 0) { g_wram[0x9E33] = (uint8_t)ent; g_wram[0x9E34] = 0; g_wram[0x97F5 + 176] = 2; g_wram[0x97F5 + 177] = 0; }
            fprintf(stderr, "focus: camera on entity %d at frame %u\n", ent, g_hw.frame);
        }
        if (g_hw.frame > from && (!to || g_hw.frame < to) && (g_hw.frame - from) % 60 == 0) {
            int le = g_wram[0x97F5 + 162] | g_wram[0x97F5 + 163] << 8, fe = g_wram[0x9E33];
            fprintf(stderr, "focus: F%u leader coords %d,%d  Ness entity %d at %d,%d  focus entity %d at %d,%d\n", g_hw.frame,
                (int16_t)(g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8), (int16_t)(g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8),
                le, (int16_t)(g_wram[0x0B8E + le * 2] | g_wram[0x0B8F + le * 2] << 8), (int16_t)(g_wram[0x0BCA + le * 2] | g_wram[0x0BCB + le * 2] << 8),
                fe, (int16_t)(g_wram[0x0B8E + fe * 2] | g_wram[0x0B8F + fe * 2] << 8), (int16_t)(g_wram[0x0BCA + fe * 2] | g_wram[0x0BCB + fe * 2] << 8));
        }
        if (to && g_hw.frame == to) { g_wram[0x97F5 + 176] = 0; g_wram[0x97F5 + 177] = 0; g_wram[0x97F5 + 144] = 0; g_wram[0x97F5 + 145] = 0; fprintf(stderr, "focus: cleared at frame %u\n", g_hw.frame); }
    }
    if (getenv("EB_CAMLOG")) {                 /* tests: camera mode / 3D capture changes */
        extern int g_v3_capture, g_wide_overworld;
        static int last = -1;
        int cam = g_wram[0x97F5 + 176] | g_wram[0x97F5 + 177] << 8;
        int st = cam | g_v3_capture << 8 | g_wide_overworld << 9 | g_wram[0xB4A1] << 10;
        if (st != last) { fprintf(stderr, "F%u cam %d capture %d wide %d slot %d inidisp %02X\n", g_hw.frame, cam, g_v3_capture, g_wide_overworld, g_wram[0xB4A1], g_ppu.reg[0]); last = st; }
    }
    if (getenv("EB_PARTYLOG")) {               /* (debug) "from,to": the party's entities when anything about them changes */
        static unsigned from, to; static int init; static char last[512];
        if (!init) { init = 1; sscanf(getenv("EB_PARTYLOG"), "%u,%u", &from, &to); }
        if (g_hw.frame >= from && g_hw.frame <= to) {
            char b[512]; int k = 0;
#define W16(a) (g_wram[(a)] | g_wram[(a) + 1] << 8)
            k += snprintf(b + k, sizeof b - k, "cam %d n %d ents %d,%d lead %d ldir %d 5DB8 %d 988B %d |", W16(0x98A5), g_wram[0x98A3], W16(0x9897), W16(0x9899),
                          W16(0x5D78), W16(0x5D76), W16(0x5DB8), g_wram[0x988B]);
            {   /* the entity list as the game walks it ($0A50, then $0A9E) */
                int x = (int16_t)W16(0x0A50), guard = 0;
                k += snprintf(b + k, sizeof b - k, " list");
                while (x >= 0 && x < 60 && guard++ < 32) { k += snprintf(b + k, sizeof b - k, " %d", x / 2); x = (int16_t)W16(0x0A9E + x); }
                k += snprintf(b + k, sizeof b - k, " |");
            }
            static const int ents[] = { 23, 24, 25 };
            for (int i = 0; i < 3; i++) {
                int e = ents[i] * 2;
                k += snprintf(b + k, sizeof b - k, " %d: tick %02X%04X 1002 %04X dir %d draw %04X f %d at %d,%d scr %d,%d |", ents[i], W16(0x10B6 + e), W16(0x107A + e), W16(0x1002 + e), W16(0x2AF6 + e), W16(0x116A + e),
                              (int16_t)W16(0x10F2 + e), (int16_t)W16(0x0B8E + e), (int16_t)W16(0x0BCA + e), (int16_t)W16(0x0B16 + e), (int16_t)W16(0x0B52 + e));
            }
#undef W16
            if (strcmp(b, last)) { fprintf(stderr, "P%u %s\n", g_hw.frame, b); strcpy(last, b); }
        }
    }
    if (getenv("EB_OAMLOG")) {                 /* (debug) "from,to": each frame's sprite list (OAM) and picture, fingerprinted */
        static unsigned from, to; static int init;
        if (!init) { init = 1; sscanf(getenv("EB_OAMLOG"), "%u,%u", &from, &to); }
        if (g_hw.frame >= from && g_hw.frame <= to) {
            uint32_t ho = 2166136261u, hp = 2166136261u;
            for (int i = 0; i < 544; i++) ho = (ho ^ g_ppu.oam[i]) * 16777619u;
            const uint16_t *px = g_wide_margin ? g_frame_wide : g_frame; int n = (g_wide_margin ? 256 + 2 * g_wide_margin : 256) * 224;
            for (int i = 0; i < n; i += 7) hp = (hp ^ px[i]) * 16777619u;
            fprintf(stderr, "O F%u %04X/%04X disp %u next %u\n", g_hw.frame, (unsigned)(hp & 0xFFFF), (unsigned)(ho & 0xFFFF), g_wram[0x2C], g_wram[0x2E]);
        }
    }
    if (getenv("EB_BATTLE")) {                 /* (debug) "frame,group": that battle starts then, as if an enemy touched the party */
        static unsigned at; static int grp = -1;
        if (grp < 0) sscanf(getenv("EB_BATTLE"), "%u,%d", &at, &grp);
        if (g_hw.frame == at && grp >= 0) {
            const uint8_t *t = g_rom + 0x10C60D + grp * 8;      /* BTL_ENTRY_PTR_TABLE */
            const uint8_t *e = g_rom + ((t[0] | t[1] << 8 | t[2] << 16) & 0x3FFFFF);
            int n = 0;
            for (; *e != 0xFF && n < 16; e += 3)
                for (int k = 0; k < e[0] && n < 16; k++) { g_wram[0x9F8C + 2 * n] = e[1]; g_wram[0x9F8D + 2 * n] = e[2]; n++; }
            g_wram[0x9F8A] = (uint8_t)n; g_wram[0x9F8B] = 0;
            g_wram[0x4A8C] = (uint8_t)grp; g_wram[0x4A8D] = (uint8_t)(grp >> 8);
            g_wram[0x4DC2] = 0xFF; g_wram[0x4DC3] = 0xFF;          /* BATTLE_MODE: the main loop starts it */
            fprintf(stderr, "B F%u battle %d started (%d enemies)\n", g_hw.frame, grp, n);
        }
    }
    if (getenv("EB_RECORD")) {                 /* (debug) battles as the Player Profile counts them (frontend/playerprofile.c) */
        static int bt, ep, fought; static uint32_t down, exp0;
#define W16(a) (g_wram[(a)] | g_wram[(a) + 1] << 8)
        int mode = W16(0x4DC2) != 0, flag = W16(0x9643) != 0;
        uint32_t exps = 0;
        for (int i = 0; i < g_wram[0x97F5 + 175] && i < 6; i++) {
            int c = g_wram[0x97F5 + 122 + i];
            if (c >= 1 && c <= 4) { const uint8_t *e = &g_wram[0x99CE + (c - 1) * 95 + 6]; exps += e[0] | e[1] << 8 | e[2] << 16 | (uint32_t)e[3] << 24; }
        }
        if (mode && !ep) { ep = 1; fought = 0; exp0 = exps; }
        if (flag && !bt) { bt = 1; fought = 1; down = eb_record_enemies_down(g_wram);
            fprintf(stderr, "R F%u battle: group %d boss %d\n", g_hw.frame, W16(0x4A8C), eb_rm_group_boss(g_rom, 0x300000, W16(0x4A8C))); }
        if (bt) {
            uint32_t d = eb_record_enemies_down(g_wram), nw = d & ~down;
            if (nw) fprintf(stderr, "R F%u enemy down (%08X)\n", g_hw.frame, nw);
            down = d;
            if (!flag) { int o = eb_record_outcome(g_wram); fprintf(stderr, "R F%u battle over: %s\n", g_hw.frame, o == 1 ? "won" : o == 2 ? "lost" : "ran/ended"); bt = 0; }
        }
        if (!mode && ep) { ep = 0; if (!fought && exps > exp0) fprintf(stderr, "R F%u won straight away (%d enemies)\n", g_hw.frame, W16(0x9F8A)); }
#undef W16
    }
    if (getenv("EB_MATHLOG")) {
        extern int g_v3_math; extern int g_v3_ready;
        static int last = -1;
        int st = g_v3_math_why | (g_v3_ready ? 0x100 : 0);
        if (st != last) { extern int g_wide_overworld; fprintf(stderr, "F%u math why %d regs %08x ready %d wide %d cam %d inidisp %02X\n", g_hw.frame, st, g_v3_math_regs, g_v3_ready, g_wide_overworld, g_wram[0x97F5 + 176] | g_wram[0x97F5 + 177] << 8, g_ppu.reg[0]); last = st; }
    }
    if (getenv("EB_WALLMAP") && g_hw.frame == (unsigned)atoi(getenv("EB_WALLMAP"))) {
        /* tests: the walls around the party leader after this frame's 3D view:
         * '.' open, 's' passed by the camera, 'H' kept out of, '@' the leader */
        extern int view3d_wall_kind(int tx, int ty);
        extern int g_v3_leader_x, g_v3_leader_y;
        int lx = g_v3_leader_x >> 3, ly = g_v3_leader_y >> 3;
        for (int y = ly - 20; y <= ly + 20; y++) {
            for (int x = lx - 30; x <= lx + 30; x++) {
                int k = view3d_wall_kind(x, y);
                fputc(x == lx && y == ly ? '@' : k == 3 ? 'T' : k == 2 ? 'H' : k == 1 ? 's' : '.', stderr);
            }
            fputc('\n', stderr);
        }
    }
    if (getenv("EB_CAMBACK")) {                /* tests: "from,to" the third-person camera's distance and heading */
        unsigned from = 0, to = 0;
        sscanf(getenv("EB_CAMBACK"), "%u,%u", &from, &to);
        extern float g_v3_cam_back, g_v3_yaw; extern int g_v3_leader_x, g_v3_leader_y;
        if (g_hw.frame >= from && g_hw.frame <= to)
            fprintf(stderr, "C%u back %.1f yaw %.0f leader %d,%d\n", g_hw.frame, g_v3_cam_back, g_v3_yaw * 57.2957795f, g_v3_leader_x, g_v3_leader_y);
    }
    if (getenv("EB_READYLOG")) {               /* tests: when the screen's brightness or the 3D view's state changes */
        extern int g_v3_ready, g_v3_capture;
        static int last = -1;
        int st = g_ppu.reg[0] | g_v3_ready << 8 | g_v3_capture << 9 | g_v3_math_why << 10;
        if (st != last) { fprintf(stderr, "R%u inidisp %02X ready %d capture %d math %d leader %d,%d\n", g_hw.frame, g_ppu.reg[0], g_v3_ready, g_v3_capture, g_v3_math_why,
                                  (int16_t)(g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8), (int16_t)(g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8)); last = st; }
    }
    if (getenv("EB_SLOG")) {                   /* (debug) the 65816 stack and the DMA queue's indices each frame */
        unsigned from = 0, to = 0;
        sscanf(getenv("EB_SLOG"), "%u,%u", &from, &to);
        extern unsigned g_s_lowest;
        if (g_hw.frame >= from && g_hw.frame <= to)
            fprintf(stderr, "S F%u S %04X lowest %04X qidx %02X last %02X\n", g_hw.frame, cpu.S, g_s_lowest, g_wram[0], g_wram[1]);
        g_s_lowest = 0xFFFF;
    }
    if (getenv("EB_PPULOG")) {                 /* tests: "from,to" the screen's registers and colours each frame */
        unsigned from = 0, to = 0;
        sscanf(getenv("EB_PPULOG"), "%u,%u", &from, &to);
        if (g_hw.frame >= from && g_hw.frame <= to) {
            extern int g_v3_ready;
            uint32_t h = 2166136261u;
            int same = 0;
            for (int i = 0; i < 256; i++) { h = (h ^ g_ppu.cgram[i]) * 16777619u; same += g_ppu.cgram[i] == g_ppu.cgram[1]; }
            fprintf(stderr, "F%u inidisp %02X tm %02X ts %02X cgwsel %02X cgadsub %02X fixed %d,%d,%d cg0 %04X cg1 %04X same-as-1 %d hash %08X ready %d math %d\n",
                    g_hw.frame, g_ppu.reg[0], g_ppu.reg[0x2C], g_ppu.reg[0x2D], g_ppu.reg[0x30], g_ppu.reg[0x31],
                    g_ppu.coldata[0], g_ppu.coldata[1], g_ppu.coldata[2], g_ppu.cgram[0], g_ppu.cgram[1], same, h, g_v3_ready, g_v3_math_why);
        }
    }
#ifdef V3_PROFILE
    if (getenv("EB_PROF_FROM") && g_hw.frame == (unsigned)atoi(getenv("EB_PROF_FROM"))) { extern double g_v3_prof[8], g_v3_sprof[8]; memset(g_v3_prof, 0, sizeof(double) * 8); memset(g_v3_sprof, 0, sizeof(double) * 8); }
    if (getenv("EB_PROF") && g_hw.frame == (unsigned)atoi(getenv("EB_PROF"))) { extern double g_v3_prof[8]; for (int i = 0; i < 6; i++) fprintf(stderr, "prof %d %.4f ms/frame\n", i, g_v3_prof[i] * 1000.0 / g_v3_prof[7]); fprintf(stderr, "frames %.0f\n", g_v3_prof[7]);
        extern double g_v3_sprof[8]; fprintf(stderr, "scene: chunks %.4f ms, world texture %.4f ms a frame; %.1f chunks built a frame\n", g_v3_sprof[0] * 1000 / g_v3_prof[7], g_v3_sprof[1] * 1000 / g_v3_prof[7], g_v3_sprof[7] / g_v3_prof[7]); }
#endif
    if (getenv("EB_TURNTEST") && g_hw.frame % 50 == 0) { extern int g_v3_turned; fprintf(stderr, "turned %d\n", g_v3_turned); }
    if (getenv("EB_INSTANT")) {                /* the frontend's Instant text + Quick battle text */
        int sp = g_wram[0x97F5 + 193];
        if (sp >= 1 && sp <= 3) {
            g_wram[0x9625] = 0xFF; g_wram[0x9626] = 0xFF;
            if (sp < 3) { g_wram[0x964B] = 15; g_wram[0x964C] = 0; }
        }
    }
    if (getenv("EB_COUNTERS") && g_hw.frame == (unsigned)atoi(getenv("EB_COUNTERS"))) {
        /* people standing just behind (north of) a solid run, as behind a
         * counter: their tile, and the walls on the three tiles south */
        extern int view3d_wall_at(int tx, int ty, int *bot);
        int lead = g_wram[0x97F5 + 162] | g_wram[0x97F5 + 163] << 8;
        int lx = g_wram[0x0B8E + lead * 2] | g_wram[0x0B8F + lead * 2] << 8, ly = g_wram[0x0BCA + lead * 2] | g_wram[0x0BCB + lead * 2] << 8;
        for (int e = 0; e < 30; e++) {
            int grp = g_wram[0x2CD6 + e * 2] | g_wram[0x2CD7 + e * 2] << 8;
            if (e == lead || grp == 0xFFFF || grp == 0) continue;
            int x = g_wram[0x0B8E + e * 2] | g_wram[0x0B8F + e * 2] << 8, y = g_wram[0x0BCA + e * 2] | g_wram[0x0BCB + e * 2] << 8;
            if (abs(x - lx) > 200 || abs(y - ly) > 200) continue;
            int tx = x >> 3, ty = y >> 3, b0, b1, b2, b3;
            int h0 = view3d_wall_at(tx, ty, &b0), h1 = view3d_wall_at(tx, ty + 1, &b1), h2 = view3d_wall_at(tx, ty + 2, &b2), h3 = view3d_wall_at(tx, ty + 3, &b3);
            fprintf(stderr, "[indoors %d] ", g_wide_indoors);
            fprintf(stderr, "who %d grp %d at %d,%d (y%%8 %d) walls here %d/%d s1 %d/%d s2 %d/%d s3 %d/%d coll", e, grp, x, y, y & 7, h0, b0 - ty, h1, b1 - ty, h2, b2 - ty, h3, b3 - ty);
            extern int view3d_collision_at(int tx, int ty);
            for (int dx = -2; dx <= 2; dx++) { fprintf(stderr, " |"); for (int dy = -3; dy <= 4; dy++) fprintf(stderr, " %02X", view3d_collision_at(tx + dx, ty + dy) & 0xFF); }
            fprintf(stderr, "\n");
        }
    }
    if (getenv("EB_CROWNSTAT") && g_hw.frame == (unsigned)atoi(getenv("EB_CROWNSTAT"))) {
        /* the walk-behind art just above each solid run: which body part it hides, and how many such rows */
        extern int view3d_collision_at(int tx, int ty);
        int cx = (g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8) >> 3, cy = (g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8) >> 3;
        int cnt[4][4] = {{0}};
        for (int ty = cy - 40; ty < cy + 40; ty++)
            for (int tx = cx - 40; tx < cx + 40; tx++) {
                int c = view3d_collision_at(tx, ty), u = view3d_collision_at(tx, ty - 1);
                if (c < 0 || u < 0 || !(c & 0x80) || (u & 0x80)) continue;
                int k = 0, f = u & 3;
                for (int y = ty - 1; k < 3; y--, k++) { int q = view3d_collision_at(tx, y); if (q < 0 || (q & 0x80) || !(q & 3)) break; }
                cnt[f][k]++;
            }
        {   int hist[256] = {0};
            for (int ty = cy - 40; ty < cy + 40; ty++) for (int tx = cx - 40; tx < cx + 40; tx++) { int c = view3d_collision_at(tx, ty); if (c >= 0) hist[c & 0xFF]++; }
            fprintf(stderr, "collhist F%u:", g_hw.frame);
            for (int v = 0; v < 256; v++) if (hist[v]) fprintf(stderr, " %02X:%d", v, hist[v]);
            fprintf(stderr, "\n");
            extern int view3d_wall_at(int tx, int ty, int *bot);
            int wet = 0;
            for (int ty = cy - 40; ty < cy + 40; ty++) for (int tx = cx - 40; tx < cx + 40; tx++) {
                int c = view3d_collision_at(tx, ty), b;
                if (c < 0 || !(c & 0x08)) continue;
                int h = view3d_wall_at(tx, ty, &b);
                for (int y = ty + 1; !h && y < ty + 9; y++) { int hh = view3d_wall_at(tx, y, &b); if (hh && y - hh / 8 < ty + 1) h = hh; }
                if (h > 0 && wet < 8) { fprintf(stderr, "wet %d,%d h %d col", tx, ty, h); for (int y = ty - 2; y <= ty + 5; y++) fprintf(stderr, " %02X", view3d_collision_at(tx, y) & 0xFF); fprintf(stderr, "\n"); }
                wet += h > 0;
            }
            fprintf(stderr, "water under a wall box: %d\n", wet); }
        fprintf(stderr, "crownstat F%u", g_hw.frame);
        for (int f = 0; f < 4; f++) fprintf(stderr, " | flag %d: rows0 %d rows1 %d rows2 %d rows3+ %d", f, cnt[f][0], cnt[f][1], cnt[f][2], cnt[f][3]);
        fprintf(stderr, "\n");
    }
    if (getenv("EB_SPRZ") && g_hw.frame == (unsigned)atoi(getenv("EB_SPRZ")) && g_v3_scene.ready) {
        /* the characters' quads: lowest and highest corner above the ground */
        for (int d = 0; d < g_v3_scene.ndraw; d++) {
            const v3draw *D = &g_v3_scene.draw[d];
            if (D->tex != V3T_SPRITES) continue;
            for (int q = 0; q + 5 < D->count; q += 6) {
                float lo = 1e9f, hi = -1e9f;
                for (int k = 0; k < 6; k++) { float z = D->v[q + k].z; if (z < lo) lo = z; if (z > hi) hi = z; }
                fprintf(stderr, "sprz quad %d: z %.1f .. %.1f\n", q / 6, lo, hi);
            }
        }
    }
    if (getenv("EB_MAPDUMP") && g_hw.frame == (unsigned)atoi(getenv("EB_MAPDUMP"))) {
        /* 96x96 tiles around the camera: BG1 entry and collision, for analysis */
        extern int view3d_entry_at(int tx, int ty), view3d_collision_at(int tx, int ty);
        int cx = (g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8) >> 3, cy = (g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8) >> 3;
        FILE *f = fopen(getenv("EB_MAPDUMP_OUT"), "w");
        if (f) {
            fprintf(f, "%d %d\n", cx - 48, cy - 48);
            for (int ty = cy - 48; ty < cy + 48; ty++) {
                for (int tx = cx - 48; tx < cx + 48; tx++) fprintf(f, "%d:%d ", view3d_entry_at(tx, ty), view3d_collision_at(tx, ty));
                fprintf(f, "\n");
            }
            fclose(f);
        }
    }
    if (getenv("EB_CGDIFF")) {
        /* which BG colours changed since the frame named (palette animation) */
        static uint16_t snap[256];
        unsigned f0 = (unsigned)atoi(getenv("EB_CGDIFF"));
        if (g_hw.frame == f0) memcpy(snap, g_ppu.cgram, sizeof snap);
        else if (g_hw.frame > f0 && (g_hw.frame - f0) % 20 == 0 && g_hw.frame - f0 <= 100) {
            fprintf(stderr, "cgdiff F%u:", g_hw.frame);
            for (int i = 0; i < 128; i++) if (snap[i] != g_ppu.cgram[i]) fprintf(stderr, " %d", i);
            fprintf(stderr, "\n");
        }
    }
    if (getenv("EB_VRAMDIFF")) {
        /* which 8x8 tiles' graphics changed since the frame named (animated tiles) */
        static uint16_t snap[0x8000];
        unsigned f0 = (unsigned)atoi(getenv("EB_VRAMDIFF"));
        if (g_hw.frame == f0) memcpy(snap, g_ppu.vram, sizeof snap);
        else if (g_hw.frame > f0 && (g_hw.frame - f0) % 10 == 0 && g_hw.frame - f0 <= 60) {
            int n = 0, first = -1;
            for (int a = 0; a < 0x8000; a++) if (snap[a] != g_ppu.vram[a]) { n++; if (first < 0) first = a; }
            fprintf(stderr, "vramdiff F%u: %d words changed since F%u, first at %04X (obsel %02X bg12nba %02X sc %02X %02X %02X)\n", g_hw.frame, n, f0, first,
                    g_ppu.reg[0x01], g_ppu.reg[0x0B], g_ppu.reg[0x07], g_ppu.reg[0x08], g_ppu.reg[0x09]);
        }
    }
    if (getenv("EB_FRAMEPROF")) {                /* per frame: the 2D lines and the 3D view, in ms */
        static uint64_t last_ppu, last_v3;
        fprintf(stderr, "fp %u %.3f %.3f\n", g_hw.frame, (double)(g_ppu_ticks - g_v3_ticks - last_ppu) / 1e6, (double)(g_v3_ticks - last_v3) / 1e6);
        last_ppu = g_ppu_ticks - g_v3_ticks; last_v3 = g_v3_ticks;
#ifdef V3_PROFILE
        {   extern double g_v3_prof[8], g_v3_sprof[8];
            static double lp[8], ls[8];
            fprintf(stderr, "fq %u", g_hw.frame);
            for (int i = 0; i < 6; i++) { fprintf(stderr, " %.3f", (g_v3_prof[i] - lp[i]) * 1e3); lp[i] = g_v3_prof[i]; }
            fprintf(stderr, " | ch %.3f wt %.3f n %.0f\n", (g_v3_sprof[0] - ls[0]) * 1e3, (g_v3_sprof[1] - ls[1]) * 1e3, g_v3_sprof[7] - ls[7]);
            ls[0] = g_v3_sprof[0]; ls[1] = g_v3_sprof[1]; ls[7] = g_v3_sprof[7]; }
#endif
    }
    if (getenv("EB_FTIME")) {                    /* time each frame took (for profiling) */
        static struct timespec last;
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (last.tv_sec) fprintf(stderr, "ftime %u %.3f\n", g_hw.frame, (now.tv_sec - last.tv_sec) * 1e3 + (now.tv_nsec - last.tv_nsec) / 1e6);
        last = now;
    }
    dump_frame();
    if (g_v3_hw) { extern void v3soft_next(void); v3soft_next(); }
    if (getenv("EB_COLLDUMP") && g_hw.frame == (unsigned)atoi(getenv("EB_COLLDUMP"))) {
        /* collision bytes of the 64x64 tiles around the screen, and the picture */
        extern int view3d_collision_at(int tx, int ty);
        int bx = (int16_t)(g_wram[0x31] | g_wram[0x32] << 8), by = (int16_t)(g_wram[0x33] | g_wram[0x34] << 8);
        FILE *o = fopen("/tmp/at/coll.txt", "w");
        fprintf(o, "%d %d %d %d\n", bx, by, (int16_t)(g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8), (int16_t)(g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8));
        for (int ty = (by >> 3) - 18; ty < (by >> 3) + 46; ty++) {
            for (int tx = (bx >> 3) - 16; tx < (bx >> 3) + 48; tx++) {
                extern int view3d_wall_at(int tx, int ty, int *bot);
                int bot; int h = view3d_wall_at(tx, ty, &bot);
                fprintf(o, "%02X:%02d:%03d ", view3d_collision_at(tx, ty) & 0xFF, h / 8, h ? bot - ty : 0);
            }
            fputc('\n', o);
        }
        fclose(o);
    }
    if (getenv("EB_WORLDCHK") && g_wide_overworld && g_hw.frame % 50 == 0) {
        extern int view3d_check_world(int *total);
        int n, same = view3d_check_world(&n);
        fprintf(stderr, "world %u: %d of %d tiles match (hofs %d vofs %d)\n", g_hw.frame, same, n, g_ppu.hofs[0], g_ppu.vofs[0]);
    }
    uint64_t h = fnv(g_wram, sizeof g_wram, 0xcbf29ce484222325ull);
    uint64_t f = fnv(g_frame, 256 * 224 * 2, 0xcbf29ce484222325ull);
    static uint64_t snd = 0xcbf29ce484222325ull;
    if (!getenv("EB_QUIET")) printf("frame %u wram %016llx picture %016llx sound %016llx\n", g_hw.frame, (unsigned long long)h, (unsigned long long)f,
           (unsigned long long)snd);
    if ((int)g_hw.frame >= max_frames) longjmp(stop_jmp, 1);
    uint16_t pad = 0;
    if (replaying) {
        static uint16_t rpad;
        while (irev < nrev && rev[irev].frame <= g_hw.frame) {
            replay_ev *e = &rev[irev++];
            if (e->kind == EV_PAGE) { ev_page(e->page, e->arg); continue; }
            if (e->kind == EV_RANDO) { ev_rando(e->arg); continue; }
            if (e->kind == EV_GOODS_PAGES) {           /* the second page of goods, as the session started with */
                static const char hx[] = "0123456789ABCDEF";
                uint8_t *b = (uint8_t *)&jt_goods;
                memset(&jt_goods, 0, sizeof jt_goods);
                for (size_t i = 0; i < EI_PAGES_FILE && e->arg[2 * i] && e->arg[2 * i + 1]; i++)
                    b[i] = (uint8_t)((strchr(hx, e->arg[2 * i]) - hx) << 4 | (strchr(hx, e->arg[2 * i + 1]) - hx));
                continue;
            }
            if (e->kind == EV_GOODS_OLD) { ei_bag_load(g_rom, g_wram, &jt_goods); continue; }   /* (a 0.9.3/0.9.4 file shown on page 2) */
            if (e->kind == EV_GOODS_FLIP) {
                if (jt_goods.shown) ei_bag_hide(g_wram, &jt_goods); else ei_bag_show(g_wram, &jt_goods);
                if (!getenv("EB_QUIET")) fprintf(stderr, "replay: goods page flip at %u (page %d)\n", g_hw.frame, jt_goods.shown + 1);
                continue;
            }
            rpad = e->pad;
            if (e->margin >= 0) g_wide_margin = e->margin;
        }
        pad = rpad;
    } else if (cur < nsteps) {
        step_t *s = &steps[cur];
        pad = s->pulse ? ((cur_frame % 30) < 6 ? s->pad : 0) : s->pad;
        if (++cur_frame >= s->frames) { cur++; cur_frame = 0; }
    }
    g_hw.pad[0] = pad;
    static int16_t abuf[8192 * 2];
    size_t got = hw_audio_read(abuf, 8192);
    snd = fnv(abuf, got * 4, snd);
    if (getenv("EB_AUDIO_OUT")) {
        static FILE *ao;
        if (!ao) ao = fopen(getenv("EB_AUDIO_OUT"), "wb");
        if (ao) { fwrite(abuf, 4, got, ao); fflush(ao); }
    }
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
    static uint8_t *cm;                       /* kept for the whole run (static: not a leak to the sanitizer) */
    cm = slurp(cm_path, &cl);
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

static uint64_t jt_ns_clock(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec; }
int main(int argc, char **argv)
{
#ifdef JT_SLOG
    if (getenv("EB_WATCH_AT")) sscanf(getenv("EB_WATCH_AT"), "%x,%x", &g_jt_watch_lo, &g_jt_watch_hi);
#endif
    if (getenv("EB_FRAMEPROF")) g_v3_clock = jt_ns_clock;
    if (argc < 5) { fprintf(stderr, "usage: jittest rom save frames script [codemap]\n"); return 2; }
    size_t n;
    uint8_t *rom = slurp(argv[1], &n);
    if (!rom) return 1;
    eb_rom_info info;
    if (!eb_rom_identify(rom, n, &info)) return 1;
    {   /* tests: EB_ROM_PATCH="offset=bytes;..." (hex, image offsets) after the ROM was checked,
         * to set a test up (a line of text that adds party members, say) */
        const char *pp = getenv("EB_ROM_PATCH");
        while (pp && *pp) {
            unsigned long off = strtoul(pp, (char **)&pp, 16);
            if (*pp++ != '=') break;
            while (pp[0] && pp[1] && pp[0] != ';' && off < info.size) { unsigned v; sscanf(pp, "%2x", &v); rom[info.offset + off++] = (uint8_t)v; pp += 2; }
            if (*pp == ';') pp++;
        }
    }
    max_frames = atoi(argv[3]);
    if (getenv("EB_REPLAY")) {
        FILE *ef = fopen(getenv("EB_REPLAY"), "r");
        if (!ef) { fprintf(stderr, "no %s\n", getenv("EB_REPLAY")); return 2; }
        unsigned fr, pd; int mg, pg; size_t cap = 0;
        char line[256], a1[160];
        while (fgets(line, sizeof line, ef)) {
            replay_ev e;
            memset(&e, 0, sizeof e);
            if (sscanf(line, "%u page %d %159s", &fr, &pg, a1) == 3) { e.kind = EV_PAGE; e.page = pg; snprintf(e.arg, sizeof e.arg, "%s", a1); }
            else if (sscanf(line, "%u rando %159s", &fr, a1) == 2) { e.kind = EV_RANDO; snprintf(e.arg, sizeof e.arg, "%s", a1); }
            else if (sscanf(line, "%u goodspages %159s", &fr, a1) == 2) { e.kind = EV_GOODS_PAGES; snprintf(e.arg, sizeof e.arg, "%s", a1); }
            else if (sscanf(line, "%u goodsfli%1[p]", &fr, a1) == 2) { e.kind = EV_GOODS_FLIP; }
            else if (sscanf(line, "%u goodsol%1[d]", &fr, a1) == 2) { e.kind = EV_GOODS_OLD; }
            else if (sscanf(line, "%u splas%1[h]", &fr, a1) == 2) {
                if (nsplash_skips < 8) splash_skips[nsplash_skips++] = fr;
                g_eb_logos_done = jt_splash;
                continue;
            }
            else if (sscanf(line, "%u %x %d", &fr, &pd, &mg) == 3) { e.kind = EV_PAD; e.pad = (uint16_t)pd; e.margin = mg; }
            else continue;
            e.frame = fr;
            if (nrev == cap) { cap = cap ? cap * 2 : 1024; rev = realloc(rev, cap * sizeof *rev); }
            rev[nrev++] = e;
        }
        if (getenv("EB_REPLAY_PAGE")) cur_page_v = atoi(getenv("EB_REPLAY_PAGE"));
        fclose(ef);
        replaying = 1;
        fprintf(stderr, "replay: %zu events\n", nrev);
    }
#ifdef JT_RANDO
    if (getenv("EB_RANDO")) {
        int m, g, sh, d; unsigned seed;
        if (sscanf(getenv("EB_RANDO"), "%d,%x,%d,%d,%d", &m, &seed, &g, &sh, &d) == 5 && m) {
            eb_rando_settings rs; eb_rando_result rr;
            eb_rando_defaults(&rs, seed);
            rs.mode = (eb_rando_mode)m; rs.gift_boxes = (uint8_t)g; rs.shops = (uint8_t)sh; rs.enemy_drops = (uint8_t)d;
            fprintf(stderr, "randomizer: %d\n", eb_rando_apply(rom + info.offset, info.size, &rs, &rr));
        }
    }
#endif
    for (char *p = argv[4]; *p && nsteps < 256 && !replaying;) {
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
    g_eb_goods = jt_goods_hook;               /* the second page of goods, as the frontend has it */
    if (getenv("EB_V3")) g_v3_mode = atoi(getenv("EB_V3"));
    if (getenv("EB_V3HW")) { extern const v3backend *v3soft_init(void); g_v3_backend = v3soft_init(); g_v3_hw = 1; }
    if (getenv("EB_V3SMOOTH")) g_v3_smooth = atoi(getenv("EB_V3SMOOTH"));
    if (getenv("EB_V3SHADOWS")) g_v3_shadows = atoi(getenv("EB_V3SHADOWS"));
    if (getenv("EB_PITCH")) { extern float g_v3_pitch; g_v3_pitch = (float)atof(getenv("EB_PITCH")); }
    if (getenv("EB_TURNTEST")) { extern int g_v3_turn_test; g_v3_turn_test = atoi(getenv("EB_TURNTEST")); }
    if (getenv("EB_YAW")) { extern float g_v3_yaw; g_v3_yaw = (float)atof(getenv("EB_YAW")) * 0.0174532925f; }
    {   /* the image the game reads (levels.h), as the frontend makes it */
        uint8_t *img = eb_levels_rom_image(rom + info.offset, info.size);
        orig_rom_p = img ? img : rom + info.offset;
        orig_img_len_v = img ? EB_ROM_IMAGE_LEN : info.size;
    }
    orig_len_v = info.size;
    if (getenv("EB_MAXLEVEL")) g_eb_max_level = atoi(getenv("EB_MAXLEVEL"));
    hw_reset(orig_rom_p);
    if (strcmp(argv[2], "-") != 0) {
        FILE *sf = fopen(argv[2], "rb");
        if (sf) { size_t got = fread(g_sram, 1, sizeof g_sram, sf); fclose(sf); (void)got; }
    }
    clock_t t0 = clock();
    int r = setjmp(stop_jmp);
    if (r == 0) hw_run();
    fprintf(stderr, "stopped %s at frame %u after %.2f s\n", r == 1 ? "normally" : "on an error", g_hw.frame,
            (double)(clock() - t0) / CLOCKS_PER_SEC);
    if (getenv("EB_CGOUT")) {                  /* tests: the colours (CGRAM) at the end */
        FILE *cf = fopen(getenv("EB_CGOUT"), "wb");
        if (cf) { fwrite(g_ppu.cgram, 1, sizeof g_ppu.cgram, cf); fclose(cf); }
    }
    if (getenv("EB_WRAMOUT")) {                /* tests: work RAM and save RAM at the end, to compare runs */
        FILE *wf = fopen(getenv("EB_WRAMOUT"), "wb");
        if (wf) { fwrite(g_wram, 1, sizeof g_wram, wf); fwrite(g_sram, 1, sizeof g_sram, wf); fclose(wf); }
    }
    return r == 1 ? 0 : 1;
}
