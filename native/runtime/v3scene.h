/* 3D view on a graphics chip (milestone M5, docs/HARDWARE.md).
 *
 * view3d.c builds the frame as a scene: textured triangles in world
 * coordinates (x east, y south, z up, in map pixels), a camera matrix and
 * fog. A backend draws it: the Wii U's GPU (frontend/gpu_wiiu.c), or a small
 * software rasteriser in the tests (native/test). The backend is set by the
 * frontend; without one the 3D view is drawn on the CPU as before. */
#ifndef EB_V3SCENE_H
#define EB_V3SCENE_H

#include <stddef.h>
#include <stdint.h>

typedef struct { float x, y, z, u, v; uint8_t r, g, b, a; } v3vert;   /* 24 bytes, the world shader's layout */

enum { V3T_WORLD, V3T_SPRITES, V3T_BLOB, V3T_COUNT };
/* the world texture: the map around the camera, one texel per map pixel,
 * wrapping (texel = world position mod V3_WORLD), RGBA8 (0xRRGGBBAA), mip levels */
#define V3_WORLD       1024
#define V3_WORLD_MIPS  4
#define V3_ATLAS       512                  /* sprite atlas, RGBA8, filled every frame */
#define V3_BLOB        32                   /* shadow: a soft round blob, RGBA8, made once */

enum { V3D_NONE, V3D_TEST_WRITE, V3D_TEST };   /* depth buffer use */
typedef struct {
    const v3vert *v;                        /* vertices (GPU-visible memory) */
    int count;                              /* vertices, 3 per triangle */
    uint8_t tex;                            /* V3T_* */
    uint8_t alpha_test;                     /* drop texels with alpha < 0.5 */
    uint8_t blend;                          /* blend by alpha (shadows) */
    uint8_t depth;                          /* V3D_* */
    uint8_t screen;                         /* positions already in clip space (sky), no fog */
    uint8_t keep_near;                      /* never cut by the near plane (people, the ground) */
} v3draw;

#define V3_MAX_DRAWS 512
typedef struct {
    int ready;                              /* this frame has a scene */
    float matrix[16];                       /* world to clip, column by column (x, y, z, 1 terms) */
    float fog_start, fog_scale;             /* fog = clamp((distance - start) * scale) */
    float fog_rgb[3];
    int brightness;                         /* the screen's brightness, 0..15 (fades) */
    int width, height;                      /* the picture it replaces, in game pixels */
    int ndraw;
    v3draw draw[V3_MAX_DRAWS];
} v3scene;

/* What the frontend gives view3d. Memory from alloc is visible to the GPU;
 * what the CPU writes there must be flushed before it is drawn. */
typedef struct {
    void *(*alloc)(size_t size, size_t align);
    void (*free_later)(void *p);            /* freed once the GPU is surely done with it */
    void (*flush)(const void *p, size_t size);
    uint32_t *world[V3_WORLD_MIPS];         /* the world texture's levels (level l: V3_WORLD >> l square) */
    int world_pitch[V3_WORLD_MIPS];         /* in texels */
    uint32_t *(*atlas)(int *pitch);         /* this frame's sprite atlas (RGBA8, V3_ATLAS square) */
    v3vert *(*verts)(int *capacity);        /* this frame's buffer for vertices made every frame */
} v3backend;

extern const v3backend *g_v3_backend;       /* set by the frontend; NULL: the CPU draws the 3D view */
extern int g_v3_hw;                         /* use the backend (the player's choice) */
extern v3scene g_v3_scene;                  /* the last frame's scene */

/* g_v3_frame then holds only what stays on top (text, windows, other
 * sprites); this colour marks "the 3D picture shows through here" */
#define V3_SEE_THROUGH 0x0001
/* ...and this one "the 3D picture shows through, half covered by glass"
 * (the online chat window) */
#define V3_GLASS       0x0002

#endif
