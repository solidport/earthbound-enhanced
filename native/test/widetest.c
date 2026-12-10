/* widetest: runs the native game headless with a save file and scripted
 * input, and writes widescreen pictures so the edges can be inspected.
 *
 *   widetest <rom.sfc> <save.srm|-> <outdir> <margin> <script>
 *
 * script: comma-separated steps "frames:buttons[:shot]"; buttons are letters
 * from "UDLRABXYSs" (s = select, S = start), '-' for none, a trailing ":p"
 * writes a picture at the end of that step. A step "pulse:N:B" presses B for
 * 6 frames every 30 frames, N frames long.
 */
#include "snes_hw.h"
#include "rominfo.h"
#include "levels.h"

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static jmp_buf stop_jmp;
static const char *outdir;
static int shot_no;

typedef struct { int frames; uint16_t pad; int pulse; int shot; } step_t;
static step_t steps[256];
static int nsteps, cur, cur_frame;

void hw_log(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n");
}
void hw_fatal(void) { longjmp(stop_jmp, 2); }

static uint16_t parse_buttons(const char *s)
{
    uint16_t b = 0;
    for (; *s && *s != ':' && *s != ','; s++) switch (*s) {
        case 'U': b |= 0x0800; break; case 'D': b |= 0x0400; break;
        case 'L': b |= 0x0200; break; case 'R': b |= 0x0100; break;
        case 'A': b |= 0x0080; break; case 'B': b |= 0x8000; break;
        case 'X': b |= 0x0040; break; case 'Y': b |= 0x4000; break;
        case 'S': b |= 0x1000; break; case 's': b |= 0x2000; break;
        default: break;
    }
    return b;
}

static void save_ppm(const uint16_t *px, int w, const char *tag)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%03d_%s.ppm", outdir, shot_no++, tag);
    FILE *o = fopen(path, "wb");
    if (!o) return;
    fprintf(o, "P6 %d 224 255\n", w);
    for (int i = 0; i < w * 224; i++) {
        uint16_t p = px[i];
        uint8_t rgb[3] = { (uint8_t)(((p >> 11) & 31) * 255 / 31), (uint8_t)(((p >> 5) & 63) * 255 / 63),
                           (uint8_t)((p & 31) * 255 / 31) };
        fwrite(rgb, 1, 3, o);
    }
    fclose(o);
}

void hw_frame_hook(void)
{
    if (cur >= nsteps) longjmp(stop_jmp, 1);
    step_t *s = &steps[cur];
    uint16_t pad = s->pad;
    if (s->pulse) pad = (cur_frame % 30) < 6 ? s->pad : 0;
    g_hw.pad[0] = pad;
    static int16_t abuf[8192 * 2];
    hw_audio_read(abuf, 8192);
    if (++cur_frame >= s->frames) {
        if (s->shot) {
            char tag[32];
            snprintf(tag, sizeof tag, "f%u", g_hw.frame);
            extern int wide_debug; wide_debug = shot_no == 0;
            int tot, same = wide_check_visible(&tot);
            int right = 0;
            for (int i = 0; i < 128; i++) {
                int sx = g_ppu.oam[i * 4] | (((g_ppu.oam[0x200 + i / 4] >> ((i & 3) * 2)) & 1) << 8);
                if (g_ppu.oam[i * 4 + 1] < 224 && g_ppu.oam[i * 4 + 1] > 0) { if (sx >= 256 && sx < 256 + g_wide_margin) right++; if (sx >= 512 - g_wide_margin) right += 1000; }
            }
            printf("  overworld %d, map check %d/%d, sprite tiles in right side area %d\n", g_wide_overworld, same, tot, right);
            printf("shot %d frame %u: mode %d bgsc %02X %02X %02X %02X tm %02X hofs %d %d %d vofs %d %d %d\n", shot_no, g_hw.frame,
                   g_ppu.reg[5] & 7, g_ppu.reg[7], g_ppu.reg[8], g_ppu.reg[9], g_ppu.reg[10], g_ppu.reg[0x2C],
                   g_ppu.hofs[0], g_ppu.hofs[1], g_ppu.hofs[2], g_ppu.vofs[0], g_ppu.vofs[1], g_ppu.vofs[2]);
            if (g_wide_margin) save_ppm(g_frame_wide, 256 + 2 * g_wide_margin, tag);
            else save_ppm(g_frame, 256, tag);
        }
        cur++; cur_frame = 0;
    }
}

int main(int argc, char **argv)
{
    if (argc < 6) { fprintf(stderr, "usage: widetest rom save outdir margin script\n"); return 2; }
    FILE *fp = fopen(argv[1], "rb");
    if (!fp) return 1;
    fseek(fp, 0, SEEK_END); long n = ftell(fp); rewind(fp);
    uint8_t *rom = malloc((size_t)n);
    if (fread(rom, 1, (size_t)n, fp) != (size_t)n) return 1;
    fclose(fp);
    eb_rom_info info;
    if (!eb_rom_identify(rom, (size_t)n, &info)) return 1;
    outdir = argv[3];
    g_wide_margin = atoi(argv[4]);

    for (char *p = argv[5]; *p && nsteps < 256;) {
        step_t *s = &steps[nsteps++];
        memset(s, 0, sizeof *s);
        if (strncmp(p, "pulse:", 6) == 0) { s->pulse = 1; p += 6; }
        s->frames = atoi(p);
        p = strchr(p, ':'); if (!p) break; p++;
        s->pad = parse_buttons(p);
        while (*p && *p != ':' && *p != ',') p++;
        if (*p == ':') { s->shot = 1; p++; while (*p && *p != ',') p++; }
        if (*p == ',') p++;
    }

    {   /* the image the game reads (levels.h) */
        uint8_t *img = eb_levels_rom_image(rom + info.offset, info.size);
        hw_reset(img ? img : rom + info.offset);
    }
    if (strcmp(argv[2], "-") != 0) {
        FILE *sf = fopen(argv[2], "rb");
        if (sf) { size_t got = fread(g_sram, 1, sizeof g_sram, sf); fclose(sf); printf("save: %zu bytes\n", got); }
    }
    int r = setjmp(stop_jmp);
    if (r == 0) hw_run();
    printf("stopped %s at frame %u, %d pictures\n", r == 1 ? "normally" : "on an error", g_hw.frame, shot_no);
    return 0;
}
