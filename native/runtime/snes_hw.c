/* Native implementation of the SNES hardware the game talks to:
 * memory map, PPU registers/VRAM/CGRAM/OAM, DMA, multiply/divide unit,
 * joypad, vblank/NMI/IRQ timing, and the APU communication ports.
 * Rendering reads the state kept here (see ppu_render.c).
 */
#include "snes_hw.h"
#include "cpu65.h"
#include "spc_cpu.h"
#include "dsp.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>

cpu_t cpu;
uint32_t g_ret, g_cycles, g_next_event;
uint8_t g_wram[0x20000];
uint8_t g_sram[0x2000];
const uint8_t *g_rom;
ppu_t g_ppu;
hw_t g_hw;

#include "eb_game.h"

const eb_game_t *g_game;
#if defined(EB_SELFBUILD)
/* PC: the engine makes the game code itself and sets g_game */
#elif defined(EB_ENGINE_MODULE)
extern const eb_game_t eb_game __attribute__((weak));   /* not linked in: the launcher sets g_game */
#else
extern const eb_game_t eb_game;                         /* static build: game code linked in */
#endif

/* ------------------------------------------------------------- timing ---- */
#define LINE_CYCLES   145     /* ~48 instructions per scanline */
#define VBLANK_LINE   225
#define LINES         262

static void schedule(void) { g_next_event = g_cycles + LINE_CYCLES; }
extern uint64_t g_cycle_base;
static void apu_sync(void);

static void fire_interrupt(uint32_t vector)
{
    uint32_t saved_ret = g_ret;
    push8(cpu.PB);
    push16(0xFFFF);           /* return PC is not used by translated code */
    push8(cpu.P);
    cpu.P |= FI;
    cpu.P &= (uint8_t)~FD;
    cpu.PB = 0;
    g_hw.in_interrupt++;
    rt_dispatch(vector);
    g_hw.in_interrupt--;
    g_ret = saved_ret;
}

void rt_hw_event(void)
{
    while (g_cycles >= g_next_event) {
        g_next_event += LINE_CYCLES;
        g_hw.line++;
        if (g_hw.line == VBLANK_LINE) {
            g_hw.vblank = 1;
            g_hw.rdnmi = 0x80;
            /* auto joypad read */
            if (g_hw.nmitimen & 1) {
                g_hw.joy[0] = g_hw.pad[0];
                g_hw.joy[1] = g_hw.pad[1];
            }
            g_hw.frame++;
            apu_sync();                             /* audio up to this frame */
            hw_frame_hook();                      /* render + present + input */
            if ((g_hw.nmitimen & 0x80) && !g_hw.in_interrupt)
                fire_interrupt(g_game->vec_nmi);
        } else if (g_hw.line >= LINES) {
            g_hw.line = 0;
            {   /* keep the 32-bit counters small (never let them wrap) */
                int32_t ahead = (int32_t)(g_next_event - g_cycles);
                g_cycle_base += g_cycles;
                g_cycles = 0;
                g_next_event = ahead > 0 ? (uint32_t)ahead : 0;
            }
            g_hw.vblank = 0;
            g_hw.rdnmi = 0;
            hw_hdma_init();
        }
        if (g_hw.line < VBLANK_LINE) {
            hw_hdma_line(g_hw.line);
            if (!g_hw.skip_render) {
                uint64_t c0 = g_v3_clock ? g_v3_clock() : 0;
                ppu_render_line((int)g_hw.line);
                if (g_v3_clock) g_ppu_ticks += g_v3_clock() - c0;
            }
        }
        /* vertical IRQ */
        if ((g_hw.nmitimen & 0x20) && g_hw.line == g_hw.vtime) {
            g_hw.timeup = 0x80;
            if (!(cpu.P & FI) && !g_hw.in_interrupt) fire_interrupt(g_game->vec_irq);
        }
    }
}

void rt_wait_interrupt(void)
{
    uint32_t f = g_hw.frame;
    unsigned guard = 0;
    while (f == g_hw.frame && guard++ < LINES * 2) {
        g_cycles = g_next_event;
        rt_hw_event();
        if (g_hw.timeup) break;
    }
}

/* -------------------------------------------------------- math unit ---- */
static void mul_start(void)
{
    uint16_t r = (uint16_t)(g_hw.wrmpya * g_hw.wrmpyb);
    g_hw.rddiv = g_hw.wrmpyb;
    g_hw.rdmpy = r;
}
static void div_start(void)
{
    uint16_t dividend = g_hw.wrdiv;
    if (g_hw.wrdivb == 0) { g_hw.rddiv = 0xFFFF; g_hw.rdmpy = dividend; return; }
    g_hw.rddiv = dividend / g_hw.wrdivb;
    g_hw.rdmpy = dividend % g_hw.wrdivb;
}

/* ---------------------------------------------------------------- PPU ---- */
uint16_t g_vram_gen[0x8000 / 16];   /* bumped on each write: 16 words = one 4bpp tile (3D view's tile cache) */

static uint16_t vram_addr_remap(uint16_t a)
{
    switch ((g_ppu.vmain >> 2) & 3) {
    case 1: return (uint16_t)((a & 0xFF00) | ((a & 0x00E0) >> 5) | ((a & 0x001F) << 3));
    case 2: return (uint16_t)((a & 0xFE00) | ((a & 0x01C0) >> 6) | ((a & 0x003F) << 3));
    case 3: return (uint16_t)((a & 0xFC00) | ((a & 0x0380) >> 7) | ((a & 0x007F) << 3));
    default: return a;
    }
}
static uint16_t vram_step(void)
{
    static const uint16_t steps[4] = { 1, 32, 128, 128 };
    return steps[g_ppu.vmain & 3];
}

static void ppu_write(uint8_t r, uint8_t v)
{
    g_ppu.reg[r] = v;
    switch (r) {
    case 0x02: g_ppu.oamaddr = (uint16_t)((g_ppu.oamaddr & 0x200) | (v << 1)); g_ppu.oamaddr_reload = g_ppu.oamaddr; break;
    case 0x03: g_ppu.oamaddr = (uint16_t)((g_ppu.oamaddr & 0x1FE) | ((v & 1) << 9)); g_ppu.oamaddr_reload = g_ppu.oamaddr; break;
    case 0x04:
        if (g_ppu.oamaddr >= 0x200) {
            g_ppu.oam[0x200 + (g_ppu.oamaddr & 0x1F)] = v;
        } else if (g_ppu.oamaddr & 1) {
            g_ppu.oam[g_ppu.oamaddr - 1] = g_ppu.oam_latch;
            g_ppu.oam[g_ppu.oamaddr] = v;
        } else {
            g_ppu.oam_latch = v;
        }
        g_ppu.oamaddr = (g_ppu.oamaddr + 1) & 0x3FF;
        break;
    case 0x0D: case 0x0F: case 0x11: case 0x13: {          /* BGnHOFS */
        int bg = (r - 0x0D) / 2;
        g_ppu.hofs[bg] = (uint16_t)((v << 8 | g_ppu.bgofs_latch) & 0x3FF);
        g_ppu.bgofs_latch = v;
        if (r == 0x0D) { g_ppu.m7hofs = (int16_t)((v << 8 | g_ppu.m7_latch) & 0x1FFF); g_ppu.m7_latch = v; }
        break;
    }
    case 0x0E: case 0x10: case 0x12: case 0x14: {          /* BGnVOFS */
        int bg = (r - 0x0E) / 2;
        g_ppu.vofs[bg] = (uint16_t)((v << 8 | g_ppu.bgofs_latch) & 0x3FF);
        g_ppu.bgofs_latch = v;
        if (r == 0x0E) { g_ppu.m7vofs = (int16_t)((v << 8 | g_ppu.m7_latch) & 0x1FFF); g_ppu.m7_latch = v; }
        break;
    }
    case 0x15: g_ppu.vmain = v; break;
    case 0x16: g_ppu.vaddr = (uint16_t)((g_ppu.vaddr & 0xFF00) | v); g_ppu.vread = (uint16_t)(g_ppu.vram[vram_addr_remap(g_ppu.vaddr) & 0x7FFF]); break;
    case 0x17: g_ppu.vaddr = (uint16_t)((g_ppu.vaddr & 0x00FF) | (v << 8)); g_ppu.vread = (uint16_t)(g_ppu.vram[vram_addr_remap(g_ppu.vaddr) & 0x7FFF]); break;
    case 0x18: {
        uint16_t a = vram_addr_remap(g_ppu.vaddr) & 0x7FFF;
        g_ppu.vram[a] = (uint16_t)((g_ppu.vram[a] & 0xFF00) | v);
        g_vram_gen[a >> 4]++;
        if (!(g_ppu.vmain & 0x80)) g_ppu.vaddr += vram_step();
        break;
    }
    case 0x19: {
        uint16_t a = vram_addr_remap(g_ppu.vaddr) & 0x7FFF;
        g_ppu.vram[a] = (uint16_t)((g_ppu.vram[a] & 0x00FF) | (v << 8));
        g_vram_gen[a >> 4]++;
        if (g_ppu.vmain & 0x80) g_ppu.vaddr += vram_step();
        break;
    }
    case 0x1B: g_ppu.m7[0] = (int16_t)(v << 8 | g_ppu.m7_latch); g_ppu.m7_latch = v; break;
    case 0x1C: g_ppu.m7[1] = (int16_t)(v << 8 | g_ppu.m7_latch); g_ppu.m7_latch = v; break;
    case 0x1D: g_ppu.m7[2] = (int16_t)(v << 8 | g_ppu.m7_latch); g_ppu.m7_latch = v; break;
    case 0x1E: g_ppu.m7[3] = (int16_t)(v << 8 | g_ppu.m7_latch); g_ppu.m7_latch = v; break;
    case 0x1F: g_ppu.m7x = (int16_t)(((v << 8 | g_ppu.m7_latch) << 3) >> 3); g_ppu.m7_latch = v; break;
    case 0x20: g_ppu.m7y = (int16_t)(((v << 8 | g_ppu.m7_latch) << 3) >> 3); g_ppu.m7_latch = v; break;
    case 0x21: g_ppu.cgaddr = (uint16_t)(v << 1); break;
    case 0x32:
        if (v & 0x20) g_ppu.coldata[0] = v & 0x1F;
        if (v & 0x40) g_ppu.coldata[1] = v & 0x1F;
        if (v & 0x80) g_ppu.coldata[2] = v & 0x1F;
        break;
    case 0x22:
        if (g_ppu.cgaddr & 1) g_ppu.cgram[g_ppu.cgaddr >> 1] = (uint16_t)(((v & 0x7F) << 8) | g_ppu.cg_latch);
        else g_ppu.cg_latch = v;
        g_ppu.cgaddr = (g_ppu.cgaddr + 1) & 0x1FF;
        break;
    default: break;
    }
}

static uint8_t ppu_read(uint8_t r)
{
    switch (r) {
    case 0x34: { int32_t p = (int32_t)g_ppu.m7[0] * (int8_t)(g_ppu.m7[1] >> 8); return (uint8_t)p; }
    case 0x35: { int32_t p = (int32_t)g_ppu.m7[0] * (int8_t)(g_ppu.m7[1] >> 8); return (uint8_t)(p >> 8); }
    case 0x36: { int32_t p = (int32_t)g_ppu.m7[0] * (int8_t)(g_ppu.m7[1] >> 8); return (uint8_t)(p >> 16); }
    case 0x37: g_ppu.vcount_latch = (uint16_t)g_hw.line; return 0;
    case 0x38: { uint8_t v = g_ppu.oam[g_ppu.oamaddr < 0x200 ? g_ppu.oamaddr : 0x200 + (g_ppu.oamaddr & 0x1F)]; g_ppu.oamaddr = (g_ppu.oamaddr + 1) & 0x3FF; return v; }
    case 0x39: { uint8_t v = (uint8_t)g_ppu.vread; if (!(g_ppu.vmain & 0x80)) { g_ppu.vread = g_ppu.vram[vram_addr_remap(g_ppu.vaddr) & 0x7FFF]; g_ppu.vaddr += vram_step(); } return v; }
    case 0x3A: { uint8_t v = (uint8_t)(g_ppu.vread >> 8); if (g_ppu.vmain & 0x80) { g_ppu.vread = g_ppu.vram[vram_addr_remap(g_ppu.vaddr) & 0x7FFF]; g_ppu.vaddr += vram_step(); } return v; }
    case 0x3B: { uint16_t c = g_ppu.cgram[g_ppu.cgaddr >> 1]; uint8_t v = (g_ppu.cgaddr & 1) ? (uint8_t)(c >> 8) : (uint8_t)c; g_ppu.cgaddr = (g_ppu.cgaddr + 1) & 0x1FF; return v; }
    case 0x3C: return (uint8_t)g_hw.line;   /* approximate H/V counters */
    case 0x3D: { uint8_t v = g_ppu.vflip ? (uint8_t)(g_ppu.vcount_latch >> 8) : (uint8_t)g_ppu.vcount_latch; g_ppu.vflip ^= 1; return v; }
    case 0x3E: return 0x01;
    case 0x3F: g_ppu.vflip = 0; return 0x03;
    default: return 0;
    }
}

/* ----------------------------------------------------------------- APU ---- *
 * Ports between the main CPU and the sound processor.
 *   IPL    : the boot loader (implemented natively here): the game streams
 *            data into sound RAM and finally tells it where to jump.
 *   DRIVER : the game's own sound driver runs (translated, see spc.c); the
 *            sound processor is advanced to the CPU's current time before
 *            every port access so both sides see each other in order.
 * The driver returns to the loader by jumping to $FFC0. */
enum { APU_IPL, APU_UPLOAD, APU_DRIVER };

#define SPC_PER_CPU_NUM 65            /* ~1.024 MHz sound clock vs our line timing */
#define SPC_PER_CPU_DEN LINE_CYCLES
uint64_t g_cycle_base;                /* CPU cycles before the last rebase */

uint64_t g_spc_ticks;                 /* time spent running the sound chip (perf log) */
static void apu_sync(void)
{
    uint64_t cpu_total = g_cycle_base + g_cycles;
    uint64_t c0 = g_v3_clock ? g_v3_clock() : 0;
    spc_run_until(cpu_total * SPC_PER_CPU_NUM / SPC_PER_CPU_DEN);
    if (g_v3_clock) g_spc_ticks += g_v3_clock() - c0;
}

void hw_apu_enter_ipl(void)
{
    g_hw.apu_state = APU_IPL;
    g_hw.apu_in[0] = 0xAA; g_hw.apu_in[1] = 0xBB;
}

static void ipl_commit(void)
{
    /* a write the loader has acknowledged: store data or act on a command */
    if (!g_hw.apu_pending) return;
    if (g_hw.apu_pending == 1) {                          /* data byte */
        g_aram[g_hw.apu_addr++] = g_hw.apu_out[1];
    } else {                                              /* command */
        uint16_t target = (uint16_t)(g_hw.apu_out[2] | g_hw.apu_out[3] << 8);
        if (g_hw.apu_out[1] == 0) {
            g_hw.apu_state = APU_DRIVER;
            g_spc_out[0] = g_hw.apu_in[0]; g_spc_out[1] = g_hw.apu_in[1];
            g_spc_out[2] = g_hw.apu_in[2]; g_spc_out[3] = g_hw.apu_in[3];
            apu_sync();
            spc_start(target);
        } else {
            g_hw.apu_addr = target;
            g_hw.apu_last_idx = 0xFF;
        }
    }
    g_hw.apu_pending = 0;
}

static uint8_t apu_read(uint8_t port)
{
    switch (g_hw.apu_state) {
    case APU_IPL:
        return port == 0 ? 0xAA : port == 1 ? 0xBB : 0;
    case APU_UPLOAD: {
        uint8_t v = g_hw.apu_in[port];
        if (port == 0) ipl_commit();
        return v;
    }
    default:
        apu_sync();
        return g_spc_out[port];
    }
}

static void apu_write(uint8_t port, uint8_t v)
{
    g_hw.apu_out[port] = v;
    switch (g_hw.apu_state) {
    case APU_IPL:
        g_hw.apu_in[port] = v;
        if (port == 0 && v == 0xCC) {
            g_hw.apu_state = APU_UPLOAD;
            g_hw.apu_booted = 1;
            g_hw.apu_last_idx = 0xFF;
            g_hw.apu_addr = (uint16_t)(g_hw.apu_out[2] | g_hw.apu_out[3] << 8);
            g_hw.apu_pending = 0;
        }
        break;
    case APU_UPLOAD:
        if (port == 0) {
            ipl_commit();                                  /* previous write, if unread */
            g_hw.apu_pending = (v == (uint8_t)(g_hw.apu_last_idx + 1)) ? 1 : 2;
            if (g_hw.apu_pending == 1) g_hw.apu_last_idx = v;
        }
        g_hw.apu_in[port] = v;                             /* loader echoes */
        break;
    default:
        apu_sync();
        g_spc_in[port] = v;
        break;
    }
}

/* ----------------------------------------------------------------- DMA ---- */
static const uint8_t dma_pattern[8][4] = {
    {0,0,0,0}, {0,1,0,1}, {0,0,0,0}, {0,0,1,1}, {0,1,2,3}, {0,1,0,1}, {0,0,0,0}, {0,0,1,1} };

static uint8_t bbus_read(uint8_t b);
static void bbus_write(uint8_t b, uint8_t v);

int g_dma_log;                      /* tests: print each DMA to VRAM (jittest EB_DMALOG) */
static void run_dma(uint8_t mask)
{
    for (int c = 0; c < 8; c++) {
        if (!(mask & (1 << c))) continue;
        uint8_t *d = g_hw.dma[c];
        uint8_t ctrl = d[0], bbad = d[1];
        uint32_t aaddr = (uint32_t)d[4] << 16 | d[3] << 8 | d[2];
        uint32_t count = (uint32_t)(d[6] << 8 | d[5]);
        if (count == 0) count = 0x10000;
        if (g_dma_log && (bbad == 0x18 || bbad == 0x19))
        {
            hw_log("dma F%u: %06X -> VRAM %04X, %u bytes (ctrl %02X)", g_hw.frame, aaddr, g_ppu.vaddr, count, ctrl);
            if (count > 0x4000) {
                for (int k = g_shadow_sp - 1; k >= 0 && k >= g_shadow_sp - 12; k--) hw_log("   called from %06X", g_shadow[k]);
                char line[200]; int n = 0;
                for (int k = 0; k < 0x20; k++) n += snprintf(line + n, sizeof line - (size_t)n, "%02X ", g_wram[k]);
                hw_log("   dp: %s", line);
                for (int r = 0; r < 4; r++) {
                    n = 0;
                    for (int k = 0; k < 0x20; k++) n += snprintf(line + n, sizeof line - (size_t)n, "%02X ", g_wram[0x400 + r * 0x20 + k]);
                    hw_log("   q%d: %s", r, line);
                }
            }
        }
        int step = (ctrl & 0x08) ? 0 : (ctrl & 0x10) ? -1 : 1;
        unsigned i = 0;
        while (count--) {
            uint8_t b = (uint8_t)(bbad + dma_pattern[ctrl & 7][i & 3]);
            if (ctrl & 0x80) wr8(aaddr, bbus_read(b));
            else bbus_write(b, rd8(aaddr));
            aaddr = (aaddr & 0xFF0000) | ((aaddr + step) & 0xFFFF);
            i++;
            g_cycles += 1;     /* DMA takes time: 8 master clocks per byte */
        }
        d[2] = (uint8_t)aaddr; d[3] = (uint8_t)(aaddr >> 8);
        d[5] = d[6] = 0;
    }
}

/* HDMA: per-scanline register tables (gradients, wavy backgrounds). */
void hw_hdma_init(void)
{
    for (int c = 0; c < 8; c++) {
        if (!(g_hw.hdmaen & (1 << c))) continue;
        uint8_t *d = g_hw.dma[c];
        d[8] = d[2]; d[9] = d[3];              /* table address = A1T */
        g_hw.hdma_lines[c] = 0;
        g_hw.hdma_done[c] = 0;
    }
}

void hw_hdma_line(unsigned line)
{
    (void)line;
    for (int c = 0; c < 8; c++) {
        if (!(g_hw.hdmaen & (1 << c)) || g_hw.hdma_done[c]) continue;
        uint8_t *d = g_hw.dma[c];
        uint8_t ctrl = d[0];
        uint32_t table = (uint32_t)d[4] << 16 | d[9] << 8 | d[8];
        if ((g_hw.hdma_lines[c] & 0x7F) == 0) {
            uint8_t n = rd8(table++);
            if (n == 0) { g_hw.hdma_done[c] = 1; continue; }
            g_hw.hdma_lines[c] = n;
            g_hw.hdma_first[c] = 1;
            if (ctrl & 0x40) {                 /* indirect: next word is data address */
                d[5] = rd8(table++); d[6] = rd8(table++);
            }
            d[8] = (uint8_t)table; d[9] = (uint8_t)(table >> 8);
        }
        int repeat = g_hw.hdma_lines[c] & 0x80;
        if (g_hw.hdma_first[c] || repeat) {
            static const uint8_t len[8] = { 1, 2, 2, 4, 4, 4, 2, 4 };
            uint32_t src = (ctrl & 0x40) ? ((uint32_t)d[7] << 16 | d[6] << 8 | d[5])
                                         : ((uint32_t)d[4] << 16 | d[9] << 8 | d[8]);
            for (int i = 0; i < len[ctrl & 7]; i++)
                bbus_write((uint8_t)(d[1] + dma_pattern[ctrl & 7][i]), rd8(src + i));
            src += len[ctrl & 7];
            if (ctrl & 0x40) { d[5] = (uint8_t)src; d[6] = (uint8_t)(src >> 8); }
            else { d[8] = (uint8_t)src; d[9] = (uint8_t)(src >> 8); }
            g_hw.hdma_first[c] = 0;
        }
        g_hw.hdma_lines[c]--;
        if ((g_hw.hdma_lines[c] & 0x7F) == 0) g_hw.hdma_lines[c] = 0;
    }
}

/* ----------------------------------------------------------------- bus ---- */
static uint8_t bbus_read(uint8_t b)
{
    if (b >= 0x40 && b < 0x80) return apu_read(b & 3);
    if (b == 0x80) { uint8_t v = g_wram[g_hw.wmaddr & 0x1FFFF]; g_hw.wmaddr = (g_hw.wmaddr + 1) & 0x1FFFF; return v; }
    return ppu_read(b);
}
static void bbus_write(uint8_t b, uint8_t v)
{
    if (b >= 0x40 && b < 0x80) { apu_write(b & 3, v); return; }
    switch (b) {
    case 0x80: g_wram[g_hw.wmaddr & 0x1FFFF] = v; g_hw.wmaddr = (g_hw.wmaddr + 1) & 0x1FFFF; return;
    case 0x81: g_hw.wmaddr = (g_hw.wmaddr & 0x1FF00) | v; return;
    case 0x82: g_hw.wmaddr = (g_hw.wmaddr & 0x100FF) | (v << 8); return;
    case 0x83: g_hw.wmaddr = (g_hw.wmaddr & 0x0FFFF) | ((v & 1) << 16); return;
    default: if (b < 0x40) ppu_write(b, v); return;
    }
}

#ifdef EB_TRACE
extern unsigned io_reads[0x10000];
#endif
uint8_t bus_rd8(uint32_t a)
{
    uint8_t bank = (uint8_t)(a >> 16);
    uint16_t off = (uint16_t)a;
#ifdef EB_TRACE
    if ((bank & 0x7F) < 0x40 && off >= 0x2100 && off < 0x4400) io_reads[off]++;
#endif
    if ((bank & 0x7F) < 0x40) {
        if (off < 0x2000) return g_wram[off];
        if (off >= 0x8000) return g_rom[((bank & 0x3F) << 16) | off];
        if (off >= 0x2100 && off < 0x2200) return bbus_read((uint8_t)off);
        if (off >= 0x6000 && (bank & 0x7F) >= 0x20) return g_sram[off & 0x1FFF];
        switch (off) {
        case 0x4016: case 0x4017: return 0;
        case 0x4210: { uint8_t v = (uint8_t)(g_hw.rdnmi | 0x02); g_hw.rdnmi = 0; return v; }
        case 0x4211: { uint8_t v = g_hw.timeup; g_hw.timeup = 0; return v; }
        case 0x4212: return (uint8_t)((g_hw.vblank ? 0x80 : 0) | (g_hw.vblank && g_hw.line < VBLANK_LINE + 3 ? 0x01 : 0));
        case 0x4214: return (uint8_t)g_hw.rddiv;
        case 0x4215: return (uint8_t)(g_hw.rddiv >> 8);
        case 0x4216: return (uint8_t)g_hw.rdmpy;
        case 0x4217: return (uint8_t)(g_hw.rdmpy >> 8);
        case 0x4218: return (uint8_t)g_hw.joy[0];
        case 0x4219: return (uint8_t)(g_hw.joy[0] >> 8);
        case 0x421A: return (uint8_t)g_hw.joy[1];
        case 0x421B: return (uint8_t)(g_hw.joy[1] >> 8);
        default: break;
        }
        if (off >= 0x4300 && off < 0x4380) return g_hw.dma[(off >> 4) & 7][off & 0xF];
        return 0;
    }
    if (bank < 0x7E) return g_rom[((bank & 0x3F) << 16) | off];
    return 0;
}

void bus_wr8(uint32_t a, uint8_t v)
{
    uint8_t bank = (uint8_t)(a >> 16);
    uint16_t off = (uint16_t)a;
    if ((bank & 0x7F) >= 0x40) return;               /* ROM */
    if (off < 0x2000) { g_wram[off] = v; return; }
    if (off >= 0x2100 && off < 0x2200) { bbus_write((uint8_t)off, v); return; }
    if (off >= 0x6000 && off < 0x8000 && (bank & 0x7F) >= 0x20) { g_sram[off & 0x1FFF] = v; g_hw.sram_dirty = 1; return; }
    if (off >= 0x4300 && off < 0x4380) { g_hw.dma[(off >> 4) & 7][off & 0xF] = v; return; }
    switch (off) {
    case 0x4200: g_hw.nmitimen = v; break;
    case 0x4202: g_hw.wrmpya = v; break;
    case 0x4203: g_hw.wrmpyb = v; mul_start(); break;
    case 0x4204: g_hw.wrdiv = (uint16_t)((g_hw.wrdiv & 0xFF00) | v); break;
    case 0x4205: g_hw.wrdiv = (uint16_t)((g_hw.wrdiv & 0x00FF) | (v << 8)); break;
    case 0x4206: g_hw.wrdivb = v; div_start(); break;
    case 0x4207: g_hw.htime = (uint16_t)((g_hw.htime & 0x100) | v); break;
    case 0x4208: g_hw.htime = (uint16_t)((g_hw.htime & 0xFF) | ((v & 1) << 8)); break;
    case 0x4209: g_hw.vtime = (uint16_t)((g_hw.vtime & 0x100) | v); break;
    case 0x420A: g_hw.vtime = (uint16_t)((g_hw.vtime & 0xFF) | ((v & 1) << 8)); break;
    case 0x420B: run_dma(v); break;
    case 0x420C: g_hw.hdmaen = v; break;
    default: break;
    }
}

/* ------------------------------------------------------- control flow ---- */

uint32_t g_shadow[SHADOW_MAX];
int g_shadow_sp;
static int jump_depth;

void rt_return(uint32_t target)
{
    if (g_shadow_sp > 0 && g_shadow_sp <= SHADOW_MAX && g_shadow[g_shadow_sp - 1] == target) {
        g_ret = target;                 /* ordinary return to the caller */
        return;
    }
    /* computed jump through the stack: run the target now; when it finally
     * returns to a real caller, g_ret carries that address back up */
    if (++jump_depth > 4000) { hw_log("native: runaway stack jumps at %06X", target); hw_fatal(); }
    g_ret = 0xFFFFFFFFu;
    rt_dispatch(target);
    jump_depth--;
}

uint32_t rt_canon(uint32_t a)
{
    uint8_t bank = (uint8_t)(a >> 16);
    uint16_t off = (uint16_t)a;
    if ((bank & 0x7F) < 0x40 && off >= 0x8000) return 0xC00000u | ((uint32_t)(bank & 0x3F) << 16) | off;
    if ((bank & 0x7F) >= 0x40 && (bank & 0x7F) < 0x7E) return 0xC00000u | ((uint32_t)(bank & 0x3F) << 16) | off;
    return a & 0xFFFFFF;
}

fn_t rt_lookup(uint32_t addr)
{
    addr = rt_canon(addr);
    const eb_func_entry_t *t = g_game->functions;
    size_t n = g_game->function_count, lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (t[mid].addr < addr) lo = mid + 1; else hi = mid;
    }
    return (lo < n && t[lo].addr == addr) ? t[lo].fn : NULL;
}

void rt_dispatch(uint32_t addr)
{
    fn_t f = rt_lookup(addr);
    if (!f) { rt_unknown(rt_canon(addr), 0); return; }
    f();
}

void rt_unknown(uint32_t addr, uint32_t from)
{
    hw_log("native: no translated code at %06X (from %06X)", addr, from);
    hw_fatal();
}

void rt_stop(uint32_t at)
{
    hw_log("native: STP/BRK/COP at %06X", at);
    hw_fatal();
}

/* Power on and run the game from the reset vector. Returns only via
 * hw_fatal()/hw_request_exit() (longjmp in the frontend). */
void hw_reset(const uint8_t *rom)
{
#ifndef EB_SELFBUILD
    if (!g_game && &eb_game) g_game = &eb_game;
#endif
    g_rom = rom;
    memset(&cpu, 0, sizeof cpu);
    memset(&g_ppu, 0, sizeof g_ppu);
    memset(&g_hw, 0, sizeof g_hw);
    memset(g_wram, 0x55, sizeof g_wram);   /* typical power-on pattern */
    cpu.E = 1; cpu.P = 0x34; cpu.S = 0x01FF;
    g_cycles = 0;
    g_cycle_base = 0;
    g_shadow_sp = 0;                       /* also used by Restart game */
    spc_reset();
    schedule();
}

void hw_run(void)
{
    /* The reset routine never returns. If the game "returns" somewhere via a
     * stack trick, keep dispatching to wherever it went. */
    uint32_t pc = g_game->vec_reset;
    for (;;) {
        g_ret = 0xFFFFFFFFu;
        rt_dispatch(pc);
        if (g_ret == 0xFFFFFFFFu) { hw_log("native: reset routine returned"); hw_fatal(); }
        pc = g_ret;
    }
}

size_t hw_audio_read(int16_t *out, size_t max_frames) { return dsp_audio_read(out, max_frames); }
