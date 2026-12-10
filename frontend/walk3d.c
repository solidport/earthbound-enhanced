/* See walk3d.h. */
#include "walk3d.h"

#define PI     3.14159265f
#define TWO_PI 6.28318531f
#define PI4    0.785398163f
#define STICKY 0.15f        /* about 9 degrees past the edge before a push changes way */

static float wrap(float a)                       /* to -PI .. PI */
{
    while (a > PI) a -= TWO_PI;
    while (a < -PI) a += TWO_PI;
    return a;
}

static float heading(float a)                    /* to 0 .. TWO_PI */
{
    while (a >= TWO_PI) a -= TWO_PI;
    while (a < 0) a += TWO_PI;
    return a;
}

void eb_walk3d_reset(eb_walk_state *s)
{
    s->settle = -1;
    s->sector = -1;
    s->last_dir = -1;
    s->lock_dir = -1;
    s->lock_sector = -1;
}

void eb_walk3d_new_heading(eb_walk_state *s)
{
    int dir = s->last_dir, sector = s->sector;
    s->settle = -1;
    s->lock_dir = dir >= 0 && sector >= 0 ? dir : -1;
    s->lock_sector = sector;
}

static int walk(eb_walk_state *s, float *yaw, int turning, float rel, int *face);

int eb_walk3d(eb_walk_state *s, float *yaw, int turning, float rel, int *face)
{
    int keep = s->sector;
    int dir = walk(s, yaw, turning, rel, face);
    if (!face) {                                 /* not walking this frame (a window, a door): the push stays as it was */
        s->sector = keep;
        return dir;
    }
    if (s->lock_dir >= 0) {
        if (dir < 0 || turning || s->sector != s->lock_sector) s->lock_dir = -1;
        else {
            dir = s->lock_dir;
            if (face && s->settle >= 0) *face = (dir - s->settle) & 7;   /* the side he shows the new view */
        }
    }
    s->last_dir = dir;
    return dir;
}

static int walk(eb_walk_state *s, float *yaw, int turning, float rel, int *face)
{
    /* the camera: the right stick's alone. While it turns, the view is
     * free; let go and it eases to the nearest of the eight headings, then
     * stays. Nothing below (the push) ever changes it. */
    if (turning) s->settle = -1;
    else {
        if (s->settle < 0) s->settle = (int)(heading(*yaw) / PI4 + 0.5f) & 7;
        float off = wrap((float)s->settle * PI4 - *yaw);
        if (off != 0.0f) {
            float step = off * 0.25f;            /* quick at first, then gentle */
            const float MAXS = 0.06f, MINS = 0.004f;
            if (step > MAXS) step = MAXS;
            if (step < -MAXS) step = -MAXS;
            if (step > 0 && step < MINS) step = MINS;
            if (step < 0 && step > -MINS) step = -MINS;
            if ((off > 0 && step >= off) || (off < 0 && step <= off)) *yaw = (float)s->settle * PI4;
            else *yaw = heading(*yaw + step);
        }
    }
    if (rel < 0) {
        s->sector = -1;
        if (face) *face = -1;
        return -1;
    }
    rel = heading(rel);
    /* the nearest of the eight ways around the view, keeping the last one
     * until the push is clearly past the edge */
    int sector = (int)(rel / PI4 + 0.5f) & 7;
    if (s->sector >= 0) {
        float d = wrap(rel - (float)s->sector * PI4);
        if (d < PI4 * 0.5f + STICKY && d > -(PI4 * 0.5f + STICKY)) sector = s->sector;
    }
    s->sector = sector;
    if (face) *face = sector;
    if (turning)                                 /* turning while walking: the way follows the view */
        return (int)(heading(*yaw + (float)sector * PI4) / PI4 + 0.5f) & 7;
    return (s->settle + sector) & 7;             /* the heading the view rests on, plus the push */
}
