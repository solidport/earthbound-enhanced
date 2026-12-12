/* See emoji.h. The pictures: 8 rows of 8 dots, a letter for each colour. */
#include "emoji.h"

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
};

static const char *const names[EB_EMOJI_COUNT] = {
    "smile", "grin", "wink", "sad", "angry", "wow", "cool", "heart", "star", "thumbs up",
    "music", "sleepy", "question", "exclaim", "burger", "present", "fire", "zap", "coin", "sweat",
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
    default: return 0;
    }
    return rgb | 0x1000000u;
}
