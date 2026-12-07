/* Headless smoke test for the game core: boots the user's ROM with no window,
 * runs N frames (optionally pressing START), and reports whether video and
 * audio are being produced, plus speed. Used in development and by CI-less
 * local checks; it never writes game graphics to disk.
 *
 *   coretest <rom.sfc> [frames=1200]
 */
#include "ebcore.h"
#include "rominfo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void log_cb(const char *m) { printf("  %s\n", m); }

/* fraction of non-black pixels and number of distinct colours (capped) */
static void frame_stats(double *lit, unsigned *colours, uint32_t *hash)
{
    unsigned w, h;
    size_t pitch;
    const uint16_t *px = eb_core_frame(&w, &h, &pitch);
    static uint8_t seen[65536];
    memset(seen, 0, sizeof seen);
    unsigned long on = 0;
    unsigned c = 0;
    uint32_t hv = 2166136261u;
    for (unsigned y = 0; y < h; y++) {
        const uint16_t *row = (const uint16_t *)((const uint8_t *)px + y * pitch);
        for (unsigned x = 0; x < w; x++) {
            uint16_t p = row[x];
            if (p) on++;
            if (!seen[p]) { seen[p] = 1; c++; }
            hv = (hv ^ p) * 16777619u;
        }
    }
    *lit = (double)on / (double)(w * h);
    *colours = c;
    *hash = hv;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: coretest <rom> [frames]\n"); return 2; }
    int frames = argc > 2 ? atoi(argv[2]) : 1200;

    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    uint8_t *rom = malloc((size_t)n);
    if (fread(rom, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 1; }
    fclose(f);

    eb_rom_info info;
    if (!eb_rom_identify(rom, (size_t)n, &info)) { printf("ROM not supported\n"); return 1; }

    eb_core_init(log_cb);
    if (eb_core_load(rom + info.offset, info.size) != 0) return 1;

    int16_t audio[4096 * 2];
    unsigned long samples = 0, nonzero = 0;
    uint32_t last_hash = 0;
    unsigned changes = 0;
    clock_t t0 = clock();

    for (int i = 1; i <= frames; i++) {
        /* tap START now and then to get past intro screens */
        eb_core_set_input(0, (i % 120 > 100) ? EB_PAD_START : 0);
        eb_core_run_frame();

        size_t got;
        while ((got = eb_core_audio_read(audio, 4096)) > 0) {
            samples += got;
            for (size_t k = 0; k < got * 2; k++) if (audio[k]) { nonzero++; break; }
        }
        double lit; unsigned colours; uint32_t hash;
        frame_stats(&lit, &colours, &hash);
        if (hash != last_hash) { changes++; last_hash = hash; }
        if (i % 300 == 0)
            printf("frame %5d: %5.1f%% lit, %3u colours, %u screen changes so far\n",
                   i, lit * 100.0, colours, changes);
    }

    double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
    uint8_t *wram = eb_core_wram();
    size_t sram_size = 0;
    eb_core_sram(&sram_size);
    printf("\n%d frames in %.2f s = %.0f fps (%.1fx real time)\n", frames, secs,
           frames / secs, frames / secs / 60.0988);
    printf("audio: %lu sample frames (%.1f s), %lu batches with sound\n",
           samples, samples / (double)EB_CORE_SAMPLE_RATE, nonzero);
    printf("wram: %s, sram: %zu bytes, savestate: %zu bytes\n",
           wram ? "available" : "MISSING", sram_size, eb_core_state_size());

    int ok = changes > 10 && samples > 0 && wram && sram_size > 0;
    printf("%s\n", ok ? "CORE OK" : "CORE PROBLEM");
    eb_core_shutdown();
    free(rom);
    return ok ? 0 : 1;
}
