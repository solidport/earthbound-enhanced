/* Walking in the third and first person views (no SDL, so it can be tested).
 *
 * The game walks only eight ways (north, north-east, ...). In the 3D views
 * the left stick or D-pad pushes relative to where the camera looks:
 *  - the push is taken to the nearest of eight ways around the view, and a
 *    push near the edge between two keeps the one it had, so a thumb's
 *    small wobble can't flip Ness from one to the other;
 *  - only the right stick moves the camera. While it turns, the view is
 *    free; let go and the view eases to the nearest of the eight headings
 *    (at most an eighth of a half turn), so straight ahead is always a way
 *    the game can walk. The left stick and D-pad never change the view.
 */
#ifndef EB_WALK3D_H
#define EB_WALK3D_H

typedef struct {
    int settle;            /* the heading (0-7) the view eases to, -1 none */
    int sector;            /* the way pushed last, relative to the view (0-7), -1 none */
    int last_dir;          /* the way walked last (0-7), -1 none */
    int lock_dir;          /* a push held through a new heading: the way it keeps (0-7), -1 none */
    int lock_sector;       /*  ... while the push stays this way round the view */
} eb_walk_state;

void eb_walk3d_reset(eb_walk_state *s);

/* The view was set to a new heading (after a door, a battle or a load; the
 * caller sets yaw). A push held through it keeps Ness walking the way he
 * went, though "up" now points elsewhere, until it is let go, pushed
 * another way or the view is turned. */
void eb_walk3d_new_heading(eb_walk_state *s);

/* One frame (also when not walking). yaw: the view's heading (radians, 0
 * north, clockwise), eased here after the right stick lets go. turning: the
 * right stick is turning the view this frame. rel: the
 * push relative to the view (radians clockwise from straight ahead), or
 * below 0 for none. Returns the way to walk (0 north .. 7, clockwise), or -1
 * when not pushing; *face is the side Ness shows the camera (0 his back).
 * face NULL: not walking this frame (only the view eases); the push held
 * before is remembered (for eb_walk3d_new_heading). */
int eb_walk3d(eb_walk_state *s, float *yaw, int turning, float rel, int *face);

#endif
