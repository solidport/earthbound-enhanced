/* Helpers for game code built on the device (self-building engine, phase B).
 *
 * The machine-code back ends (native/translator/mc_*.c) turn each game
 * instruction into a call to one of these functions with its operand as an
 * argument, plus native branches and calls for control flow. Every helper is
 * exactly the statement the C translator would write for that instruction,
 * built from the same cpu65.h operations, so both kinds of game code behave
 * the same. Looked up by name when the code is generated (jit_helper).
 */
#include "cpu65.h"
#include "jit_rt.h"

uint32_t rt_canon(uint32_t a);   /* snes_hw.c */

#include <stdlib.h>
#include <string.h>

/* effective addresses, as tools/native/recomp65.py ea_expr() writes them */
#define EA_dp(o)    (uint16_t)(cpu.D + (o))
#define EA_dpx(o)   (uint16_t)(cpu.D + (o) + cpu.X)
#define EA_dpy(o)   (uint16_t)(cpu.D + (o) + cpu.Y)
#define EA_idp(o)   ((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + (o))))
#define EA_idpx(o)  ((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + (o) + cpu.X)))
#define EA_idpy(o)  (((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + (o)))) + cpu.Y)
#define EA_ildp(o)  rd24b0((uint16_t)(cpu.D + (o)))
#define EA_ildpy(o) (rd24b0((uint16_t)(cpu.D + (o))) + cpu.Y)
#define EA_sr(o)    (uint16_t)(cpu.S + (o))
#define EA_isry(o)  (((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.S + (o)))) + cpu.Y)
#define EA_abs(o)   ((uint32_t)cpu.DB << 16 | (o))
#define EA_absx(o)  (((uint32_t)cpu.DB << 16 | (o)) + cpu.X)
#define EA_absy(o)  (((uint32_t)cpu.DB << 16 | (o)) + cpu.Y)
#define EA_long(o)  (o)
#define EA_longx(o) ((o) + cpu.X)

#define MH(op, mode) static void m_##op##_##mode(uint32_t o, uint32_t u) { (void)u; op_##op(EA_##mode(o)); }
#define ALLMODES(op) MH(op, dp) MH(op, dpx) MH(op, dpy) MH(op, idp) MH(op, idpx) MH(op, idpy) MH(op, ildp) \
    MH(op, ildpy) MH(op, sr) MH(op, isry) MH(op, abs) MH(op, absx) MH(op, absy) MH(op, long) MH(op, longx)
ALLMODES(lda) ALLMODES(ldx) ALLMODES(ldy) ALLMODES(sta) ALLMODES(stx) ALLMODES(sty) ALLMODES(stz)
ALLMODES(ora) ALLMODES(and) ALLMODES(eor) ALLMODES(adc) ALLMODES(sbc) ALLMODES(cmp) ALLMODES(cpx)
ALLMODES(cpy) ALLMODES(bit) ALLMODES(inc) ALLMODES(dec) ALLMODES(asl) ALLMODES(lsr) ALLMODES(rol)
ALLMODES(ror) ALLMODES(tsb) ALLMODES(trb)

/* immediates */
#ifdef JT_WIDTH
/* debug audit: an immediate read at the wrong register width (a code map
 * mistake) is reported once per address */
#include <stdio.h>
static void width_check(uint32_t a, int want8, int is8)
{
    static uint32_t seen[512]; static int n;
    if (!want8 == !is8) return;
    for (int i = 0; i < n; i++) if (seen[i] == a) return;
    if (n < 512) seen[n++] = a;
    fprintf(stderr, "WIDTH %06X read as %s-bit, runs %s-bit\n", (unsigned)a, want8 ? "8" : "16", is8 ? "8" : "16");
}
#define WM(w) width_check(u, (w) == 8, M8)
#define WX(w) width_check(u, (w) == 8, X8)
#else
#define WM(w) ((void)0)
#define WX(w) ((void)0)
#endif
#define IH(name, stmt) static void i_##name(uint32_t o, uint32_t u) { (void)u; stmt; }
IH(ora8, WM(8); alu_ora8(o)) IH(ora16, WM(16); alu_ora16(o)) IH(and8, WM(8); alu_and8(o)) IH(and16, WM(16); alu_and16(o))
IH(eor8, WM(8); alu_eor8(o)) IH(eor16, WM(16); alu_eor16(o)) IH(adc8, WM(8); alu_adc8(o)) IH(adc16, WM(16); alu_adc16(o))
IH(sbc8, WM(8); alu_sbc8(o)) IH(sbc16, WM(16); alu_sbc16(o))
IH(lda8, WM(8); imm_lda8(o)) IH(lda16, WM(16); imm_lda16(o)) IH(ldx8, WX(8); imm_ldx8(o)) IH(ldx16, WX(16); imm_ldx16(o))
IH(ldy8, WX(8); imm_ldy8(o)) IH(ldy16, WX(16); imm_ldy16(o))
IH(cmp8, WM(8); cmp8((uint8_t)cpu.A, o)) IH(cmp16, WM(16); cmp16((uint16_t)cpu.A, o))
IH(cpx8, WX(8); cmp8((uint8_t)cpu.X, o)) IH(cpx16, WX(16); cmp16((uint16_t)cpu.X, o))
IH(cpy8, WX(8); cmp8((uint8_t)cpu.Y, o)) IH(cpy16, WX(16); cmp16((uint16_t)cpu.Y, o))
IH(bit8, WM(8); bit8(o, 1)) IH(bit16, WM(16); bit16(o, 1))

/* no operand */
#define SH(name, stmt) static void s_##name(uint32_t o, uint32_t u) { (void)o; (void)u; stmt; }
SH(clc, cpu.P &= ~FC) SH(sec, cpu.P |= FC) SH(cli, cpu.P &= ~FI) SH(sei, cpu.P |= FI)
SH(clv, cpu.P &= ~FV) SH(cld, cpu.P &= ~FD) SH(sed, cpu.P |= FD)
SH(tax, op_tax()) SH(tay, op_tay()) SH(txa, op_txa()) SH(tya, op_tya()) SH(txs, op_txs()) SH(tsx, op_tsx())
SH(txy, op_txy()) SH(tyx, op_tyx()) SH(tcd, op_tcd()) SH(tdc, op_tdc()) SH(tcs, op_tcs()) SH(tsc, op_tsc())
SH(inx, op_inx()) SH(iny, op_iny()) SH(dex, op_dex()) SH(dey, op_dey()) SH(xba, op_xba()) SH(xce, op_xce())
SH(pha, op_pha()) SH(pla, op_pla()) SH(phx, op_phx()) SH(plx, op_plx()) SH(phy, op_phy()) SH(ply, op_ply())
SH(php, push8(cpu.P)) SH(plp, op_plp()) SH(phb, push8(cpu.DB)) SH(plb, op_plb()) SH(phd, push16(cpu.D))
SH(pld, op_pld()) SH(phk, push8(cpu.PB)) SH(wai, rt_wait_interrupt())
SH(acc_inc, acc_inc()) SH(acc_dec, acc_dec()) SH(acc_asl, acc_asl()) SH(acc_lsr, acc_lsr())
SH(acc_rol, acc_rol()) SH(acc_ror, acc_ror())
SH(hook_oam, eb_hook_oam_xhigh())
static void s_hook(uint32_t o, uint32_t u) { (void)u; eb_hook(o); }
SH(tick, TICK(3))
SH(rts, { uint16_t r = pull16(); rt_return(rt_canon((uint32_t)cpu.PB << 16 | (uint16_t)(r + 1))); })
SH(rtl, { uint16_t r = pull16(); cpu.PB = pull8(); rt_return(rt_canon((uint32_t)cpu.PB << 16 | (uint16_t)(r + 1))); })
SH(rti, { cpu.P = pull8(); fix_p(); uint16_t r = pull16(); if (!cpu.E) cpu.PB = pull8(); g_ret = rt_canon((uint32_t)cpu.PB << 16 | r); })

/* one operand */
static void o_rep(uint32_t o, uint32_t u) { (void)u; op_rep((uint8_t)o); }
static void o_sep(uint32_t o, uint32_t u) { (void)u; op_sep((uint8_t)o); }
static void o_mvn(uint32_t o, uint32_t u) { (void)u; op_mvn((uint8_t)(o & 0xFF), (uint8_t)(o >> 8)); }
static void o_mvp(uint32_t o, uint32_t u) { (void)u; op_mvp((uint8_t)(o & 0xFF), (uint8_t)(o >> 8)); }
static void o_push16(uint32_t o, uint32_t u) { (void)u; push16((uint16_t)o); }
static void o_pei(uint32_t o, uint32_t u) { (void)u; push16(rd16b0((uint16_t)(cpu.D + o))); }
static void o_set_pb(uint32_t o, uint32_t u) { (void)u; cpu.PB = (uint8_t)o; }
static void o_dispatch(uint32_t o, uint32_t u) { (void)u; rt_dispatch(o); }
static void o_stop(uint32_t o, uint32_t u) { (void)u; rt_stop(o); }
static void o_unknown(uint32_t o, uint32_t u) { rt_unknown(o, u); }
static void o_jmp_ind(uint32_t o, uint32_t u) { (void)u; rt_dispatch((uint32_t)cpu.PB << 16 | rd16(o)); }
static void o_jmp_indx(uint32_t o, uint32_t u) { (void)u; rt_dispatch((uint32_t)cpu.PB << 16 | rd16((uint32_t)cpu.PB << 16 | (uint16_t)(o + cpu.X))); }
static void o_jml_indl(uint32_t o, uint32_t u) { (void)u; uint32_t t = rd16(o) | (uint32_t)rd8((o + 2) & 0xFFFF) << 16; cpu.PB = (uint8_t)(t >> 16); rt_dispatch(t); }
static void o_jsr_indx(uint32_t o, uint32_t u) { (void)u; rt_dispatch((uint32_t)cpu.PB << 16 | rd16((uint32_t)cpu.PB << 16 | (uint16_t)(o + cpu.X))); }
/* calls: before (return address on the game's stack + shadow stack) and after */
static void c_jsr_pre(uint32_t ret, uint32_t nxt) { push16((uint16_t)ret); SHADOW_PUSH(nxt); }
static void c_jsl_pre(uint32_t ret_pb, uint32_t nxt) { push8(cpu.PB); push16((uint16_t)ret_pb); cpu.PB = (uint8_t)(ret_pb >> 16); SHADOW_PUSH(nxt); }
static int c_post(uint32_t nxt, uint32_t u) { (void)u; SHADOW_POP(); return g_ret != nxt; }

typedef struct { const char *name; const void *fn; } helper_t;
#define M(op) { "m_" #op "_dp", (const void *)m_##op##_dp }, { "m_" #op "_dpx", (const void *)m_##op##_dpx }, \
    { "m_" #op "_dpy", (const void *)m_##op##_dpy }, { "m_" #op "_idp", (const void *)m_##op##_idp }, \
    { "m_" #op "_idpx", (const void *)m_##op##_idpx }, { "m_" #op "_idpy", (const void *)m_##op##_idpy }, \
    { "m_" #op "_ildp", (const void *)m_##op##_ildp }, { "m_" #op "_ildpy", (const void *)m_##op##_ildpy }, \
    { "m_" #op "_sr", (const void *)m_##op##_sr }, { "m_" #op "_isry", (const void *)m_##op##_isry }, \
    { "m_" #op "_abs", (const void *)m_##op##_abs }, { "m_" #op "_absx", (const void *)m_##op##_absx }, \
    { "m_" #op "_absy", (const void *)m_##op##_absy }, { "m_" #op "_long", (const void *)m_##op##_long }, \
    { "m_" #op "_longx", (const void *)m_##op##_longx }
#define F(prefix, n) { #prefix "_" #n, (const void *)prefix##_##n }
static helper_t helpers[] = {
    M(lda), M(ldx), M(ldy), M(sta), M(stx), M(sty), M(stz), M(ora), M(and), M(eor), M(adc), M(sbc), M(cmp),
    M(cpx), M(cpy), M(bit), M(inc), M(dec), M(asl), M(lsr), M(rol), M(ror), M(tsb), M(trb),
    F(i, ora8), F(i, ora16), F(i, and8), F(i, and16), F(i, eor8), F(i, eor16), F(i, adc8), F(i, adc16),
    F(i, sbc8), F(i, sbc16), F(i, lda8), F(i, lda16), F(i, ldx8), F(i, ldx16), F(i, ldy8), F(i, ldy16),
    F(i, cmp8), F(i, cmp16), F(i, cpx8), F(i, cpx16), F(i, cpy8), F(i, cpy16), F(i, bit8), F(i, bit16),
    F(s, clc), F(s, sec), F(s, cli), F(s, sei), F(s, clv), F(s, cld), F(s, sed), F(s, tax), F(s, tay), F(s, txa),
    F(s, tya), F(s, txs), F(s, tsx), F(s, txy), F(s, tyx), F(s, tcd), F(s, tdc), F(s, tcs), F(s, tsc), F(s, inx),
    F(s, iny), F(s, dex), F(s, dey), F(s, xba), F(s, xce), F(s, pha), F(s, pla), F(s, phx), F(s, plx), F(s, phy),
    F(s, ply), F(s, php), F(s, plp), F(s, phb), F(s, plb), F(s, phd), F(s, pld), F(s, phk), F(s, wai),
    F(s, acc_inc), F(s, acc_dec), F(s, acc_asl), F(s, acc_lsr), F(s, acc_rol), F(s, acc_ror), F(s, hook_oam), F(s, hook),
    F(s, tick), F(s, rts), F(s, rtl), F(s, rti),
    F(o, rep), F(o, sep), F(o, mvn), F(o, mvp), F(o, push16), F(o, pei), F(o, set_pb), F(o, dispatch), F(o, stop),
    F(o, unknown), F(o, jmp_ind), F(o, jmp_indx), F(o, jml_indl), F(o, jsr_indx),
    F(c, jsr_pre), F(c, jsl_pre), F(c, post),
};
#define NHELPERS (sizeof helpers / sizeof helpers[0])

static int by_name(const void *a, const void *b) { return strcmp(((const helper_t *)a)->name, ((const helper_t *)b)->name); }

const void *jit_spc_control_helper(const char *name);   /* jit_spc_rt.c */

const void *jit_helper(const char *name)
{
    static int sorted;
    if (!sorted) { qsort(helpers, NHELPERS, sizeof helpers[0], by_name); sorted = 1; }
    if (name[0] == 's' && name[1] == 'p' && name[2] == '_') return jit_spc_control_helper(name);
    helper_t key = { name, NULL };
    const helper_t *h = bsearch(&key, helpers, NHELPERS, sizeof helpers[0], by_name);
    return h ? h->fn : NULL;
}

const void *jit_cpu_p(void) { return &cpu.P; }
