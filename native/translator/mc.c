#include "mc.h"

#include <stdlib.h>
#include <string.h>

#define PUSH(arr, n, cap, val) do { \
    if ((n) >= (cap)) { size_t nc = (cap) ? (cap) * 2 : 1024; void *q = tr_grow((arr), (cap) * sizeof *(arr), nc * sizeof *(arr)); \
        if (!q) { b->error = 1; break; } (arr) = q; (cap) = nc; } \
    (arr)[(n)++] = (val); } while (0)

void mc_mark_func(mc_buf_t *b, uint32_t entry) { mc_label_t l = { entry, (uint32_t)b->len }; PUSH(b->funcs, b->nfuncs, b->funcs_cap, l); }
void mc_add_label(mc_buf_t *b, uint32_t addr) { mc_label_t l = { addr, (uint32_t)b->len }; PUSH(b->labels, b->nlabels, b->labels_cap, l); }
void mc_add_local_fixup(mc_buf_t *b, uint32_t pos, uint32_t target) { mc_fixup_t f = { pos, target }; PUSH(b->local, b->nlocal, b->local_cap, f); }
void mc_add_call_fixup(mc_buf_t *b, uint32_t pos, uint32_t entry) { mc_fixup_t f = { pos, entry }; PUSH(b->calls, b->ncalls, b->calls_cap, f); }

/* labels are added in address order (the routine is laid out sorted) */
static int64_t find(const mc_label_t *l, size_t n, uint32_t addr)
{
    size_t lo = 0, hi = n;
    while (lo < hi) { size_t m = (lo + hi) / 2; if (l[m].addr < addr) lo = m + 1; else hi = m; }
    return (lo < n && l[lo].addr == addr) ? (int64_t)l[lo].off : -1;
}
int64_t mc_find_label(mc_buf_t *b, uint32_t addr) { return find(b->labels, b->nlabels, addr); }
static int by_addr(const void *x, const void *y) { uint32_t a = ((const mc_label_t *)x)->addr, c = ((const mc_label_t *)y)->addr; return a < c ? -1 : a > c; }
void mc_sort_labels(mc_buf_t *b) { qsort(b->labels, b->nlabels, sizeof *b->labels, by_addr); }
int64_t mc_find_func(mc_buf_t *b, uint32_t entry) { return find(b->funcs, b->nfuncs, entry); }

int mc_link(mc_buf_t *b)
{
    for (size_t i = 0; i < b->ncalls; i++) {
        int64_t at = mc_find_func(b, b->calls[i].target);
        if (at < 0 || b->link_call(b, b->calls[i].pos, (uint32_t)at) != 0) return -1;
    }
    return b->error;
}

void mc_free(mc_buf_t *b)
{
    free(b->labels); free(b->local); free(b->funcs); free(b->calls);
    b->labels = NULL; b->local = NULL; b->funcs = NULL; b->calls = NULL;
}
