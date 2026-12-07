/* SPC700 sound driver -> C, the same translation as
 * tools/native/recomp_spc.py (byte-identical output). Needs only the ROM. */
#include "translator.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PACK1 0x260000
#define ENTRY 0x0500

typedef struct {
    uint8_t img[0x10000];
    uint16_t lo, hi;                  /* the driver's code block */
    uint8_t has[0x10000];             /* instruction starts here */
    uint8_t extra[0x10000];           /* table target */
} gen_t;

static int is(const char *a, const char *b) { return strcmp(a, b) == 0; }
static int s8(int v) { return v >= 0x80 ? v - 0x100 : v; }
static uint8_t B(const gen_t *g, unsigned a) { return g->img[a & 0xFFFF]; }
static int in_code(const gen_t *g, unsigned a) { return g->lo <= a && a < g->hi; }

static const char *const CONDN[8] = { "BPL", "BMI", "BVC", "BVS", "BCC", "BCS", "BNE", "BEQ" };
static const char *const CONDC[8] = { "!(spc.psw & SN)", "(spc.psw & SN)", "!(spc.psw & SV)", "(spc.psw & SV)",
                                      "!(spc.psw & SC)", "(spc.psw & SC)", "!(spc.psw & SZ)", "(spc.psw & SZ)" };
static int cond_index(const char *mn) { for (int i = 0; i < 8; i++) if (is(mn, CONDN[i])) return i; return -1; }

static void discover(gen_t *g, unsigned *work, int nw)
{
    while (nw) {
        unsigned a = work[--nw];
        while (!g->has[a] && in_code(g, a)) {
            const opspc_t *op = &tr_opsspc[B(g, a)];
            g->has[a] = 1;
            uint8_t o1 = B(g, a + 1), o2 = B(g, a + 2);
            unsigned absv = o1 | o2 << 8;
            unsigned nxt = (a + op->len) & 0xFFFF;
            const char *mn = op->mn, *mode = op->mode;
            if (cond_index(mn) >= 0 || is(mn, "BRA")) work[nw++] = (unsigned)(a + 2 + s8(o1)) & 0xFFFF;
            else if (is(mn, "BBS") || is(mn, "BBC") || is(mn, "CBNE") || (is(mn, "DBNZ") && is(mode, "dp_rel")))
                work[nw++] = (unsigned)(a + 3 + s8(o2)) & 0xFFFF;
            else if (is(mn, "DBNZ")) work[nw++] = (unsigned)(a + 2 + s8(o1)) & 0xFFFF;
            else if ((is(mn, "JMP") || is(mn, "CALL")) && is(mode, "abs")) work[nw++] = absv;
            else if (is(mn, "JMP") && is(mode, "iabsx")) {
                for (int k = 0; k < 128; k++) {
                    unsigned t = B(g, absv + 2 * k) | B(g, absv + 2 * k + 1) << 8;
                    if (!in_code(g, t)) break;
                    work[nw++] = t;
                    g->extra[t] = 1;
                }
            }
            if (is(mn, "JMP") || is(mn, "RET") || is(mn, "RETI") || is(mn, "BRA") || is(mn, "STOP") || is(mn, "SLEEP") || is(mn, "BRK"))
                break;
            a = nxt;
        }
    }
}

static int scan_tables(gen_t *g, unsigned *work)
{
    static uint8_t covered[0x10000], found[0x10000];
    memset(covered, 0, sizeof covered);
    memset(found, 0, sizeof found);
    for (unsigned a = 0; a < 0x10000; a++)
        if (g->has[a]) for (int i = 0; i < tr_opsspc[B(g, a)].len; i++) covered[(a + i) & 0xFFFF] = 1;
    unsigned a = g->lo;
    while (a + 6 <= g->hi) {
        unsigned run[0x8000];
        int n = 0;
        unsigned p = a;
        while (p + 2 <= g->hi && !covered[p] && !covered[p + 1]) {
            unsigned t = g->img[p] | g->img[p + 1] << 8;
            if (!in_code(g, t)) break;
            run[n++] = t;
            p += 2;
        }
        if (n >= 3) { for (int i = 0; i < n; i++) found[run[i]] = 1; a = p; }
        else a++;
    }
    int nw = 0;
    for (unsigned t = 0; t < 0x10000; t++)
        if (found[t]) { g->extra[t] = 1; if (!g->has[t]) work[nw++] = t; }
    return nw;
}

static void go(const gen_t *g, unsigned t, char *b, size_t n)
{
    if (g->has[t & 0xFFFF]) snprintf(b, n, "SPC_GOTO(0x%04X, S_%04X);", t, t);
    else snprintf(b, n, "spc.pc = 0x%04X; goto dispatch;", t);
}

static int lookup(const char *const (*tab)[2], int n, const char *key, const char **val)
{
    for (int i = 0; i < n; i++) if (is(tab[i][0], key)) { *val = tab[i][1]; return 1; }
    return 0;
}

static int emit(const gen_t *g, unsigned a, char *c, size_t cn)
{
    const opspc_t *op = &tr_opsspc[B(g, a)];
    const char *mn = op->mn, *mode = op->mode;
    unsigned o1 = B(g, a + 1), o2 = B(g, a + 2), absv = o1 | o2 << 8, nxt = (a + op->len) & 0xFFFF;
    char tick[24], t1[128], t2[128], t3[128];
    snprintf(tick, sizeof tick, "SPC_TICK(%d);", op->cycles);
    /* operand forms that read memory into A */
    const char *addr_k[8] = { "A_dp", "A_abs", "A_ix", "A_idpx", "A_dpx", "A_absx", "A_absy", "A_idpy" };
    char addr_v[8][64];
    snprintf(addr_v[0], 64, "SDP(0x%02X)", o1);
    snprintf(addr_v[1], 64, "0x%04X", absv);
    snprintf(addr_v[2], 64, "SDP(spc.x)");
    snprintf(addr_v[3], 64, "sdp16((uint8_t)(0x%02X + spc.x))", o1);
    snprintf(addr_v[4], 64, "SDP((uint8_t)(0x%02X + spc.x))", o1);
    snprintf(addr_v[5], 64, "(uint16_t)(0x%04X + spc.x)", absv);
    snprintf(addr_v[6], 64, "(uint16_t)(0x%04X + spc.y)", absv);
    snprintf(addr_v[7], 64, "(uint16_t)(sdp16(0x%02X) + spc.y)", o1);
    int ai = -1;
    for (int i = 0; i < 8; i++) if (is(mode, addr_k[i])) ai = i;
    static const char *const ALU[][2] = { { "OR", "s_or" }, { "AND", "s_and" }, { "EOR", "s_eor" }, { "ADC", "s_adc" }, { "SBC", "s_sbc" } };
    const char *alu = NULL;
    int is_alu = lookup(ALU, 5, mn, &alu);
    if (is_alu || is(mn, "CMP")) {
        const char *v = NULL;
        if (is(mode, "A_imm")) { snprintf(t1, sizeof t1, "0x%02X", o1); v = t1; }
        else if (ai >= 0) { snprintf(t1, sizeof t1, "srd(%s)", addr_v[ai]); v = t1; }
        if (v) {
            if (is(mn, "CMP")) snprintf(c, cn, "%s s_cmp(spc.a, %s);", tick, v);
            else snprintf(c, cn, "%s spc.a = %s(spc.a, %s);", tick, alu, v);
            return 0;
        }
        if (is(mode, "dp_dp") || is(mode, "dp_imm") || is(mode, "ix_iy")) {
            if (is(mode, "dp_dp")) { snprintf(t1, sizeof t1, "srd(SDP(0x%02X))", o1); snprintf(t2, sizeof t2, "SDP(0x%02X)", o2); }
            else if (is(mode, "dp_imm")) { snprintf(t1, sizeof t1, "0x%02X", o1); snprintf(t2, sizeof t2, "SDP(0x%02X)", o2); }
            else { snprintf(t1, sizeof t1, "srd(SDP(spc.y))"); snprintf(t2, sizeof t2, "SDP(spc.x)"); }
            if (is(mn, "CMP")) snprintf(c, cn, "%s { uint8_t s_ = %s; s_cmp(srd(%s), s_); }", tick, t1, t2);
            else snprintf(c, cn, "%s { uint8_t s_ = %s; uint16_t d_ = %s; swr(d_, %s(srd(d_), s_)); }", tick, t1, t2, alu);
            return 0;
        }
        const char *reg = mode[0] == 'X' ? "spc.x" : mode[0] == 'Y' ? "spc.y" : NULL;
        const char *kind = mode + 2;
        if (!reg) return -1;
        if (is(kind, "imm")) snprintf(t1, sizeof t1, "0x%02X", o1);
        else if (is(kind, "dp")) snprintf(t1, sizeof t1, "srd(SDP(0x%02X))", o1);
        else if (is(kind, "abs")) snprintf(t1, sizeof t1, "srd(0x%04X)", absv);
        else return -1;
        snprintf(c, cn, "%s s_cmp(%s, %s);", tick, reg, t1);
        return 0;
    }
    if (is(mn, "MOV")) {
        if (ai >= 0) { snprintf(c, cn, "%s spc.a = snz(srd(%s));", tick, addr_v[ai]); return 0; }
        struct { const char *k, *r, *fmt; int arg; } loads[] = {
            { "A_imm", "a", "0x%02X", 1 }, { "X_imm", "x", "0x%02X", 1 }, { "Y_imm", "y", "0x%02X", 1 },
            { "X_dp", "x", "srd(SDP(0x%02X))", 1 }, { "X_dpy", "x", "srd(SDP((uint8_t)(0x%02X + spc.y)))", 1 },
            { "X_abs", "x", "srd(0x%04X)", 2 }, { "Y_dp", "y", "srd(SDP(0x%02X))", 1 },
            { "Y_dpx", "y", "srd(SDP((uint8_t)(0x%02X + spc.x)))", 1 }, { "Y_abs", "y", "srd(0x%04X)", 2 },
            { "X_A", "x", "spc.a", 0 }, { "A_X", "a", "spc.x", 0 }, { "A_Y", "a", "spc.y", 0 }, { "Y_A", "y", "spc.a", 0 },
            { "X_SP", "x", "spc.sp", 0 } };
        for (unsigned i = 0; i < sizeof loads / sizeof loads[0]; i++)
            if (is(mode, loads[i].k)) {
                snprintf(t1, sizeof t1, loads[i].fmt, loads[i].arg == 1 ? o1 : absv);
                snprintf(c, cn, "%s spc.%s = snz(%s);", tick, loads[i].r, t1);
                return 0;
            }
        struct { const char *k, *dfmt; int darg; const char *vfmt; int varg; } st[] = {
            { "dp_A", "SDP(0x%02X)", 1, "spc.a", 0 }, { "abs_A", "0x%04X", 3, "spc.a", 0 },
            { "ix_A", "SDP(spc.x)", 0, "spc.a", 0 }, { "idpx_A", "sdp16((uint8_t)(0x%02X + spc.x))", 1, "spc.a", 0 },
            { "dpx_A", "SDP((uint8_t)(0x%02X + spc.x))", 1, "spc.a", 0 },
            { "absx_A", "(uint16_t)(0x%04X + spc.x)", 3, "spc.a", 0 }, { "absy_A", "(uint16_t)(0x%04X + spc.y)", 3, "spc.a", 0 },
            { "idpy_A", "(uint16_t)(sdp16(0x%02X) + spc.y)", 1, "spc.a", 0 },
            { "dp_X", "SDP(0x%02X)", 1, "spc.x", 0 }, { "dpy_X", "SDP((uint8_t)(0x%02X + spc.y))", 1, "spc.x", 0 },
            { "abs_X", "0x%04X", 3, "spc.x", 0 }, { "dp_Y", "SDP(0x%02X)", 1, "spc.y", 0 },
            { "dpx_Y", "SDP((uint8_t)(0x%02X + spc.x))", 1, "spc.y", 0 }, { "abs_Y", "0x%04X", 3, "spc.y", 0 },
            { "dp_imm", "SDP(0x%02X)", 2, "0x%02X", 1 }, { "dp_dp", "SDP(0x%02X)", 2, "srd(SDP(0x%02X))", 1 } };
        for (unsigned i = 0; i < sizeof st / sizeof st[0]; i++)
            if (is(mode, st[i].k)) {
                unsigned dv = st[i].darg == 1 ? o1 : st[i].darg == 2 ? o2 : absv;
                snprintf(t1, sizeof t1, st[i].dfmt, dv);
                snprintf(t2, sizeof t2, st[i].vfmt, o1);
                snprintf(c, cn, "%s swr(%s, %s);", tick, t1, t2);
                return 0;
            }
        if (is(mode, "SP_X")) { snprintf(c, cn, "%s spc.sp = spc.x;", tick); return 0; }
        if (is(mode, "A_ixinc")) { snprintf(c, cn, "%s spc.a = snz(srd(SDP(spc.x))); spc.x++;", tick); return 0; }
        if (is(mode, "ixinc_A")) { snprintf(c, cn, "%s swr(SDP(spc.x), spc.a); spc.x++;", tick); return 0; }
    }
    if (is(mn, "ASL") || is(mn, "ROL") || is(mn, "LSR") || is(mn, "ROR") || is(mn, "INC") || is(mn, "DEC")) {
        char f[8];
        snprintf(f, sizeof f, "s_%c%c%c", mn[0] + 32, mn[1] + 32, mn[2] + 32);
        if (is(mode, "A") || is(mode, "X") || is(mode, "Y")) {
            char r = (char)(mode[0] + 32);
            snprintf(c, cn, "%s spc.%c = %s(spc.%c);", tick, r, f, r);
            return 0;
        }
        if (is(mode, "dp")) snprintf(t1, sizeof t1, "SDP(0x%02X)", o1);
        else if (is(mode, "abs")) snprintf(t1, sizeof t1, "0x%04X", absv);
        else if (is(mode, "dpx")) snprintf(t1, sizeof t1, "SDP((uint8_t)(0x%02X + spc.x))", o1);
        else return -1;
        snprintf(c, cn, "%s { uint16_t d_ = %s; swr(d_, %s(srd(d_))); }", tick, t1, f);
        return 0;
    }
    if (is(mn, "INCW") || is(mn, "DECW")) {
        snprintf(c, cn, "%s { uint16_t v_ = (uint16_t)(sdp16(0x%02X) %s 1); swdp16(0x%02X, v_); sflag(SN, v_ & 0x8000); sflag(SZ, v_ == 0); }",
                 tick, o1, is(mn, "INCW") ? "+" : "-", o1);
        return 0;
    }
    if (is(mn, "ADDW")) { snprintf(c, cn, "%s s_addw(sdp16(0x%02X));", tick, o1); return 0; }
    if (is(mn, "SUBW")) { snprintf(c, cn, "%s s_subw(sdp16(0x%02X));", tick, o1); return 0; }
    if (is(mn, "CMPW")) { snprintf(c, cn, "%s s_cmpw(sdp16(0x%02X));", tick, o1); return 0; }
    if (is(mn, "MOVW")) {
        if (is(mode, "YA_dp")) snprintf(c, cn, "%s s_setya(sdp16(0x%02X));", tick, o1);
        else snprintf(c, cn, "%s swdp16(0x%02X, SYA);", tick, o1);
        return 0;
    }
    if (is(mn, "SET1") || is(mn, "CLR1")) {
        int bit = mode[5] - '0';
        if (is(mn, "SET1")) snprintf(c, cn, "%s { uint16_t d_ = SDP(0x%02X); swr(d_, (uint8_t)(srd(d_) | 0x%02X)); }", tick, o1, 1 << bit);
        else snprintf(c, cn, "%s { uint16_t d_ = SDP(0x%02X); swr(d_, (uint8_t)(srd(d_) & 0x%02X)); }", tick, o1, 0xFF ^ (1 << bit));
        return 0;
    }
    if (is(mn, "TSET1") || is(mn, "TCLR1")) {
        snprintf(c, cn, "%s { uint8_t v_ = srd(0x%04X); snz((uint8_t)(spc.a - v_)); swr(0x%04X, %s); }", tick, absv, absv,
                 is(mn, "TSET1") ? "(uint8_t)(v_ | spc.a)" : "(uint8_t)(v_ & ~spc.a)");
        return 0;
    }
    if (is(mn, "OR1") || is(mn, "OR1N") || is(mn, "AND1") || is(mn, "AND1N") || is(mn, "EOR1") || is(mn, "MOV1") || is(mn, "NOT1")) {
        char m[16];
        snprintf(m, sizeof m, "0x%04X", absv);
        if (is(mn, "OR1")) snprintf(c, cn, "%s if (s_mbit(%s)) spc.psw |= SC;", tick, m);
        else if (is(mn, "OR1N")) snprintf(c, cn, "%s if (!s_mbit(%s)) spc.psw |= SC;", tick, m);
        else if (is(mn, "AND1")) snprintf(c, cn, "%s if (!s_mbit(%s)) spc.psw &= ~SC;", tick, m);
        else if (is(mn, "AND1N")) snprintf(c, cn, "%s if (s_mbit(%s)) spc.psw &= ~SC;", tick, m);
        else if (is(mn, "EOR1")) snprintf(c, cn, "%s if (s_mbit(%s)) spc.psw ^= SC;", tick, m);
        else if (is(mn, "NOT1")) snprintf(c, cn, "%s s_set_mbit(%s, !s_mbit(%s));", tick, m, m);
        else if (is(mode, "C_mbit")) snprintf(c, cn, "%s sflag(SC, s_mbit(%s));", tick, m);
        else snprintf(c, cn, "%s s_set_mbit(%s, spc.psw & SC);", tick, m);
        return 0;
    }
    if (is(mn, "PUSH") || is(mn, "POP")) {
        char r[4];
        if (is(mode, "PSW")) snprintf(r, sizeof r, "psw"); else { r[0] = (char)(mode[0] + 32); r[1] = 0; }
        if (is(mn, "PUSH")) snprintf(c, cn, "%s spush(spc.%s);", tick, r);
        else snprintf(c, cn, "%s spc.%s = spop();", tick, r);
        return 0;
    }
    static const char *const SIMPLE[][2] = {
        { "NOP", "" }, { "CLRP", "spc.psw &= ~SP_;" }, { "SETP", "spc.psw |= SP_;" }, { "CLRC", "spc.psw &= ~SC;" },
        { "SETC", "spc.psw |= SC;" }, { "EI", "spc.psw |= SI;" }, { "DI", "spc.psw &= ~SI;" },
        { "CLRV", "spc.psw &= ~(SV | SH);" }, { "NOTC", "spc.psw ^= SC;" }, { "MUL", "s_mul();" },
        { "DIV", "s_div();" }, { "DAA", "s_daa();" }, { "DAS", "s_das();" },
        { "XCN", "spc.a = snz((uint8_t)(spc.a >> 4 | spc.a << 4));" } };
    const char *sv;
    if (lookup(SIMPLE, sizeof SIMPLE / sizeof SIMPLE[0], mn, &sv)) { snprintf(c, cn, "%s %s", tick, sv); return 0; }
    int ci = cond_index(mn);
    if (ci >= 0) {
        go(g, (unsigned)(a + 2 + s8(o1)) & 0xFFFF, t1, sizeof t1);
        snprintf(c, cn, "%s if (%s) { SPC_TICK(2); %s }", tick, CONDC[ci], t1);
        return 0;
    }
    if (is(mn, "BRA")) { go(g, (unsigned)(a + 2 + s8(o1)) & 0xFFFF, t1, sizeof t1); snprintf(c, cn, "%s %s", tick, t1); return 0; }
    if (is(mn, "BBS") || is(mn, "BBC")) {
        int bit = mode[5] - '0';
        go(g, (unsigned)(a + 3 + s8(o2)) & 0xFFFF, t1, sizeof t1);
        snprintf(t2, sizeof t2, "%s(srd(SDP(0x%02X)) & 0x%02X)", is(mn, "BBC") ? "!" : "", o1, 1 << bit);
        snprintf(c, cn, "%s if (%s) { SPC_TICK(2); %s }", tick, t2, t1);
        return 0;
    }
    if (is(mn, "CBNE")) {
        go(g, (unsigned)(a + 3 + s8(o2)) & 0xFFFF, t1, sizeof t1);
        if (is(mode, "dp_rel")) snprintf(t2, sizeof t2, "SDP(0x%02X)", o1);
        else snprintf(t2, sizeof t2, "SDP((uint8_t)(0x%02X + spc.x))", o1);
        snprintf(c, cn, "%s if (spc.a != srd(%s)) { SPC_TICK(2); %s }", tick, t2, t1);
        return 0;
    }
    if (is(mn, "DBNZ")) {
        if (is(mode, "Y_rel")) {
            go(g, (unsigned)(a + 2 + s8(o1)) & 0xFFFF, t1, sizeof t1);
            snprintf(c, cn, "%s if (--spc.y) { SPC_TICK(2); %s }", tick, t1);
        } else {
            go(g, (unsigned)(a + 3 + s8(o2)) & 0xFFFF, t1, sizeof t1);
            snprintf(c, cn, "%s { uint16_t d_ = SDP(0x%02X); uint8_t v_ = (uint8_t)(srd(d_) - 1); swr(d_, v_); if (v_) { SPC_TICK(2); %s } }", tick, o1, t1);
        }
        return 0;
    }
    if (is(mn, "JMP") && is(mode, "abs")) { go(g, absv, t1, sizeof t1); snprintf(c, cn, "%s %s", tick, t1); return 0; }
    if (is(mn, "JMP")) { snprintf(c, cn, "%s spc.pc = srd16((uint16_t)(0x%04X + spc.x)); goto dispatch;", tick, absv); return 0; }
    if (is(mn, "CALL")) { go(g, absv, t1, sizeof t1); snprintf(c, cn, "%s spush16(0x%04X); %s", tick, nxt, t1); return 0; }
    if (is(mn, "TCALL")) { int n = atoi(mode + 5); snprintf(c, cn, "%s spush16(0x%04X); spc.pc = srd16(0x%04X); goto dispatch;", tick, nxt, 0xFFDE - 2 * n); return 0; }
    if (is(mn, "PCALL")) { snprintf(c, cn, "%s spush16(0x%04X); spc.pc = 0xFF%02X; goto dispatch;", tick, nxt, o1); return 0; }
    if (is(mn, "RET")) { snprintf(c, cn, "%s spc.pc = spop16(); goto dispatch;", tick); return 0; }
    if (is(mn, "RETI")) { snprintf(c, cn, "%s spc.psw = spop(); spc.pc = spop16(); goto dispatch;", tick); return 0; }
    if (is(mn, "BRK")) { snprintf(c, cn, "%s spush16(0x%04X); spush(spc.psw); spc.psw |= SB; spc.psw &= ~SI; spc.pc = srd16(0xFFDE); goto dispatch;", tick, nxt); return 0; }
    if (is(mn, "SLEEP") || is(mn, "STOP")) { snprintf(c, cn, "%s spc.halted = 1; spc.pc = 0x%04X; return;", tick, a); return 0; }
    (void)t3;
    return -1;
}

int tr_translate_spc(const uint8_t *rom, size_t rom_len, const tr_out_t *out)
{
    static gen_t g;
    static unsigned work[0x20000];
    char m[200];
    memset(&g, 0, sizeof g);
    /* load audio pack 1 into the sound processor's memory */
    size_t off = PACK1;
    int code_found = 0;
    char blocks[160] = "";
    for (;;) {
        if (off + 4 > rom_len) goto bad;
        unsigned n = rom[off] | rom[off + 1] << 8;
        if (n == 0) break;
        unsigned dest = rom[off + 2] | rom[off + 3] << 8;
        if (off + 4 + n > rom_len || dest + n > 0x10000) goto bad;
        memcpy(g.img + dest, rom + off + 4, n);
        size_t bl = strlen(blocks);
        snprintf(blocks + bl, sizeof blocks - bl, "%s%04X+%u", bl ? ", " : "", dest, n);
        if (dest == ENTRY && !code_found) { g.lo = (uint16_t)dest; g.hi = (uint16_t)(dest + n); code_found = 1; }
        off += 4 + n;
    }
    if (!code_found) goto bad;
    work[0] = ENTRY;
    discover(&g, work, 1);
    for (int i = 0; i < 4; i++) {
        int nw = scan_tables(&g, work);
        if (!nw) break;
        discover(&g, work, nw);
    }
    sbuf_t b = { 0 };
    sb_put(&b, "#include \"spc_cpu.h\"\n\nvoid spc_exec(void)\n{\n    goto dispatch;\n");
    char code[512], t[96];
    int count = 0, ntargets = 0;
    unsigned lo = 0xFFFF, hi = 0;
    for (unsigned a = 0; a < 0x10000; a++) {
        if (g.extra[a]) ntargets++;
        if (!g.has[a]) continue;
        count++;
        if (a < lo) lo = a;
        hi = a;
        if (emit(&g, a, code, sizeof code) != 0) {
            snprintf(m, sizeof m, "sound driver: unhandled %s %s at %04X", tr_opsspc[B(&g, a)].mn, tr_opsspc[B(&g, a)].mode, a);
            if (out->log) out->log(out->user, m);
            sb_free(&b);
            return -1;
        }
        sb_printf(&b, "S_%04X: %s\n", a, code);
        const opspc_t *op = &tr_opsspc[B(&g, a)];
        unsigned nxt = (a + op->len) & 0xFFFF;
        const char *mn = op->mn;
        int ends = is(mn, "JMP") || is(mn, "RET") || is(mn, "RETI") || is(mn, "BRA") || is(mn, "STOP") || is(mn, "SLEEP") ||
                   is(mn, "BRK") || is(mn, "TCALL") || is(mn, "PCALL");
        unsigned na = a + 1;
        while (na < 0x10000 && !g.has[na]) na++;
        if (!ends && (na >= 0x10000 || na != nxt)) { go(&g, nxt, t, sizeof t); sb_printf(&b, "    %s\n", t); }
    }
    sb_put(&b, "dispatch:\n    if (spc.cyc >= spc.target || spc.halted) return;\n    switch (spc.pc) {\n");
    for (unsigned a = 0; a < 0x10000; a++) if (g.has[a]) sb_printf(&b, "    case 0x%04X: goto S_%04X;\n", a, a);
    sb_put(&b, "    case 0xFFC0: spc_enter_ipl(); return;   /* back to the boot loader */\n");
    sb_put(&b, "    default: spc_unknown(spc.pc); return;\n    }\n}\n");
    int rc = out->write(out->user, "spc_driver.c", b.p, b.n);
    sb_free(&b);
    snprintf(m, sizeof m, "sound driver: %d instructions translated (%04X-%04X), %d table targets; pack 1 blocks: %s",
             count, lo, hi, ntargets, blocks);
    if (out->log) out->log(out->user, m);
    return rc;
bad:
    if (out->log) out->log(out->user, "sound driver: audio pack 1 not found or damaged");
    return -1;
}
