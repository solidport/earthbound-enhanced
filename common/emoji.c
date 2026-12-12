/* See emoji.h. The pictures: 8 rows of 8 dots, a letter for each colour. */
#include "emoji.h"

#include <stddef.h>

static const char *const art[EB_EMOJI_COUNT][8] = {
    { "..kkkk..", ".kyyyyk.", "kykyykyk", "kyyyyyyk", "kykyykyk", "kyykkyyk", ".kyyyyk.", "..kkkk.." },   /* smile */
    { "..kkkk..", ".kyyyyk.", "kykyykyk", "kyyyyyyk", "kkkkkkkk", "kkwwwwkk", ".kkrrkk.", "..kkkk.." },   /* grin */
    { "..kkkk..", ".kyyyyk.", "kykyykkk", "kyyyyyyk", "kykyykyk", "kyykkyyk", ".kyyyyk.", "..kkkk.." },   /* wink */
    { "..kkkk..", ".kyyyyk.", "kykyykyk", "kbyyyyyk", "kbykkyyk", "kykyykyk", ".kyyyyk.", "..kkkk.." },   /* sad */
    { "..kkkk..", ".kkrrkk.", "krkrrkrk", "krrrrrrk", "krrkkrrk", "krkrrkrk", ".krrrrk.", "..kkkk.." },   /* angry */
    { "..kkkk..", ".kyyyyk.", "kykyykyk", "kyyyyyyk", "kyykkyyk", "kyykkyyk", ".kyyyyk.", "..kkkk.." },   /* wow */
    { "..kkkk..", ".kyyyyk.", "kkkkkkkk", "kkkyykkk", "kyyyyyyk", "kyykkkyk", ".kyyyyk.", "..kkkk.." },   /* cool */
    { "........", ".rr..rr.", "rwrrrrrr", "rrrrrrrr", ".rrrrrr.", "..rrrr..", "...rr...", "........" },   /* heart */
    { "...yy...", "...yy...", "yyyyyyyy", ".yyyyyy.", "..yyyy..", ".yyyyyy.", ".yy..yy.", "y......y" },   /* star */
    { "....yy..", "...yyy..", "..yyy...", "bbyyyyyy", "bbyyyydd", "bbyyyyyy", "bbyyyydd", "bbyyyyy." },   /* thumbs up */
    { "....bbbb", "....b..b", "....b..b", "....b..b", "..bbb.bb", ".bbbbbbb", ".bbb.bb.", "........" },   /* music */
    { "....wwww", "......w.", ".....w..", "....wwww", "www.....", "..w.....", ".w......", "www....." },   /* sleepy */
    { "..bbbb..", ".bb..bb.", ".....bb.", "....bb..", "...bb...", "...bb...", "........", "...bb..." },   /* question */
    { "...rr...", "...rr...", "...rr...", "...rr...", "...rr...", "........", "...rr...", "...rr..." },   /* exclaim */
    { "..oooo..", ".oooooo.", "oowoowoo", "gggggggg", "nnnnnnnn", "yyyyyyyy", ".oooooo.", "........" },   /* burger */
    { "..y..y..", "...yy...", "rrryyrrr", "yyyyyyyy", "rrryyrrr", "rrryyrrr", "rrryyrrr", "rrryyrrr" },   /* present */
    { "...r....", "..rr..r.", "..rro.rr", ".rroorr.", ".rooyorr", "rroyyoor", "royyyyor", ".roooor." },   /* fire */
    { "....yyy.", "...yyy..", "..yyy...", ".yyyyyy.", "....yyy.", "...yyy..", "..yy....", ".y......" },   /* zap */
    { "..yyyy..", ".yyyyyy.", "yyddddyy", "yydyydyy", "yydyydyy", "yyddddyy", ".yyyyyy.", "..yyyy.." },   /* coin */
    { "...b....", "...b....", "..bbb...", ".bbbbb..", "bbwbbbb.", "bbwbbbb.", ".bbbbb..", "..bbb..." },   /* sweat */
    /* (0.9.19 on) */
    { "..kkkk..", ".kyyyyk.", "kkkyykkk", "byyyyyyb", "bkkkkkkb", "kkwwwwkk", ".kkrrkk.", "..kkkk.." },   /* laugh */
    { "..kkkk..", ".kyyyyk.", "krryyrrk", "krryyrrk", "kykyykyk", "kyykkyyk", ".kyyyyk.", "..kkkk.." },   /* love */
    { "..kkkk..", ".kyyyyk.", "kykyykyk", "kyyyyyyk", "kykkkkyk", "kyyrrryk", ".kyrryk.", "..kkkk.." },   /* tongue */
    { "..kkkk..", ".kyyyyk.", "kykyykyk", "kyyyyyyk", "kyyyyyyk", "kykkkkyk", ".kyyyyk.", "..kkkk.." },   /* meh */
    { "..kkkk..", ".kyyyyk.", "kykyykyk", "kyyyyyyk", "kyyykkyk", "kykkyyyk", ".kyyyyk.", "..kkkk.." },   /* confused */
    { "..kkkk..", ".kyyyyk.", "kkkyykkk", "kybyybyk", "kybyybyk", "kybkkbyk", ".kbyybk.", "..kkkk.." },   /* cry */
    { "..wwww..", ".wwwwww.", "wkkwwkkw", "wkkwwkkw", "wwwkkwww", ".wwwwww.", "..wkwk..", "..wwww.." },   /* skull */
    { "..wwww..", ".wwwwww.", "wwkwwkww", "wwkwwkww", "wwwwwwww", "wwwwwwww", "wwwwwwww", "ww.ww.ww" },   /* ghost */
    { "bbyyyyy.", "bbyyyydd", "bbyyyyyy", "bbyyyydd", "bbyyyyyy", "..yyy...", "...yyy..", "....yy.." },   /* thumbs down */
    { "........", ".......g", "......gg", ".....gg.", "g...gg..", "gg.gg...", ".ggg....", "..g....." },   /* check */
    { "rr....rr", "rrr..rrr", ".rrrrrr.", "..rrrr..", "..rrrr..", ".rrrrrr.", "rrr..rrr", "rr....rr" },   /* cross */
    { "nnnnnnnn", ".yyryyy.", ".yyyyry.", "..yryy..", "..yyyy..", "...yr...", "...yy...", "........" },   /* pizza */
    { "..nnnn..", ".nnknnn.", "nnnnnnkn", "nknnnnnn", "nnnnknnn", "nnknnnnn", ".nnnnkn.", "..nnnn.." },   /* cookie */
    { "........", "...rrrr.", "..rrrrrr", "..rrwrrr", "..rrrrrr", "bbbbbbbb", "........", "........" },   /* cap */
    { "........", "..bbbb..", ".bwbbbb.", "eeeeeeee", "eyeeyeey", ".eeeeee.", "..y..y..", "........" },   /* ufo */
    { "..rrrr..", ".rwrrwr.", "rrrrrrrr", "rwrrrrwr", "rrrrrrrr", "..wwww..", "..wwww..", "..wwww.." },   /* mushroom */
    { "........", ".rrrrrr.", "rrr..rrr", "...rr...", "..rrrr..", ".rrwwrr.", ".rrrrrr.", "........" },   /* phone */
    { "y..yy..y", ".y.yy.y.", "..oooo..", "yyooooyy", "yyooooyy", "..oooo..", ".y.yy.y.", "y..yy..y" },   /* sun */
    { "...yyy..", "..yyy...", ".yyy....", ".yyy....", ".yyy....", ".yyy....", "..yyy...", "...yyy.." },   /* moon */
    { "...y....", "...y....", "..yyy...", "yyywyyy.", "..yyy...", "...y..w.", "...y.www", "......w." },   /* sparkle */
};

static const char *const names[EB_EMOJI_COUNT] = {
    "smile", "grin", "wink", "sad", "angry", "wow", "cool", "heart", "star", "thumbs up",
    "music", "sleepy", "question", "exclaim", "burger", "present", "fire", "zap", "coin", "sweat",
    "laugh", "love", "tongue", "meh", "confused", "cry", "skull", "ghost", "thumbs down", "check",
    "cross", "pizza", "cookie", "cap", "ufo", "mushroom", "phone", "sun", "moon", "sparkle",
};

const char *eb_emoji_name(int i) { return i >= 0 && i < EB_EMOJI_COUNT ? names[i] : ""; }

uint32_t eb_emoji_dot(int i, int x, int y)
{
    if (i < 0 || i >= EB_EMOJI_COUNT || x < 0 || x >= 8 || y < 0 || y >= 8) return 0;
    uint32_t rgb;
    switch (art[i][y][x]) {
    case 'k': rgb = 0x181820; break;      /* outline */
    case 'y': rgb = 0xF8D840; break;      /* yellow */
    case 'd': rgb = 0xC89828; break;      /* dark yellow */
    case 'w': rgb = 0xF8F8F8; break;
    case 'r': rgb = 0xE84040; break;
    case 'o': rgb = 0xF89030; break;
    case 'b': rgb = 0x68A8F8; break;
    case 'g': rgb = 0x60C860; break;
    case 'n': rgb = 0x986038; break;      /* brown */
    case 'e': rgb = 0x9098A8; break;      /* grey */
    default: return 0;
    }
    return rgb | 0x1000000u;
}

/* ---- typed shortcuts ------------------------------------------------------ */
/* the faces people type, each to its emoji; the longest are tried first */
static const struct { const char *text; uint8_t emoji; } SHORT[] = {
    { ">:-(", 4 }, { ">:(", 4 }, { ":'(", 25 }, { "T_T", 25 }, { ";_;", 25 },
    { ":-)", 0 }, { ":-D", 1 }, { ";-)", 2 }, { ":-(", 3 }, { ":-O", 5 }, { ":-o", 5 },
    { "B-)", 6 }, { "8-)", 6 }, { ":-P", 22 }, { ":-p", 22 }, { ":-|", 23 }, { ":-/", 24 },
    { ":)", 0 }, { "=)", 0 }, { ":D", 1 }, { "=D", 1 }, { ";)", 2 }, { ":(", 3 }, { "=(", 3 },
    { ":O", 5 }, { ":o", 5 }, { "<3", 7 }, { "XD", 20 }, { "xD", 20 },
    { ":P", 22 }, { ":p", 22 }, { ":|", 23 }, { ":/", 24 },
};

/* a name as typed between colons: its letters, no spaces ("thumbsup") */
static int code_is(const char *name, const char *t, int n)
{
    int k = 0;
    for (const char *c = name; *c; c++) {
        if (*c == ' ') continue;
        if (k >= n || t[k] != *c) return 0;
        k++;
    }
    return k == n;
}

static int alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

int eb_emoji_shortcut(const char *text, int len, int ended, int *start)
{
    if (!text || len < 2) return -1;
    for (size_t i = 0; i < sizeof SHORT / sizeof SHORT[0]; i++) {
        int n = 0;
        while (SHORT[i].text[n]) n++;
        if (!ended && alnum(SHORT[i].text[n - 1])) continue;     /* (the word may go on) */
        int at = len - n;
        if (at < 0 || (at > 0 && text[at - 1] != ' ')) continue;   /* (a word of its own: not inside a web address) */
        int same = 1;
        for (int k = 0; k < n && same; k++) same = text[at + k] == SHORT[i].text[k];
        if (!same) continue;
        if (start) *start = at;
        return SHORT[i].emoji;
    }
    if (text[len - 1] == ':') {                                   /* ":name:" */
        int open = len - 2;
        while (open >= 0 && text[open] != ':' && text[open] != ' ') open--;
        if (open < 0 || text[open] != ':' || (open > 0 && text[open - 1] != ' ')) return -1;
        int n = len - 1 - open - 1;
        if (n < 2) return -1;
        for (int i = 0; i < EB_EMOJI_COUNT; i++)
            if (code_is(names[i], text + open + 1, n)) { if (start) *start = open; return i; }
    }
    return -1;
}

void eb_emoji_code(int i, char *out, int cap)
{
    if (cap < 1) return;
    out[0] = 0;
    if (i < 0 || i >= EB_EMOJI_COUNT) return;
    const char *best = 0;                                         /* the shortest face for it */
    for (size_t k = 0; k < sizeof SHORT / sizeof SHORT[0]; k++)
        if (SHORT[k].emoji == i) {
            const char *t = SHORT[k].text;
            int n = 0, bn = 0;
            while (t[n]) n++;
            if (best) while (best[bn]) bn++;
            if (!best || n < bn) best = t;
        }
    int k = 0;
    if (best) { while (best[k] && k < cap - 1) { out[k] = best[k]; k++; } }
    else {                                                        /* else its name, between colons */
        if (k < cap - 1) out[k++] = ':';
        for (const char *c = names[i]; *c && k < cap - 1; c++) if (*c != ' ') out[k++] = *c;
        if (k < cap - 1) out[k++] = ':';
    }
    out[k] = 0;
}
