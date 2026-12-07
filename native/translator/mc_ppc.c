/* PowerPC (Wii U, Espresso, 32-bit big endian) back end for the machine-code
 * translator. Each routine: a 16-byte stack frame saving LR; helpers are
 * called through CTR with up to three arguments in r3-r5; branches inside a
 * routine and calls between routines are relative (the code can be built in
 * a heap buffer and copied into the codegen area as it is). Conditional
 * branches are written as a short inverted branch over an unconditional one,
 * so routines of any size work. */
#include "mc.h"

#include <string.h>

static void w(mc_buf_t *b, uint32_t v)
{
    if (b->len + 4 > b->cap) { b->error = 1; return; }
    uint8_t *p = b->code + b->len;
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
    b->len += 4;
}
static uint32_t rd(const mc_buf_t *b, uint32_t pos)
{
    const uint8_t *p = b->code + pos;
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
static void patch(mc_buf_t *b, uint32_t pos, uint32_t v)
{
    uint8_t *p = b->code + pos;
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static void load32(mc_buf_t *b, int r, uint32_t v)
{
    if ((int32_t)v >= -32768 && (int32_t)v <= 32767) { w(b, 0x38000000u | r << 21 | (v & 0xFFFF)); return; }   /* li */
    w(b, 0x3C000000u | r << 21 | (v >> 16));                                     /* lis */
    if (v & 0xFFFF) w(b, 0x60000000u | r << 21 | r << 16 | (v & 0xFFFF));       /* ori */
}

static void epilogue(mc_buf_t *b)
{
    w(b, 0x80010014);           /* lwz r0, 20(r1) */
    w(b, 0x7C0803A6);           /* mtlr r0 */
    w(b, 0x38210010);           /* addi r1, r1, 16 */
    w(b, 0x4E800020);           /* blr */
}

static void func_begin(void *c, uint32_t entry)
{
    mc_buf_t *b = c;
    mc_mark_func(b, entry);
    b->nlabels = b->nlocal = 0;
    w(b, 0x9421FFF0);           /* stwu r1, -16(r1) */
    w(b, 0x7C0802A6);           /* mflr r0 */
    w(b, 0x90010014);           /* stw r0, 20(r1) */
}

static void insn(void *c, uint32_t addr) { mc_add_label(c, addr); }

static void call(void *c, const void *fn, uint32_t a, uint32_t x, uint32_t y)
{
    mc_buf_t *b = c;
    load32(b, 3, a);
    load32(b, 4, x);
    load32(b, 5, y);
    load32(b, 12, b->addr32(b, fn));
    w(b, 0x7D8903A6);           /* mtctr r12 */
    w(b, 0x4E800421);           /* bctrl */
}

static void call_routine(void *c, uint32_t entry)
{
    mc_buf_t *b = c;
    mc_add_call_fixup(b, (uint32_t)b->len, entry);
    w(b, 0x48000001);           /* bl (patched when linking) */
}

static void jump(void *c, uint32_t target)
{
    mc_buf_t *b = c;
    mc_add_local_fixup(b, (uint32_t)b->len, target);
    w(b, 0x48000000);           /* b (patched at the end of the routine) */
}

static void branch_p(void *c, uint8_t mask, int if_set, uint32_t target)
{
    mc_buf_t *b = c;
    load32(b, 12, b->addr32(b, b->cpu_p));
    w(b, 0x880C0000);           /* lbz r0, 0(r12) */
    w(b, 0x70000000u | mask);   /* andi. r0, r0, mask */
    w(b, if_set ? 0x41820008 : 0x40820008);   /* beq/bne +8: skip the jump */
    jump(c, target);
}

static void ret(void *c) { epilogue(c); }

static void return_if(void *c)
{
    mc_buf_t *b = c;
    w(b, 0x2C030000);           /* cmpwi r3, 0 */
    w(b, 0x41820014);           /* beq +20: over the epilogue */
    epilogue(b);
}

static void branch_result(void *c, int if_nonzero, uint32_t target)
{
    mc_buf_t *b = c;
    w(b, 0x2C030000);           /* cmpwi r3, 0 */
    w(b, if_nonzero ? 0x41820008 : 0x40820008);
    jump(c, target);
}

static void jump_to_result(void *c)
{
    mc_buf_t *b = c;
    w(b, 0x2C030000);           /* cmpwi r3, 0 */
    w(b, 0x40820014);           /* bne +20 */
    epilogue(b);
    w(b, 0x7C6903A6);           /* mtctr r3 */
    w(b, 0x4E800420);           /* bctr */
}

static int func_end(void *c)
{
    mc_buf_t *b = c;
    mc_sort_labels(b);
    for (size_t i = 0; i < b->nlocal; i++) {
        int64_t at = mc_find_label(b, b->local[i].target);
        if (at < 0) return -1;
        int32_t d = (int32_t)(at - (int64_t)b->local[i].pos);
        if (d < -0x2000000 || d >= 0x2000000) return -1;
        patch(b, b->local[i].pos, (rd(b, b->local[i].pos) & 0xFC000003u) | ((uint32_t)d & 0x03FFFFFC));
    }
    return b->error;
}

static int link_call(mc_buf_t *b, uint32_t pos, uint32_t func_off)
{
    int32_t d = (int32_t)((int64_t)func_off - (int64_t)pos);
    if (d < -0x2000000 || d >= 0x2000000) return -1;
    patch(b, pos, 0x48000001u | ((uint32_t)d & 0x03FFFFFC));
    return 0;
}

static uint32_t addr32_native(mc_buf_t *b, const void *p) { (void)b; return (uint32_t)(uintptr_t)p; }

void mc_ppc_backend(mc_buf_t *b, mc_backend_t *be)
{
    b->link_call = link_call;
    if (!b->addr32) b->addr32 = addr32_native;
    be->ctx = b;
    be->func_begin = func_begin;
    be->insn = insn;
    be->call = call;
    be->call_routine = call_routine;
    be->branch_p = branch_p;
    be->jump = jump;
    be->return_if = return_if;
    be->ret = ret;
    be->branch_result = branch_result;
    be->jump_to_result = jump_to_result;
    be->func_end = func_end;
}
