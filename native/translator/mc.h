/* Shared parts of the machine-code back ends: the code buffer, labels for
 * 65816 addresses inside a routine, and calls between routines. */
#ifndef EB_MC_H
#define EB_MC_H

#include "translator.h"

typedef struct { uint32_t pos, target; } mc_fixup_t;
typedef struct { uint32_t addr, off; } mc_label_t;

typedef struct mc_buf {
    uint8_t *code;
    size_t len, cap;
    int error;
    const void *cpu_p;                 /* &cpu.P for flag tests */
    /* current routine */
    mc_label_t *labels; size_t nlabels, labels_cap;
    mc_fixup_t *local; size_t nlocal, local_cap;
    /* whole program */
    mc_label_t *funcs; size_t nfuncs, funcs_cap;        /* routine entry -> offset */
    mc_fixup_t *calls; size_t ncalls, calls_cap;
    int (*link_call)(struct mc_buf *b, uint32_t pos, uint32_t func_off);
    /* 32-bit back ends: the address code will use for a helper / &cpu.P
     * (on the console simply the pointer; a test harness may map them) */
    uint32_t (*addr32)(struct mc_buf *b, const void *p);
    void *backend_state;
} mc_buf_t;

void mc_mark_func(mc_buf_t *b, uint32_t entry);
void mc_add_label(mc_buf_t *b, uint32_t addr);
int64_t mc_find_label(mc_buf_t *b, uint32_t addr);
void mc_sort_labels(mc_buf_t *b);          /* before resolving (labels may come out of order) */
void mc_add_local_fixup(mc_buf_t *b, uint32_t pos, uint32_t target);
void mc_add_call_fixup(mc_buf_t *b, uint32_t pos, uint32_t entry);
int64_t mc_find_func(mc_buf_t *b, uint32_t entry);
int mc_link(mc_buf_t *b);              /* after all routines: resolve calls */
void mc_free(mc_buf_t *b);

void mc_x64_backend(mc_buf_t *b, mc_backend_t *be);
void mc_ppc_backend(mc_buf_t *b, mc_backend_t *be);

#endif
