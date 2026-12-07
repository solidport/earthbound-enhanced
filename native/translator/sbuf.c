#include "translator.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void grow(sbuf_t *b, size_t need)
{
    if (b->n + need + 1 <= b->cap) return;
    size_t c = b->cap ? b->cap : 4096;
    while (c < b->n + need + 1) c *= 2;
    char *q = realloc(b->p, c);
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
