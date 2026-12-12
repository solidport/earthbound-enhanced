/* See chatlayer.h. */
#include "chatlayer.h"
#include "../common/misc_fonts.h"
#include "../common/emoji.h"
#include "ngcolour.h"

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
    int line;           /* which of the view's lines */
    int name;           /* the first row: the name it starts with (letters), drawn in its colour */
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
        r->name = n == 1 && EB_CHAT_NAME_TIER(kind) ? (EB_CHAT_NAME_LEN(kind) < cut ? EB_CHAT_NAME_LEN(kind) : cut) : 0;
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

#define RGBA(r, g, b, a) ((uint32_t)(r) << 24 | (uint32_t)(g) << 16 | (uint32_t)(b) << 8 | (uint32_t)(a))

int eb_chat_layer(const eb_chat_view *v, int pic_w, int dst_w, int dst_h, uint32_t *px, eb_chat_rect *r,
                  int *older, int *newer)
{
    if (older) *older = 0;
    if (newer) *newer = 0;
    int nn = v && v->typing && v->names ? (v->nnames < 0 ? 0 : v->nnames > 8 ? 8 : v->nnames) : 0;
    if (!v || (v->n <= 0 && !nn) || pic_w <= 0 || dst_w <= 0 || dst_h <= 0) return 0;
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
        bottom = 216 * dst_h / 224;
        rows = 5;
    }
    if (rows > ROWS_MAX) rows = ROWS_MAX;
    if (rows < 1) rows = 1;
    int extra = nn ? nn + 1 : 0;                                 /* the names to pick, and the keys under them */
    if (extra > rows) { nn = rows - 1; extra = nn > 0 ? nn + 1 : 0; }
    int lrows = rows - extra;                                    /* (what's left for the chat's lines) */
    int cols = (w - 2 * pad) / cw - 1;                           /* (a column kept for the arrows) */
    if (cols < 12) { cols = 12; w = (cols + 1) * cw + 2 * pad; }
    /* from the newest line shown back, only as many rows as fit */
    int scroll = v->scroll < 0 ? 0 : v->scroll >= v->n ? v->n - 1 : v->scroll;
    row_t all[ROWS_MAX], part[ROWS_MAX];
    int nrows = 0, first = v->n > 0 ? v->n - scroll : 0, cut = 0;
    while (first > 0 && nrows < lrows) {
        char tm[8];
        eb_chat_time_text(v->times ? v->times[first - 1] : 0, tm);
        int k = wrap_line(v->lines[first - 1], v->kinds ? v->kinds[first - 1] : 0, tm, cols, emoji_cols(fc), part, ROWS_MAX);
        for (int j = 0; j < k; j++) part[j].line = first - 1;
        int take = k;
        if (nrows + take > lrows) { take = lrows - nrows; cut = 1; }
        memmove(all + take, all, sizeof all[0] * (size_t)nrows);   /* (older rows go on top) */
        memcpy(all, part + (k - take), sizeof all[0] * (size_t)take);
        nrows += take;
        first--;
    }
    if (!nrows && !nn) return 0;
    int gap = nrows && nn ? pad : 0;                             /* (between the lines and the names) */
    int h = (nrows + extra) * line + 2 * pad - fc.k + gap;
    if (older) *older = first > 0 || cut;
    if (newer) *newer = scroll > 0;
    r->x = x0; r->w = w; r->h = h; r->y = bottom - h;
    if (r->y < 0) r->y = 0;
    r->names_y = nn ? pad + nrows * line + gap : 0;
    r->names_row = line;
    r->nnames = nn;
    r->nlinks = 0;
    r->row_h = line;
    for (int i = 0; i < nrows && r->nlinks < EB_CHAT_LINKS; i++)
        if (EB_CHAT_KIND(all[i].kind) == EB_CHAT_KIND_TRADE && strstr(all[i].text, "Trade")) {
            r->link_y[r->nlinks] = pad + i * line;
            r->link_line[r->nlinks++] = all[i].line;
        }
    if (!px) return 1;

    /* the glass: a deep blue, half see-through, its corners rounded */
    const uint32_t glass = RGBA(16, 24, 56, 168), clear = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int corner = (y < fc.k || y >= h - fc.k) && (x < fc.k || x >= w - fc.k);
            px[y * w + x] = corner ? clear : glass;
        }
    /* by kind (NP_LINE_*): said to all, the game's own, to one player, news,
     * news from New Game+ 1 .. 9 (ngcolour.h), SMAAAAASH!! (the party's green,
     * an enemy's red), and to you with a link */
    uint32_t colours[16] = { RGBA(248, 248, 248, 255), RGBA(184, 184, 200, 255), RGBA(255, 168, 216, 255), RGBA(248, 216, 88, 255) };
    for (int t = 1; t <= EB_NG_TIERS; t++) colours[3 + t] = RGBA(eb_ng_rgb[t][0], eb_ng_rgb[t][1], eb_ng_rgb[t][2], 255);
    colours[13] = RGBA(72, 240, 72, 255);
    colours[14] = RGBA(255, 72, 72, 255);
    colours[EB_CHAT_KIND_TRADE] = RGBA(255, 168, 216, 255);
    const uint32_t shadow = RGBA(8, 8, 24, 255), timec = RGBA(136, 144, 176, 255), arrowc = RGBA(200, 208, 232, 255);
    for (int i = 0; i < nrows; i++) {
        int y = pad + i * line;
        if (all[i].time[0]) text(px, w, h, pad, y, fc, all[i].time, timec, shadow);
        int kd = EB_CHAT_KIND(all[i].kind);
        text(px, w, h, pad + all[i].indent * cw, y, fc, all[i].text, colours[kd < 16 ? kd : 0], shadow);
        if (all[i].name > 0) {                                   /* the name it starts with: in its New Game+ colour */
            const uint8_t *c = eb_ng_rgb[EB_CHAT_NAME_TIER(all[i].kind) <= EB_NG_TIERS ? EB_CHAT_NAME_TIER(all[i].kind) : EB_NG_TIERS];
            char nm[ROW_MAX];
            memcpy(nm, all[i].text, (size_t)all[i].name);
            nm[all[i].name] = 0;
            text(px, w, h, pad + all[i].indent * cw, y, fc, nm, RGBA(c[0], c[1], c[2], 255), shadow);
        }
        const char *ln = EB_CHAT_KIND(all[i].kind) == EB_CHAT_KIND_TRADE ? strstr(all[i].text, "Trade") : NULL;
        if (ln) {                                                /* the link: lit, underlined */
            const uint32_t linkc = RGBA(112, 232, 255, 255);
            int lx = pad + (all[i].indent + (int)(ln - all[i].text)) * cw;
            text(px, w, h, lx, y, fc, "Trade", linkc, shadow);
            for (int yy = y + line - 2 * fc.k; yy < y + line - fc.k && yy < h; yy++)
                for (int xx = lx; xx < lx + 5 * cw - fc.k && xx < w; xx++) if (yy >= 0) px[yy * w + xx] = linkc;
        }
    }
    if (nn) {                                                    /* "@Pa": the names, the one picked lit */
        const uint32_t panel = RGBA(40, 52, 108, 236), lit = RGBA(88, 104, 176, 255), gold = RGBA(248, 216, 120, 255);
        int y0 = r->names_y;
        for (int y = y0 - fc.k; y < h - pad + fc.k && y < h; y++)
            for (int x = pad - fc.k; x < w - pad + fc.k; x++) if (y >= 0 && x >= 0) px[y * w + x] = panel;
        for (int i = 0; i < nn; i++) {
            int y = y0 + i * line;
            char at[40];
            snprintf(at, sizeof at, "@%s", v->names[i] ? v->names[i] : "");
            if (i == v->pick)
                for (int yy = y - fc.k; yy < y + line - fc.k && yy < h; yy++)
                    for (int x = pad; x < w - pad; x++) if (yy >= 0) px[yy * w + x] = lit;
            text(px, w, h, pad + cw, y, fc, at, i == v->pick ? gold : colours[0], shadow);
        }
        if (v->names_hint) text(px, w, h, pad + cw, y0 + nn * line, fc, v->names_hint, timec, shadow);
    }
    int as = cw < 4 ? 4 : cw;                                    /* the arrows: a letter wide */
    if (nrows && (first > 0 || cut)) arrow(px, w, h, w - pad - as * 2 + 1, pad, as, 1, arrowc);
    if (nrows && scroll > 0) arrow(px, w, h, w - pad - as * 2 + 1, pad + nrows * line - as - fc.k, as, 0, arrowc);
    return 1;
}

/* ---- where it was, for taps, clicks and the wheel ------------------------ */
static struct { int on, x, y, w, h, older, newer, names_y, names_row, nnames, dst_h, nlinks, link_y[EB_CHAT_LINKS], link_line[EB_CHAT_LINKS], row_h; } seen[2];   /* (the names: in the screen's pixels) */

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
    seen[screen].nnames = r->nnames;
    seen[screen].names_y = r->y + r->names_y;
    seen[screen].names_row = r->names_row > 0 ? r->names_row : 1;
    seen[screen].dst_h = dst_h;
    seen[screen].nlinks = r->nlinks;
    seen[screen].row_h = r->row_h > 0 ? r->row_h : 1;
    for (int i = 0; i < r->nlinks && i < EB_CHAT_LINKS; i++) { seen[screen].link_y[i] = r->y + r->link_y[i]; seen[screen].link_line[i] = r->link_line[i]; }
}

int eb_chat_layer_link(int screen, int x, int y)
{
    if (screen < 0 || screen > 1 || !seen[screen].on) return -1;
    if (x < seen[screen].x || x >= seen[screen].x + seen[screen].w || y < seen[screen].y || y >= seen[screen].y + seen[screen].h) return -1;
    int sy = (y * 2 + 1) * seen[screen].dst_h / 448;              /* (the middle of the picture's row, on the screen) */
    for (int i = 0; i < seen[screen].nlinks; i++)
        if (sy >= seen[screen].link_y[i] - seen[screen].row_h / 4 && sy < seen[screen].link_y[i] + seen[screen].row_h) return seen[screen].link_line[i];
    return -1;
}

int eb_chat_layer_hit(int screen, int x, int y)
{
    for (int s = screen; s == screen && s >= 0 && s < 2; s++) {
        if (!seen[s].on) continue;
        if (x < seen[s].x || x >= seen[s].x + seen[s].w || y < seen[s].y || y >= seen[s].y + seen[s].h) continue;
        int sy = (y * 2 + 1) * seen[s].dst_h / 448;               /* (the middle of the picture's row, on the screen) */
        if (seen[s].nnames && sy >= seen[s].names_y) {            /* the names to pick */
            int i = (sy - seen[s].names_y) / seen[s].names_row;
            return i < seen[s].nnames ? 4 + i : 1;
        }
        if (x >= seen[s].x + seen[s].w - 14) {                   /* the right edge: the arrows */
            if (y < seen[s].y + seen[s].h / 2 && seen[s].older) return 2;
            if (y >= seen[s].y + seen[s].h / 2 && seen[s].newer) return 3;
        }
        return 1;
    }
    return 0;
}
