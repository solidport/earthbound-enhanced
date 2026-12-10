/* Walking in the third and first person views (no SDL, so it can be tested).
 *
 * The game walks only eight ways (north, north-east, ...). In the 3D views
 * the left stick or D-pad pushes relative to where the camera looks:
 *  - the push is taken to the nearest of eight ways around the view, and a
 *    push near the edge between two keeps the one it had, so a thumb's
 *    small wobble can't flip Ness from one to the other;
 *  - the left stick never turns the camera. Only when Ness starts walking
 *    with the view left between two of the eight headings (after turning it
 *    with the right stick) does the view ease to the nearest one, once, by
 *    at most an eighth of a half turn, so straight ahead is a way the game
 *    can walk. Standing still, the right stick looks anywhere.
 */
#ifndef EB_WALK3D_H
#define EB_WALK3D_H

typedef struct {
    int settle;            /* the heading (0-7) the view eases to, -1 none */
    int sector;            /* the way pushed last, relative to the view (0-7), -1 none */
} eb_walk_state;

void eb_walk3d_reset(eb_walk_state *s);

/* One frame. yaw: the view's heading (radians, 0 north, clockwise), eased
 * here. turning: the right stick is turning the view this frame. rel: the
 * push relative to the view (radians clockwise from straight ahead), or
 * below 0 for none. Returns the way to walk (0 north .. 7, clockwise), or -1
 * when not pushing; *face is the side Ness shows the camera (0 his back). */
int eb_walk3d(eb_walk_state *s, float *yaw, int turning, float rel, int *face);

#endif
