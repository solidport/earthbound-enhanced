#include <stdio.h>
#include <stdlib.h>
/* Tests: a software stand-in for the Wii U's GPU, drawing view3d's scene
 * (v3scene.h) the way the world shader does (perspective-correct texture,
 * depth, alpha test, fog, blending), so the hardware path can be checked
 * on a PC. Point sampling only. */
#include "v3scene.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static uint32_t *lvl[V3_WORLD_MIPS];
static uint32_t *atl[3], blob[V3_BLOB * V3_BLOB];
static v3vert *vb[3];
static int cur;
#define VCAP 65536
static void *pend[3][4096];
static int npend[3];

static void *s_alloc(size_t size, size_t align) { (void)align; return calloc(1, size); }
static void s_free_later(void *p) { if (npend[cur] < 4096) pend[cur][npend[cur]++] = p; else free(p); }
static void s_flush(const void *p, size_t n) { (void)p; (void)n; }
static uint32_t *s_atlas(int *pitch) { *pitch = V3_ATLAS; return atl[cur]; }
static v3vert *s_verts(int *cap) { *cap = VCAP; return vb[cur]; }

static v3backend be;

const v3backend *v3soft_init(void)
{
    for (int l = 0; l < V3_WORLD_MIPS; l++) {
        lvl[l] = calloc((size_t)(V3_WORLD >> l) * (V3_WORLD >> l), 4);
        be.world[l] = lvl[l]; be.world_pitch[l] = V3_WORLD >> l;
    }
    for (int i = 0; i < 3; i++) { atl[i] = calloc(V3_ATLAS * V3_ATLAS, 4); vb[i] = calloc(VCAP, sizeof(v3vert)); }
    for (int y = 0; y < V3_BLOB; y++)
        for (int x = 0; x < V3_BLOB; x++) {
            float dx = (x + 0.5f) / V3_BLOB * 2 - 1, dy = (y + 0.5f) / V3_BLOB * 2 - 1, d = dx * dx + dy * dy;
            int a = d >= 1 ? 0 : (int)(255 * (1 - d));
            blob[y * V3_BLOB + x] = 0xFFFFFF00u | (uint32_t)a;
        }
    be.alloc = s_alloc; be.free_later = s_free_later; be.flush = s_flush;
    be.atlas = s_atlas; be.verts = s_verts;
    return &be;
}

/* the next frame's buffers (the GPU would still be reading the last ones) */
void v3soft_next(void)
{
    cur = (cur + 1) % 3;
    for (int i = 0; i < npend[cur]; i++) free(pend[cur][i]);
    npend[cur] = 0;
}

typedef struct { float x, y, z, w, u, v, r, g, b, a; } cv;

static void sample(int tex, float u, float v, float *o)
{
    if (tex == V3T_WORLD) {
        int x = (int)floorf(u * V3_WORLD) & (V3_WORLD - 1), y = (int)floorf(v * V3_WORLD) & (V3_WORLD - 1);
        uint32_t c = lvl[0][y * V3_WORLD + x];
        o[0] = (c >> 24) / 255.0f; o[1] = ((c >> 16) & 255) / 255.0f; o[2] = ((c >> 8) & 255) / 255.0f; o[3] = (c & 255) / 255.0f;
        return;
    }
    const uint32_t *t = tex == V3T_SPRITES ? atl[cur] : blob;   /* this frame's */
    int n = tex == V3T_SPRITES ? V3_ATLAS : V3_BLOB;
    int x = (int)floorf(u * n), y = (int)floorf(v * n);
    if (x < 0) x = 0; if (y < 0) y = 0; if (x >= n) x = n - 1; if (y >= n) y = n - 1;
    uint32_t c = t[y * n + x];
    o[0] = (c >> 24) / 255.0f; o[1] = ((c >> 16) & 255) / 255.0f; o[2] = ((c >> 8) & 255) / 255.0f; o[3] = (c & 255) / 255.0f;
}

static void tri(const v3scene *s, const v3draw *d, cv a, cv b, cv c, float *rgb, float *depth, int W, int H)
{
    cv p[3] = { a, b, c };
    float sx[3], sy[3], iw[3];
    for (int i = 0; i < 3; i++) {
        iw[i] = 1.0f / p[i].w;
        sx[i] = (p[i].x * iw[i] * 0.5f + 0.5f) * W;
        sy[i] = (0.5f - p[i].y * iw[i] * 0.5f) * H;
    }
    float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (fabsf(area) < 1e-6f) return;
    int x0 = (int)floorf(fminf(sx[0], fminf(sx[1], sx[2]))), x1 = (int)ceilf(fmaxf(sx[0], fmaxf(sx[1], sx[2])));
    int y0 = (int)floorf(fminf(sy[0], fminf(sy[1], sy[2]))), y1 = (int)ceilf(fmaxf(sy[0], fmaxf(sy[1], sy[2])));
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) / area;
            float w1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) / area;
            float w2 = 1 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float z = (w0 * p[0].z * iw[0] + w1 * p[1].z * iw[1] + w2 * p[2].z * iw[2]);
            float q = w0 * iw[0] + w1 * iw[1] + w2 * iw[2];
#define I(f) ((w0 * p[0].f * iw[0] + w1 * p[1].f * iw[1] + w2 * p[2].f * iw[2]) / q)
            float dist = 1.0f / q;
            float *dp = &depth[y * W + x];
            if (d->depth && z >= *dp) continue;
            float t[4];
            sample(d->tex, I(u), I(v), t);
            float col[4] = { I(r), I(g), I(b), I(a) };
            float alpha = t[3] * col[3];
            if (d->alpha_test && alpha < 0.5f) continue;
            float f = d->screen ? 0 : (dist - s->fog_start) * s->fog_scale;
            if (f < 0) f = 0; if (f > 1) f = 1;
            float out[3];
            for (int k = 0; k < 3; k++) out[k] = t[k] * col[k] * (1 - f) + s->fog_rgb[k] * f;
            float *o = &rgb[(y * W + x) * 3];
            if (d->blend) for (int k = 0; k < 3; k++) o[k] = out[k] * alpha + o[k] * (1 - alpha);
            else for (int k = 0; k < 3; k++) o[k] = out[k];
            if (d->depth == V3D_TEST_WRITE) *dp = z;
#undef I
        }
}

/* clip against a plane: keep where k(v) >= 0 */
static int clip(cv *in, int n, cv *out, int which)   /* which: 0 in front of the camera, 1 near plane, 2 far plane */
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        cv a = in[i], b = in[(i + 1) % n];
        float ka = which == 1 ? a.z : which == 2 ? a.w - a.z : a.w - 0.01f, kb = which == 1 ? b.z : which == 2 ? b.w - b.z : b.w - 0.01f;
        if (ka >= 0) out[m++] = a;
        if ((ka >= 0) != (kb >= 0)) {
            float t = ka / (ka - kb);
            cv c;
            float *pa = &a.x, *pb = &b.x, *pc = &c.x;
            for (int k = 0; k < 10; k++) pc[k] = pa[k] + (pb[k] - pa[k]) * t;
            out[m++] = c;
        }
    }
    return m;
}

/* draws the scene into rgb (W x H, floats 0..1) */
void v3soft_draw(const v3scene *s, float *rgb, int W, int H)
{
    float *depth = malloc(sizeof(float) * W * H);
    for (int i = 0; i < W * H; i++) depth[i] = 1.0f;
    static int dbg = -1;
    if (dbg < 0) dbg = getenv("EB_V3DBG") != NULL;
    for (int i = 0; i < s->ndraw; i++) {
        const v3draw *d = &s->draw[i];
        if (dbg) {
            fprintf(stderr, "draw %d: %d verts tex %d alpha %d depth %d screen %d near %d", i, d->count, d->tex, d->alpha_test, d->depth, d->screen, d->keep_near);
            if (d->count && !d->screen) {
                const float *m = s->matrix; const v3vert *v = &d->v[0];
                fprintf(stderr, " v0 (%.0f %.0f %.0f) w %.1f z %.1f", v->x, v->y, v->z, v->x * m[3] + v->y * m[7] + v->z * m[11] + m[15], v->x * m[2] + v->y * m[6] + v->z * m[10] + m[14]);
            }
            fprintf(stderr, "\n");
        }
        for (int t = 0; t + 2 < d->count; t += 3) {
            cv c[3];
            for (int k = 0; k < 3; k++) {
                const v3vert *v = &d->v[t + k];
                if (d->screen) { c[k].x = v->x; c[k].y = v->y; c[k].z = v->z * 0.999f; c[k].w = 1; }
                else {
                    const float *m = s->matrix;
                    c[k].x = v->x * m[0] + v->y * m[4] + v->z * m[8] + m[12];
                    c[k].y = v->x * m[1] + v->y * m[5] + v->z * m[9] + m[13];
                    c[k].z = v->x * m[2] + v->y * m[6] + v->z * m[10] + m[14];
                    c[k].w = v->x * m[3] + v->y * m[7] + v->z * m[11] + m[15];
                    if (d->keep_near && c[k].z < 0) c[k].z = 0;
                }
                c[k].u = v->u; c[k].v = v->v;
                c[k].r = v->r / 255.0f; c[k].g = v->g / 255.0f; c[k].b = v->b / 255.0f; c[k].a = v->a / 255.0f;
            }
            cv p1[8], p2[12], p3[16];
            int n = clip(c, 3, p1, 0);
            n = clip(p1, n, p2, 1);
            n = clip(p2, n, p3, 2);                 /* the far plane, as the GPU does */
            memcpy(p2, p3, sizeof(cv) * (size_t)n);
            for (int k = 1; k + 1 < n; k++) tri(s, d, p2[0], p2[k], p2[k + 1], rgb, depth, W, H);
        }
    }
    free(depth);
}
