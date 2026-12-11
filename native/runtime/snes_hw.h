/* State of the console hardware, implemented natively. */
#ifndef EB_SNES_HW_H
#define EB_SNES_HW_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t  reg[0x40];          /* last value written to each $21xx register */
    uint16_t vram[0x8000];       /* 64 KiB, word addressed */
    uint16_t cgram[0x100];       /* 256 colours, BGR555 */
    uint8_t  oam[0x220];
    uint16_t vaddr, vread, cgaddr, oamaddr, oamaddr_reload, vcount_latch;
    uint8_t  vmain, cg_latch, oam_latch, bgofs_latch, m7_latch, vflip;
    uint16_t hofs[4], vofs[4], hofs_latch;
    int16_t  m7[4], m7x, m7y, m7hofs, m7vofs;
    uint8_t  coldata[3];          /* fixed colour R,G,B (0-31) */
} ppu_t;

typedef struct {
    unsigned line, frame;
    uint8_t  vblank, rdnmi, timeup, nmitimen, hdmaen;
    uint8_t  wrmpya, wrmpyb, wrdivb;
    uint16_t wrdiv, rddiv, rdmpy, htime, vtime;
    uint16_t pad[2], joy[2];
    uint32_t wmaddr;
    uint8_t  dma[8][16];
    uint8_t  hdma_lines[8], hdma_done[8], hdma_first[8];
    uint8_t  apu_booted, apu_state, apu_pending, apu_last_idx, apu_in[4], apu_out[4];
    uint16_t apu_addr;
    uint8_t  sram_dirty;
    int      in_interrupt;
    int      skip_render;          /* profiling only */
} hw_t;

extern ppu_t g_ppu;
extern hw_t g_hw;
extern uint8_t g_sram[0x2000];

void hw_reset(const uint8_t *rom);
void hw_run(void);                 /* runs the game; leaves via longjmp */
void hw_hdma_init(void);
void hw_hdma_line(unsigned line);
void ppu_render_line(int y);
extern int g_ppu_skip_map;           /* the frontend: the map layers may be left out of this frame's 2D picture */
extern int g_ppu_map_skipped;        /* lines of this frame drawn without them */
void ppu_redraw_full(void);          /* this frame's whole 2D picture, if anything was left out */
void hw_apu_enter_ipl(void);
size_t hw_audio_read(int16_t *out, size_t max_frames);   /* 32 kHz stereo */

/* sound processor (spc.c) */
extern uint8_t g_spc_in[4], g_spc_out[4];
void spc_reset(void);
void spc_start(uint16_t pc);
void spc_run_until(uint64_t target);
extern uint16_t g_frame[256 * 224];  /* RGB565, last completed lines */

/* Widescreen rendering (see ppu_render.c). Width is 256 + 2 * g_wide_margin. */
#define PPU_WIDE_MARGIN_MAX 64
#define PPU_WIDE_MAX (256 + 2 * PPU_WIDE_MARGIN_MAX)
extern uint16_t g_frame_wide[PPU_WIDE_MAX * 224];
extern int g_wide_margin;
extern uint8_t g_wide_bg_mask;       /* BG layers widened this frame (widescreen.c) */
extern int g_wide_overworld;
extern int g_wide_indoors;
extern uint16_t g_vram_gen[0x8000 / 16];
/* colour grading (ppu_render.c): rgb in 0..255, changed in place; tinted:
 * 1 for the day/night set, used while g_ppu_tint is set */
typedef void (*ppu_grade_fn)(int rgb[3], int tinted);
void ppu_set_grade(ppu_grade_fn f);   /* NULL: the original colours */
void ppu_grade_changed(void);         /* the grade's settings changed: tables built again */
extern int g_ppu_tint;
const uint16_t *ppu_conv(int bright);
/* 3D view (view3d.c) */
extern int g_v3_mode, g_v3_capture, g_v3_math, g_v3_ready, g_v3_smooth, g_v3_shadows;
extern void (*g_v3_note)(const char *line);   /* view3d.c: a line for the log (the frontend sets it) */
extern float g_v3_yaw;
extern float g_v3_pitch;      /* first person: look up (-) / down (+), radians */
extern int g_v3_face;                  /* the leader's facing as seen from the camera (0 away, clockwise), -1: the game's own */
extern int g_v3_scripted;              /* the game moves its camera itself (a story scene): the stick does not steer */
extern int g_v3_pick_heading;          /* set by the frontend: choose a heading afresh at the next 3D frame */
extern int g_v3_heading_picked;        /* the 3D view chose a heading (in g_v3_yaw) after a door or a while away */
extern float g_v3_cam_back;            /* third person: how far behind Ness the camera is this frame (walls bring it in) */
extern uint64_t (*g_v3_clock)(void);   /* set by the frontend: a fine clock, to time the 3D view */
extern uint64_t g_v3_ticks;            /* clock ticks spent drawing the 3D view */
extern uint64_t g_ppu_ticks;
extern uint64_t g_spc_ticks;             /* the sound chip */
extern int g_v3_math_why;
extern uint32_t g_v3_fx[];             /* see view3d.c */
extern uint8_t g_v3_fxrow[224];
/* A g_v3_fx entry: 0 nothing; low byte 64..255: colour k (the high three
 * bytes, R G B) laid over the 3D picture with that strength; low byte
 * V3_FX_EXACT (+ SUB, + HALF): the game's fixed colour (the high bytes) added
 * or subtracted, then halved if HALF, as the SNES does */
#define V3_FX_EXACT 0x10u
#define V3_FX_SUB   0x01u
#define V3_FX_HALF  0x02u
#define V3_FX_IS_EXACT(e) (((e) & 0xF0u) == V3_FX_EXACT && ((e) & 0xFFu) < 64u)
static inline uint32_t fx_rgb8(uint16_t c)       /* a 15-bit colour as the high three bytes */
{
    uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return (r << 3 | r >> 2) << 24 | (g << 3 | g >> 2) << 16 | (b << 3 | b >> 2) << 8;
}
/* the exact maths on one 8-bit channel */
static inline int fx_exact8(int v, int d, uint32_t e)
{
    v = (e & V3_FX_SUB) ? v - d : v + d;
    if (v < 0) v = 0;
    if (e & V3_FX_HALF) v >>= 1;
    return v > 255 ? 255 : v;
}
extern uint32_t g_v3_math_regs;           /* clock ticks spent drawing the 2D picture */
extern int g_v3_leader_x, g_v3_leader_y, g_v3_have_leader;
extern uint8_t g_v3_layer[PPU_WIDE_MAX * 224], g_v3_owner[PPU_WIDE_MAX * 224];
extern uint8_t g_v3_objc[PPU_WIDE_MAX * 224];   /* the sprite's own colour (CGRAM index) where g_v3_owner has one */
extern uint16_t g_v3_frame[PPU_WIDE_MAX * 224];
extern uint8_t g_v3_rowtop[224];
void view3d_frame_start(void);
void view3d_frame_end(int margin, int lines);
void view3d_note_oam(void);
void wide_clip_frame(int margin, int lines);   /* indoors: hide what lies past the room's darkness */
void wide_frame_start(void);
uint16_t wide_map_entry(int bg, int tx, int ty);
int  wide_check_visible(int *total);

/* provided by the frontend */
void hw_frame_hook(void);          /* once per frame at vblank start */
void hw_log(const char *fmt, ...);
void hw_fatal(void);               /* stop running the game (longjmp) */

#ifdef __cplusplus
}
#endif
#endif
