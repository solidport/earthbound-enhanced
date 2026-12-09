/* Wii U hardware engine: the Latte GPU through GX2 (docs/HARDWARE.md).
 *
 * The engine may only import what launcher 3 provides, so every GX2 call
 * goes through a pointer found at run time in gx2.rpl (the wut headers are
 * used for the types only). The engine keeps its own GX2ContextState: SDL's
 * renderer restores its own each time it runs, so neither disturbs the
 * other. The GPU draws into the memory of an SDL streaming texture (SDL
 * makes those linear-aligned, which GX2 can render to), and the frontend
 * shows that texture as it shows any other. */
#include "gpu.h"
#include "platform.h"
#include <stdio.h>
#include "v3scene.h"
#include <SDL.h>

#ifndef __WIIU__
int gpu_init(void *sdl_renderer) { (void)sdl_renderer; return 0; }
const char *gpu_status(void) { return "Wii U only"; }
int gpu_self_test(char *out, size_t cap) { if (cap) snprintf(out, cap, "Graphics chip test: Wii U only"); return 0; }
const v3backend *gpu_v3_backend(void *sdl_renderer) { (void)sdl_renderer; return NULL; }
SDL_Texture *gpu_v3_draw(const v3scene *s, int scale, int smooth) { (void)s; (void)scale; (void)smooth; return NULL; }
#else

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gx2/clear.h>
#include <gx2/context.h>
#include <gx2/draw.h>
#include <gx2/enum.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/state.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <gx2/utils.h>

#include "v3scene.h"
#include "shaders/world_gsh.inc"         /* wiiu/shaders: world.vsh + world.psh (build.sh) */

extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));

/* ---------------------------------------------------- GX2, found at run time */
#define GX2_FUNCS(X) \
    X(GX2SetupContextStateEx) X(GX2SetContextState) X(GX2CalcSurfaceSizeAndAlignment) \
    X(GX2InitColorBufferRegs) X(GX2InitDepthBufferRegs) X(GX2SetColorBuffer) X(GX2SetDepthBuffer) \
    X(GX2ClearColor) X(GX2ClearDepthStencilEx) X(GX2SetViewport) X(GX2SetScissor) \
    X(GX2CalcFetchShaderSizeEx) X(GX2InitFetchShaderEx) X(GX2SetFetchShader) X(GX2SetVertexShader) \
    X(GX2SetPixelShader) X(GX2SetShaderModeEx) X(GX2SetVertexUniformReg) X(GX2SetPixelUniformReg) \
    X(GX2SetAttribBuffer) X(GX2InitTextureRegs) X(GX2SetPixelTexture) X(GX2InitSampler) \
    X(GX2InitSamplerLOD) X(GX2SetPixelSampler) X(GX2DrawEx) X(GX2SetDepthOnlyControl) \
    X(GX2SetColorControl) X(GX2SetBlendControl) X(GX2SetAlphaTest) X(GX2SetCullOnlyControl) \
    X(GX2SetTargetChannelMasks) X(GX2Invalidate) X(GX2Flush) X(GX2DrawDone) \
    X(GX2InitSamplerXYFilter) X(GX2InitSamplerZMFilter)
#define GX2_PTR(name) static __typeof__(name) *p_##name;
GX2_FUNCS(GX2_PTR)
static void (*p_DCInvalidateRange)(void *addr, uint32_t size);
static __typeof__(GX2CopySurface) *p_GX2CopySurface;     /* optional: the tiled colour buffer's copy out */
static void (*p_DCFlushRange)(const void *addr, uint32_t size);

static int ready = -1;                      /* -1 not tried, 0 unavailable, 1 ready */
static char status[96] = "Not started";
static GX2ContextState *ctx;
static GX2VertexShader *vsh;
static GX2PixelShader *psh;
static GX2FetchShader fsh;
static SDL_Renderer *ren;

/* GPU memory: the default heap is visible to the GPU; GX2 wants alignment */
static void *gmem_alloc(size_t size, size_t align)
{
    uint8_t *raw = malloc(size + align + sizeof(void *));
    if (!raw) return NULL;
    uintptr_t p = ((uintptr_t)raw + sizeof(void *) + align - 1) & ~(uintptr_t)(align - 1);
    ((void **)p)[-1] = raw;
    return (void *)p;
}
static void gmem_free(void *p) { if (p) free(((void **)p)[-1]); }

/* ------------------------------------------------------------ GFD shaders
 * A GFD file (what latte-assembler writes) is a list of blocks; a shader's
 * header block is the GX2VertexShader / GX2PixelShader struct followed by
 * its tables, with pointers stored as tagged offsets and a relocation table
 * at the end (after wut's libgfd, zlib licence). */
#define GFD_BLOCK_MAGIC 0x424C4B7Bu
#define GFD_RELOC_MAGIC 0x7D424C4Bu
#define GFD_PATCH_MASK  0xFFF00000u
#define GFD_PATCH_DATA  0xD0600000u
#define GFD_PATCH_TEXT  0xCA700000u

static const uint8_t *gfd_block(const uint8_t *file, size_t size, uint32_t type, uint32_t *len)
{
    if (size < 32 || memcmp(file, "Gfx2", 4) != 0) return NULL;
    size_t p = ((const uint32_t *)file)[1];
    while (p + 32 <= size) {
        const uint32_t *h = (const uint32_t *)(file + p);
        if (h[0] != GFD_BLOCK_MAGIC) return NULL;
        uint32_t hs = h[1], t = h[4], ds = h[5];
        if (p + hs + ds > size) return NULL;
        if (t == type) { *len = ds; return file + p + hs; }
        if (t == 1) return NULL;                 /* end of file */
        p += hs + ds;
    }
    return NULL;
}

/* a copy of a shader header block with its pointers made real */
static void *gfd_header(const uint8_t *file, size_t size, uint32_t type)
{
    uint32_t len;
    const uint8_t *data = gfd_block(file, size, type, &len);
    if (!data || len < 40) return NULL;
    uint8_t *copy = gmem_alloc(len, 0x40);
    if (!copy) return NULL;
    memcpy(copy, data, len);
    const uint32_t *rel = (const uint32_t *)(data + len - 40);
    if (rel[0] != GFD_RELOC_MAGIC || (rel[9] & GFD_PATCH_MASK) != GFD_PATCH_DATA) { gmem_free(copy); return NULL; }
    const uint32_t *patch = (const uint32_t *)(data + (rel[9] & ~GFD_PATCH_MASK));
    for (uint32_t i = 0; i < rel[8]; i++) {
        uint32_t off = patch[i];
        if (!off) continue;
        uint32_t tag = off & GFD_PATCH_MASK;
        if (tag != GFD_PATCH_DATA && tag != GFD_PATCH_TEXT) { gmem_free(copy); return NULL; }
        uint32_t *target = (uint32_t *)(copy + (off & ~GFD_PATCH_MASK));
        uint32_t ttag = *target & GFD_PATCH_MASK;
        if (ttag != GFD_PATCH_DATA && ttag != GFD_PATCH_TEXT) { gmem_free(copy); return NULL; }
        *target = (uint32_t)(uintptr_t)(copy + (*target & ~GFD_PATCH_MASK));
    }
    return copy;
}

static void *gfd_program(const uint8_t *file, size_t size, uint32_t type, uint32_t *len)
{
    const uint8_t *data = gfd_block(file, size, type, len);
    if (!data) return NULL;
    void *prog = gmem_alloc(*len, GX2_SHADER_PROGRAM_ALIGNMENT);
    if (!prog) return NULL;
    memcpy(prog, data, *len);
    p_GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, prog, *len);
    return prog;
}

/* the world shader's vertex: position, texture coordinate, colour */
typedef struct { float x, y, z, u, v; uint8_t r, g, b, a; } gvert_t;

static int load_shaders(void)
{
    const uint8_t *f = world_gsh;
    size_t n = sizeof world_gsh;
    vsh = gfd_header(f, n, 3);
    psh = gfd_header(f, n, 6);
    if (!vsh || !psh) return 0;
    uint32_t len;
    vsh->program = gfd_program(f, n, 5, &len);
    psh->program = gfd_program(f, n, 7, &len);
    if (!vsh->program || !psh->program) return 0;
    GX2AttribStream at[3] = {
        { 0, 0, offsetof(gvert_t, x), GX2_ATTRIB_FORMAT_FLOAT_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0,
          GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT },
        { 1, 0, offsetof(gvert_t, r), GX2_ATTRIB_FORMAT_UNORM_8_8_8_8, GX2_ATTRIB_INDEX_PER_VERTEX, 0,
          GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W), GX2_ENDIAN_SWAP_DEFAULT },
        { 2, 0, offsetof(gvert_t, u), GX2_ATTRIB_FORMAT_FLOAT_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0,
          GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT },
    };
    uint32_t fs = p_GX2CalcFetchShaderSizeEx(3, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    uint8_t *fprog = gmem_alloc(fs, GX2_SHADER_PROGRAM_ALIGNMENT);
    if (!fs || !fprog) return 0;
    p_GX2InitFetchShaderEx(&fsh, fprog, 3, at, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    p_GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, fprog, fs);
    return 1;
}

const char *gpu_status(void) { return status; }

int gpu_init(void *sdl_renderer)
{
    if (sdl_renderer) ren = sdl_renderer;
    if (ready >= 0) return ready;
    ready = 0;
    void *gx2 = NULL, *ci = NULL;
    if (!OSDynLoad_Acquire || !OSDynLoad_FindExport || OSDynLoad_Acquire("gx2.rpl", &gx2) != 0 || !gx2) {
        snprintf(status, sizeof status, "gx2.rpl not reachable");
        eb_log("gpu: %s", status);
        return 0;
    }
    int missing = 0;
#define GX2_FIND(name) \
    if (OSDynLoad_FindExport(gx2, 0, #name, (void **)&p_##name) != 0 || !p_##name) { eb_log("gpu: %s missing", #name); missing++; }
    GX2_FUNCS(GX2_FIND)
    if (OSDynLoad_FindExport(gx2, 0, "GX2CopySurface", (void **)&p_GX2CopySurface) != 0) p_GX2CopySurface = NULL;
    if (OSDynLoad_Acquire("coreinit.rpl", &ci) == 0 && ci)
        OSDynLoad_FindExport(ci, 0, "DCInvalidateRange", (void **)&p_DCInvalidateRange);
    if (ci) OSDynLoad_FindExport(ci, 0, "DCFlushRange", (void **)&p_DCFlushRange);
    if (missing || !p_DCInvalidateRange || !p_DCFlushRange) {
        snprintf(status, sizeof status, "%d GX2 functions missing", missing + !p_DCInvalidateRange);
        eb_log("gpu: %s", status);
        return 0;
    }
    ctx = gmem_alloc(sizeof(GX2ContextState), GX2_CONTEXT_STATE_ALIGNMENT);
    if (!ctx) { snprintf(status, sizeof status, "no memory"); return 0; }
    memset(ctx, 0, sizeof *ctx);
    p_GX2SetupContextStateEx(ctx, TRUE);
    if (!load_shaders()) {
        snprintf(status, sizeof status, "shaders did not load");
        eb_log("gpu: %s", status);
        return 0;
    }
    ready = 1;
    snprintf(status, sizeof status, "ready");
    eb_log("gpu: ready (GX2 found, own context state, world shader %u+%u bytes)",
           (unsigned)vsh->size, (unsigned)psh->size);
    return 1;
}

/* ---------------------------------------------------------------- test */
/* A 64x64 picture with known content:
 *   cleared blue; a green quad on the left three quarters (depth 0.2) and a
 *   red one on the right three quarters behind it (0.6): where they
 *   overlap the depth test keeps green; a strip along one edge with a
 *   black and white texture (point sampled); a strip along the other edge
 *   fully in fog (magenta); a see-through quad in front of the middle that
 *   the alpha test must drop. */
#define TW 64
static void quad(gvert_t *v, float x0, float y0, float x1, float y1, float z,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a, float u0, float u1)
{
    gvert_t c[4] = { { x0, y0, z, u0, 0, r, g, b, a }, { x1, y0, z, u1, 0, r, g, b, a },
                     { x1, y1, z, u1, 1, r, g, b, a }, { x0, y1, z, u0, 1, r, g, b, a } };
    v[0] = c[0]; v[1] = c[1]; v[2] = c[2];
    v[3] = c[0]; v[4] = c[2]; v[5] = c[3];
}

static void make_texture(GX2Texture *t, int w, int h, const uint32_t *rgba)
{
    memset(t, 0, sizeof *t);
    t->surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    t->surface.width = (uint32_t)w; t->surface.height = (uint32_t)h; t->surface.depth = 1;
    t->surface.mipLevels = 1;
    t->surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    t->surface.use = GX2_SURFACE_USE_TEXTURE;
    t->surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    t->viewNumMips = 1; t->viewNumSlices = 1;
    t->compMap = GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_G, GX2_SQ_SEL_B, GX2_SQ_SEL_A);
    p_GX2CalcSurfaceSizeAndAlignment(&t->surface);
    p_GX2InitTextureRegs(t);
    t->surface.image = gmem_alloc(t->surface.imageSize, t->surface.alignment);
    if (!t->surface.image) return;
    uint32_t *px = t->surface.image;
    memset(px, 0, t->surface.imageSize);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) px[y * t->surface.pitch + x] = rgba[y * w + x];
    p_GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, t->surface.image, t->surface.imageSize);
}

static int same(const uint8_t *p, int r, int g, int b) { return abs(p[0] - r) < 24 && abs(p[1] - g) < 24 && abs(p[2] - b) < 24; }

int gpu_self_test(char *out, size_t cap)
{
    if (!gpu_init(ren)) { snprintf(out, cap, "Graphics chip: %s", status); return 0; }
    if (!ren) { snprintf(out, cap, "Graphics chip: no renderer"); return 0; }
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, TW, TW);
    void *pix = NULL; int pitch = 0;
    if (!tex || SDL_LockTexture(tex, NULL, &pix, &pitch) != 0 || !pix) {
        if (tex) SDL_DestroyTexture(tex);
        snprintf(out, cap, "Graphics chip: no target texture");
        return 0;
    }
    SDL_UnlockTexture(tex);                      /* the memory stays where it is */

    /* colour buffer over the texture's memory, and a depth buffer */
    GX2ColorBuffer cb; memset(&cb, 0, sizeof cb);
    cb.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    cb.surface.width = TW; cb.surface.height = TW; cb.surface.depth = 1; cb.surface.mipLevels = 1;
    cb.surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    cb.surface.aa = GX2_AA_MODE1X;
    cb.surface.use = GX2_SURFACE_USE_TEXTURE | GX2_SURFACE_USE_COLOR_BUFFER;
    cb.surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    cb.viewNumSlices = 1;
    p_GX2CalcSurfaceSizeAndAlignment(&cb.surface);
    int ok_layout = (int)cb.surface.pitch * 4 == pitch;
    cb.surface.image = pix;
    p_GX2InitColorBufferRegs(&cb);

    GX2DepthBuffer db; memset(&db, 0, sizeof db);
    db.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    db.surface.width = TW; db.surface.height = TW; db.surface.depth = 1; db.surface.mipLevels = 1;
    db.surface.format = GX2_SURFACE_FORMAT_FLOAT_D24_S8;
    db.surface.aa = GX2_AA_MODE1X;
    db.surface.use = GX2_SURFACE_USE_DEPTH_BUFFER;
    db.surface.tileMode = GX2_TILE_MODE_DEFAULT;
    db.viewNumSlices = 1;
    db.depthClear = 1.0f;
    p_GX2CalcSurfaceSizeAndAlignment(&db.surface);
    db.surface.image = gmem_alloc(db.surface.imageSize, db.surface.alignment);
    p_GX2InitDepthBufferRegs(&db);

    static const uint32_t white[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
    static const uint32_t checker[4] = { 0x000000FFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0x000000FFu };
    static const uint32_t clear_tex[4] = { 0, 0, 0, 0 };
    GX2Texture tw, tc, tz;
    make_texture(&tw, 2, 2, white);
    make_texture(&tc, 2, 2, checker);
    make_texture(&tz, 2, 2, clear_tex);
    GX2Sampler smp;
    p_GX2InitSampler(&smp, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_POINT);

    gvert_t *vb = gmem_alloc(sizeof(gvert_t) * 30, GX2_VERTEX_BUFFER_ALIGNMENT);
    if (!db.surface.image || !vb || !tw.surface.image || !tc.surface.image || !tz.surface.image) {
        snprintf(out, cap, "Graphics chip: no memory for the test");
        SDL_DestroyTexture(tex);
        return 0;
    }
    quad(vb + 0, -1.0f, -1.0f, 0.5f, 1.0f, 0.2f, 0, 255, 0, 255, 0, 1);       /* green */
    quad(vb + 6, -0.5f, -1.0f, 1.0f, 1.0f, 0.6f, 255, 0, 0, 255, 0, 1);       /* red, behind */
    quad(vb + 12, -1.0f, 0.75f, 1.0f, 1.0f, 0.1f, 255, 255, 255, 255, 0, 1);  /* checker strip */
    quad(vb + 18, -1.0f, -1.0f, 1.0f, -0.75f, 0.1f, 255, 255, 255, 255, 0, 1);/* fog strip */
    quad(vb + 24, -0.25f, -0.25f, 0.25f, 0.25f, 0.05f, 255, 255, 0, 255, 0, 1);/* see-through */
    p_GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vb, sizeof(gvert_t) * 30);

    static const float ident[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static const float nofog[12] = { 1e6f, 0, 0, 0, 1, 0, 1, 1, -1e9f, 0, 0, 0 };
    static const float allfog[12] = { -10.0f, 1.0f, 0, 0, 1, 0, 1, 1, -1e9f, 0, 0, 0 };

    p_GX2SetContextState(ctx);                    /* ours, never SDL's, from here on */
    p_GX2ClearColor(&cb, 0.0f, 0.0f, 1.0f, 1.0f);
    p_GX2ClearDepthStencilEx(&db, 1.0f, 0, GX2_CLEAR_FLAGS_BOTH);
    p_GX2SetContextState(ctx);                    /* clears change the state: ours again */
    p_GX2SetColorBuffer(&cb, GX2_RENDER_TARGET_0);
    p_GX2SetDepthBuffer(&db);
    p_GX2SetViewport(0, 0, TW, TW, 0.0f, 1.0f);
    p_GX2SetScissor(0, 0, TW, TW);
    p_GX2SetShaderModeEx(GX2_SHADER_MODE_UNIFORM_REGISTER, 0x30, 0x40, 0x0, 0x0, 0xc8, 0xc0);
    p_GX2SetFetchShader(&fsh);
    p_GX2SetVertexShader(vsh);
    p_GX2SetPixelShader(psh);
    p_GX2SetColorControl(GX2_LOGIC_OP_COPY, 0, FALSE, TRUE);
    p_GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA, 0, 0, 0, 0, 0, 0, 0);
    p_GX2SetDepthOnlyControl(TRUE, TRUE, GX2_COMPARE_FUNC_LESS);
    p_GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
    p_GX2SetAlphaTest(TRUE, GX2_COMPARE_FUNC_GREATER, 0.5f);
    p_GX2SetVertexUniformReg(0, 16, ident);
    p_GX2SetPixelSampler(&smp, 0);
    p_GX2SetAttribBuffer(0, sizeof(gvert_t) * 30, sizeof(gvert_t), vb);

    p_GX2SetVertexUniformReg(16, 12, nofog);
    p_GX2SetPixelTexture(&tw, 0);
    p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 12, 0, 1);        /* green, red */
    p_GX2SetPixelTexture(&tc, 0);
    p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 6, 12, 1);        /* checker */
    p_GX2SetVertexUniformReg(16, 12, allfog);
    p_GX2SetPixelTexture(&tw, 0);
    p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 6, 18, 1);        /* fog */
    p_GX2SetVertexUniformReg(16, 12, nofog);
    p_GX2SetPixelTexture(&tz, 0);
    p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 6, 24, 1);        /* see-through */
    p_GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER, pix, cb.surface.imageSize);
    p_GX2Flush();
    p_GX2DrawDone();                                             /* the CPU waits for the GPU */
    p_DCInvalidateRange(pix, cb.surface.imageSize);

    /* read it back */
    const uint8_t *img = pix;
    int stride = (int)cb.surface.pitch * 4;
#define PX(x, y) (img + (y) * stride + (x) * 4)
    int green = same(PX(8, 32), 0, 255, 0) && same(PX(36, 32), 0, 255, 0);
    int red = same(PX(60, 32), 255, 0, 0);
    int depth = same(PX(36, 20), 0, 255, 0);                     /* overlap: green in front */
    int alpha = same(PX(32, 32), 0, 255, 0);                     /* the see-through quad dropped */
    /* which edge is the first row: the checker strip is at clip y +1 */
    int top_is_up = same(PX(16, 2), 0, 0, 0) || same(PX(16, 2), 255, 255, 255);
    const uint8_t *s0 = top_is_up ? PX(8, 2) : PX(8, 61), *s1 = top_is_up ? PX(56, 2) : PX(56, 61);
    const uint8_t *f0 = top_is_up ? PX(32, 61) : PX(32, 2);
    int texture = (same(s0, 0, 0, 0) && same(s1, 255, 255, 255)) || (same(s0, 255, 255, 255) && same(s1, 0, 0, 0));
    int fog = same(f0, 255, 0, 255);
    int passed = green && red && depth && alpha && texture && fog && ok_layout;
    eb_log("gpu: test %s: drawing %s, depth %s, texture %s, alpha test %s, fog %s, layout %s, rows %s"
           " (middle %02X%02X%02X, right %02X%02X%02X, strips %02X%02X%02X %02X%02X%02X fog %02X%02X%02X)",
           passed ? "passed" : "FAILED", green && red ? "ok" : "wrong", depth ? "ok" : "wrong",
           texture ? "ok" : "wrong", alpha ? "ok" : "wrong", fog ? "ok" : "wrong", ok_layout ? "ok" : "wrong",
           top_is_up ? "top first" : "bottom first",
           PX(32, 32)[0], PX(32, 32)[1], PX(32, 32)[2], PX(60, 32)[0], PX(60, 32)[1], PX(60, 32)[2],
           s0[0], s0[1], s0[2], s1[0], s1[1], s1[2], f0[0], f0[1], f0[2]);
    if (passed) snprintf(out, cap, "Graphics chip test passed: 3D drawing, depth, textures, fog.");
    else snprintf(out, cap, "Graphics chip test: some checks failed (details in the log).");

    gmem_free(vb); gmem_free(db.surface.image);
    gmem_free(tw.surface.image); gmem_free(tc.surface.image); gmem_free(tz.surface.image);
    SDL_DestroyTexture(tex);
    return passed;
}

/* ===================================================== the 3D view's backend
 * view3d.c builds each frame as a scene (v3scene.h); this draws it with the
 * world shader into the memory of an SDL texture, which the frontend shows
 * like the game's own picture. */
#define FRAMES 3                                    /* buffers in flight: the GPU runs up to a frame or two behind */
#define VCAP   49152
static int hw3d = -1;                               /* -1 not set up, 0 failed, 1 ready */
static GX2Texture t_world, t_atlas[FRAMES], t_blob;
static GX2Sampler s_world, s_point;
static v3vert *vbuf[FRAMES];
static int fidx;
static void *pending[FRAMES][2048];
static int npending[FRAMES];
static v3backend be;
static SDL_Texture *target;
static GX2ColorBuffer t_cb;                         /* over the SDL texture's memory (linear) */
static GX2ColorBuffer t_cbt;                        /* tiled, the GPU's own layout: drawn into, then copied to t_cb */
static GX2ColorBuffer t_cbs;                        /* linear scratch: the one-off check of the tiled path */
static int tiled = -1;                              /* -1 not checked, 0 draw straight into t_cb, 1 tiled + copy */
static GX2DepthBuffer t_db;
static int tw_, th_;

static void *be_alloc(size_t size, size_t align) { return gmem_alloc(size, align < 0x40 ? 0x40 : align); }
static void be_free_later(void *p)
{
    if (!p) return;
    if (npending[fidx] < 2048) pending[fidx][npending[fidx]++] = p;
}
/* the CPU's writes out of its cache; the GPU's caches are emptied once a
 * frame when drawing */
static void be_flush(const void *p, size_t n) { p_DCFlushRange(p, (uint32_t)n); }
static uint32_t *be_atlas(int *pitch) { *pitch = (int)t_atlas[fidx].surface.pitch; return t_atlas[fidx].surface.image; }
static v3vert *be_verts(int *cap) { *cap = VCAP; return vbuf[fidx]; }

static int make_tex(GX2Texture *t, int w, int h, int fmt, int mips)
{
    memset(t, 0, sizeof *t);
    t->surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    t->surface.width = (uint32_t)w; t->surface.height = (uint32_t)h; t->surface.depth = 1;
    t->surface.mipLevels = (uint32_t)mips;
    t->surface.format = (GX2SurfaceFormat)fmt;
    t->surface.use = GX2_SURFACE_USE_TEXTURE;
    t->surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    t->viewNumMips = (uint32_t)mips; t->viewNumSlices = 1;
    t->compMap = GX2_COMP_MAP(GX2_SQ_SEL_R, GX2_SQ_SEL_G, GX2_SQ_SEL_B, GX2_SQ_SEL_A);
    p_GX2CalcSurfaceSizeAndAlignment(&t->surface);
    p_GX2InitTextureRegs(t);
    t->surface.image = gmem_alloc(t->surface.imageSize, t->surface.alignment);
    if (!t->surface.image) return 0;
    memset(t->surface.image, 0, t->surface.imageSize);
    if (mips > 1) {
        t->surface.mipmaps = gmem_alloc(t->surface.mipmapSize, t->surface.alignment);
        if (!t->surface.mipmaps) return 0;
        memset(t->surface.mipmaps, 0, t->surface.mipmapSize);
        p_GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, t->surface.mipmaps, t->surface.mipmapSize);
    }
    p_GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, t->surface.image, t->surface.imageSize);
    return 1;
}

/* the 3D view's backend, or NULL (the CPU draws it) */
const v3backend *gpu_v3_backend(void *sdl_renderer)
{
    if (sdl_renderer) ren = sdl_renderer;          /* (the chip test may have run first, without it) */
    if (hw3d >= 0) return hw3d ? &be : NULL;
    hw3d = 0;
    if (!gpu_init(ren)) return NULL;
    if (!make_tex(&t_world, V3_WORLD, V3_WORLD, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, V3_WORLD_MIPS)) { eb_log("gpu: no memory for the world texture"); return NULL; }
    for (int l = 0; l < V3_WORLD_MIPS; l++) {
        uint8_t *base = l == 0 ? t_world.surface.image : l == 1 ? t_world.surface.mipmaps
                      : (uint8_t *)t_world.surface.mipmaps + t_world.surface.mipLevelOffset[l - 1];
        be.world[l] = (uint32_t *)base;
        be.world_pitch[l] = l == 0 ? (int)t_world.surface.pitch : ((V3_WORLD >> l) + 63) & ~63;
    }
    eb_log("gpu: world texture %ux%u, pitch %u, levels at +0, mipmaps %u bytes, offsets %u %u %u",
           (unsigned)t_world.surface.width, (unsigned)t_world.surface.height, (unsigned)t_world.surface.pitch,
           (unsigned)t_world.surface.mipmapSize, (unsigned)t_world.surface.mipLevelOffset[0],
           (unsigned)t_world.surface.mipLevelOffset[1], (unsigned)t_world.surface.mipLevelOffset[2]);
    for (int i = 0; i < FRAMES; i++) {
        if (!make_tex(&t_atlas[i], V3_ATLAS, V3_ATLAS, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, 1)) return NULL;
        vbuf[i] = gmem_alloc(sizeof(v3vert) * VCAP, GX2_VERTEX_BUFFER_ALIGNMENT);
        if (!vbuf[i]) return NULL;
    }
    if (!make_tex(&t_blob, V3_BLOB, V3_BLOB, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, 1)) return NULL;
    {   /* the shadow blob: white, see-through towards its edge */
        uint32_t *px = t_blob.surface.image;
        for (int y = 0; y < V3_BLOB; y++)
            for (int x = 0; x < V3_BLOB; x++) {
                int dx = x * 2 + 1 - V3_BLOB, dy = y * 2 + 1 - V3_BLOB, d = dx * dx + dy * dy, r = V3_BLOB * V3_BLOB;
                int a = d >= r ? 0 : 255 - 255 * d / r;
                px[y * t_blob.surface.pitch + x] = 0xFFFFFF00u | (uint32_t)a;
            }
        p_GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, t_blob.surface.image, t_blob.surface.imageSize);
    }
    p_GX2InitSampler(&s_point, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_POINT);
    p_GX2InitSampler(&s_world, GX2_TEX_CLAMP_MODE_WRAP, GX2_TEX_XY_FILTER_MODE_POINT);
    p_GX2InitSamplerXYFilter(&s_world, GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_XY_FILTER_MODE_LINEAR, GX2_TEX_ANISO_RATIO_NONE);
    p_GX2InitSamplerZMFilter(&s_world, GX2_TEX_Z_FILTER_MODE_POINT, GX2_TEX_MIP_FILTER_MODE_LINEAR);
    p_GX2InitSamplerLOD(&s_world, 0.0f, (float)(V3_WORLD_MIPS - 1), 0.0f);
    be.alloc = be_alloc; be.free_later = be_free_later; be.flush = be_flush;
    be.atlas = be_atlas; be.verts = be_verts;
    hw3d = 1;
    eb_log("gpu: the 3D view is drawn by the graphics chip");
    return &be;
}

static int target_for(int w, int h)
{
    if (target && tw_ == w && th_ == h) return 1;
    if (target) {
        SDL_DestroyTexture(target); target = NULL; gmem_free(t_db.surface.image);
        if (t_cbt.surface.image) gmem_free(t_cbt.surface.image);
        if (t_cbs.surface.image) gmem_free(t_cbs.surface.image);
        t_cbt.surface.image = t_cbs.surface.image = NULL;
    }
    target = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    void *pix = NULL; int pitch = 0;
    if (!target) { eb_log("gpu: no %dx%d picture texture (%s)", w, h, SDL_GetError()); return 0; }
    if (SDL_LockTexture(target, NULL, &pix, &pitch) != 0 || !pix) {
        eb_log("gpu: the picture texture cannot be locked (%s)", SDL_GetError());
        SDL_DestroyTexture(target); target = NULL; return 0;
    }
    SDL_UnlockTexture(target);
    SDL_SetTextureScaleMode(target, SDL_ScaleModeLinear);
    memset(&t_cb, 0, sizeof t_cb);
    t_cb.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    t_cb.surface.width = (uint32_t)w; t_cb.surface.height = (uint32_t)h; t_cb.surface.depth = 1; t_cb.surface.mipLevels = 1;
    t_cb.surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    t_cb.surface.aa = GX2_AA_MODE1X;
    t_cb.surface.use = GX2_SURFACE_USE_TEXTURE | GX2_SURFACE_USE_COLOR_BUFFER;
    t_cb.surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    t_cb.viewNumSlices = 1;
    p_GX2CalcSurfaceSizeAndAlignment(&t_cb.surface);
    eb_log("gpu: picture texture %dx%d, pitch %d bytes (colour buffer %u texels)", w, h, pitch, (unsigned)t_cb.surface.pitch);
    if ((int)t_cb.surface.pitch * 4 != pitch) {
        eb_log("gpu: target layout differs (%u vs %d)", (unsigned)t_cb.surface.pitch * 4, pitch);
        SDL_DestroyTexture(target); target = NULL; return 0;
    }
    t_cb.surface.image = pix;
    p_GX2InitColorBufferRegs(&t_cb);
    memset(&t_db, 0, sizeof t_db);
    t_db.surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    t_db.surface.width = (uint32_t)w; t_db.surface.height = (uint32_t)h; t_db.surface.depth = 1; t_db.surface.mipLevels = 1;
    t_db.surface.format = GX2_SURFACE_FORMAT_FLOAT_D24_S8;
    t_db.surface.aa = GX2_AA_MODE1X;
    t_db.surface.use = GX2_SURFACE_USE_DEPTH_BUFFER;
    t_db.surface.tileMode = GX2_TILE_MODE_DEFAULT;
    t_db.viewNumSlices = 1;
    t_db.depthClear = 1.0f;
    p_GX2CalcSurfaceSizeAndAlignment(&t_db.surface);
    t_db.surface.image = gmem_alloc(t_db.surface.imageSize, t_db.surface.alignment);
    if (!t_db.surface.image) { eb_log("gpu: no memory for the depth buffer (%u bytes)", (unsigned)t_db.surface.imageSize); SDL_DestroyTexture(target); target = NULL; return 0; }
    p_GX2InitDepthBufferRegs(&t_db);
    /* the tiled colour buffer (writing a linear one is slow for the GPU),
     * and a linear scratch one for checking it once */
    if (p_GX2CopySurface && tiled != 0) {
        t_cbt = t_cb;
        t_cbt.surface.use = GX2_SURFACE_USE_TEXTURE | GX2_SURFACE_USE_COLOR_BUFFER;
        t_cbt.surface.tileMode = GX2_TILE_MODE_DEFAULT;
        t_cbt.surface.image = NULL;
        p_GX2CalcSurfaceSizeAndAlignment(&t_cbt.surface);
        t_cbt.surface.image = gmem_alloc(t_cbt.surface.imageSize, t_cbt.surface.alignment);
        if (t_cbt.surface.image) p_GX2InitColorBufferRegs(&t_cbt);
        if (tiled < 0) {
            t_cbs = t_cb;
            t_cbs.surface.image = gmem_alloc(t_cb.surface.imageSize, t_cb.surface.alignment);
            if (t_cbs.surface.image) p_GX2InitColorBufferRegs(&t_cbs);
        }
        if (!t_cbt.surface.image) tiled = 0;
    }
    tw_ = w; th_ = h;
    eb_log("gpu: 3D picture %dx%d", w, h);
    return 1;
}

static void draw_scene(const v3scene *s, GX2ColorBuffer *cb, int w, int h, float *fog, float *nofog, const float *ident)
{
    p_GX2SetContextState(ctx);
    p_GX2ClearColor(cb, s->fog_rgb[0], s->fog_rgb[1], s->fog_rgb[2], 1.0f);
    p_GX2ClearDepthStencilEx(&t_db, 1.0f, 0, GX2_CLEAR_FLAGS_BOTH);
    p_GX2SetContextState(ctx);
    p_GX2SetColorBuffer(cb, GX2_RENDER_TARGET_0);
    p_GX2SetDepthBuffer(&t_db);
    p_GX2SetViewport(0, 0, (float)w, (float)h, 0.0f, 1.0f);
    p_GX2SetScissor(0, 0, (uint32_t)w, (uint32_t)h);
    p_GX2SetShaderModeEx(GX2_SHADER_MODE_UNIFORM_REGISTER, 0x30, 0x40, 0x0, 0x0, 0xc8, 0xc0);
    p_GX2SetFetchShader(&fsh);
    p_GX2SetVertexShader(vsh);
    p_GX2SetPixelShader(psh);
    p_GX2SetColorControl(GX2_LOGIC_OP_COPY, 0, FALSE, TRUE);
    p_GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA, 0, 0, 0, 0, 0, 0, 0);
    p_GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
    int last_tex = -1, last_matrix = -1, last_blend = -1;
    for (int i = 0; i < s->ndraw; i++) {
        const v3draw *d = &s->draw[i];
        if (d->count < 3) continue;
        if (d->screen != last_matrix) {
            p_GX2SetVertexUniformReg(0, 16, d->screen ? ident : s->matrix);
            last_matrix = d->screen;
        }
        float *u = d->screen ? nofog : fog;
        u[8] = d->keep_near ? 0.0f : -1e9f;
        p_GX2SetVertexUniformReg(16, 12, u);
        if (d->tex != last_tex) {
            const GX2Texture *t = d->tex == V3T_WORLD ? &t_world : d->tex == V3T_SPRITES ? &t_atlas[fidx] : &t_blob;
            p_GX2SetPixelTexture(t, 0);
            p_GX2SetPixelSampler(d->tex == V3T_WORLD ? &s_world : &s_point, 0);
            last_tex = d->tex;
        }
        p_GX2SetAlphaTest(d->alpha_test ? TRUE : FALSE, GX2_COMPARE_FUNC_GREATER, 0.5f);
        p_GX2SetDepthOnlyControl(d->depth != V3D_NONE, d->depth == V3D_TEST_WRITE, GX2_COMPARE_FUNC_LESS);
        if (d->blend != last_blend) {
            p_GX2SetColorControl(GX2_LOGIC_OP_COPY, d->blend ? 1 : 0, FALSE, TRUE);
            if (d->blend)
                p_GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD,
                                     FALSE, GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD);
            last_blend = d->blend;
        }
        p_GX2Invalidate(GX2_INVALIDATE_MODE_ATTRIBUTE_BUFFER, (void *)d->v, sizeof(v3vert) * (uint32_t)d->count);
        p_GX2SetAttribBuffer(0, sizeof(v3vert) * (uint32_t)d->count, sizeof(v3vert), d->v);
        p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, (uint32_t)d->count, 0, 1);
    }
}

/* draws the scene; returns the texture holding it (NULL: not drawn) */
SDL_Texture *gpu_v3_draw(const v3scene *s, int scale, int smooth)
{
    static int said;
    if (hw3d != 1 || !s->ready) { if (!said) { said = 1; eb_log("gpu: not drawn (state %d, scene %d)", hw3d, s->ready); } return NULL; }
    int w = s->width * scale, h = s->height * scale;
    /* the texture's width a multiple of 64 texels, so a texture and a colour
     * buffer lay it out the same; the picture uses the left w of it */
    if (!target_for((w + 63) & ~63, h)) return NULL;
    static const float ident[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    float fog[12] = { s->fog_start, s->fog_scale, 0, 0, s->fog_rgb[0], s->fog_rgb[1], s->fog_rgb[2], 1, 0, 0, 0, 0 };
    float nofog[12] = { 1e9f, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0 };
    p_GX2InitSamplerZMFilter(&s_world, GX2_TEX_Z_FILTER_MODE_POINT, smooth ? GX2_TEX_MIP_FILTER_MODE_LINEAR : GX2_TEX_MIP_FILTER_MODE_NONE);
    p_GX2InitSamplerXYFilter(&s_world, GX2_TEX_XY_FILTER_MODE_POINT, smooth ? GX2_TEX_XY_FILTER_MODE_LINEAR : GX2_TEX_XY_FILTER_MODE_POINT, GX2_TEX_ANISO_RATIO_NONE);

    p_GX2SetContextState(ctx);
    /* what the CPU wrote this frame: the GPU reads it fresh */
    p_GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, t_world.surface.image, t_world.surface.imageSize);
    p_GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, t_world.surface.mipmaps, t_world.surface.mipmapSize);
    p_GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, t_atlas[fidx].surface.image, t_atlas[fidx].surface.imageSize);
    if (tiled != 0 && t_cbt.surface.image) {
        draw_scene(s, &t_cbt, w, h, fog, nofog, ident);
        p_GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER, t_cbt.surface.image, t_cbt.surface.imageSize);
        p_GX2CopySurface(&t_cbt.surface, 0, 0, &t_cb.surface, 0, 0);
        p_GX2SetContextState(ctx);                   /* (the copy may change the state) */
        if (tiled < 0) {
            /* once: the same frame drawn straight into a linear buffer must
             * match the copy, or the tiled path is not used */
            if (t_cbs.surface.image) {
                draw_scene(s, &t_cbs, w, h, fog, nofog, ident);
                p_GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER, t_cbs.surface.image, t_cbs.surface.imageSize);
                p_GX2Flush();
                p_GX2DrawDone();
                p_DCInvalidateRange(t_cb.surface.image, t_cb.surface.imageSize);
                p_DCInvalidateRange(t_cbs.surface.image, t_cbs.surface.imageSize);
                const uint8_t *a = t_cb.surface.image, *b = t_cbs.surface.image;
                unsigned diff = 0, n = (unsigned)t_cb.surface.pitch * (unsigned)h * 4;
                for (unsigned k = 0; k < n; k++) diff += (unsigned)abs(a[k] - b[k]) > 2;
                tiled = diff < n / 1000 ? 1 : 0;
                eb_log("gpu: tiled colour buffer %s (%u of %u bytes differ)", tiled ? "used" : "NOT used: drawn straight", diff, n);
                gmem_free(t_cbs.surface.image); t_cbs.surface.image = NULL;
                if (!tiled) draw_scene(s, &t_cb, w, h, fog, nofog, ident);
            } else tiled = 0;
        }
    } else {
        draw_scene(s, &t_cb, w, h, fog, nofog, ident);
    }
    p_GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER, t_cb.surface.image, t_cb.surface.imageSize);
    p_GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, t_cb.surface.image, t_cb.surface.imageSize);
    /* the next frame's buffers; what was let go three frames ago is free now */
    fidx = (fidx + 1) % FRAMES;
    for (int i = 0; i < npending[fidx]; i++) gmem_free(pending[fidx][i]);
    npending[fidx] = 0;
    int b = s->brightness * 17;
    SDL_SetTextureColorMod(target, (Uint8)b, (Uint8)b, (Uint8)b);
    return target;
}
#endif
