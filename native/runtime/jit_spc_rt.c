/* Control helpers for the machine-code sound driver (see jit_rt.c and the
 * generated per-opcode helpers in jit_spc.c). */
#include "spc_cpu.h"
#include "jit_rt.h"

#include <string.h>

void spc_enter_ipl(void);       /* spc.c */
void spc_unknown(uint16_t pc);

static void *spc_code[0x10000];     /* driver address -> machine code */

void jit_spc_set_code(unsigned pc, void *code) { spc_code[pc & 0xFFFF] = code; }

static void sp_tick2(unsigned a, unsigned b, unsigned c) { (void)a; (void)b; (void)c; SPC_TICK(2); }
static int sp_yield(unsigned t, unsigned b, unsigned c) { (void)b; (void)c; if (spc.cyc >= spc.target) { spc.pc = (uint16_t)t; return 1; } return 0; }
static void sp_setpc(unsigned t, unsigned b, unsigned c) { (void)b; (void)c; spc.pc = (uint16_t)t; }
static int sp_check(unsigned a, unsigned b, unsigned c) { (void)a; (void)b; (void)c; return spc.cyc >= spc.target || spc.halted; }
static void *sp_resolve(unsigned a, unsigned b, unsigned c)
{
    (void)a; (void)b; (void)c;
    if (spc.pc == 0xFFC0) { spc_enter_ipl(); return NULL; }   /* back to the boot loader */
    void *p = spc_code[spc.pc];
    if (!p) spc_unknown(spc.pc);
    return p;
}

const void *jit_spc_helper(const char *name);   /* jit_spc.c (generated) */

const void *jit_spc_control_helper(const char *name)
{
    static const struct { const char *n; const void *f; } h[] = {
        { "sp_tick2", (const void *)sp_tick2 }, { "sp_yield", (const void *)sp_yield }, { "sp_setpc", (const void *)sp_setpc },
        { "sp_check", (const void *)sp_check }, { "sp_resolve", (const void *)sp_resolve } };
    for (unsigned i = 0; i < sizeof h / sizeof h[0]; i++) if (!strcmp(h[i].n, name)) return h[i].f;
    return jit_spc_helper(name);
}
