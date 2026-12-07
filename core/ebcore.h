/* Game core interface.
 *
 * Everything above this line (Wii U / PC / Android frontends, Enhanced
 * Mode, 3D renderer, online) talks to the game only through these calls.
 * M1 backs it with an interpreter core (Snes9x); a static recompilation
 * can replace it later without touching the frontends.
 */
#ifndef EB_CORE_H
#define EB_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SNES controller bits, in the order the original game reads them */
enum {
    EB_PAD_B = 1u << 0,  EB_PAD_Y = 1u << 1,  EB_PAD_SELECT = 1u << 2, EB_PAD_START = 1u << 3,
    EB_PAD_UP = 1u << 4, EB_PAD_DOWN = 1u << 5, EB_PAD_LEFT = 1u << 6, EB_PAD_RIGHT = 1u << 7,
    EB_PAD_A = 1u << 8,  EB_PAD_X = 1u << 9,  EB_PAD_L = 1u << 10,     EB_PAD_R = 1u << 11
};

#define EB_CORE_SAMPLE_RATE 32040   /* native SNES output rate */
#define EB_WRAM_SIZE        0x20000 /* 128 KiB */

typedef void (*eb_core_log_fn)(const char *msg);

int  eb_core_init(eb_core_log_fn log);
/* rom: verified, headerless 3 MiB image (may already be randomized). */
int  eb_core_load(const uint8_t *rom, size_t len);
void eb_core_unload(void);
void eb_core_shutdown(void);

void eb_core_set_input(unsigned port, uint16_t buttons);
void eb_core_run_frame(void);

/* Last frame, RGB565. Pitch in bytes. Width 256 (or 512 in hi-res scenes). */
const uint16_t *eb_core_frame(unsigned *w, unsigned *h, size_t *pitch);

/* Pull interleaved stereo int16 samples produced so far; returns frames read. */
size_t eb_core_audio_read(int16_t *out, size_t max_frames);
size_t eb_core_audio_available(void);

/* Live game RAM: renderers and online sync read game state from here. */
uint8_t *eb_core_wram(void);

/* Battery save RAM (the game's 3 save slots). */
uint8_t *eb_core_sram(size_t *size);

/* Whole-machine snapshot (quick save, rewind, online resync). */
size_t eb_core_state_size(void);
int    eb_core_state_save(void *buf, size_t size);
int    eb_core_state_load(const void *buf, size_t size);

#ifdef __cplusplus
}
#endif
#endif
