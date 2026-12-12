/* Native runtime for translated 65816 code.
 *
 * The translator (tools/native/recomp65.py) turns every game routine into a
 * C function made of these operations. Register widths follow the M/X flags
 * exactly as on hardware; immediates are emitted with the width they were
 * assembled with. No instruction decoding happens at runtime.
 */
#ifndef EB_CPU65_H
#define EB_CPU65_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t A, X, Y, S, D;
    uint8_t DB, PB, P, E;
} cpu_t;

extern cpu_t cpu;
extern uint32_t g_ret;        /* address the last RTS/RTL/RTI returned to */
extern uint32_t g_cycles;     /* CPU work counter, drives scanline timing  */
extern uint32_t g_next_event;

/* bus (native/runtime/snes_hw.c) */
uint8_t bus_rd8(uint32_t a);
void    bus_wr8(uint32_t a, uint8_t v);
extern uint8_t g_wram[0x20000];
extern const uint8_t *g_rom;

/* fast paths for work RAM and ROM, everything else through the bus */
static inline uint8_t rd8(uint32_t a)
{
    a &= 0xFFFFFF;
    uint8_t bank = (uint8_t)(a >> 16);
    if (bank == 0x7E || bank == 0x7F) return g_wram[a - 0x7E0000];
    if (bank >= 0xC0) return g_rom[a & 0x3FFFFF];
    return bus_rd8(a);
}
#ifdef JT_SLOG
void jt_watch(uint32_t a, uint8_t v);
extern unsigned g_jt_watch_lo, g_jt_watch_hi;   /* (EB_WATCH_AT=lo,hi: the bank-7E range watched) */
#endif
static inline void wr8(uint32_t a, uint8_t v)
{
    a &= 0xFFFFFF;
    uint8_t bank = (uint8_t)(a >> 16);
#ifdef JT_SLOG
    if ((a & 0xFFFF) >= g_jt_watch_lo && (a & 0xFFFF) < g_jt_watch_hi && (bank == 0x7E || (bank & 0x7F) < 0x40)) jt_watch(a, v);
#endif
    if (bank == 0x7E || bank == 0x7F) { g_wram[a - 0x7E0000] = v; return; }
    bus_wr8(a, v);
}
static inline uint16_t rd16(uint32_t a) { return (uint16_t)(rd8(a) | rd8(a + 1) << 8); }
static inline void wr16(uint32_t a, uint16_t v) { wr8(a, (uint8_t)v); wr8(a + 1, (uint8_t)(v >> 8)); }
/* direct page and stack live in bank 0 and wrap within it */
static inline uint16_t rd16b0(uint16_t a) { return (uint16_t)(rd8(a) | rd8((uint16_t)(a + 1)) << 8); }
static inline uint32_t rd24b0(uint16_t a) { return rd16b0(a) | (uint32_t)rd8((uint16_t)(a + 2)) << 16; }

/* flags */
enum { FC = 0x01, FZ = 0x02, FI = 0x04, FD = 0x08, FX = 0x10, FM = 0x20, FV = 0x40, FN = 0x80 };
#define M8 (cpu.P & FM)
#define X8 (cpu.P & FX)
static inline void nz8(uint8_t v) { cpu.P = (uint8_t)((cpu.P & ~(FN | FZ)) | (v & 0x80) | (v ? 0 : FZ)); }
static inline void nz16(uint16_t v) { cpu.P = (uint8_t)((cpu.P & ~(FN | FZ)) | ((v >> 8) & 0x80) | (v ? 0 : FZ)); }
static inline void setf(uint8_t f, int on) { cpu.P = (uint8_t)(on ? (cpu.P | f) : (cpu.P & ~f)); }

/* after P changes: 8-bit index mode clears the index high bytes */
static inline void fix_p(void)
{
    if (cpu.E) cpu.P |= FM | FX;
    if (cpu.P & FX) { cpu.X &= 0xFF; cpu.Y &= 0xFF; }
}

/* ---------------------------------------------------------------- stack */
#ifdef JT_SLOG
extern unsigned g_s_lowest;
static inline void push8(uint8_t v) { wr8(cpu.S, v); cpu.S--; if (cpu.E) cpu.S = 0x100 | (cpu.S & 0xFF); if (cpu.S < g_s_lowest) g_s_lowest = cpu.S; }
#else
static inline void push8(uint8_t v) { wr8(cpu.S, v); cpu.S--; if (cpu.E) cpu.S = 0x100 | (cpu.S & 0xFF); }
#endif
static inline uint8_t pull8(void) { cpu.S++; if (cpu.E) cpu.S = 0x100 | (cpu.S & 0xFF); return rd8(cpu.S); }
static inline void push16(uint16_t v) { push8((uint8_t)(v >> 8)); push8((uint8_t)v); }
static inline uint16_t pull16(void) { uint8_t lo = pull8(); return (uint16_t)(lo | pull8() << 8); }

/* -------------------------------------------------------- loads / stores */
static inline void op_lda(uint32_t a) { if (M8) { uint8_t v = rd8(a); cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { cpu.A = rd16(a); nz16(cpu.A); } }
static inline void op_ldx(uint32_t a) { if (X8) { cpu.X = rd8(a); nz8((uint8_t)cpu.X); } else { cpu.X = rd16(a); nz16(cpu.X); } }
static inline void op_ldy(uint32_t a) { if (X8) { cpu.Y = rd8(a); nz8((uint8_t)cpu.Y); } else { cpu.Y = rd16(a); nz16(cpu.Y); } }
static inline void op_sta(uint32_t a) { if (M8) wr8(a, (uint8_t)cpu.A); else wr16(a, cpu.A); }
static inline void op_stx(uint32_t a) { if (X8) wr8(a, (uint8_t)cpu.X); else wr16(a, cpu.X); }
static inline void op_sty(uint32_t a) { if (X8) wr8(a, (uint8_t)cpu.Y); else wr16(a, cpu.Y); }
static inline void op_stz(uint32_t a) { if (M8) wr8(a, 0); else wr16(a, 0); }
static inline void imm_lda8(uint8_t v) { cpu.A = (cpu.A & 0xFF00) | v; nz8(v); }
static inline void imm_lda16(uint16_t v) { cpu.A = v; nz16(v); }
static inline void imm_ldx8(uint8_t v) { cpu.X = v; nz8(v); }
static inline void imm_ldx16(uint16_t v) { cpu.X = v; nz16(v); }
static inline void imm_ldy8(uint8_t v) { cpu.Y = v; nz8(v); }
static inline void imm_ldy16(uint16_t v) { cpu.Y = v; nz16(v); }

/* -------------------------------------------------------------- logic */
static inline void alu_ora8(uint8_t v) { uint8_t r = (uint8_t)cpu.A | v; cpu.A = (cpu.A & 0xFF00) | r; nz8(r); }
static inline void alu_ora16(uint16_t v) { cpu.A |= v; nz16(cpu.A); }
static inline void alu_and8(uint8_t v) { uint8_t r = (uint8_t)cpu.A & v; cpu.A = (cpu.A & 0xFF00) | r; nz8(r); }
static inline void alu_and16(uint16_t v) { cpu.A &= v; nz16(cpu.A); }
static inline void alu_eor8(uint8_t v) { uint8_t r = (uint8_t)cpu.A ^ v; cpu.A = (cpu.A & 0xFF00) | r; nz8(r); }
static inline void alu_eor16(uint16_t v) { cpu.A ^= v; nz16(cpu.A); }

static inline void alu_adc8(uint8_t v)
{
    uint8_t a = (uint8_t)cpu.A;
    int c = cpu.P & FC;
    int r;
    if (cpu.P & FD) {
        r = (a & 0x0F) + (v & 0x0F) + c;
        if (r > 0x09) r += 0x06;
        c = r > 0x0F;
        r = (a & 0xF0) + (v & 0xF0) + (c << 4) + (r & 0x0F);
    } else {
        r = a + v + c;
    }
    setf(FV, (~(a ^ v) & (a ^ r) & 0x80) != 0);
    if ((cpu.P & FD) && r > 0x9F) r += 0x60;
    setf(FC, r > 0xFF);
    cpu.A = (cpu.A & 0xFF00) | (uint8_t)r;
    nz8((uint8_t)r);
}
static inline void alu_adc16(uint16_t v)
{
    uint16_t a = cpu.A;
    int c = cpu.P & FC;
    int r;
    if (cpu.P & FD) {
        r = (a & 0x000F) + (v & 0x000F) + c;
        if (r > 0x0009) r += 0x0006;
        c = r > 0x000F;
        r = (a & 0x00F0) + (v & 0x00F0) + (c << 4) + (r & 0x000F);
        if (r > 0x009F) r += 0x0060;
        c = r > 0x00FF;
        r = (a & 0x0F00) + (v & 0x0F00) + (c << 8) + (r & 0x00FF);
        if (r > 0x09FF) r += 0x0600;
        c = r > 0x0FFF;
        r = (a & 0xF000) + (v & 0xF000) + (c << 12) + (r & 0x0FFF);
    } else {
        r = a + v + c;
    }
    setf(FV, (~(a ^ v) & (a ^ r) & 0x8000) != 0);
    if ((cpu.P & FD) && r > 0x9FFF) r += 0x6000;
    setf(FC, r > 0xFFFF);
    cpu.A = (uint16_t)r;
    nz16(cpu.A);
}
static inline void alu_sbc8(uint8_t v)
{
    if (!(cpu.P & FD)) { alu_adc8((uint8_t)~v); return; }
    uint8_t a = (uint8_t)cpu.A;
    int c = cpu.P & FC;
    v = (uint8_t)~v;
    int r = (a & 0x0F) + (v & 0x0F) + c;
    if (r <= 0x0F) r -= 0x06;
    c = r > 0x0F;
    r = (a & 0xF0) + (v & 0xF0) + (c << 4) + (r & 0x0F);
    setf(FV, (~(a ^ v) & (a ^ r) & 0x80) != 0);
    if (r <= 0xFF) r -= 0x60;
    setf(FC, r > 0xFF);
    cpu.A = (cpu.A & 0xFF00) | (uint8_t)r;
    nz8((uint8_t)r);
}
static inline void alu_sbc16(uint16_t v)
{
    if (!(cpu.P & FD)) { alu_adc16((uint16_t)~v); return; }
    uint16_t a = cpu.A;
    int c = cpu.P & FC;
    v = (uint16_t)~v;
    int r = (a & 0x000F) + (v & 0x000F) + c;
    if (r <= 0x000F) r -= 0x0006;
    c = r > 0x000F;
    r = (a & 0x00F0) + (v & 0x00F0) + (c << 4) + (r & 0x000F);
    if (r <= 0x00FF) r -= 0x0060;
    c = r > 0x00FF;
    r = (a & 0x0F00) + (v & 0x0F00) + (c << 8) + (r & 0x00FF);
    if (r <= 0x0FFF) r -= 0x0600;
    c = r > 0x0FFF;
    r = (a & 0xF000) + (v & 0xF000) + (c << 12) + (r & 0x0FFF);
    setf(FV, (~(a ^ v) & (a ^ r) & 0x8000) != 0);
    if (r <= 0xFFFF) r -= 0x6000;
    setf(FC, r > 0xFFFF);
    cpu.A = (uint16_t)r;
    nz16(cpu.A);
}
static inline void cmp8(uint8_t r, uint8_t v) { setf(FC, r >= v); nz8((uint8_t)(r - v)); }
static inline void cmp16(uint16_t r, uint16_t v) { setf(FC, r >= v); nz16((uint16_t)(r - v)); }
static inline void bit8(uint8_t v, int imm) { setf(FZ, ((uint8_t)cpu.A & v) == 0); if (!imm) { setf(FN, v & 0x80); setf(FV, v & 0x40); } }
static inline void bit16(uint16_t v, int imm) { setf(FZ, (cpu.A & v) == 0); if (!imm) { setf(FN, v & 0x8000); setf(FV, v & 0x4000); } }

/* ALU with a memory operand at the width of the M flag */
#define MEM_ALU(name) \
    static inline void op_##name(uint32_t a) { if (M8) alu_##name##8(rd8(a)); else alu_##name##16(rd16(a)); }
MEM_ALU(ora) MEM_ALU(and) MEM_ALU(eor) MEM_ALU(adc) MEM_ALU(sbc)
static inline void op_cmp(uint32_t a) { if (M8) cmp8((uint8_t)cpu.A, rd8(a)); else cmp16(cpu.A, rd16(a)); }
static inline void op_cpx(uint32_t a) { if (X8) cmp8((uint8_t)cpu.X, rd8(a)); else cmp16(cpu.X, rd16(a)); }
static inline void op_cpy(uint32_t a) { if (X8) cmp8((uint8_t)cpu.Y, rd8(a)); else cmp16(cpu.Y, rd16(a)); }
static inline void op_bit(uint32_t a) { if (M8) bit8(rd8(a), 0); else bit16(rd16(a), 0); }

/* -------------------------------------------- read-modify-write (memory) */
#define RMW(name, body8, body16) \
    static inline void op_##name(uint32_t a) { \
        if (M8) { uint8_t v = rd8(a); body8; wr8(a, v); nz8(v); } \
        else { uint16_t v = rd16(a); body16; wr16(a, v); nz16(v); } }
RMW(inc, v++, v++)
RMW(dec, v--, v--)
RMW(asl, setf(FC, v & 0x80); v = (uint8_t)(v << 1), setf(FC, v & 0x8000); v = (uint16_t)(v << 1))
RMW(lsr, setf(FC, v & 1); v >>= 1, setf(FC, v & 1); v >>= 1)
RMW(rol, { int c = cpu.P & FC; setf(FC, v & 0x80); v = (uint8_t)((v << 1) | c); },
         { int c = cpu.P & FC; setf(FC, v & 0x8000); v = (uint16_t)((v << 1) | c); })
RMW(ror, { int c = cpu.P & FC; setf(FC, v & 1); v = (uint8_t)((v >> 1) | (c << 7)); },
         { int c = cpu.P & FC; setf(FC, v & 1); v = (uint16_t)((v >> 1) | (c << 15)); })

static inline void op_tsb(uint32_t a)
{
    if (M8) { uint8_t v = rd8(a); setf(FZ, (v & (uint8_t)cpu.A) == 0); wr8(a, v | (uint8_t)cpu.A); }
    else { uint16_t v = rd16(a); setf(FZ, (v & cpu.A) == 0); wr16(a, v | cpu.A); }
}
static inline void op_trb(uint32_t a)
{
    if (M8) { uint8_t v = rd8(a); setf(FZ, (v & (uint8_t)cpu.A) == 0); wr8(a, v & (uint8_t)~cpu.A); }
    else { uint16_t v = rd16(a); setf(FZ, (v & cpu.A) == 0); wr16(a, v & (uint16_t)~cpu.A); }
}

/* accumulator forms */
static inline void acc_inc(void) { if (M8) { uint8_t v = (uint8_t)(cpu.A + 1); cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { cpu.A++; nz16(cpu.A); } }
static inline void acc_dec(void) { if (M8) { uint8_t v = (uint8_t)(cpu.A - 1); cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { cpu.A--; nz16(cpu.A); } }
static inline void acc_asl(void) { if (M8) { uint8_t v = (uint8_t)cpu.A; setf(FC, v & 0x80); v = (uint8_t)(v << 1); cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { setf(FC, cpu.A & 0x8000); cpu.A <<= 1; nz16(cpu.A); } }
static inline void acc_lsr(void) { if (M8) { uint8_t v = (uint8_t)cpu.A; setf(FC, v & 1); v >>= 1; cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { setf(FC, cpu.A & 1); cpu.A >>= 1; nz16(cpu.A); } }
static inline void acc_rol(void) { int c = cpu.P & FC; if (M8) { uint8_t v = (uint8_t)cpu.A; setf(FC, v & 0x80); v = (uint8_t)((v << 1) | c); cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { setf(FC, cpu.A & 0x8000); cpu.A = (uint16_t)((cpu.A << 1) | c); nz16(cpu.A); } }
static inline void acc_ror(void) { int c = cpu.P & FC; if (M8) { uint8_t v = (uint8_t)cpu.A; setf(FC, v & 1); v = (uint8_t)((v >> 1) | (c << 7)); cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { setf(FC, cpu.A & 1); cpu.A = (uint16_t)((cpu.A >> 1) | (c << 15)); nz16(cpu.A); } }

/* ------------------------------------------------------------ registers */
static inline void op_tax(void) { if (X8) { cpu.X = cpu.A & 0xFF; nz8((uint8_t)cpu.X); } else { cpu.X = cpu.A; nz16(cpu.X); } }
static inline void op_tay(void) { if (X8) { cpu.Y = cpu.A & 0xFF; nz8((uint8_t)cpu.Y); } else { cpu.Y = cpu.A; nz16(cpu.Y); } }
static inline void op_txa(void) { if (M8) { cpu.A = (cpu.A & 0xFF00) | (cpu.X & 0xFF); nz8((uint8_t)cpu.A); } else { cpu.A = cpu.X; nz16(cpu.A); } }
static inline void op_tya(void) { if (M8) { cpu.A = (cpu.A & 0xFF00) | (cpu.Y & 0xFF); nz8((uint8_t)cpu.A); } else { cpu.A = cpu.Y; nz16(cpu.A); } }
static inline void op_txy(void) { cpu.Y = cpu.X; if (X8) nz8((uint8_t)cpu.Y); else nz16(cpu.Y); }
static inline void op_tyx(void) { cpu.X = cpu.Y; if (X8) nz8((uint8_t)cpu.X); else nz16(cpu.X); }
static inline void op_tsx(void) { if (X8) { cpu.X = cpu.S & 0xFF; nz8((uint8_t)cpu.X); } else { cpu.X = cpu.S; nz16(cpu.X); } }
static inline void op_txs(void) { cpu.S = cpu.E ? (uint16_t)(0x100 | (cpu.X & 0xFF)) : cpu.X; }
static inline void op_tcd(void) { cpu.D = cpu.A; nz16(cpu.D); }
static inline void op_tdc(void) { cpu.A = cpu.D; nz16(cpu.A); }
static inline void op_tcs(void) { cpu.S = cpu.E ? (uint16_t)(0x100 | (cpu.A & 0xFF)) : cpu.A; }
static inline void op_tsc(void) { cpu.A = cpu.S; nz16(cpu.A); }
static inline void op_xba(void) { cpu.A = (uint16_t)((cpu.A >> 8) | (cpu.A << 8)); nz8((uint8_t)cpu.A); }
static inline void op_inx(void) { if (X8) { cpu.X = (cpu.X + 1) & 0xFF; nz8((uint8_t)cpu.X); } else { cpu.X++; nz16(cpu.X); } }
static inline void op_iny(void) { if (X8) { cpu.Y = (cpu.Y + 1) & 0xFF; nz8((uint8_t)cpu.Y); } else { cpu.Y++; nz16(cpu.Y); } }
static inline void op_dex(void) { if (X8) { cpu.X = (cpu.X - 1) & 0xFF; nz8((uint8_t)cpu.X); } else { cpu.X--; nz16(cpu.X); } }
static inline void op_dey(void) { if (X8) { cpu.Y = (cpu.Y - 1) & 0xFF; nz8((uint8_t)cpu.Y); } else { cpu.Y--; nz16(cpu.Y); } }
static inline void op_rep(uint8_t m) { cpu.P &= (uint8_t)~m; fix_p(); }
static inline void op_sep(uint8_t m) { cpu.P |= m; fix_p(); }
static inline void op_xce(void)
{
    int c = cpu.P & FC;
    setf(FC, cpu.E);
    cpu.E = (uint8_t)c;
    if (cpu.E) { cpu.S = 0x100 | (cpu.S & 0xFF); }
    fix_p();
}
static inline void op_pha(void) { if (M8) push8((uint8_t)cpu.A); else push16(cpu.A); }
static inline void op_phx(void) { if (X8) push8((uint8_t)cpu.X); else push16(cpu.X); }
static inline void op_phy(void) { if (X8) push8((uint8_t)cpu.Y); else push16(cpu.Y); }
static inline void op_pla(void) { if (M8) { uint8_t v = pull8(); cpu.A = (cpu.A & 0xFF00) | v; nz8(v); } else { cpu.A = pull16(); nz16(cpu.A); } }
static inline void op_plx(void) { if (X8) { cpu.X = pull8(); nz8((uint8_t)cpu.X); } else { cpu.X = pull16(); nz16(cpu.X); } }
static inline void op_ply(void) { if (X8) { cpu.Y = pull8(); nz8((uint8_t)cpu.Y); } else { cpu.Y = pull16(); nz16(cpu.Y); } }
static inline void op_plp(void) { cpu.P = pull8(); fix_p(); }
static inline void op_plb(void) { cpu.DB = pull8(); nz8(cpu.DB); }
static inline void op_pld(void) { cpu.D = pull16(); nz16(cpu.D); }

/* block moves: run the whole move at once (A+1 bytes) */
static inline void op_mvn(uint8_t dst, uint8_t src)
{
    cpu.DB = dst;
    do {
        wr8((uint32_t)dst << 16 | cpu.Y, rd8((uint32_t)src << 16 | cpu.X));
        if (X8) { cpu.X = (cpu.X + 1) & 0xFF; cpu.Y = (cpu.Y + 1) & 0xFF; } else { cpu.X++; cpu.Y++; }
    } while (cpu.A-- != 0);
}
static inline void op_mvp(uint8_t dst, uint8_t src)
{
    cpu.DB = dst;
    do {
        wr8((uint32_t)dst << 16 | cpu.Y, rd8((uint32_t)src << 16 | cpu.X));
        if (X8) { cpu.X = (cpu.X - 1) & 0xFF; cpu.Y = (cpu.Y - 1) & 0xFF; } else { cpu.X--; cpu.Y--; }
    } while (cpu.A-- != 0);
}

/* -------------------------------------------------- control flow support */
typedef void (*fn_t)(void);
fn_t rt_lookup(uint32_t addr);              /* generated dispatch table */
void rt_dispatch(uint32_t addr);            /* call by address (indirect jumps) */
void rt_unknown(uint32_t addr, uint32_t from);
void rt_hw_event(void);                     /* scanline / vblank / NMI */

/* Shadow call stack: the return address each translated call expects.
 * An RTS/RTL that does not go back to the innermost caller is really a jump
 * (the game pushes addresses and "returns" to them); it is dispatched in
 * place instead of unwinding C frames that the game still intends to use. */
#define SHADOW_MAX 1024
extern uint32_t g_shadow[SHADOW_MAX];
extern int g_shadow_sp;
#define SHADOW_PUSH(a) do { if (g_shadow_sp < SHADOW_MAX) g_shadow[g_shadow_sp] = (a); g_shadow_sp++; } while (0)
#define SHADOW_POP()   do { if (g_shadow_sp > 0) g_shadow_sp--; } while (0)
void rt_return(uint32_t target);
void eb_hook_oam_xhigh(void);       /* widescreen.c */
void eb_hook(uint32_t id);          /* game_hooks.c: the translator's other hooks (hooks.h) */
extern int g_eb_max_level;          /* game_hooks.c: 99, or 255 in New Game+ (common/levels.h) */
extern int (*g_eb_logos_done)(int skipped);   /* game_hooks.c: the frontend's splash after the game's logos */
extern int (*g_eb_goods)(int what, int a, int x);   /* game_hooks.c: the second page of goods (eb_items.h, ei_bag_hook) */
extern uint32_t (*g_eb_rematch)(int what, uint32_t a);   /* game_hooks.c: boss rematches (frontend/rematch.c) */
void rt_wait_interrupt(void);               /* WAI */
void rt_stop(uint32_t at);                  /* STP / BRK / COP */

/* optional tracing of routine entries (development builds) */
#ifdef EB_TRACE
void rt_trace_enter(uint32_t addr);
#define RT_ENTER(a) rt_trace_enter(a)
#else
#define RT_ENTER(a) ((void)0)
#endif

#define TICK(n) do { g_cycles += (n); if (g_cycles >= g_next_event) rt_hw_event(); } while (0)

#ifdef __cplusplus
}
#endif
#endif
