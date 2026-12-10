/* The solidport splash, after the game's own logos (Nintendo, APE, HALKEN):
 * the word "solidport" in white pixel letters in the middle of the logos'
 * near-black background, the version small in the bottom right corner. It
 * fades in and out as the logos do (16 steps of 2 frames) and stays 2
 * seconds, like APE's and HALKEN's. A button skips it (and the game's
 * opening after it, as a button does during the logos). No SDL here, so it
 * can be tested. */
#ifndef EB_SPLASH_H
#define EB_SPLASH_H

#include <stdint.h>

#define EB_SPLASH_FADE  32      /* frames to fade in, and to fade out */
#define EB_SPLASH_HOLD  120     /* frames at full brightness */
#define EB_SPLASH_BLACK 12      /* black frames at the end, before the game goes on */

/* The brightness (0..15) at frame f of the splash; skip_at: the frame a
 * button skipped it (it fades out from there, a step a frame), or -1. */
int eb_splash_brightness(int f, int skip_at);

/* The splash is over at frame f (nothing more to show). */
int eb_splash_done(int f, int skip_at);

/* Draws one frame: width 256, or wider for a 16:9 picture (the background
 * fills it all, the word stays in the middle, the version goes to the
 * right-hand corner); 224 lines. bright: 0..15. conv: the game picture's
 * colour table at that brightness (ppu_conv: the colour settings apply as
 * to the logos), or NULL for plain colours. */
void eb_splash_draw(uint16_t *buf, int width, int bright, const char *version, const uint16_t *conv);

#endif
