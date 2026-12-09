/* Wii U hardware engine: the Latte GPU (milestone M5, docs/HARDWARE.md).
 *
 * Everything here is reached at run time (gx2.rpl through OSDynLoad), so
 * the engine still runs on every launcher; on any failure the game carries
 * on with the CPU picture. On other platforms these do nothing. */
#ifndef EB_GPU_H
#define EB_GPU_H

#include <stddef.h>
#include <stdint.h>

/* Finds the GX2 functions and sets up the engine's own GX2 state (once).
 * 1: ready, 0: not available (the reason is in the log and gpu_status()). */
int gpu_init(void *sdl_renderer);
const char *gpu_status(void);

/* Draws a small known scene on the GPU (textured, depth-tested, fogged)
 * into an SDL texture and reads it back. Writes a one-line result. */
int gpu_self_test(char *out, size_t cap);

/* The 3D view's backend (v3scene.h): NULL if the graphics chip cannot be
 * used. gpu_v3_draw draws a frame's scene at scale times the game's
 * picture size and returns the SDL texture holding it (NULL: not drawn). */
#include "v3scene.h"
struct SDL_Texture;
const v3backend *gpu_v3_backend(void *sdl_renderer);
struct SDL_Texture *gpu_v3_draw(const v3scene *s, int scale, int smooth);

#endif
