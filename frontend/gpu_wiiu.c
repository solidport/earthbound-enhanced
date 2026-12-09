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

#ifndef __WIIU__
int gpu_init(void *sdl_renderer) { (void)sdl_renderer; return 0; }
const char *gpu_status(void) { return "Wii U only"; }
int gpu_self_test(char *out, size_t cap) { if (cap) snprintf(out, cap, "Graphics chip test: Wii U only"); return 0; }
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
    X(GX2SetTargetChannelMasks) X(GX2Invalidate) X(GX2Flush) X(GX2DrawDone)
#define GX2_PTR(name) static __typeof__(name) *p_##name;
GX2_FUNCS(GX2_PTR)
static void (*p_DCInvalidateRange)(void *addr, uint32_t size);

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
    if (ready >= 0) return ready;
    ready = 0;
    ren = sdl_renderer;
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
    if (OSDynLoad_Acquire("coreinit.rpl", &ci) == 0 && ci)
        OSDynLoad_FindExport(ci, 0, "DCInvalidateRange", (void **)&p_DCInvalidateRange);
    if (missing || !p_DCInvalidateRange) {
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
    static const float nofog[8] = { 1e6f, 0, 0, 0, 1, 0, 1, 1 };
    static const float allfog[8] = { -10.0f, 1.0f, 0, 0, 1, 0, 1, 1 };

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

    p_GX2SetVertexUniformReg(16, 8, nofog);
    p_GX2SetPixelTexture(&tw, 0);
    p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 12, 0, 1);        /* green, red */
    p_GX2SetPixelTexture(&tc, 0);
    p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 6, 12, 1);        /* checker */
    p_GX2SetVertexUniformReg(16, 8, allfog);
    p_GX2SetPixelTexture(&tw, 0);
    p_GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 6, 18, 1);        /* fog */
    p_GX2SetVertexUniformReg(16, 8, nofog);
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
#endif
