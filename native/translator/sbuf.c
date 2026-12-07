#include "translator.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (through a pointer so the compiler can't turn malloc + memset into calloc) */
static void *(*volatile zero_fill)(void *, int, size_t) = memset;
void *tr_zalloc(size_t n) { void *p = malloc(n); if (p) zero_fill(p, 0, n); return p; }
void *tr_grow(void *p, size_t old_bytes, size_t new_bytes)
{
    void *q = malloc(new_bytes);
    if (!q) return NULL;
    if (p) { memcpy(q, p, old_bytes < new_bytes ? old_bytes : new_bytes); free(p); }
    return q;
}
char *tr_strdup(const char *s) { size_t l = strlen(s) + 1; char *p = malloc(l); if (p) memcpy(p, s, l); return p; }

static void grow(sbuf_t *b, size_t need)
{
    if (b->n + need + 1 <= b->cap) return;
    size_t c = b->cap ? b->cap : 4096;
    while (c < b->n + need + 1) c *= 2;
    char *q = tr_grow(b->p, b->cap, c);
    if (!q) abort();
    b->p = q;
    b->cap = c;
}

void sb_put(sbuf_t *b, const char *s)
{
    size_t l = strlen(s);
    grow(b, l);
    memcpy(b->p + b->n, s, l + 1);
    b->n += l;
}

void sb_printf(sbuf_t *b, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char tmp[512];
    int l = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (l < 0) return;
    if ((size_t)l < sizeof tmp) { grow(b, (size_t)l); memcpy(b->p + b->n, tmp, (size_t)l + 1); b->n += (size_t)l; return; }
    grow(b, (size_t)l);
    va_start(ap, fmt);
    vsnprintf(b->p + b->n, (size_t)l + 1, fmt, ap);
    va_end(ap);
    b->n += (size_t)l;
}

void sb_free(sbuf_t *b)
{
    free(b->p);
    b->p = NULL;
    b->n = b->cap = 0;
}
