/* x86-64 back end (System V: Linux, macOS; and Windows x64 when built for
 * Windows) for the machine-code translator.
 * Used for the PC game and to prove the machine-code path against the
 * compiled C game on a PC before the Wii U back end runs on a console. */
#include "mc.h"

#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t addr, off; } mark_t;

static void put(mc_buf_t *b, const void *p, size_t n)
{
    if (b->len + n > b->cap) { b->error = 1; return; }
    memcpy(b->code + b->len, p, n);
    b->len += n;
}
static void u8(mc_buf_t *b, uint8_t v) { put(b, &v, 1); }
static void u32(mc_buf_t *b, uint32_t v) { put(b, &v, 4); }
static void u64(mc_buf_t *b, uint64_t v) { put(b, &v, 8); }

static void func_begin(void *c, uint32_t entry)
{
    mc_buf_t *b = c;
    mc_mark_func(b, entry);
    b->nlabels = b->nlocal = 0;
#ifdef _WIN32
    u8(b, 0x48); u8(b, 0x83); u8(b, 0xEC); u8(b, 0x28);   /* sub rsp, 40: shadow space + alignment */
#else
    u8(b, 0x53);                                    /* push rbx: aligns the stack for calls */
#endif
}

static void insn(void *c, uint32_t addr) { mc_add_label(c, addr); }

static void call(void *c, const void *fn, uint32_t a, uint32_t x, uint32_t y)
{
    mc_buf_t *b = c;
#ifdef _WIN32
    u8(b, 0xB9); u32(b, a);                         /* mov ecx, a */
    u8(b, 0xBA); u32(b, x);                         /* mov edx, b */
    u8(b, 0x41); u8(b, 0xB8); u32(b, y);            /* mov r8d, c */
#else
    u8(b, 0xBF); u32(b, a);                         /* mov edi, a */
    u8(b, 0xBE); u32(b, x);                         /* mov esi, b */
    u8(b, 0xBA); u32(b, y);                         /* mov edx, c */
#endif
    u8(b, 0x48); u8(b, 0xB8); u64(b, (uint64_t)(uintptr_t)fn);   /* mov rax, fn */
    u8(b, 0xFF); u8(b, 0xD0);                       /* call rax */
}

static void call_routine(void *c, uint32_t entry)
{
    mc_buf_t *b = c;
    u8(b, 0xE8);                                    /* call rel32 */
    mc_add_call_fixup(b, (uint32_t)b->len, entry);
    u32(b, 0);
}

static void branch_p(void *c, uint8_t mask, int if_set, uint32_t target)
{
    mc_buf_t *b = c;
    u8(b, 0x48); u8(b, 0xB8); u64(b, (uint64_t)(uintptr_t)b->cpu_p);   /* mov rax, &cpu.P */
    u8(b, 0x0F); u8(b, 0xB6); u8(b, 0x00);          /* movzx eax, byte [rax] */
    u8(b, 0xA8); u8(b, mask);                       /* test al, mask */
    u8(b, 0x0F); u8(b, if_set ? 0x85 : 0x84);       /* jnz / jz rel32 */
    mc_add_local_fixup(b, (uint32_t)b->len, target);
    u32(b, 0);
}

static void jump(void *c, uint32_t target)
{
    mc_buf_t *b = c;
    u8(b, 0xE9);
    mc_add_local_fixup(b, (uint32_t)b->len, target);
    u32(b, 0);
}

#ifdef _WIN32
#define RET_LEN 5
#else
#define RET_LEN 2
#endif
static void ret(void *c)
{
    mc_buf_t *b = c;
#ifdef _WIN32
    u8(b, 0x48); u8(b, 0x83); u8(b, 0xC4); u8(b, 0x28);   /* add rsp, 40 */
    u8(b, 0xC3);
#else
    u8(b, 0x5B); u8(b, 0xC3);                       /* pop rbx; ret */
#endif
}

static void return_if(void *c)
{
    mc_buf_t *b = c;
    u8(b, 0x85); u8(b, 0xC0);                       /* test eax, eax */
    u8(b, 0x74); u8(b, RET_LEN);                    /* jz over the return */
    ret(c);
}

static void branch_result(void *c, int if_nonzero, uint32_t target)
{
    mc_buf_t *b = c;
    u8(b, 0x85); u8(b, 0xC0);                       /* test eax, eax */
    u8(b, 0x0F); u8(b, if_nonzero ? 0x85 : 0x84);   /* jnz / jz rel32 */
    mc_add_local_fixup(b, (uint32_t)b->len, target);
    u32(b, 0);
}

static void jump_to_result(void *c)
{
    mc_buf_t *b = c;
    u8(b, 0x48); u8(b, 0x85); u8(b, 0xC0);          /* test rax, rax */
    u8(b, 0x75); u8(b, RET_LEN);                    /* jnz over the return */
    ret(c);
    u8(b, 0xFF); u8(b, 0xE0);                       /* jmp rax */
}

static int func_end(void *c)
{
    mc_buf_t *b = c;
    mc_sort_labels(b);
    for (size_t i = 0; i < b->nlocal; i++) {
        int64_t at = mc_find_label(b, b->local[i].target);
        if (at < 0) return -1;
        int32_t rel = (int32_t)(at - (int64_t)(b->local[i].pos + 4));
        memcpy(b->code + b->local[i].pos, &rel, 4);
    }
    return b->error;
}

static int link_call(mc_buf_t *b, uint32_t pos, uint32_t func_off)
{
    int32_t rel = (int32_t)((int64_t)func_off - (int64_t)(pos + 4));
    memcpy(b->code + pos, &rel, 4);
    return 0;
}

void mc_x64_backend(mc_buf_t *b, mc_backend_t *be)
{
    b->link_call = link_call;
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
