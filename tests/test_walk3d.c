/* Walking in the 3D views (frontend/walk3d.c): only the right stick moves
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
static float wobble(float deg, float amount) { float r = DEG(deg) + jitter(amount); while (r < 0) r += 6.28318531f; return r; }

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

    /* the view left between headings by the right stick: it stays there
     * (free look), whether Ness stands or walks either way, and walking
     * goes the nearest way to it: the left stick has no part in it */
    {
        float path[3][90];
        float rels[3] = { -1.0f, rel_of(10), rel_of(-10) };
        for (int k = 0; k < 3; k++) {
            eb_walk3d_reset(&s);
            float yaw = DEG(30);
            int d0 = -1, changed = 0;
            for (int f = 0; f < 90; f++) {
                int d = eb_walk3d(&s, &yaw, 0, rels[k] < 0 ? -1.0f : rels[k] + jitter(4), &face);
                path[k][f] = yaw;
                if (k && d0 < 0) d0 = d;
                if (k) changed += d != d0;
            }
            CHECK(yaw == DEG(30), "push %d: the view moved to %f", k, yaw / 0.0174532925f);
            if (k) CHECK(d0 == 1 && !changed, "push %d: walked north-east throughout (%d, %d changes)", k, d0, changed);
        }
        int same = 1;
        for (int f = 0; f < 90; f++) same &= path[0][f] == path[1][f] && path[0][f] == path[2][f];
        CHECK(same, "the camera moved differently with the left stick");
    }

    /* a long run of anything on the left stick, the right stick left alone:
     * the camera never moves */
    {
        eb_walk3d_reset(&s);
        float yaw = DEG(270);
        for (int f = 0; f < 20000; f++) {
            seed = seed * 1103515245u + 12345u;
            float r = (seed >> 16) % 5 == 0 ? -1.0f : (float)((seed >> 8) % 6283) / 1000.0f;
            eb_walk3d(&s, &yaw, 0, r, &face);
        }
        CHECK(yaw == DEG(270), "camera moved to %f", yaw / 0.0174532925f);
    }

    /* left alone: the view stays where the right stick left it */
    {
        eb_walk3d_reset(&s);
        float yaw = DEG(20);
        for (int f = 0; f < 120; f++) eb_walk3d(&s, &yaw, 0, -1.0f, &face);
        CHECK(yaw == DEG(20), "the view moved to %f", yaw / 0.0174532925f);
    }

    /* the view on the line between two headings: it stays, and walking
     * ahead with a wobbling thumb doesn't flip between the two ways */
    {
        eb_walk3d_reset(&s);
        float yaw = DEG(22.5f);
        int flips = 0, last = -1;
        for (int f = 0; f < 60; f++) {
            int d = eb_walk3d(&s, &yaw, 0, wobble(0, 8), &face);
            if (last >= 0 && d != last) flips++;
            last = d;
        }
        CHECK(yaw == DEG(22.5f) && flips <= 1, "between headings: at %f, %d flips", yaw / 0.0174532925f, flips);
    }

    /* turning with the right stick while walking: the camera is the
     * player's, the way follows it; let go and it stays turned */
    {
        eb_walk3d_reset(&s);
        float yaw = 0;
        int d = 0;
        for (int f = 0; f < 20; f++) { yaw += 0.055f; d = eb_walk3d(&s, &yaw, 1, rel_of(0), &face); }
        float turned = yaw;
        CHECK(turned > DEG(60) && turned < DEG(65), "turned to %f", turned / 0.0174532925f);
        CHECK(d == 1, "walking north-east while the view faces %f: %d", turned / 0.0174532925f, d);
        for (int f = 0; f < 60; f++) d = eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        CHECK(yaw == turned && d == 1, "stayed at %f, way %d", yaw / 0.0174532925f, d);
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

    /* a door: walking north with "up" held, the view is turned to face east
     * on the other side (a few frames with no walking in between, the door
     * itself): Ness keeps going north while "up" stays held, and shows the
     * new view his left side. Let go and push "up" again: east */
    {
        eb_walk3d_reset(&s);
        float yaw = 0;
        int d = -1;
        for (int f = 0; f < 30; f++) d = eb_walk3d(&s, &yaw, 0, wobble(0, 5), &face);
        CHECK(d == 0, "walking north: %d", d);
        for (int f = 0; f < 12; f++) eb_walk3d(&s, &yaw, 0, -1, NULL);       /* the door: no walking */
        yaw = DEG(90);
        eb_walk3d_new_heading(&s);
        int changed = 0;
        for (int f = 0; f < 120; f++) { d = eb_walk3d(&s, &yaw, 0, wobble(0, 5), &face); changed += d != 0; }
        CHECK(!changed && d == 0, "kept north through the door: %d (%d changes)", d, changed);
        CHECK(face == 6, "shows the new view his left side: %d", face);
        CHECK(yaw == DEG(90), "view stays east: %f", yaw / 0.0174532925f);
        d = eb_walk3d(&s, &yaw, 0, -1, &face);
        CHECK(d == -1, "let go: %d", d);
        d = eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        CHECK(d == 2 && face == 0, "\"up\" again is east now: %d face %d", d, face);
    }

    /* pushing another way, or turning the view, ends it at once */
    {
        eb_walk3d_reset(&s);
        float yaw = 0;
        for (int f = 0; f < 10; f++) eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        yaw = DEG(180);
        eb_walk3d_new_heading(&s);
        int d = eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        CHECK(d == 0, "kept north: %d", d);
        d = eb_walk3d(&s, &yaw, 0, rel_of(90), &face);
        CHECK(d == 6, "pushed right with the view facing south: west, %d", d);
        d = eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        CHECK(d == 4, "and \"up\" is south now: %d", d);

        eb_walk3d_reset(&s);
        yaw = 0;
        for (int f = 0; f < 10; f++) eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        yaw = DEG(270);
        eb_walk3d_new_heading(&s);
        d = eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        CHECK(d == 0, "kept north: %d", d);
        yaw += 0.055f;
        d = eb_walk3d(&s, &yaw, 1, rel_of(0), &face);
        CHECK(d == 6, "turning the view: the push follows it (west), %d", d);
    }

    /* a new heading with nothing held: nothing kept */
    {
        eb_walk3d_reset(&s);
        float yaw = 0;
        eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        eb_walk3d(&s, &yaw, 0, -1, &face);
        yaw = DEG(90);
        eb_walk3d_new_heading(&s);
        int d = eb_walk3d(&s, &yaw, 0, rel_of(0), &face);
        CHECK(d == 2, "not held through: \"up\" is east, %d", d);
    }

    if (fails) { printf("walk3d: %d failed\n", fails); return 1; }
    printf("walk3d: all passed\n");
    return 0;
}
