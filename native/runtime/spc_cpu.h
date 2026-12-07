/* Native runtime for the translated SPC700 sound driver.
 *
 * tools/native/recomp_spc.py translates the game's sound driver into one C
 * function (spc_exec) built from these operations. It runs until its cycle
 * budget is used, saves its position and returns, so the sound processor
 * can be advanced in step with the main CPU. No SPC700 instructions are
 * decoded at runtime.
 */
#ifndef EB_SPC_CPU_H
#define EB_SPC_CPU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t  a, x, y, sp, psw;
    uint16_t pc;
    uint64_t cyc;          /* cycles executed since power on */
    uint64_t target;       /* run until cyc reaches this */
    int      halted;       /* SLEEP/STOP or unknown code */
    int      running;      /* translated driver is in control (not the IPL loader) */
} spc_t;

extern spc_t spc;
extern uint8_t g_aram[0x10000];

uint8_t spc_io_read(uint16_t a);
void    spc_io_write(uint16_t a, uint8_t v);
void    spc_unknown(uint16_t pc);
void    spc_enter_ipl(void);

enum { SN = 0x80, SV = 0x40, SP_ = 0x20, SB = 0x10, SH = 0x08, SI = 0x04, SZ = 0x02, SC = 0x01 };

static inline uint8_t srd(uint16_t a) { return (a >= 0xF0 && a <= 0xFF) ? spc_io_read(a) : g_aram[a]; }
static inline void swr(uint16_t a, uint8_t v) { if (a >= 0xF0 && a <= 0xFF) spc_io_write(a, v); else g_aram[a] = v; }
static inline uint16_t srd16(uint16_t a) { return (uint16_t)(srd(a) | srd((uint16_t)(a + 1)) << 8); }

#define SDP(o)   ((uint16_t)(((spc.psw & SP_) ? 0x100 : 0) | ((o) & 0xFF)))
/* word in direct page: high byte wraps within the page */
static inline uint16_t sdp16(uint8_t o) { return (uint16_t)(srd(SDP(o)) | srd(SDP((uint8_t)(o + 1))) << 8); }
static inline void swdp16(uint8_t o, uint16_t v) { swr(SDP(o), (uint8_t)v); swr(SDP((uint8_t)(o + 1)), (uint8_t)(v >> 8)); }

static inline void sflag(uint8_t f, int on) { spc.psw = (uint8_t)(on ? (spc.psw | f) : (spc.psw & ~f)); }
static inline uint8_t snz(uint8_t v) { sflag(SN, v & 0x80); sflag(SZ, v == 0); return v; }

static inline void spush(uint8_t v) { g_aram[0x100 | spc.sp] = v; spc.sp--; }
static inline uint8_t spop(void) { spc.sp++; return g_aram[0x100 | spc.sp]; }
static inline void spush16(uint16_t v) { spush((uint8_t)(v >> 8)); spush((uint8_t)v); }
static inline uint16_t spop16(void) { uint8_t lo = spop(); return (uint16_t)(lo | spop() << 8); }

/* ALU */
static inline uint8_t s_or(uint8_t a, uint8_t b)  { return snz(a | b); }
static inline uint8_t s_and(uint8_t a, uint8_t b) { return snz(a & b); }
static inline uint8_t s_eor(uint8_t a, uint8_t b) { return snz(a ^ b); }
static inline void    s_cmp(uint8_t a, uint8_t b) { int r = a - b; sflag(SC, r >= 0); snz((uint8_t)r); }
static inline uint8_t s_adc(uint8_t a, uint8_t b)
{
    int c = spc.psw & SC;
    int r = a + b + c;
    sflag(SV, (~(a ^ b) & (a ^ r) & 0x80) != 0);
    sflag(SH, ((a & 0x0F) + (b & 0x0F) + c) > 0x0F);
    sflag(SC, r > 0xFF);
    return snz((uint8_t)r);
}
static inline uint8_t s_sbc(uint8_t a, uint8_t b) { return s_adc(a, (uint8_t)~b); }

static inline uint8_t s_asl(uint8_t v) { sflag(SC, v & 0x80); return snz((uint8_t)(v << 1)); }
static inline uint8_t s_lsr(uint8_t v) { sflag(SC, v & 1); return snz((uint8_t)(v >> 1)); }
static inline uint8_t s_rol(uint8_t v) { int c = spc.psw & SC; sflag(SC, v & 0x80); return snz((uint8_t)((v << 1) | c)); }
static inline uint8_t s_ror(uint8_t v) { int c = spc.psw & SC; sflag(SC, v & 1); return snz((uint8_t)((v >> 1) | (c << 7))); }
static inline uint8_t s_inc(uint8_t v) { return snz((uint8_t)(v + 1)); }
static inline uint8_t s_dec(uint8_t v) { return snz((uint8_t)(v - 1)); }

/* 16-bit YA operations */
#define SYA ((uint16_t)(spc.y << 8 | spc.a))
static inline void s_setya(uint16_t v) { spc.a = (uint8_t)v; spc.y = (uint8_t)(v >> 8); sflag(SN, v & 0x8000); sflag(SZ, v == 0); }
static inline void s_addw(uint16_t b)
{
    uint16_t a = SYA;
    uint32_t r = (uint32_t)a + b;
    sflag(SC, r > 0xFFFF);
    sflag(SV, (~(a ^ b) & (a ^ r) & 0x8000) != 0);
    sflag(SH, ((a & 0x0FFF) + (b & 0x0FFF)) > 0x0FFF);
    s_setya((uint16_t)r);
}
static inline void s_subw(uint16_t b)
{
    uint16_t a = SYA;
    int32_t r = (int32_t)a - b;
    sflag(SC, r >= 0);
    sflag(SV, ((a ^ b) & (a ^ (uint16_t)r) & 0x8000) != 0);
    sflag(SH, ((a & 0x0FFF) - (b & 0x0FFF)) >= 0);
    s_setya((uint16_t)r);
}
static inline void s_cmpw(uint16_t b) { int32_t r = (int32_t)SYA - b; sflag(SC, r >= 0); sflag(SN, r & 0x8000); sflag(SZ, (uint16_t)r == 0); }
static inline void s_mul(void) { uint16_t r = (uint16_t)(spc.y * spc.a); spc.a = (uint8_t)r; spc.y = (uint8_t)(r >> 8); snz(spc.y); }
static inline void s_div(void)
{
    /* YA / X -> A quotient, Y remainder, with the chip's overflow behaviour */
    uint16_t ya = SYA;
    uint8_t x = spc.x;
    sflag(SH, (x & 0x0F) <= (spc.y & 0x0F));
    if (spc.y < (uint16_t)x << 1) {
        sflag(SV, spc.y >= x);
        if (x) { spc.a = (uint8_t)(ya / x); spc.y = (uint8_t)(ya % x); }
        else { spc.a = 0xFF; spc.y = (uint8_t)ya; }
    } else {
        sflag(SV, 1);
        uint32_t q = 255 - (ya - (x << 9)) / (256 - x);
        uint32_t r = x + (ya - (x << 9)) % (256 - x);
        spc.a = (uint8_t)q; spc.y = (uint8_t)r;
    }
    snz(spc.a);
}
static inline void s_daa(void)
{
    if ((spc.psw & SC) || spc.a > 0x99) { spc.a += 0x60; sflag(SC, 1); }
    if ((spc.psw & SH) || (spc.a & 0x0F) > 9) spc.a += 0x06;
    snz(spc.a);
}
static inline void s_das(void)
{
    if (!(spc.psw & SC) || spc.a > 0x99) { spc.a -= 0x60; sflag(SC, 0); }
    if (!(spc.psw & SH) || (spc.a & 0x0F) > 9) spc.a -= 0x06;
    snz(spc.a);
}

/* memory bit (13-bit address + 3-bit index) */
static inline int s_mbit(uint16_t m) { return (srd(m & 0x1FFF) >> (m >> 13)) & 1; }
static inline void s_set_mbit(uint16_t m, int v)
{
    uint16_t a = m & 0x1FFF; uint8_t b = (uint8_t)(1 << (m >> 13));
    uint8_t x = srd(a);
    swr(a, v ? (uint8_t)(x | b) : (uint8_t)(x & ~b));
}

#define SPC_TICK(n) (spc.cyc += (n))
/* yield when the budget is used; resume at t next time */
#define SPC_GOTO(t, lbl) do { if (spc.cyc >= spc.target) { spc.pc = (t); return; } goto lbl; } while (0)

void spc_exec(void);   /* generated */

#ifdef __cplusplus
}
#endif
#endif
