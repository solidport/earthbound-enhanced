/* Other players (online play), drawn into the picture.
 *
 * The frontend lists where each other player's party leader is (world
 * position, sprite group, direction, step); every frame they are drawn the
 * way the game draws its own characters: their picture comes from the
 * player's ROM (the sprite group's frame for that direction and step), they
 * stand on the map at their position, and they go behind roofs and tree tops
 * like the local party. Nothing in the game's memory is touched.
 *
 * 2D: extra sprites in the PPU renderer (after the game's own, so the game's
 * sprites stay in front). 3D view: extra characters with their own picture.
 * Shown only while the overworld is on screen. */
#ifndef EB_REMOTE_H
#define EB_REMOTE_H

#include <stdint.h>

#define EB_REMOTE_MAX 18   /* 15 other players, and bosses waiting for a rematch (frontend/rematch.h) */

typedef struct {
    int16_t  x, y;          /* world position (the game's leader_x/y_coord) */
    uint16_t sprite;        /* sprite group */
    uint8_t  dir;           /* 0 up, clockwise */
    uint8_t  step;          /* walking step, 0 or 1 */
    uint8_t  prio;          /* sprite priority (0-3): 3 normally, lower behind foreground */
    uint8_t  shown;
} eb_remote_t;

extern eb_remote_t g_remote[EB_REMOTE_MAX];
extern int g_nremote;

/* Where each remote player was drawn this frame, for name tags: the top
 * middle of its picture in the frame being shown (2D or 3D), and whether it
 * was drawn at all. x includes the widescreen margin. */
typedef struct { int drawn; int x, y; } eb_remote_tag_t;
extern eb_remote_tag_t g_remote_tag[EB_REMOTE_MAX];
extern int g_remote_tags_3d;   /* the tags are for the 3D picture (else the 2D one) */

/* A sprite group's picture for a direction and step, as the game would show
 * it on the map: colour indices (palette * 16 + colour, 0 = see-through),
 * w x h, and where its top left sits from the character's position.
 * Returns 1, or 0 if the group can't be drawn this way. */
int remote_picture(int sprite, int dir, int step, uint8_t *pix, int max,
                   int *w, int *h, int *minx, int *miny);

/* the BG1 scroll in world pixels: a position on the map less this is where
 * it shows on screen */
void remote_screen_origin(int *hofs, int *vofs);

/* PPU renderer: at the start of a frame (after view3d_frame_start), and per
 * line, the extra sprites. */
void remote_frame_start(void);
typedef struct { int x, y, w, h, pal, prio; const uint8_t *pix; } remote_spr_t;
extern remote_spr_t g_remote_spr[EB_REMOTE_MAX];
extern int g_nremote_spr;

/* 3D view: remote player i's picture facing direction dir as seen, and its
 * spot on screen (2D picture coordinates, without the widescreen margin) */
int remote_for_3d(int i, int dir, const uint8_t **pix, int *w, int *h, int *ax, int *ay, int *minx, int *miny);

#endif
