/* See chatlayer.h. */
#include "chatlayer.h"
#include "../common/misc_fonts.h"
#include "../common/emoji.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* a font, each of its dots k x k pixels */
typedef struct { const eb_misc_font *f; int k; } face_t;

static int iabs(int v) { return v < 0 ? -v : v; }

/* the face whose line (its letters and a dot between lines) comes closest
 * to `target` pixels, going over less readily than under */
static face_t pick_face(int target)
{
    static const eb_misc_font *const fonts[] = { &misc_5x8, &misc_6x9, &misc_8x13, &misc_7x14 };
    face_t best = { &misc_5x8, 1 };
    int bd = 1 << 30;
    for (int i = 0; i < 4; i++)
        for (int k = 1; k <= 6; k++) {
            int line = (fonts[i]->h + 1) * k;
            int d = iabs(line - target) * 2 + (line > target ? line - target : 0);
            if (d < bd) { bd = d; best.f = fonts[i]; best.k = k; }
        }
    return best;
}

void eb_chat_time_text(long long t, char out[8])
{
    out[0] = 0;
    if (!t) return;
    time_t tt = (time_t)t;
    struct tm *tm = localtime(&tt);
    if (tm) snprintf(out, 8, "%02d:%02d", tm->tm_hour % 24, tm->tm_min % 60);
}

/* ---- the lines, cut to rows ------------------------------------------- */
#define ROW_MAX 64
#define ROWS_MAX 40
typedef struct {
    char text[ROW_MAX];
    char time[8];       /* the first row of a line: its time */
    int indent;         /* letters in from the left (after a time) */
    int kind;
} row_t;

/* one line cut at spaces into rows of `cols` letters (fewer after a time);
 * an emoji takes `ecols` of them */
static int wrap_line(const char *s, int kind, const char *tm, int cols, int ecols, row_t *out, int max)
{
    int n = 0, ind = tm[0] ? 6 : 0;
    int room = cols - ind;
    if (room < 8) room = 8;
    if (room > ROW_MAX - 1) room = ROW_MAX - 1;
    while (*s == ' ') s++;
    do {
        if (n == max) break;
        int len = (int)strlen(s), cut = 0, used = 0;
        while (cut < len) {
            int w = eb_emoji_index((unsigned char)s[cut]) >= 0 ? ecols : 1;
            if (used + w > room) break;
            used += w;
            cut++;
        }
        if (cut < len) {                                     /* (at a space, if there's one) */
            int sp = cut;
            while (sp > cut / 2 && s[sp] != ' ') sp--;
            if (s[sp] == ' ') cut = sp;
        }
        if (!cut) cut = 1;
        row_t *r = &out[n++];
        memcpy(r->text, s, (size_t)cut);
        r->text[cut] = 0;
        snprintf(r->time, sizeof r->time, "%s", n == 1 ? tm : "");
        r->indent = ind;
        r->kind = kind;
        s += cut;
        while (*s == ' ') s++;
    } while (*s);
    return n;
}

/* ---- drawing ------------------------------------------------------------ */
static void put(uint32_t *px, int w, int h, int x, int y, int k, uint32_t c)
{
    for (int j = 0; j < k; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= h) continue;
        for (int i = 0; i < k; i++) {
            int xx = x + i;
            if (xx >= 0 && xx < w) px[yy * w + xx] = c;
        }
    }
}
/* an emoji's dots in a line of these letters: this many pixels each */
static int emoji_k(face_t fc) { int k = fc.f->h * fc.k / EB_EMOJI_SIZE; return k < 1 ? 1 : k; }
static int emoji_cols(face_t fc)
{
    int cw = fc.f->w * fc.k, adv = EB_EMOJI_SIZE * emoji_k(fc) + fc.k;
    return (adv + cw - 1) / cw;
}
static void text(uint32_t *px, int w, int h, int x, int y, face_t fc, const char *s, uint32_t c, uint32_t shadow)
{
    const eb_misc_font *f = fc.f;
    int cw = f->w * fc.k, ek = emoji_k(fc), ecw = emoji_cols(fc) * cw;
    for (int pass = 0; pass < 2; pass++) {                       /* the shadow first, then the letters */
        int gx = x;
        for (const char *p = s, *q; *p; p++) {
            int e = eb_emoji_index((unsigned char)*p);
            if (e >= 0) {                                        /* an emoji: in its own colours, its own shadow */
                int ey = y + (f->h * fc.k - EB_EMOJI_SIZE * ek) / 2;
                for (int r = 0; r < EB_EMOJI_SIZE; r++)
                    for (int b = 0; b < EB_EMOJI_SIZE; b++) {
                        uint32_t d = eb_emoji_dot(e, b, r);
                        if (!d) continue;
                        if (pass == 0) put(px, w, h, gx + b * ek + fc.k, ey + r * ek + fc.k, ek, shadow);
                        else put(px, w, h, gx + b * ek, ey + r * ek, ek, (d & 0xFFFFFFu) << 8 | 0xFF);
                    }
                gx += ecw;
                continue;
            }
            int g = (unsigned char)*p - 32;
            if (g <= 0 || g >= 95) { gx += cw; continue; }
            q = (const char *)&f->rows[g * f->h];
            for (int r = 0; r < f->h; r++) {
                uint8_t bits = (uint8_t)q[r];
                for (int b = 0; b < 8 && bits; b++)
                    if (bits & (0x80 >> b)) {
                        if (pass == 0) put(px, w, h, gx + b * fc.k + fc.k, y + r * fc.k + fc.k, fc.k, shadow);
                        else put(px, w, h, gx + b * fc.k, y + r * fc.k, fc.k, c);
                    }
            }
            gx += cw;
        }
    }
}
/* a small triangle, pointing up or down, its top-left at x, y */
static void arrow(uint32_t *px, int w, int h, int x, int y, int size, int up, uint32_t c)
{
    for (int j = 0; j < size; j++) {
        int half = up ? j : size - 1 - j;
        for (int i = size - 1 - half; i <= size - 1 + half; i++)
            if (x + i >= 0 && x + i < w && y + j >= 0 && y + j < h) px[(y + j) * w + x + i] = c;
    }
}

/* in a battle, the window's bottom (picture lines): above the party's HP
 * and PP windows, also when the one choosing what to do rises a little */
#define EB_CHAT_BATTLE_BOTTOM 140
#define RGBA(r, g, b, a) ((uint32_t)(r) << 24 | (uint32_t)(g) << 16 | (uint32_t)(b) << 8 | (uint32_t)(a))

int eb_chat_layer(const eb_chat_view *v, int pic_w, int dst_w, int dst_h, uint32_t *px, eb_chat_rect *r,
                  int *older, int *newer)
{
    if (older) *older = 0;
    if (newer) *newer = 0;
    if (!v || v->n <= 0 || pic_w <= 0 || dst_w <= 0 || dst_h <= 0) return 0;
    int size = v->size < 0 ? 0 : v->size > 2 ? 2 : v->size;
    /* the letters: a line about 1.9%, 2.6% or 3.4% of the picture's height */
    static const int per_mille[3] = { 19, 26, 34 };
    face_t fc = pick_face(dst_h * per_mille[size] / 1000);
    int cw = fc.f->w * fc.k, line = (fc.f->h + 1) * fc.k, pad = 3 * fc.k;
    /* where: bottom left (a few lines), or over the chat box (more of them) */
    int x0, w, bottom, rows;
    if (v->typing) {
        x0 = (pic_w - 248) / 2 * dst_w / pic_w;
        w = 248 * dst_w / pic_w;
        bottom = 100 * dst_h / 224;
        rows = (96 * dst_h / 224 - 2 * pad) / line;
    } else {
        static const int width[3] = { 92, 108, 128 };            /* in the picture's own pixels */
        x0 = 10 * dst_w / pic_w;                                  /* (in from the edges, where TVs may hide a little) */
        w = width[size] * dst_w / pic_w;
        bottom = (v->battle ? EB_CHAT_BATTLE_BOTTOM : 216) * dst_h / 224;
        rows = 5;
    }
    if (rows > ROWS_MAX) rows = ROWS_MAX;
    if (rows < 1) rows = 1;
    int cols = (w - 2 * pad) / cw - 1;                           /* (a column kept for the arrows) */
    if (cols < 12) { cols = 12; w = (cols + 1) * cw + 2 * pad; }
    /* from the newest line shown back, only as many rows as fit */
    int scroll = v->scroll < 0 ? 0 : v->scroll >= v->n ? v->n - 1 : v->scroll;
    row_t all[ROWS_MAX], part[ROWS_MAX];
    int nrows = 0, first = v->n - scroll, cut = 0;
    while (first > 0 && nrows < rows) {
        char tm[8];
        eb_chat_time_text(v->times ? v->times[first - 1] : 0, tm);
        int k = wrap_line(v->lines[first - 1], v->kinds ? v->kinds[first - 1] : 0, tm, cols, emoji_cols(fc), part, ROWS_MAX);
        int take = k;
        if (nrows + take > rows) { take = rows - nrows; cut = 1; }
        memmove(all + take, all, sizeof all[0] * (size_t)nrows);   /* (older rows go on top) */
        memcpy(all, part + (k - take), sizeof all[0] * (size_t)take);
        nrows += take;
        first--;
    }
    if (!nrows) return 0;
    int h = nrows * line + 2 * pad - fc.k;
    if (older) *older = first > 0 || cut;
    if (newer) *newer = scroll > 0;
    r->x = x0; r->w = w; r->h = h; r->y = bottom - h;
    if (r->y < 0) r->y = 0;
    if (!px) return 1;

    /* the glass: a deep blue, half see-through, its corners rounded */
    const uint32_t glass = RGBA(16, 24, 56, 168), clear = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int corner = (y < fc.k || y >= h - fc.k) && (x < fc.k || x >= w - fc.k);
            px[y * w + x] = corner ? clear : glass;
        }
    static const uint32_t colours[8] = { RGBA(248, 248, 248, 255), RGBA(184, 184, 200, 255), RGBA(255, 168, 216, 255) /* to one player */,
        RGBA(248, 216, 88, 255) /* news */, RGBA(152, 232, 120, 255), RGBA(120, 200, 248, 255), RGBA(208, 160, 248, 255),
        RGBA(248, 128, 96, 255) /* news from New Game+ 1, 2, 3, 4 and on */ };
    const uint32_t shadow = RGBA(8, 8, 24, 255), timec = RGBA(136, 144, 176, 255), arrowc = RGBA(200, 208, 232, 255);
    for (int i = 0; i < nrows; i++) {
        int y = pad + i * line;
        if (all[i].time[0]) text(px, w, h, pad, y, fc, all[i].time, timec, shadow);
        text(px, w, h, pad + all[i].indent * cw, y, fc, all[i].text, colours[all[i].kind & 7], shadow);
    }
    int as = cw < 4 ? 4 : cw;                                    /* the arrows: a letter wide */
    if (first > 0 || cut) arrow(px, w, h, w - pad - as * 2 + 1, pad, as, 1, arrowc);
    if (scroll > 0) arrow(px, w, h, w - pad - as * 2 + 1, h - pad - as, as, 0, arrowc);
    return 1;
}

/* ---- where it was, for taps, clicks and the wheel ------------------------ */
static struct { int on, x, y, w, h, older, newer; } seen[2];

void eb_chat_layer_remember(int screen, const eb_chat_rect *r, int pic_w, int dst_w, int dst_h, int older, int newer)
{
    if (screen < 0 || screen > 1) return;
    if (!r || dst_w <= 0 || dst_h <= 0) { seen[screen].on = 0; return; }
    seen[screen].on = 1;
    seen[screen].x = r->x * pic_w / dst_w;
    seen[screen].w = (r->w * pic_w + dst_w - 1) / dst_w;
    seen[screen].y = r->y * 224 / dst_h;
    seen[screen].h = (r->h * 224 + dst_h - 1) / dst_h;
    seen[screen].older = older;
    seen[screen].newer = newer;
}

int eb_chat_layer_hit(int screen, int x, int y)
{
    for (int s = screen; s == screen && s >= 0 && s < 2; s++) {
        if (!seen[s].on) continue;
        if (x < seen[s].x || x >= seen[s].x + seen[s].w || y < seen[s].y || y >= seen[s].y + seen[s].h) continue;
        if (x >= seen[s].x + seen[s].w - 14) {                   /* the right edge: the arrows */
            if (y < seen[s].y + seen[s].h / 2 && seen[s].older) return 2;
            if (y >= seen[s].y + seen[s].h / 2 && seen[s].newer) return 3;
        }
        return 1;
    }
    return 0;
}
