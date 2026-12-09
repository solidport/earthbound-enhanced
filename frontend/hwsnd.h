/* Wii U hardware engine: the audio DSP (milestone M5, docs/HARDWARE.md).
 * Reached at run time (sndcore2.rpl through OSDynLoad); nothing on other
 * platforms. */
#ifndef EB_HWSND_H
#define EB_HWSND_H

#include <stddef.h>

/* Plays a short chime on an AX voice of its own; writes a one-line result. */
int hwsnd_self_test(char *out, size_t cap);

#endif
