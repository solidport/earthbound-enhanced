/* Walking in the 3D views (frontend/walk3d.c): the left stick never turns
 * the camera, and a wobbling thumb doesn't make Ness weave. */
#include "walk3d.h"

#include <stdio.h>
#include <stdlib.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define DEG(d) ((float)(d) * 0.0174532925f)

static unsigned seed = 12345;
static float jitter(float amount_deg)            /* -amount .. +amount degrees */
{
    seed = seed * 1103515245u + 12345u;
    return DEG(((float)(seed >> 16 & 0x7FFF) / 32767.0f * 2.0f - 1.0f) * amount_deg);
}

static float rel_of(float deg) { float r = DEG(deg); while (r < 0) r += 6.28318531f; return r; }

int main(void)
{
    eb_walk_state s;
    int face;

    /* view on a heading; forward and a little left, thumb wobbling 6 degrees:
     * the camera never moves, Ness walks straight on */
    {
        eb_walk3d_reset(&s);
        float yaw = DEG(90), start = yaw;
        int changed = 0, dir0 = -1;
        for (int f = 0; f < 600; f++) {
            int d = eb_walk3d(&s, &yaw, 0, rel_of(-12) + jitter(6), &face);
            if (dir0 < 0) dir0 = d;
            changed += d != dir0;
        }
        CHECK(yaw == start, "camera moved: %f", yaw);
        CHECK(dir0 == 2 && !changed, "walked east (2), %d changes", changed);
        CHECK(face == 0, "Ness shows his back: %d", face);
    }

    /* right on the edge between forward and forward-left, wobbling: no
     * flipping back and forth */
    {
        eb_walk3d_reset(&s);
        float yaw = 0;
        int flips = 0, last = -1;
        for (int f = 0; f < 600; f++) {
            int d = eb_walk3d(&s, &yaw, 0, rel_of(-22.5f) + jitter(6), &face);
            if (last >= 0 && d != last) flips++;
            last = d;
        }
        CHECK(flips <= 1, "%d flips on the edge", flips);
        CHECK(yaw == 0, "camera moved: %f", yaw);
    }

    /* clearly forward-left: north-west, camera still */
    {
        eb_walk3d_reset(&s);
        float yaw = 0;
        int d = 0;
        for (int f = 0; f < 60; f++) d = eb_walk3d(&s, &yaw, 0, rel_of(-45) + jitter(5), &face);
        CHECK(d == 7 && face == 7 && yaw == 0, "north-west: dir %d face %d yaw %f", d, face, yaw);
        d = eb_walk3d(&s, &yaw, 0, rel_of(180), &face);
        CHECK(d == 4 && face == 4, "backward: south, %d", d);
    }

    /* the view left between headings by the right stick: walking eases it to
     * the nearest heading, the same whichever way the stick leans, by at
     * most 22.5 degrees, and the way walked doesn't change on the way */
    for (int lean = -1; lean <= 1; lean += 2) {
        eb_walk3d_reset(&s);
        float yaw = DEG(30);
        int d0 = -1, changed = 0;
        float most = 0;
        for (int f = 0; f < 90; f++) {
            int d = eb_walk3d(&s, &yaw, 0, rel_of(10 * lean) + jitter(4), &face);
            if (d0 < 0) d0 = d;
            changed += d != d0;
            float moved = yaw - DEG(30);
            if (moved < 0) moved = -moved;
            if (moved > most) most = moved;
        }
        CHECK(yaw == DEG(45), "lean %d: settled at %f", lean, yaw / 0.0174532925f);
        CHECK(d0 == 1 && !changed, "lean %d: walked north-east throughout (%d, %d changes)", lean, d0, changed);
        CHECK(most <= DEG(22.5f) + 0.0001f, "lean %d: turned %f degrees", lean, most / 0.0174532925f);
    }

    /* how quickly: settled within half a second */
    {
        eb_walk3d_reset(&s);
        float yaw = DEG(20);
        int frames = 0;
        while (yaw != 0 && frames < 120) { eb_walk3d(&s, &yaw, 0, rel_of(0), &face); frames++; }
        CHECK(frames <= 30, "settled in %d frames", frames);
    }

    /* the view on the line between two headings: it picks one and goes there */
    {
        eb_walk3d_reset(&s);
        float yaw = DEG(22.5f), prev = yaw;
        int back = 0;
        for (int f = 0; f < 60; f++) {
            eb_walk3d(&s, &yaw, 0, rel_of(0) + jitter(8), &face);
            if ((yaw - prev) * (prev - DEG(22.5f)) < 0) back++;
            prev = yaw;
        }
        CHECK((yaw == 0 || yaw == DEG(45)) && !back, "between headings: ended at %f, %d reversals", yaw / 0.0174532925f, back);
    }

    /* turning with the right stick while walking: the camera is the
     * player's, the way follows it; let go and it settles */
    {
        eb_walk3d_reset(&s);
        float yaw = 0;
        int d = 0;
        for (int f = 0; f < 20; f++) { yaw += 0.055f; d = eb_walk3d(&s, &yaw, 1, rel_of(0), &face); }
        float turned = yaw;
        CHECK(turned > DEG(60) && turned < DEG(65), "turned to %f", turned / 0.0174532925f);
        CHECK(d == 1, "walking north-east while the view faces %f: %d", turned / 0.0174532925f, d);
        for (int f = 0; f < 60; f++) d = eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        CHECK(yaw == DEG(45) && d == 1, "settled at %f, way %d", yaw / 0.0174532925f, d);
    }

    /* letting go: no way, nothing moves */
    {
        float yaw = DEG(45);
        int d = eb_walk3d(&s, &yaw, 0, -1, &face);
        CHECK(d == -1 && face == -1 && yaw == DEG(45), "no push");
    }

    /* the D-pad: exact eighths */
    {
        eb_walk3d_reset(&s);
        float yaw = DEG(135);
        for (int i = 0; i < 8; i++) {
            eb_walk3d_reset(&s);
            int d = eb_walk3d(&s, &yaw, 0, (float)i * 0.785398163f, &face);
            CHECK(d == ((3 + i) & 7) && face == i, "D-pad %d: way %d face %d", i, d, face);
        }
    }

    if (fails) { printf("walk3d: %d failed\n", fails); return 1; }
    printf("walk3d: all passed\n");
    return 0;
}
