/* Development harness: runs the translated game headless for N frames and
 * compares work RAM with the reference core frame by frame. Prints only
 * statistics; never writes game data to disk.
 *
 *   nativetest <rom.sfc> [frames]
 */
#include "snes_hw.h"
#include "enhanced.h"
#include "cpu65.h"
#include "ebcore.h"
#include "rominfo.h"

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

static jmp_buf stop_jmp;

/* Scripted input, same for both runs: START taps through the intro, then
 * A taps (new game, naming screens, menus). Returns $4218 layout. */
static uint16_t script_pad(unsigned f)
{
    if (f < 1000) return (f % 120 > 100) ? 0x1000 : 0;   /* START */
    return (f % 40 > 32) ? 0x0080 : 0;                     /* A */
}
static uint16_t to_ref_pad(uint16_t j)
{
    uint16_t b = 0;
    if (j & 0x1000) b |= EB_PAD_START;
    if (j & 0x0080) b |= EB_PAD_A;
    return b;
}

/* routine-entry trace: how often each routine ran in the last frame */
#define TRACE_SLOTS 65536
static uint32_t trace_addr[TRACE_SLOTS];
static uint32_t trace_count[TRACE_SLOTS];
static uint32_t last_entered;
unsigned io_reads[0x10000];
void rt_trace_enter(uint32_t a)
{
    last_entered = a;
    uint32_t h = (a * 2654435761u) >> 16;
    while (trace_addr[h] && trace_addr[h] != a) h = (h + 1) & (TRACE_SLOTS - 1);
    trace_addr[h] = a;
    trace_count[h]++;
}
static void trace_report(void)
{
    printf("last routine entered: %06X\n", last_entered);
    printf("I/O reads this frame:");
    for (int i = 0x2100; i < 0x4400; i++) if (io_reads[i]) printf(" %04X x%u", i, io_reads[i]);
    printf("\n");
    printf("routines entered during the last frame (top 12):\n");
    for (int k = 0; k < 12; k++) {
        uint32_t best = 0; int bi = -1;
        for (int i = 0; i < TRACE_SLOTS; i++) if (trace_count[i] > best) { best = trace_count[i]; bi = i; }
        if (bi < 0) break;
        printf("  %06X x%u\n", trace_addr[bi], best);
        trace_count[bi] = 0;
    }
}
static unsigned target_frames, first_mismatch_frame;
static uint8_t *ref_wram_frames;      /* reference WRAM for each frame */
static uint16_t *ref_video_frames;    /* reference picture for each frame */
static double *ref_rms, *nat_rms;      /* audio loudness per frame */

static double rms_of(const int16_t *buf, size_t frames)
{
    double acc = 0;
    for (size_t i = 0; i < frames * 2; i++) acc += (double)buf[i] * buf[i];
    return frames ? sqrt(acc / (frames * 2)) : 0;
}
static unsigned ref_frames;
static unsigned best_offset;

void hw_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

void hw_fatal(void) { longjmp(stop_jmp, 2); }

static unsigned diff_bytes(const uint8_t *a, const uint8_t *b)
{
    unsigned d = 0;
    for (unsigned i = 0; i < 0x20000; i++) d += a[i] != b[i];
    return d;
}

/* Pictures of the game and of each Enhanced Options page (EB_SHOT_DIR). */
static const uint8_t *shot_rom;
static size_t shot_rom_size;
static void save_ppm(const char *dir, const char *name, const uint16_t *px)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *o = fopen(path, "wb");
    if (!o) return;
    fprintf(o, "P6 256 224 255\n");
    for (int i = 0; i < 256 * 224; i++) {
        uint16_t p = px[i];
        uint8_t rgb[3] = { (uint8_t)(((p >> 11) & 31) * 255 / 31), (uint8_t)(((p >> 5) & 63) * 255 / 63),
                           (uint8_t)((p & 31) * 255 / 31) };
        fwrite(rgb, 1, 3, o);
    }
    fclose(o);
}
static void menu_shots(const char *dir)
{
    static uint16_t out[256 * 224];
    eb_settings_defaults(&g_settings);
    eb_menu_init(shot_rom, shot_rom_size);
    save_ppm(dir, "game", g_frame);
    memcpy(out, g_frame, sizeof out);
    eb_draw_fps(out, 256, 59.9);
    save_ppm(dir, "fps", out);
    eb_menu_open();
    for (int i = 0; i < 10; i++) eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_main", out);
    /* Display page, cursor on smoothing */
    eb_menu_update(EBM_A, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_DOWN, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_A, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_RIGHT, 0); eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_display", out);
    eb_menu_update(EBM_A, 0); eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_saved", out);
    eb_menu_update(EBM_B, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_DOWN, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_DOWN, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_DOWN, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_A, 0); eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_about", out);
    /* Controls page: open it, start remapping A, assign ZR */
    eb_menu_update(EBM_B, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_B, 0); eb_menu_update(0, 0);
    eb_menu_open();
    for (int i = 0; i < 10; i++) eb_menu_update(0, 0);
    eb_menu_update(EBM_DOWN, 0); eb_menu_update(0, 0);
    eb_menu_update(EBM_DOWN, 0); eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_main2", out);
    eb_menu_update(EBM_A, 0); eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_controls", out);
    eb_menu_update(EBM_A, 0); eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_capture", out);
    eb_menu_capture(EB_PB_ZR);
    int r = eb_menu_update(0, 0);
    eb_menu_draw(out, g_frame); save_ppm(dir, "menu_assigned", out);
    printf("menu shots written; smoothing now %d; bind A=%X R=%X (result %d)\n", g_settings.smoothing,
           g_settings.bind[EB_BIND_A], g_settings.bind[EB_BIND_R], r);
    eb_settings_save("/tmp/eb_settings_test.ini");
    eb_settings saved = g_settings;
    eb_settings_load("/tmp/eb_settings_test.ini");
    printf("settings round trip: %s\n", memcmp(&saved, &g_settings, sizeof saved) == 0 ? "ok" : "MISMATCH");
}

void hw_frame_hook(void)
{
    unsigned f = g_hw.frame;
    if (!getenv("EB_PERF") && (f % 60 == 0 || f == target_frames)) {
        /* compare with the reference frames around f: the two may be a frame
         * or two apart at boot, so report the closest */
        unsigned best = 0xFFFFFFFF, bestf = 0;
        for (int k = -3; k <= 3; k++) {
            int rf = (int)f + k;
            if (rf < 1 || rf > (int)ref_frames) continue;
            unsigned d = diff_bytes(g_wram, ref_wram_frames + (size_t)(rf - 1) * 0x20000);
            if (d < best) { best = d; bestf = (unsigned)rf; }
        }
        /* picture: share of pixels identical to the reference's frame */
        const uint16_t *rv = ref_video_frames + (size_t)(bestf ? bestf - 1 : 0) * 256 * 224;
        unsigned same = 0, lit = 0;
        for (int i = 0; i < 256 * 224; i++) { same += g_frame[i] == rv[i]; lit += g_frame[i] != 0; }
        printf("frame %4u: WRAM differs in %6u bytes | picture %5.1f%% identical, %5.1f%% non-black (ref frame %u)\n",
               f, best, same * 100.0 / (256 * 224), lit * 100.0 / (256 * 224), bestf);
        if (best > 64 && !first_mismatch_frame) first_mismatch_frame = f;
    }
    g_hw.pad[0] = script_pad(f);
    {
        static int16_t abuf[8192 * 2];
        size_t n = hw_audio_read(abuf, 8192);
        if (nat_rms && f <= target_frames) nat_rms[f - 1] = rms_of(abuf, n);
    }
    if (f >= target_frames) {
        if (getenv("EB_SHOT_DIR")) menu_shots(getenv("EB_SHOT_DIR"));
        trace_report(); longjmp(stop_jmp, 1);
    }
    memset(trace_count, 0, sizeof trace_count);
    memset(io_reads, 0, sizeof io_reads);
}

static void ref_log(const char *m) { (void)m; }

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: nativetest <rom> [frames]\n"); return 2; }
    target_frames = argc > 2 ? (unsigned)atoi(argv[2]) : 600;
    FILE *fp = fopen(argv[1], "rb");
    if (!fp) { perror(argv[1]); return 1; }
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    rewind(fp);
    uint8_t *rom = malloc((size_t)n);
    if (fread(rom, 1, (size_t)n, fp) != (size_t)n) return 1;
    fclose(fp);
    eb_rom_info info;
    if (!eb_rom_identify(rom, (size_t)n, &info)) { printf("unsupported ROM\n"); return 1; }
    const uint8_t *image = rom + info.offset;
    shot_rom = image; shot_rom_size = info.size;

    int perf = getenv("EB_PERF") != NULL;
    /* reference run */
    ref_frames = perf ? 1 : target_frames + 4;
    ref_wram_frames = malloc((size_t)ref_frames * 0x20000);
    ref_video_frames = malloc((size_t)ref_frames * 256 * 224 * 2);
    ref_rms = calloc(ref_frames + 8, sizeof(double));
    nat_rms = calloc(target_frames + 8, sizeof(double));
    eb_core_init(ref_log);
    eb_core_load(image, info.size);
    for (unsigned f = 1; f <= ref_frames; f++) {
        eb_core_set_input(0, to_ref_pad(script_pad(f)));
        eb_core_run_frame();
        memcpy(ref_wram_frames + (size_t)(f - 1) * 0x20000, eb_core_wram(), 0x20000);
        {
            static int16_t abuf[8192 * 2];
            size_t n = eb_core_audio_read(abuf, 8192);
            ref_rms[f - 1] = rms_of(abuf, n);
        }
        unsigned w, h; size_t pitch;
        const uint16_t *px = eb_core_frame(&w, &h, &pitch);
        for (unsigned y = 0; y < 224; y++)
            memcpy(ref_video_frames + ((size_t)(f - 1) * 224 + y) * 256,
                   (const uint8_t *)px + (y < h ? y : 0) * pitch, 256 * 2);
    }
    eb_core_shutdown();

    /* native run */
    clock_t t0 = clock();
    hw_reset(image);
    g_hw.skip_render = getenv("EB_NORENDER") != NULL;
    int r = setjmp(stop_jmp);
    if (r == 0) hw_run();
    double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
    printf("\nnative: %u frames in %.2f s (%.0f fps), stopped %s\n", g_hw.frame, secs,
           g_hw.frame / (secs > 0 ? secs : 1), r == 1 ? "normally" : "on an error");
    if (getenv("EB_RMS_DUMP")) {          /* loudness numbers only, for analysis */
        FILE *o = fopen(getenv("EB_RMS_DUMP"), "w");
        for (unsigned f = 0; f < target_frames && f < ref_frames; f++) fprintf(o, "%.1f %.1f\n", nat_rms[f], ref_rms[f]);
        fclose(o);
    }
    if (!perf) {
        /* audio: compare loudness envelopes (aligned within +-3 frames) */
        unsigned from = 300, to = g_hw.frame < target_frames ? g_hw.frame : target_frames;
        double best_corr = -2; int best_k = 0; double sn = 0, sr = 0;
        for (int k = -3; k <= 3; k++) {
            double mx = 0, my = 0, sxy = 0, sxx = 0, syy = 0; unsigned cnt = 0;
            for (unsigned f = from; f < to; f++) {
                int rf = (int)f + k; if (rf < 0 || rf >= (int)ref_frames) continue;
                mx += nat_rms[f]; my += ref_rms[rf]; cnt++;
            }
            if (!cnt) continue;
            mx /= cnt; my /= cnt;
            for (unsigned f = from; f < to; f++) {
                int rf = (int)f + k; if (rf < 0 || rf >= (int)ref_frames) continue;
                double dx = nat_rms[f] - mx, dy = ref_rms[rf] - my;
                sxy += dx * dy; sxx += dx * dx; syy += dy * dy;
            }
            double c = (sxx > 0 && syy > 0) ? sxy / sqrt(sxx * syy) : 0;
            if (c > best_corr) { best_corr = c; best_k = k; sn = mx; sr = my; }
        }
        printf("audio: loudness envelope correlation with reference %.3f (offset %d), mean level native %.0f vs reference %.0f\n",
               best_corr, best_k, sn, sr);
    }
    printf("vram words set: %u, apu booted: %d\n",
           (unsigned)({ unsigned c = 0; for (int i = 0; i < 0x8000; i++) c += g_ppu.vram[i] != 0; c; }), g_hw.apu_booted);
    (void)best_offset;
    return r == 1 && !first_mismatch_frame ? 0 : 1;
}
