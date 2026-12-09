/* Wii U hardware engine: the audio DSP (milestone M5, docs/HARDWARE.md).
 * Reached at run time (sndcore2.rpl through OSDynLoad); nothing on other
 * platforms. */
#ifndef EB_HWSND_H
#define EB_HWSND_H

#include <stddef.h>

/* Plays a short chime on an AX voice of its own; writes a one-line result. */
int hwsnd_self_test(char *out, size_t cap);

/* The game's sound on the sound chip (native/runtime/dsp_hw.h): AX voices
 * for the S-DSP's voices and their echo. NULL where it cannot be used. */
struct hws_backend_s;
const void *hwsnd_backend(void);     /* a const hws_backend * */
void hwsnd_release(void);            /* give the voices back */

#endif
