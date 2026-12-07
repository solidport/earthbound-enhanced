/* ppcsim: a tiny PowerPC interpreter for the instructions the Wii U back end
 * writes (mc_ppc.c), so the console's machine code can be checked on a PC
 * against the C-compiled game before it ever runs on a Wii U. Helpers are
 * called as host functions. Development only. */
#include "ppcsim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CODE_BASE 0x01800000u
#define HELPER_BASE 0x70000000u
#define CPU_P_ADDR 0x6FFF0000u
#define STACK_TOP 0x7E100000u
#define STACK_SIZE 0x100000u

static const uint8_t *code;
static size_t code_len;
static const void *helpers[4096];
static int nhelpers;
static const void *cpu_p;
static uint8_t stack[STACK_SIZE];
static uint32_t sp = STACK_TOP;
uint64_t ppcsim_insns;

uint32_t ppcsim_addr32(const void *p)
{
    if (p == cpu_p) return CPU_P_ADDR;
    for (int i = 0; i < nhelpers; i++) if (helpers[i] == p) return HELPER_BASE + 4u * (uint32_t)i;
    if (nhelpers >= 4096) { fprintf(stderr, "ppcsim: too many helpers\n"); exit(1); }
    helpers[nhelpers] = p;
    return HELPER_BASE + 4u * (uint32_t)nhelpers++;
}

void ppcsim_init(const uint8_t *c, size_t len, const void *cpu_p_host) { code = c; code_len = len; cpu_p = cpu_p_host; }
uint32_t ppcsim_code_addr(uint32_t off) { return CODE_BASE + off; }

static uint8_t *mem(uint32_t a, int n)
{
    if (a >= STACK_TOP - STACK_SIZE && a + n <= STACK_TOP) return stack + (a - (STACK_TOP - STACK_SIZE));
    fprintf(stderr, "ppcsim: bad memory access %08X\n", a);
    exit(1);
}
static uint32_t rd32(uint32_t a) { uint8_t *p = mem(a, 4); return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void wr32(uint32_t a, uint32_t v) { uint8_t *p = mem(a, 4); p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

typedef uint64_t (*hfn)(uint32_t, uint32_t, uint32_t);

void ppcsim_call(uint32_t addr)
{
    uint32_t r[32] = { 0 }, lr = 0, ctr = 0, pc = addr;
    int eq = 0, lt = 0, gt = 0;
    r[1] = sp - 64;                    /* room for the caller's LR save word */
    for (;;) {
        if (pc < CODE_BASE || pc + 4 > CODE_BASE + code_len) { fprintf(stderr, "ppcsim: pc %08X outside code\n", pc); exit(1); }
        const uint8_t *q = code + (pc - CODE_BASE);
        uint32_t in = (uint32_t)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3];
        ppcsim_insns++;
        uint32_t op = in >> 26, D = (in >> 21) & 31, A = (in >> 16) & 31;
        int32_t simm = (int16_t)(in & 0xFFFF);
        uint32_t uimm = in & 0xFFFF, next = pc + 4;
        switch (op) {
        case 14: r[D] = (A ? r[A] : 0) + (uint32_t)simm; break;                     /* addi / li */
        case 15: r[D] = (A ? r[A] : 0) + (uimm << 16); break;                       /* addis / lis */
        case 24: r[A] = r[D] | uimm; break;                                          /* ori */
        case 28: r[A] = r[D] & uimm; eq = r[A] == 0; lt = (int32_t)r[A] < 0; gt = !eq && !lt; break;   /* andi. */
        case 11: { int32_t v = (int32_t)r[A]; eq = v == simm; lt = v < simm; gt = v > simm; break; }   /* cmpwi */
        case 34: {                                                                   /* lbz */
            uint32_t ea = (A ? r[A] : 0) + (uint32_t)simm;
            if (ea == CPU_P_ADDR) r[D] = *(const uint8_t *)cpu_p;
            else r[D] = *mem(ea, 1);
            break;
        }
        case 37: { uint32_t ea = r[A] + (uint32_t)simm; wr32(ea, r[D]); r[A] = ea; break; }   /* stwu */
        case 36: wr32(r[A] + (uint32_t)simm, r[D]); break;                           /* stw */
        case 32: r[D] = rd32(r[A] + (uint32_t)simm); break;                          /* lwz */
        case 16: {                                                                   /* bc (BI = eq only) */
            uint32_t BO = D, BI = A;
            int c = BI == 2 ? eq : BI == 0 ? lt : gt;
            int take = (BO & 0x14) == 0x14 || ((BO & 0x08) ? c : !c);
            if (take) next = pc + (uint32_t)(int32_t)(int16_t)(in & 0xFFFC);
            break;
        }
        case 18: {                                                                   /* b / bl */
            int32_t li = (int32_t)(in & 0x03FFFFFC);
            if (li & 0x02000000) li -= 0x04000000;
            if (in & 1) lr = pc + 4;
            next = pc + (uint32_t)li;
            break;
        }
        case 19: {
            uint32_t xo = (in >> 1) & 0x3FF;
            if (xo == 16) {                                                          /* blr */
                if (lr == 0) return;
                next = lr;
            } else if (xo == 528) {                                                  /* bcctr(l) */
                if (ctr >= HELPER_BASE) {
                    uint32_t saved = sp;
                    sp = r[1] - 64;                                                  /* helpers may call back into code */
                    r[3] = (uint32_t)((hfn)helpers[(ctr - HELPER_BASE) / 4])(r[3], r[4], r[5]);
                    sp = saved;
                    if (!(in & 1)) { fprintf(stderr, "ppcsim: bctr to a helper\n"); exit(1); }
                } else {
                    if (in & 1) lr = pc + 4;
                    next = ctr;
                }
            } else { fprintf(stderr, "ppcsim: unknown op19 %u\n", xo); exit(1); }
            break;
        }
        case 31: {
            uint32_t xo = (in >> 1) & 0x3FF, spr = ((in >> 16) & 31) | ((in >> 6) & 0x3E0);
            if (xo == 467 && spr == 9) ctr = r[D];
            else if (xo == 467 && spr == 8) lr = r[D];
            else if (xo == 339 && spr == 8) r[D] = lr;
            else { fprintf(stderr, "ppcsim: unknown op31 %u spr %u\n", xo, spr); exit(1); }
            break;
        }
        default: fprintf(stderr, "ppcsim: unknown instruction %08X at %08X\n", in, pc); exit(1);
        }
        pc = next;
    }
}
