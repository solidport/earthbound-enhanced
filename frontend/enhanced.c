/* Enhanced Options: settings file and the in-game options menu. */
#include "enhanced.h"
#include "emoji.h"
#include "v3scene.h"
#define NP_TRADE_PLAYERS 16
#include "version.h"
#include "updater.h"
#include "selfupdate.h"
#include "randomizer.h"
#include "ngcolour.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* the Wii U's own options: on the console, and in the menu test on a PC */
#if defined(__WIIU__) || defined(EB_MENU_ALL)
#define EB_MENU_WIIU 1
#else
#define EB_MENU_WIIU 0
#endif

eb_settings g_settings;

const char *const eb_size_names[EB_SIZE_COUNT] = { "4:3 (TV)", "Pixel perfect", "Square pixels", "16:9 Stretch",
                                                   "16:9 Widescreen" };
const char *const eb_smooth_names[EB_SMOOTH_COUNT] = { "Off", "Sharp", "Soft" };
static const char *const scan_names[EB_SCAN_COUNT] = { "Off", "Light", "Strong" };
static const char *const border_names[EB_BORDER_COUNT] = { "Black", "Ambient" };
static const char *const onoff_names[2] = { "Off", "On" };
#ifndef __WIIU__
static const char *const screen_names[2] = { "Window", "Full screen" };
#endif
static const char *const view_names[EB_VIEW_COUNT] = { "Original", "Third person", "First person" };
static const char *const chatwin_names[EB_CHATWIN_COUNT] = { "Shown", "New lines", "Hidden" };
static const char *const chatsize_names[3] = { "Small", "Medium", "Large" };
static const char *const chatwin_help[EB_CHATWIN_COUNT] = {
    "Always, in battles too.",
    "Briefly, when something new comes in.",
    "Only while you type.",
};
static const char *const drawn_names[2] = { "CPU", "GPU" };
static const char *const drawn_help[2] = {
    "CPU: the processor draws the 3D world.",
    "GPU: the Wii U's graphics chip draws it." };
static const char *const sound_engine_names[2] = { "CPU", "DSP" };
static const char *const sound_engine_help[2] = {
    "CPU: the processor, exactly as the SNES.",
    "DSP: the Wii U's digital signal processor." };
static const char *const gamepad_view_names[5] = { "Same as TV", "Original 2D", "Town map", "Online players", "Chat" };
static const char *const colours_names[EB_COLOURS_COUNT] = { "Original", "Warm TV", "Vivid", "Pastel", "Sepia",
                                                             "Greyscale", "Game Boy" };
static const char *const filter_names[EB_FILTER_COUNT] = { "Off", "Smooth edges", "Extra smooth" };

/* What each value does, for the frame at the bottom of the menu */
static const char *const size_help[EB_SIZE_COUNT] = {
    "4:3 (TV): the shape the game had on a TV.",
    "Pixel perfect: every pixel the same size.",
    "Square pixels: no TV stretching.",
    "16:9 Stretch: fills the screen, a little wide.",
    "16:9 Widescreen: more of the world." };
static const char *const smooth_help[EB_SMOOTH_COUNT] = {
    "Off: hard pixels.", "Sharp: clean pixels, soft edges.", "Soft: a gentle blur." };
static const char *const scan_help[EB_SCAN_COUNT] = {
    "Off: no lines.", "Light: faint lines.", "Strong: dark lines." };
static const char *const border_help[EB_BORDER_COUNT] = {
    "Black: plain bars.", "Ambient: a glow of the picture's colours." };
static const char *const view_help[EB_VIEW_COUNT] = {
    "Original: the game as it was, flat.",
    "Third person: from behind Ness.",
    "First person: right stick looks around." };
static const char *const gamepad_help[5] = {
    "Same as TV: both show the same picture.",
    "Original 2D: the flat game.",
    "Town map: the live map of this town.",
    "Online players: who is playing, or away.",
    "Chat: read and type online, on the GamePad." };
static const char *const filter_help[EB_FILTER_COUNT] = {
    "Off: the pixels as they are.",
    "Smooth edges: rounded diagonals.",
    "Extra smooth: rounder still, a little heavier." };
static const char *const colours_help[EB_COLOURS_COUNT] = {
    "Original: the game's own colours.", "Warm TV: like an old CRT.", "Vivid: richer colours.",
    "Pastel: soft and light.", "Sepia: an old photo.", "Greyscale: black and white.",
    "Game Boy: four shades of green." };
static const char *const fit_names[21] = { "100%", "99%", "98%", "97%", "96%", "95%", "94%", "93%", "92%", "91%", "90%",
    "89%", "88%", "87%", "86%", "85%", "84%", "83%", "82%", "81%", "80%" };
static const char *const volume_names[11] = { "Mute", "10%", "20%", "30%", "40%", "50%",
                                              "60%", "70%", "80%", "90%", "100%" };

/* ------------------------------------------------------------- settings */
void eb_settings_defaults(eb_settings *s)
{
    memset(s, 0, sizeof *s);
    s->picture_size = EB_SIZE_4_3;
    s->smoothing = EB_SMOOTH_OFF;
    s->scanlines = EB_SCAN_OFF;
    s->border = EB_BORDER_BLACK;
    s->volume = 10;
    s->show_fps = 0;
    s->bind[EB_BIND_A] = EB_PBIT(EB_PB_A);
    s->bind[EB_BIND_B] = EB_PBIT(EB_PB_B);
    s->bind[EB_BIND_X] = EB_PBIT(EB_PB_X);
    s->bind[EB_BIND_Y] = 0;                          /* (the game has no use for Y: it opens Online) */
    s->bind[EB_BIND_L] = EB_PBIT(EB_PB_L) | EB_PBIT(EB_PB_ZL);
    s->bind[EB_BIND_R] = EB_PBIT(EB_PB_R) | EB_PBIT(EB_PB_ZR);
    s->bind[EB_BIND_START] = EB_PBIT(EB_PB_PLUS);
    s->bind[EB_BIND_SELECT] = EB_PBIT(EB_PB_MINUS);
    s->bind[EB_BIND_MENU] = EB_PBIT(EB_PB_LSTICK);     /* (and - and + together, always) */
    s->bind[EB_BIND_ONLINE] = EB_PBIT(EB_PB_Y);        /* as Phantasy Star Online has it */
    s->bind[EB_BIND_CAMERA] = EB_PBIT(EB_PB_RSTICK);
    s->stick_moves = 1;
    s->check_updates = 1;
    s->save_logs = 1;
    s->v3_smooth = 1;
    s->v3_shadows = 1;
    s->renderer = 1;
    s->trade_news = 1;
    s->upnp = 0;                     /* (less secure: the relay is the way in) */
    s->relay = 1;
#ifdef __WIIU__
    s->sound_engine = 1;            /* the DSP: no crackle, and the processor's time back for the game */
#endif
}

static const struct { const char *key; size_t off; int count; } keys[] = {
    { "picture_size", offsetof(eb_settings, picture_size), EB_SIZE_COUNT },
    { "smoothing",    offsetof(eb_settings, smoothing),    EB_SMOOTH_COUNT },
    { "scanlines",    offsetof(eb_settings, scanlines),    EB_SCAN_COUNT },
    { "border",       offsetof(eb_settings, border),       EB_BORDER_COUNT },
    { "volume",       offsetof(eb_settings, volume),       11 },
    { "show_fps",     offsetof(eb_settings, show_fps),     2 },
    { "bind_a",       offsetof(eb_settings, bind[EB_BIND_A]),      1 << EB_PB_COUNT },
    { "bind_b",       offsetof(eb_settings, bind[EB_BIND_B]),      1 << EB_PB_COUNT },
    { "bind_x",       offsetof(eb_settings, bind[EB_BIND_X]),      1 << EB_PB_COUNT },
    { "bind_y",       offsetof(eb_settings, bind[EB_BIND_Y]),      1 << EB_PB_COUNT },
    { "bind_l",       offsetof(eb_settings, bind[EB_BIND_L]),      1 << EB_PB_COUNT },
    { "bind_r",       offsetof(eb_settings, bind[EB_BIND_R]),      1 << EB_PB_COUNT },
    { "bind_start",   offsetof(eb_settings, bind[EB_BIND_START]),  1 << EB_PB_COUNT },
    { "bind_select",  offsetof(eb_settings, bind[EB_BIND_SELECT]), 1 << EB_PB_COUNT },
    { "bind_menu",    offsetof(eb_settings, bind[EB_BIND_MENU]),   1 << EB_PB_COUNT },
    { "bind_online",  offsetof(eb_settings, bind[EB_BIND_ONLINE]), 1 << EB_PB_COUNT },
    { "bind_camera",  offsetof(eb_settings, bind[EB_BIND_CAMERA]), 1 << EB_PB_COUNT },
    { "stick_moves",  offsetof(eb_settings, stick_moves),  2 },
    { "check_updates", offsetof(eb_settings, check_updates), 2 },
    { "save_logs",    offsetof(eb_settings, save_logs),    2 },
    { "save_page",    offsetof(eb_settings, save_page),    9 },
    { "view",         offsetof(eb_settings, view3d),       EB_VIEW_COUNT },
    { "gamepad_view", offsetof(eb_settings, gamepad_view), 5 },
    { "colours",      offsetof(eb_settings, colours),      EB_COLOURS_COUNT },
    { "day_night",    offsetof(eb_settings, day_night),    2 },
    { "pixel_filter", offsetof(eb_settings, pixel_filter), EB_FILTER_COUNT },
    { "v3_smooth",    offsetof(eb_settings, v3_smooth),    2 },
    { "v3_shadows",   offsetof(eb_settings, v3_shadows),   2 },
    { "renderer",     offsetof(eb_settings, renderer),     2 },
    { "sound_engine", offsetof(eb_settings, sound_engine), 2 },
    { "instant_text", offsetof(eb_settings, instant_text), 2 },
    { "quick_battle", offsetof(eb_settings, quick_battle), 2 },
    { "rumble",       offsetof(eb_settings, rumble),       2 },
    { "save_on_exit", offsetof(eb_settings, save_on_exit), 2 },
    { "chat_window",  offsetof(eb_settings, chat_window),  EB_CHATWIN_COUNT },
    { "chat_size",    offsetof(eb_settings, chat_size),    3 },
    { "pic_width",    offsetof(eb_settings, pic_width),    21 },
    { "pic_height",   offsetof(eb_settings, pic_height),   21 },
    { "fullscreen",   offsetof(eb_settings, fullscreen),   2 },
    { "trade_news",   offsetof(eb_settings, trade_news),   2 },
    { "upnp_on",      offsetof(eb_settings, upnp),         2 },   /* (a new name: off for everyone at first, as 0.9.14 has it) */
    { "relay",        offsetof(eb_settings, relay),        2 },
};
#define NKEYS (int)(sizeof keys / sizeof keys[0])

int eb_settings_load(const char *path)
{
    eb_settings_defaults(&g_settings);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == ';' || *p == '#' || *p == '[' || !*p) continue;
        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = p, *e = eq - 1;
        while (e >= k && (*e == ' ' || *e == '\t')) *e-- = '\0';
        if (strcmp(k, "join_address") == 0) {          /* text: a host's name or address */
            char *v = eq + 1, *ve;
            while (*v == ' ' || *v == '\t') v++;
            ve = v + strlen(v);
            while (ve > v && (ve[-1] == '\n' || ve[-1] == '\r' || ve[-1] == ' ' || ve[-1] == '\t')) *--ve = '\0';
            snprintf(g_settings.join_address, sizeof g_settings.join_address, "%s", v);
            continue;
        }
        int v = (int)strtol(eq + 1, NULL, 0);
        for (int i = 0; i < NKEYS; i++)
            if (strcmp(k, keys[i].key) == 0 && v >= 0 && v < keys[i].count)
                *(int *)((char *)&g_settings + keys[i].off) = v;
    }
    fclose(f);
    eb_binds_fix(&g_settings);
    return 1;
}

/* one bit of a mask (the lowest), or 0 */
static int one_bit(int m) { return m & -m; }
void eb_binds_fix(eb_settings *s)
{
    eb_settings d;
    eb_settings_defaults(&d);
    for (int a = EB_BIND_GAME; a < EB_BIND_COUNT; a++) {
        int m = s->bind[a] & ((1 << EB_PB_COUNT) - 1) & ~(EB_PBIT(EB_PB_HOME) | 0x1FF800);   /* (not HOME, not the D-pad) */
        if (!m) m = d.bind[a];                                   /* none: the usual one */
        m = one_bit(m);
        for (int b = EB_BIND_GAME; b < a; b++) if (s->bind[b] == m) m = 0;   /* (taken by another of these) */
        if (!m) {                                                /* the usual one, or any free one */
            m = d.bind[a];
            for (int b = EB_BIND_GAME; b < a; b++) if (s->bind[b] == m) m = 0;
            for (int pb = 0; !m && pb < EB_PB_COUNT; pb++) {
                int bit = EB_PBIT(pb), used = pb == EB_PB_HOME || (bit & 0x1FF800) || pb == EB_PB_A || pb == EB_PB_B;
                for (int b = EB_BIND_GAME; b < a; b++) used |= s->bind[b] == bit;
                if (!used) m = bit;
            }
        }
        s->bind[a] = m;
        for (int g = 0; g < EB_BIND_GAME; g++) s->bind[g] &= ~m;   /* a button does one thing: these come first */
    }
}

int eb_settings_save(const char *path)
{
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "; EarthBound Enhanced settings. Change these in the game:\n"
               "; open Enhanced Options with the left stick button, or - and + together.\n"
               "[enhanced]\n");
    for (int i = 0; i < NKEYS; i++)
        fprintf(f, "%s = %d\n", keys[i].key, *(const int *)((const char *)&g_settings + keys[i].off));
    fprintf(f, "join_address = %s\n", g_settings.join_address);
    int bad = ferror(f);
    if (fclose(f) != 0 || bad) { remove(tmp); return -1; }
    remove(path);
    return rename(tmp, path) == 0 ? 0 : -1;
}

/* ----------------------------------------------------------------- font */
/* EarthBound's main font: 96 glyphs of 16x16 at 1 bit per pixel (0 = ink),
 * left half then right half, plus a width table. Offsets are for the
 * verified US ROM without a copier header. */
#define FONT_GFX_OFF   0x210CDA
#define FONT_WIDTH_OFF 0x210C7A
#define TINY_GFX_OFF   0x211F9A          /* the small font: 96 glyphs of 8x8, 1 bit per pixel (0 = ink), 6 wide */
static const uint8_t *font_gfx, *font_w, *tiny_gfx;

static int glyph_index(char c)
{
    int g = (unsigned char)c - 0x20;
    return (g < 0 || g >= 96) ? 0 : g;
}

#define EMOJI_ADV (EB_EMOJI_SIZE + 2)    /* an emoji in a line of the game's letters: its width, and a gap */
/* '@' (the chat's "@Name"): the game's font has a dot there, so our own,
 * as tall as its capitals */
static const char *const at_rows[8] = {
    "..####.", ".#....#", "#..##.#", "#.#.#.#", "#.#.#.#", "#..###.", ".#.....", "..####.",
};
#define AT_ADV 8
/* a whole UTF-8 character (a lead byte, then 0x80..0xBF): the game's font
 * has none, so it's left out; a byte 0x80.. on its own is an emoji */
static const char *skip_utf8(const char *s)
{
    if ((unsigned char)*s < 0xC0) return s;
    s++;
    while (((unsigned char)*s & 0xC0) == 0x80) s++;
    return s;
}
int eb_text_width(const char *s)
{
    int w = 0;
    if (!font_w) return 0;
    while (*s) {
        const char *n = skip_utf8(s);
        if (n != s) { s = n; continue; }
        w += eb_emoji_index((unsigned char)*s) >= 0 ? EMOJI_ADV : *s == '@' ? AT_ADV : font_w[glyph_index(*s)] + 1;
        s++;
    }
    return w;
}

static int draw_w = EB_SCR_W;          /* stride of the picture being drawn on */

static inline void put(uint16_t *buf, int x, int y, uint16_t c)
{
    if ((unsigned)x < (unsigned)draw_w && (unsigned)y < EB_SCR_H) buf[y * draw_w + x] = c;
}

/* y is the top of the text line; letters occupy roughly y..y+10. */
void eb_draw_text(uint16_t *buf, int x, int y, const char *s, uint16_t color)
{
    if (!font_gfx) return;
    for (; *s; s++) {
        const char *nx = skip_utf8(s);
        if (nx != s) { s = nx - 1; continue; }         /* (a UTF-8 character: left out) */
        int e = eb_emoji_index((unsigned char)*s);
        if (e >= 0) {                                  /* an emoji: its own picture, in its own colours */
            for (int r = 0; r < EB_EMOJI_SIZE; r++)
                for (int b = 0; b < EB_EMOJI_SIZE; b++) {
                    uint32_t d = eb_emoji_dot(e, b, r);
                    if (d) put(buf, x + 1 + b, y + 1 + r, (uint16_t)((((d >> 16) & 0xF8) << 8) | (((d >> 8) & 0xFC) << 3) | ((d & 0xF8) >> 3)));
                }
            x += EMOJI_ADV;
            continue;
        }
        if (*s == '@') {
            for (int r = 0; r < 8; r++)
                for (int b = 0; at_rows[r][b]; b++) if (at_rows[r][b] == '#') put(buf, x + b, y + 1 + r, color);
            x += AT_ADV;
            continue;
        }
        int g = glyph_index(*s);
        const uint8_t *c = font_gfx + g * 32;
        int w = font_w[g] + 1;
        for (int r = 0; r < 16; r++)
            for (int b = 0; b < w && b < 16; b++) {
                uint8_t byte = b < 8 ? c[r] : c[16 + r];
                if (!((byte >> (7 - (b & 7))) & 1)) put(buf, x + b, y + r - 2, color);
            }
        x += w;
    }
}

/* ------------------------------------------------------------- drawing */
#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
#define C_WHITE   RGB(248, 248, 248)
#define C_GREY    RGB(150, 150, 160)
#define C_DIM     RGB(100, 100, 112)
#define C_GOLD    RGB(248, 216, 120)
/* a New Game+ cycle's colour (ngcolour.h), for names */
static uint16_t ng_565(int tier) { tier = eb_ng_tier(tier); return RGB(eb_ng_rgb[tier][0], eb_ng_rgb[tier][1], eb_ng_rgb[tier][2]); }
#define C_WIN     RGB(16, 16, 24)
#define C_EDGE    RGB(200, 200, 208)
#define C_SEL     RGB(48, 56, 88)
#define C_EDIT    RGB(88, 64, 24)

static void fill(uint16_t *buf, int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) put(buf, i, j, c);
}

/* An EarthBound-style window: dark inside, light double border, round corners. */
static void window(uint16_t *buf, int x, int y, int w, int h)
{
    fill(buf, x + 2, y, w - 4, h, C_EDGE);
    fill(buf, x, y + 2, w, h - 4, C_EDGE);
    fill(buf, x + 1, y + 1, w - 2, h - 2, C_EDGE);
    fill(buf, x + 2, y + 2, w - 4, h - 4, C_WIN);
    fill(buf, x + 3, y + 3, w - 6, 1, C_DIM);
    fill(buf, x + 3, y + h - 4, w - 6, 1, C_DIM);
    fill(buf, x + 3, y + 3, 1, h - 6, C_DIM);
    fill(buf, x + w - 4, y + 3, 1, h - 6, C_DIM);
}

/* Small arrows drawn as pixels (the game font has no arrow glyphs). */
static void arrow_right(uint16_t *buf, int x, int y, uint16_t c)
{
    for (int i = 0; i < 4; i++) fill(buf, x + i, y + i, 1, 7 - 2 * i, c);
}
static void arrow_left(uint16_t *buf, int x, int y, uint16_t c)
{
    for (int i = 0; i < 4; i++) fill(buf, x + 3 - i, y + i, 1, 7 - 2 * i, c);
}

static uint16_t dim565(uint16_t p, int keep /* 0..256 */)
{
    int r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
    r = r * keep >> 8; g = g * keep >> 8; b = b * keep >> 8;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

void eb_draw_fps(uint16_t *buf, int width, double fps)
{
    char t[24];
    snprintf(t, sizeof t, "%.1f fps", fps);
    int w = eb_text_width(t);
    for (int j = 2; j < 15; j++)
        for (int i = 2; i < w + 8; i++) buf[j * width + i] = dim565(buf[j * width + i], 90);
    draw_w = width;
    eb_draw_text(buf, 5, 3, t, C_WHITE);
    draw_w = EB_SCR_W;
}

/* A small EarthBound-style window with a title and up to three lines, centred over the
 * original 256 columns (also in a 16:9 picture). */
void eb_draw_panel(uint16_t *buf, int width, int y, const char *l1, const char *l2, const char *l3, const char *l4, uint16_t c2)
{
    const char *more[3] = { l2, l3, l4 };
    int nmore = 0;
    for (int i = 0; i < 3; i++) if (more[i] && *more[i]) more[nmore++] = more[i];
    draw_w = width;
    int w = eb_text_width(l1);
    for (int i = 0; i < nmore; i++) if (eb_text_width(more[i]) > w) w = eb_text_width(more[i]);
    w += 20;
    if (w > 248) w = 248;
    int x = (width - w) / 2, h = 24 + 14 * nmore;
    window(buf, x, y, w, h);
    eb_draw_text(buf, x + 10, y + 6, l1, C_WHITE);
    for (int i = 0; i < nmore; i++) eb_draw_text(buf, x + 10, y + 20 + 14 * i, more[i], c2 ? c2 : C_GOLD);
    draw_w = EB_SCR_W;
}

void eb_draw_toast(uint16_t *buf, int width, const char *text)
{
    int w = eb_text_width(text) + 12, x0 = (width - w) / 2, y0 = EB_SCR_H - 22;
    if (x0 < 0) { x0 = 0; w = width; }          /* too long: never draw outside the picture */
    for (int j = y0; j < y0 + 16; j++)
        for (int i = x0; i < x0 + w; i++) buf[j * width + i] = dim565(buf[j * width + i], 70);
    draw_w = width;
    eb_draw_text(buf, x0 + 6, y0 + 3, text, C_GOLD);
    draw_w = EB_SCR_W;
}

void eb_dim(uint16_t *px, size_t n)
{
    for (size_t i = 0; i < n; i++) px[i] = dim565(px[i], 112);
}

/* ----------------------------------------------------------------- menu */
enum { K_CHOICE, K_PAGE, K_ACTION, K_TEXT, K_BIND };
enum { P_MAIN, P_DISPLAY, P_VIEW3D, P_SOUND, P_CONTROLS, P_GAMEPLAY, P_UPDATES, P_ADVANCED, P_ABOUT, P_CONFIRM, P_GAMEINFO, P_NEWGAME, P_NGPLUS, P_UPDREADY, P_ONLINE, P_ONLINE_LAN, P_TRADE, P_NOTES, P_HOSTNET, P_TRADEASK, P_PROFILE, P_PROFBOSS, P_PLAYER, P_PLAYERS, P_TRADEWAIT, P_TRADEDONE, P_COUNT };
enum { A_RESUME, A_BACK, A_RESET_CONTROLS, A_CHECK_UPDATE, A_INSTALL_UPDATE, A_RESTART, A_EXIT,
       A_CONFIRM_YES, A_NG_ORIGINAL, A_NG_SHUFFLE, A_NG_BALANCED, A_NG_CHAOS, A_NGP_SLOT1, A_NGP_SLOT2, A_NGP_SLOT3, A_NGP_LATER, A_UPD_NOW, A_GPU_TEST, A_SND_TEST,
       A_ON_HOST, A_ON_CHAT, A_ON_LEAVE, A_ON_JOIN0, A_ON_JOIN5 = A_ON_JOIN0 + 5, A_ON_PLAYER0, A_ON_PLAYERN = A_ON_PLAYER0 + EB_ONLINE_PLAYERS - 1, A_TR_READY, A_TR_CANCEL, A_ON_JOINADDR, A_ON_JOINCODE, A_TR_ACCEPT, A_TR_DECLINE, A_PB_NEXT, A_PB_PREV, A_PL_WHISPER, A_PL_PROFILE, A_PL_TRADE, A_TR_WAITCANCEL, A_TR_DONEOK };

typedef struct {
    int kind;
    const char *label;
    int *value;                     /* K_CHOICE */
    int count;
    const char *const *names;
    int target;                     /* K_PAGE page / K_ACTION action */
    const char *help;               /* shown in the frame at the bottom */
    const char *const *value_help;  /* K_CHOICE: a sentence about each value, after help */
} item_t;

#define PAGE_ITEMS 20                   /* a page's options at most (eb_menu_check_help checks) */
typedef struct {
    const char *title;
    item_t items[PAGE_ITEMS];
    int n;
} page_t;

static page_t pages[P_COUNT];
static char info_line[64] = "Picture output: unknown";
static char updates_label[32] = "Updates";
static char update_line[96] = "";
static char launcher_line[64] = "";
static char restart_label[32] = "Restart game";
static char exit_label[32] = "Exit game";
static char confirm_title[32] = "", confirm_line1[48] = "", confirm_line2[48] = "";
static char ready_line1[48] = "", ready_line2[48] = "", ready_now[32] = "Restart now";
static int can_save, save_slot, save_forced;
static int confirm_action, request, can_relaunch;
/* "Game Session" page and the questions asked in the game's own new-game setup */
static char game_line1[48] = "", game_line2[48] = "", game_line3[48] = "", game_line4[48] = "", game_line5[48] = "";
static char gs_online_game[48] = "", gs_online_addr[48] = "", gs_online_room[48] = "";   /* Game Session, while online */
static int modal, ng_mode = -1, ngp_slot = -1;
/* Online pages: lines from the frontend */
static const eb_online_hooks *on_hooks;
static int on_state = EB_ONLINE_UNAVAILABLE, on_nplayers, on_max = EB_ONLINE_PLAYERS, on_ngames, on_scanning;
static char on_status[64] = "Online play is not available.";
static char on_player[EB_ONLINE_PLAYERS][48], on_game[6][48];
static char on_players_label[32] = "Online players";   /* "Online players 3/16" */
static char on_detail[EB_ONLINE_PLAYERS][24];             /* each line's right side ("you, host", "40 ms") */
static int on_away[EB_ONLINE_PLAYERS], on_you[EB_ONLINE_PLAYERS];
static char on_lan_status[64] = "Looking for games...";
/* the Trade page */
static char tr_status[64] = "", tr_offer[64] = "", tr_ready_label[32] = "Ready to trade";
static char tr_ask_line[64] = "";                 /* "<who> would like to trade with you." */
static char td_line[3][48];                       /* a trade done: with whom, what you gave, what you got */
static char tw_line[64] = "", tw_secs[32] = "";    /* asked: "Waiting for <who> to answer...", "60 seconds left" */
static char tr_with_line[48] = "";                 /* the Trade page: "With: <who>" (who it's with: fixed) */
/* Player Profile: its lines, and the bosses beaten, a page of them at a time */
#define PB_PER_PAGE 9                   /* (with Next, Previous and Back: no scrolling) */
#define PB_LINES 10
static char pf_line[EB_PROFILE_LINES][48], pf_bosses[48] = "Bosses beaten";
static int pf_n;
static char pf_title[40] = "Player Profile";
/* your own record, kept while the pages show someone else's (pv_mode) */
static char own_line[EB_PROFILE_LINES][48], own_bosses[48] = "Bosses beaten", own_all[EB_RECORD_BOSSES_MAX][48];
static int own_n, own_nb, pv_mode;
/* a player picked on the Online page (or on the map): their line, name */
static int pl_line;
static char pl_title[24];
static char pb_all[EB_RECORD_BOSSES_MAX][48], pb_line[PB_LINES][48], pb_title[40] = "Bosses beaten";
static int pb_n, pb_page;
static char tr_with_s[NP_TRADE_PLAYERS][20], tr_item_s[EB_TRADE_LIST][32], tr_money_s[12][20];
static const char *tr_with_n[NP_TRADE_PLAYERS], *tr_item_n[EB_TRADE_LIST], *tr_money_n[12];
static int tr_with, tr_item, tr_money, tr_nwith, tr_has_offer, tr_session, tr_locked, tr_others;
static char tr_purse[32];
static char ngp_label[3][48];
static int touch_cursor = -1;                  /* a tap on the GamePad: the option it picked, and its button */
static uint16_t touch_press;
static const char installed_line[] = "Installed version: " EB_VERSION_STRING;

/* refresh the lines that show the updater's state */
static void refresh_update_lines(void)
{
    const upd_status_t *u = upd_status();
    snprintf(updates_label, sizeof updates_label, u->state == UPD_AVAILABLE ? "Updates   (new version!)" : "Updates");
    int installed = u->state == UPD_INSTALLED;
    if (installed && can_relaunch)
        snprintf(update_line, sizeof update_line, "Installed: choose Restart and update");
    else if (installed)
        snprintf(update_line, sizeof update_line, "Installed: choose Exit and update");
    else
        snprintf(update_line, sizeof update_line, "%s", upd_status_text());
    if (!upd_launcher_version())
        launcher_line[0] = 0;                                  /* PC: no separate launcher */
    else if (upd_newer_launcher() && !lu_available())
        snprintf(launcher_line, sizeof launcher_line, "Launcher v%d (v%d in the Wii U ZIP)",
                 upd_launcher_version(), upd_latest_launcher());
    else if (upd_newer_launcher())
        snprintf(launcher_line, sizeof launcher_line, "Launcher v%d (v%d available)",
                 upd_launcher_version(), upd_latest_launcher());
    else
        snprintf(launcher_line, sizeof launcher_line, "Launcher version: v%d", upd_launcher_version());
    snprintf(exit_label, sizeof exit_label, "%s", installed && !can_relaunch ? "Exit and update" : "Exit game");
    snprintf(restart_label, sizeof restart_label, "%s",
             u->state == UPD_INSTALLED && can_relaunch ? "Restart and update" : "Restart game");
}

void eb_menu_set_can_relaunch(int yes) { can_relaunch = yes; }
static int (*gpu_test_fn)(char *out, size_t cap), (*snd_test_fn)(char *out, size_t cap);
static char gpu_line[96] = "Draws a small 3D scene on the Wii U's graphics chip and checks it.";
static char snd_line[96] = "Plays a short chime on the Wii U's sound chip, next to the game's sound.";
void eb_menu_set_hw_tests(int (*gpu)(char *out, size_t cap), int (*snd)(char *out, size_t cap)) { gpu_test_fn = gpu; snd_test_fn = snd; }
void eb_menu_set_can_save(int yes, int slot)
{
    can_save = yes;
    save_slot = slot;
}
void eb_menu_set_save_forced(int on) { save_forced = on; }
/* "Save when closing", locked on: not to be changed, shown On */
static const char *const save_forced_help = "Always on once you've played online, until you restart the game.";
static int item_forced(const item_t *it) { return save_forced && it->kind == K_CHOICE && it->value == &g_settings.save_on_exit; }

void eb_menu_set_online_session(const char *game, const char *address, const char *room)
{
    snprintf(gs_online_game, sizeof gs_online_game, "%s%s", game && game[0] ? "Online: " : "", game ? game : "");
    snprintf(gs_online_addr, sizeof gs_online_addr, "%s", address ? address : "");
    snprintf(gs_online_room, sizeof gs_online_room, "%s", room ? room : "");
}

void eb_menu_set_game_info(const char *l1, const char *l2, const char *l3, const char *l4, const char *l5)
{
    snprintf(game_line5, sizeof game_line5, "%s", l5 ? l5 : "");
    snprintf(game_line4, sizeof game_line4, "%s", l4 ? l4 : "");
    snprintf(game_line1, sizeof game_line1, "%s", l1 ? l1 : "");
    snprintf(game_line2, sizeof game_line2, "%s", l2 ? l2 : "");
    snprintf(game_line3, sizeof game_line3, "%s", l3 ? l3 : "");
}

static void pb_fill(void)
{
    int pages_n = pb_n ? (pb_n + PB_PER_PAGE - 1) / PB_PER_PAGE : 1;
    if (pb_page >= pages_n) pb_page = pages_n - 1;
    if (pb_page < 0) pb_page = 0;
    for (int i = 0; i < PB_LINES; i++) {
        int k = pb_page * PB_PER_PAGE + i;
        if (i >= PB_PER_PAGE) pb_line[i][0] = 0;                 /* (a spare line: empty, so hidden) */
        else snprintf(pb_line[i], sizeof pb_line[i], "%s", k < pb_n ? pb_all[k] : (k == 0 ? "None yet." : ""));
    }
    if (pages_n > 1) snprintf(pb_title, sizeof pb_title, "Bosses beaten (%d of %d)", pb_page + 1, pages_n);
    else snprintf(pb_title, sizeof pb_title, "Bosses beaten");
}

/* the profile pages' lines: yours, or someone else's */
static void pf_show(const char *const *lines, int n, const char *bosses, const char *const *boss_lines, int nb)
{
    if (n > EB_PROFILE_LINES) n = EB_PROFILE_LINES;
    for (int i = 0; i < EB_PROFILE_LINES; i++) snprintf(pf_line[i], sizeof pf_line[i], "%s", i < n && lines[i] ? lines[i] : "");
    pf_n = n < 0 ? 0 : n;
    snprintf(pf_bosses, sizeof pf_bosses, "%s", bosses ? bosses : "");
    if (nb > EB_RECORD_BOSSES_MAX) nb = EB_RECORD_BOSSES_MAX;
    for (int i = 0; i < nb; i++) snprintf(pb_all[i], sizeof pb_all[i], "%s", boss_lines && boss_lines[i] ? boss_lines[i] : "");
    pb_n = nb < 0 ? 0 : nb;
    pb_fill();
}
static int pf_tier, own_tier, other_tier;   /* the "Game mode:" line's New Game+ colour: shown, yours, someone's */
void eb_menu_profile_mode(int someone, int tier) { if (someone) other_tier = tier; else own_tier = tier; }
static void pf_show_own(void)
{
    const char *l[EB_PROFILE_LINES], *b[EB_RECORD_BOSSES_MAX];
    for (int i = 0; i < EB_PROFILE_LINES; i++) l[i] = own_line[i];
    for (int i = 0; i < own_nb; i++) b[i] = own_all[i];
    pv_mode = 0;
    snprintf(pf_title, sizeof pf_title, "Player Profile");
    pf_tier = own_tier;
    pf_show(l, own_n, own_bosses, b, own_nb);
}
void eb_menu_set_profile(const char *const *lines, int n, const char *bosses, const char *const *boss_lines, int nb)
{
    if (n > EB_PROFILE_LINES) n = EB_PROFILE_LINES;
    for (int i = 0; i < EB_PROFILE_LINES; i++) snprintf(own_line[i], sizeof own_line[i], "%s", i < n && lines[i] ? lines[i] : "");
    own_n = n < 0 ? 0 : n;
    snprintf(own_bosses, sizeof own_bosses, "%s", bosses ? bosses : "Bosses beaten");
    if (nb > EB_RECORD_BOSSES_MAX) nb = EB_RECORD_BOSSES_MAX;
    for (int i = 0; i < nb; i++) snprintf(own_all[i], sizeof own_all[i], "%s", boss_lines[i] ? boss_lines[i] : "");
    own_nb = nb < 0 ? 0 : nb;
    if (!pv_mode) pf_show_own();
}


int eb_menu_take_request(void)
{
    int r = request;
    request = EB_REQ_NONE;
    return r;
}

void eb_menu_set_info(const char *s)
{
    snprintf(info_line, sizeof info_line, "%s", s);
}
static int active, page, cursor[P_COUNT], anim, held_frames;
static uint16_t prev_pad;
static uint16_t open_held;                   /* buttons held when it opened: nothing until each is let go */
static int editing, edit_old, saved_timer;  /* A on a setting edits it; A again saves */
static int capturing, capture_timer, capture_result; /* waiting for a button to assign */
static int capture_note;                            /* that button can't come here (a menu would have none) */
static int one_bit(int m);

static const char *pb_name(int pb)
{
    switch (pb) {
    case EB_PB_A: return "A";       case EB_PB_B: return "B";
    case EB_PB_X: return "X";       case EB_PB_Y: return "Y";
    case EB_PB_MINUS: return "-";   case EB_PB_PLUS: return "+";
    case EB_PB_LSTICK: return "L-stick"; case EB_PB_RSTICK: return "R-stick";
    case EB_PB_L: return "L";       case EB_PB_R: return "R";
    case EB_PB_ZL: return "ZL";     case EB_PB_ZR: return "ZR";
    default: return "?";
    }
}

static void bind_text(int mask, char *out, size_t cap)
{
    out[0] = 0;
    if (!mask) { snprintf(out, cap, "(none)"); return; }
    for (int pb = 0; pb < EB_PB_COUNT; pb++)
        if (mask & EB_PBIT(pb)) {
            size_t n = strlen(out);
            snprintf(out + n, cap - n, "%s%s", n ? " / " : "", pb_name(pb));
        }
}

int eb_menu_capturing(void) { return active && capturing; }

void eb_menu_capture(int pb)
{
    if (!capturing) return;
    /* the D-pad and HOME can't be assigned */
    if (pb < 0 || pb >= EB_PB_COUNT || pb == EB_PB_HOME || (pb >= 11 && pb <= 20)) return;
    item_t *it = &pages[page].items[cursor[page]];
    int bit = EB_PBIT(pb), t = (int)(it->value - g_settings.bind);
    if (t < 0 || t >= EB_BIND_COUNT) return;
    /* a button does one job: one that's in use swaps with this one's (the
     * port's own buttons are never left without one) */
    int old = g_settings.bind[t];
    if (old == bit) { capturing = 0; capture_result = 1; prev_pad = 0xFFFF; return; }
    for (int i = 0; i < EB_BIND_COUNT; i++) {
        if (i == t || !(g_settings.bind[i] & bit)) continue;
        int rest = g_settings.bind[i] & ~bit;
        if (i >= EB_BIND_GAME) {
            if (!old) { capture_note = 1; return; }          /* (it would be left with none: not that button) */
            rest = one_bit(old);
        } else if (!rest) rest = old;
        g_settings.bind[i] = rest;
    }
    *it->value = bit;
    if (t >= EB_BIND_GAME)                                   /* (the port's own: one button, not also the game's) */
        for (int g = 0; g < EB_BIND_GAME; g++) g_settings.bind[g] &= ~bit;
    capture_note = 0;
    capturing = 0;
    capture_result = 1;
    prev_pad = 0xFFFF;                       /* ignore that press in the menu */
}

/* The main page as built; "Game Session" is shown only while a game is being
 * played (not on the title or file screens). */
static page_t main_all;
static int game_info_shown;
void eb_menu_show_game_info(int show) { game_info_shown = show; }
/* Display without "Side borders" when the picture fills the screen's width
 * (16:9 stretch and widescreen): there are no sides then */
static page_t display_all, view3d_all;
/* a page showing only the items that apply now: hide(item) says which not */
static void filter_page(int pg, const page_t *all, int (*hide)(const item_t *))
{
    page_t *p = &pages[pg];
    int n = 0;
    item_t *was = cursor[pg] < p->n ? &p->items[cursor[pg]] : NULL;
    const int *was_value = was ? was->value : NULL;
    const char *was_label = was ? was->label : NULL;
    for (int i = 0; i < all->n; i++) {
        if (hide(&all->items[i])) continue;
        p->items[n++] = all->items[i];
    }
    p->n = n;
    for (int i = 0; i < n; i++)                  /* the cursor stays on the same item */
        if (p->items[i].value == was_value && p->items[i].label == was_label) { cursor[pg] = i; break; }
    if (cursor[pg] >= n) cursor[pg] = n - 1;
}
/* side borders: not with a picture that fills the screen */
static int hide_display(const item_t *it)
{
    if (it->kind == K_PAGE && it->target == P_VIEW3D) return !game_info_shown;   /* (the camera: while playing) */
    int full = g_settings.picture_size == EB_SIZE_STRETCH || g_settings.picture_size == EB_SIZE_WIDE;
    return full && it->value == &g_settings.border;
}
/* the 3D settings only with a 3D view: Original is the game's own picture */
static int hide_view3d(const item_t *it)
{
    if (g_settings.view3d != EB_VIEW_ORIGINAL) return 0;
    return it->value == &g_settings.renderer || it->value == &g_settings.v3_smooth || it->value == &g_settings.v3_shadows;
}
static void filter_display(void) { filter_page(P_DISPLAY, &display_all, hide_display); }
static void filter_view3d(void) { filter_page(P_VIEW3D, &view3d_all, hide_view3d); }
/* Online: what applies to being in a game or not */
static page_t online_all, lan_all, trade_all;
static int hide_online(const item_t *it)
{
    if (it->kind == K_ACTION && it->target == A_ON_CHAT) return on_state != EB_ONLINE_IN_GAME;
    if (it->kind == K_PAGE && it->target == P_PLAYERS) return on_state != EB_ONLINE_IN_GAME;
    if (it->kind == K_ACTION && it->target == A_ON_LEAVE) return on_state != EB_ONLINE_IN_GAME && on_state != EB_ONLINE_JOINING;
    if (it->kind == K_ACTION && it->target == A_BACK) return on_state == EB_ONLINE_JOINING;   /* joining: Leave only (B still goes back) */
    if (it->kind == K_CHOICE) return on_state == EB_ONLINE_JOINING;   /* the chat's settings: once in the game */
    if (it->kind == K_TEXT && (it->label == gs_online_addr || it->label == gs_online_room))   /* as in Game Session */
        return !it->label[0] || (on_state != EB_ONLINE_IN_GAME && on_state != EB_ONLINE_JOINING);
    if (it->kind == K_PAGE && (it->target == P_HOSTNET || it->target == P_ONLINE_LAN))
        return on_state != EB_ONLINE_OFF;
    return 0;
}
static int hide_lan(const item_t *it)
{
    if (it->kind == K_ACTION && it->target >= A_ON_JOIN0 && it->target <= A_ON_JOIN5) return it->target - A_ON_JOIN0 >= on_ngames;
    return 0;
}
static void go_page(int pg);
static int hide_trade(const item_t *it)
{
    if (it->kind == K_TEXT && it->label == tr_offer) return !tr_has_offer;
    if (it->kind == K_TEXT && it->label == tr_purse) return !tr_purse[0];
    if (it->kind == K_TEXT && it->label == tr_with_line) return !tr_with_line[0];
    if (it->kind == K_ACTION && (it->target == A_TR_READY || it->target == A_TR_CANCEL)) return !tr_session;
    if (it->kind == K_CHOICE) return !tr_nwith && !tr_session;     /* nobody near: nothing to pick */
    return 0;
}
static void filter_trade(void)
{
    if (page == P_TRADE && (on_state != EB_ONLINE_IN_GAME || !tr_others)) { go_page(P_ONLINE); return; }   /* everyone left */
    filter_page(P_TRADE, &trade_all, hide_trade);
}
static void filter_online(void)
{
    filter_page(P_ONLINE, &online_all, hide_online);
}
/* Online players: a line each, you first */
static page_t players_all;
static int hide_players(const item_t *it)
{
    if (it->kind == K_ACTION && it->target >= A_ON_PLAYER0 && it->target <= A_ON_PLAYERN)
        return on_state != EB_ONLINE_IN_GAME || it->target - A_ON_PLAYER0 >= on_nplayers;
    return 0;
}
static void filter_players(void) { filter_page(P_PLAYERS, &players_all, hide_players); }
/* Game Session: the online lines only while in an online game */
static page_t gameinfo_all;
static int hide_gameinfo(const item_t *it)
{
    if (it->kind == K_TEXT && (it->label == gs_online_game || it->label == gs_online_addr || it->label == gs_online_room))
        return !it->label[0] || (on_state != EB_ONLINE_IN_GAME && on_state != EB_ONLINE_JOINING);
    return 0;
}
static void filter_gameinfo(void) { filter_page(P_GAMEINFO, &gameinfo_all, hide_gameinfo); }
/* Player Profile: the lines there are; the boss pages' turns where they go */
static page_t profile_all, profboss_all;
static int hide_profile(const item_t *it) { return (it->kind == K_TEXT || it->kind == K_PAGE) && !it->label[0]; }
/* a player's page: what you can do with them (and yourself: your profile) */
static int pl_kind(void)
{
    char name[24];
    return on_hooks && on_hooks->player ? on_hooks->player(pl_line, name, sizeof name) : -1;
}
static int hide_player(const item_t *it)
{
    int k = pl_kind();
    if (it->kind == K_ACTION && it->target == A_PL_WHISPER) return k < 0;
    if (it->kind == K_ACTION && it->target == A_PL_TRADE) return k != 0;      /* (not with yourself) */
    if (it->kind == K_ACTION && it->target == A_PL_PROFILE) return k < 0;
    return 0;
}
static page_t player_all;
static const char trade_help_on[] = "Ask them to swap goods and money. Both say yes first.";
static const char trade_help_off[] = "Get on the same screen as them to trade.";
/* Trade on a player's page: greyed (and A does nothing) unless they're on
 * the screen with you; its help says why */
static int pl_trade_ok(void) { return on_hooks && on_hooks->trade_ok && on_hooks->trade_ok(pl_line); }
static void filter_player(void)
{
    filter_page(P_PLAYER, &player_all, hide_player);
    for (int i = 0; i < pages[P_PLAYER].n; i++)
        if (pages[P_PLAYER].items[i].target == A_PL_TRADE && pages[P_PLAYER].items[i].kind == K_ACTION)
            pages[P_PLAYER].items[i].help = pl_trade_ok() ? trade_help_on : trade_help_off;
}
static int dimmed(const item_t *it) { return page == P_PLAYER && it->kind == K_ACTION && it->target == A_PL_TRADE && !pl_trade_ok(); }
/* a player's page, for an Online players line: 0 if there is no one
 * there (yourself: Whisper, a note only you see, and your profile) */
static int open_player(int line)
{
    char name[24] = "";
    int k = on_hooks && on_hooks->player ? on_hooks->player(line, name, sizeof name) : -1;
    if (k < 0) return 0;
    pl_line = line;
    snprintf(pl_title, sizeof pl_title, k == 1 ? "%s (you)" : "%s", name);
    filter_player();
    cursor[P_PLAYER] = 0;
    go_page(P_PLAYER);
    return 1;
}
static int hide_profboss(const item_t *it)
{
    int pages_n = pb_n ? (pb_n + PB_PER_PAGE - 1) / PB_PER_PAGE : 1;
    if (it->kind == K_TEXT) return !it->label[0];
    if (it->kind == K_ACTION && it->target == A_PB_NEXT) return pb_page >= pages_n - 1;
    if (it->kind == K_ACTION && it->target == A_PB_PREV) return pb_page <= 0;
    return 0;
}
static void filter_profile(void) { filter_page(P_PROFILE, &profile_all, hide_profile); }
static void filter_profboss(void) { filter_page(P_PROFBOSS, &profboss_all, hide_profboss); }
static void filter_lan(void)
{
    static int had_games;
    filter_page(P_ONLINE_LAN, &lan_all, hide_lan);
    if (on_ngames && !had_games) cursor[P_ONLINE_LAN] = 1;    /* the first game found: the cursor goes to it */
    had_games = on_ngames;
}
static void lan_scan(int on)
{
    if (on == on_scanning) return;
    on_scanning = on;
    if (on_hooks && on_hooks->scan) on_hooks->scan(on);
}
void eb_menu_set_online(const eb_online_hooks *h) { on_hooks = h; }
/* the Online page (or Online players) open: their page, from Online
 * players with the cursor on their line; 1 if done */
int eb_menu_online_pick_player(int line)
{
    if (!active || (page != P_ONLINE && page != P_PLAYERS)) return 0;
    filter_players();
    for (int i = 0; i < pages[P_PLAYERS].n; i++)
        if (pages[P_PLAYERS].items[i].kind == K_ACTION && pages[P_PLAYERS].items[i].target == A_ON_PLAYER0 + line) {
            cursor[P_PLAYERS] = i;                      /* (Back from their page: on their line) */
            go_page(P_PLAYERS);
            open_player(line);
            return 1;
        }
    return 0;
}
void eb_menu_online_rows(const char *const *details, const int *away, const int *you, int n)
{
    for (int i = 0; i < EB_ONLINE_PLAYERS; i++) {
        snprintf(on_detail[i], sizeof on_detail[i], "%s", i < n && details && details[i] ? details[i] : "");
        on_away[i] = i < n && away ? away[i] : 0;
        on_you[i] = i < n && you ? you[i] : 0;
    }
}
void eb_menu_online_info(int state, const char *status, const char *const *players, int nplayers, int max_players,
                         const char *const *games, int ngames)
{
    if (state != on_state) cursor[P_ONLINE] = 0;    /* hosting, joined or left: from the top (not on Leave) */
    on_state = state;
    snprintf(on_status, sizeof on_status, "%s", status ? status : "");
    on_nplayers = nplayers < 0 ? 0 : nplayers > EB_ONLINE_PLAYERS ? EB_ONLINE_PLAYERS : nplayers;
    on_max = max_players > 0 ? max_players : EB_ONLINE_PLAYERS;
    for (int i = 0; i < on_nplayers; i++) snprintf(on_player[i], sizeof on_player[i], "%s", players[i]);
    snprintf(on_players_label, sizeof on_players_label, "Online players %d/%d", on_nplayers, on_max);
    on_ngames = ngames < 0 ? 0 : ngames > 6 ? 6 : ngames;
    for (int i = 0; i < on_ngames; i++) snprintf(on_game[i], sizeof on_game[i], "%s", games[i]);
    snprintf(on_lan_status, sizeof on_lan_status, "%s",
             on_ngames ? "Pick a game to join." : "Looking for games...");
}

static int fill_list(char (*store)[20], const char **ptrs, int cap, const char *const *src, int n)
{
    if (n < 1 || !src) { snprintf(store[0], 20, "Nothing"); ptrs[0] = store[0]; return 1; }
    if (n > cap) n = cap;
    for (int i = 0; i < n; i++) { snprintf(store[i], 20, "%s", src[i]); ptrs[i] = store[i]; }
    return n;
}
void eb_menu_trade(const eb_trade_info *t)
{
    snprintf(tr_status, sizeof tr_status, "%s", t->status ? t->status : "");
    tr_has_offer = t->theirs && t->theirs[0];
    snprintf(tr_offer, sizeof tr_offer, "%s", tr_has_offer ? t->theirs : "");
    tr_nwith = t->nwith < 0 ? 0 : t->nwith;
    tr_session = t->session;
    tr_locked = t->locked;
    tr_others = t->others;
    snprintf(tr_ready_label, sizeof tr_ready_label, "%s", t->ready ? "Not ready after all" : "Ready to trade");
    snprintf(tr_purse, sizeof tr_purse, "%s", t->purse ? t->purse : "");
    int nw = fill_list(tr_with_s, tr_with_n, NP_TRADE_PLAYERS, t->with, t->nwith);
    {   /* who it's with (fixed: from asking, or saying yes) */
        int ws = t->with_sel >= 0 ? t->with_sel : tr_with;
        if (t->session && ws >= 0 && ws < t->nwith && t->with && t->with[ws]) snprintf(tr_with_line, sizeof tr_with_line, "With: %s", t->with[ws]);
        else tr_with_line[0] = 0;
    }
    int nm = fill_list(tr_money_s, tr_money_n, 12, t->money, t->nmoney);
    int ni = t->nitems < 1 ? 1 : t->nitems > EB_TRADE_LIST ? EB_TRADE_LIST : t->nitems;
    for (int i = 0; i < ni; i++) {
        snprintf(tr_item_s[i], sizeof tr_item_s[i], "%s", t->items && i < t->nitems ? t->items[i] : "Nothing");
        tr_item_n[i] = tr_item_s[i];
    }
    if (!editing || page != P_TRADE) {                 /* (not while one is being changed) */
        if (t->with_sel >= 0) tr_with = t->with_sel;
        if (t->item_sel >= 0) tr_item = t->item_sel;
        if (t->money_sel >= 0) tr_money = t->money_sel;
        if (tr_with >= nw) tr_with = nw - 1;
        if (tr_item >= ni) tr_item = ni - 1;
        if (tr_money >= nm) tr_money = nm - 1;
    }
    for (int i = 0; i < trade_all.n; i++) {
        item_t *it = &trade_all.items[i];
        if (it->value == &tr_with) it->count = nw;
        if (it->value == &tr_item) it->count = ni;
        if (it->value == &tr_money) it->count = nm;
    }
}

static void filter_main(void)
{
    page_t *p = &pages[P_MAIN];
    int n = 0;
    for (int i = 0; i < main_all.n; i++) {
        /* the game's own pages (the save, online play): only while playing */
        if (!game_info_shown && main_all.items[i].kind == K_PAGE
            && (main_all.items[i].target == P_GAMEINFO || main_all.items[i].target == P_ONLINE || main_all.items[i].target == P_PROFILE)) continue;
        p->items[n++] = main_all.items[i];
    }
    p->n = n;
}

static void build_pages(void)
{
    eb_settings *s = &g_settings;
    page_t *p;

    p = &pages[P_MAIN];
    *p = (page_t){ "Enhanced Options", {
        { K_ACTION, "Back to the game", 0, 0, 0, A_RESUME, "Close this menu and carry on. Your settings are saved." },
        { K_PAGE, "Online (preview)", 0, 0, 0, P_ONLINE, "Play alongside friends: host, join, chat and trade. Y (see Controls) or Tab opens this." },
        { K_PAGE, "Display", 0, 0, 0, P_DISPLAY, "How the game looks: the camera, picture size, filters, colours, day and night, FPS." },
        { K_PAGE, "Sound", 0, 0, 0, P_SOUND, "How loud the music and sound effects are." },
        { K_PAGE, "Controls", 0, 0, 0, P_CONTROLS, "Choose which button does what, the left stick, and rumble." },
        { K_PAGE, "Gameplay", 0, 0, 0, P_GAMEPLAY, "Instant text, quick battle text, and saving when you close the game." },
        { K_PAGE, "Game Session", 0, 0, 0, P_GAMEINFO, "The save you are playing: slot, play time, game mode, randomizer, online game." },
        { K_PAGE, "Player Profile", 0, 0, 0, P_PROFILE, "Your record in this save: levels, battles won, game overs, bosses beaten and more." },
        { K_PAGE, updates_label, 0, 0, 0, P_UPDATES, "Check for and install new versions." },
#if EB_MENU_WIIU
        { K_PAGE, "Advanced", 0, 0, 0, P_ADVANCED, "Logs, tests of the graphics and sound chips, and About." },
#else
        { K_PAGE, "Advanced", 0, 0, 0, P_ADVANCED, "Logs, and About." },
#endif
        { K_ACTION, restart_label, 0, 0, 0, A_RESTART, "Back to the title screen. With an update installed, the app restarts to use it." },
        { K_ACTION, exit_label, 0, 0, 0, A_EXIT, "Close EarthBound Enhanced and go back to the Wii U Menu." },
    }, 12 };
    main_all = pages[P_MAIN];

    p = &online_all;
    *p = (page_t){ "Online (preview)", {
        { K_TEXT, on_status, 0, 0, 0, 0, "" },
        { K_TEXT, gs_online_addr, 0, 0, 0, 0, "" },
        { K_TEXT, gs_online_room, 0, 0, 0, 0, "" },
        { K_ACTION, "Chat", 0, 0, 0, A_ON_CHAT, "Say something to everyone. To talk to one player only, pick them in Online players." },
        { K_PAGE, on_players_label, 0, 0, 0, P_PLAYERS, "Everyone in the game. Pick one to whisper, see their profile or trade." },
        { K_PAGE, "Host a game", 0, 0, 0, P_HOSTNET, "Choose how friends reach you, then name your game. Everyone plays their own save." },
        { K_PAGE, "Join a game", 0, 0, 0, P_ONLINE_LAN, "Games on your network and over the internet." },
        { K_CHOICE, "Chat window", &s->chat_window, EB_CHATWIN_COUNT, chatwin_names, 0, "The chat lines in the bottom-left corner.", chatwin_help },
        { K_CHOICE, "Chat size", &s->chat_size, 3, chatsize_names, 0, "How big the chat window is; its letters grow with it." },
        { K_CHOICE, "Trade announcements", &s->trade_news, 2, onoff_names, 0, "Your trades cheered in the chat for everyone (both players need it on)." },
        { K_ACTION, "Leave the game", 0, 0, 0, A_ON_LEAVE, "Stop playing online. Your game carries on as it is." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 12 };
    pages[P_ONLINE] = online_all;

    /* Online players: everyone in the game, you first */
    p = &players_all;
    *p = (page_t){ on_players_label, {
        { K_ACTION, on_player[0], 0, 0, 0, A_ON_PLAYER0 + 0, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[1], 0, 0, 0, A_ON_PLAYER0 + 1, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[2], 0, 0, 0, A_ON_PLAYER0 + 2, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[3], 0, 0, 0, A_ON_PLAYER0 + 3, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[4], 0, 0, 0, A_ON_PLAYER0 + 4, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[5], 0, 0, 0, A_ON_PLAYER0 + 5, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[6], 0, 0, 0, A_ON_PLAYER0 + 6, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[7], 0, 0, 0, A_ON_PLAYER0 + 7, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[8], 0, 0, 0, A_ON_PLAYER0 + 8, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[9], 0, 0, 0, A_ON_PLAYER0 + 9, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[10], 0, 0, 0, A_ON_PLAYER0 + 10, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[11], 0, 0, 0, A_ON_PLAYER0 + 11, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[12], 0, 0, 0, A_ON_PLAYER0 + 12, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[13], 0, 0, 0, A_ON_PLAYER0 + 13, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[14], 0, 0, 0, A_ON_PLAYER0 + 14, "Whisper to them, see their profile or trade." },
        { K_ACTION, on_player[15], 0, 0, 0, A_ON_PLAYER0 + 15, "Whisper to them, see their profile or trade." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the Online page." },
    }, 17 };
    pages[P_PLAYERS] = players_all;

    /* before hosting: how friends reach the game (then its name) */
    pages[P_HOSTNET] = (page_t){ "Host Network Options", {
        { K_TEXT, "How friends reach your game:", 0, 0, 0, 0, "" },
        { K_CHOICE, "Relay", &s->relay, 2, onoff_names, 0, "Friends anywhere join you through a relay on the internet. No router setup." },
        { K_CHOICE, "UPnP (less secure)", &s->upnp, 2, onoff_names, 0, "Automatic UDP 52525 port forwarding if your router supports it." },
        { K_ACTION, "Continue", 0, 0, 0, A_ON_HOST, "Next: name your game, and friends can join it." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 5 };

    p = &lan_all;
    *p = (page_t){ "Join a game", {
        { K_TEXT, on_lan_status, 0, 0, 0, 0, "" },
        { K_ACTION, on_game[0], 0, 0, 0, A_ON_JOIN0 + 0, "Join this game." },
        { K_ACTION, on_game[1], 0, 0, 0, A_ON_JOIN0 + 1, "Join this game." },
        { K_ACTION, on_game[2], 0, 0, 0, A_ON_JOIN0 + 2, "Join this game." },
        { K_ACTION, on_game[3], 0, 0, 0, A_ON_JOIN0 + 3, "Join this game." },
        { K_ACTION, on_game[4], 0, 0, 0, A_ON_JOIN0 + 4, "Join this game." },
        { K_ACTION, on_game[5], 0, 0, 0, A_ON_JOIN0 + 5, "Join this game." },
        { K_ACTION, "Join by relay code", 0, 0, 0, A_ON_JOINCODE, "Type the host's six-letter Game join code (like K7Q2PX)." },
        { K_ACTION, "Join by address", 0, 0, 0, A_ON_JOINADDR, "Type the host's address or name to join their game." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 10 };
    pages[P_ONLINE_LAN] = lan_all;

    p = &trade_all;
    *p = (page_t){ "Trade", {
        { K_TEXT, tr_status, 0, 0, 0, 0, "" },
        { K_TEXT, tr_offer, 0, 0, 0, 0, "" },
        { K_TEXT, tr_with_line, 0, 0, 0, 0, "" },
        { K_CHOICE, "You give", &tr_item, 1, tr_item_n, 0, "Goods you put up. Key items and what you have on stay with you." },
        { K_CHOICE, "Money", &tr_money, 1, tr_money_n, 0, "Money you put up, from what you carry." },
        { K_TEXT, tr_purse, 0, 0, 0, 0, "" },
        { K_ACTION, tr_ready_label, 0, 0, 0, A_TR_READY, "When you both say ready, the swap happens. Any change starts over." },
        { K_ACTION, "Call it off", 0, 0, 0, A_TR_CANCEL, "Stop trading with them. Nothing changes hands." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 9 };
    pages[P_TRADE] = trade_all;

    p = &pages[P_TRADEASK];
    *p = (page_t){ "Trade?", {
        { K_TEXT, tr_ask_line, 0, 0, 0, 0, "" },
        { K_ACTION, "Accept", 0, 0, 0, A_TR_ACCEPT, "Trade with them: you both go to the Trade page." },
        { K_ACTION, "Reject", 0, 0, 0, A_TR_DECLINE, "Not now. They're told you said no. B rejects too." },
    }, 3 };

    p = &pages[P_TRADEDONE];
    *p = (page_t){ "It's a deal!", {
        { K_TEXT, td_line[0], 0, 0, 0, 0, "" },
        { K_TEXT, td_line[1], 0, 0, 0, 0, "" },
        { K_TEXT, td_line[2], 0, 0, 0, 0, "" },
        { K_ACTION, "OK", 0, 0, 0, A_TR_DONEOK, "The trade went through. A or B closes this." },
    }, 4 };

    p = &pages[P_TRADEWAIT];
    *p = (page_t){ "Trade request", {
        { K_TEXT, tw_line, 0, 0, 0, 0, "" },
        { K_TEXT, tw_secs, 0, 0, 0, 0, "" },
        { K_ACTION, "Cancel", 0, 0, 0, A_TR_WAITCANCEL, "Call off the request. B does too. No answer in a minute: it's off." },
    }, 3 };

    p = &pages[P_VIEW3D];
    *p = (page_t){ "Camera (experimental)", {
        { K_CHOICE, "View", &s->view3d, EB_VIEW_COUNT, view_names, 0,
          "Walk around in 3D. Battles and story scenes stay as they are.", view_help },
        { K_CHOICE, "Smooth distance", &s->v3_smooth, 2, onoff_names, 0,
          "Draws far-away ground more carefully, so it does not shimmer. Off is faster." },
        { K_CHOICE, "Shadows", &s->v3_shadows, 2, onoff_names, 0,
          "Soft shadows on the ground under people, animals and cars." },
#if EB_MENU_WIIU
        { K_CHOICE, "Renderer", &s->renderer, 2, drawn_names, 0,
          "What draws the 3D views. Original is the game's own picture, scaled by the GPU.", drawn_help },
#endif
        { K_TEXT, "The game itself is unchanged.", 0, 0, 0, 0, "" },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
#if EB_MENU_WIIU
    }, 6 };
#else
    }, 5 };
#endif

    p = &pages[P_DISPLAY];
    *p = (page_t){ "Display", {
        { K_PAGE, "Camera (experimental)", 0, 0, 0, P_VIEW3D, "Original, or walk around in 3D (still being worked on)." },
#ifndef __WIIU__
        { K_CHOICE, "Display mode", &s->fullscreen, 2, screen_names, 0,
          "Full screen, or a window you can move and resize. F11 switches too." },
#endif
        { K_CHOICE, "Picture size", &s->picture_size, EB_SIZE_COUNT, eb_size_names, 0,
          "The shape and size of the picture.", size_help },
        { K_CHOICE, "Smoothing", &s->smoothing, EB_SMOOTH_COUNT, eb_smooth_names, 0,
          "How pixels look when the picture is made bigger.", smooth_help },
        { K_CHOICE, "Pixel filter", &s->pixel_filter, EB_FILTER_COUNT, filter_names, 0,
          "Rounds off the jagged edges of the pixel art; flat areas stay sharp.", filter_help },
        { K_CHOICE, "Scanlines", &s->scanlines, EB_SCAN_COUNT, scan_names, 0,
          "Dark lines between the rows, like an old TV.", scan_help },
        { K_CHOICE, "Side borders", &s->border, EB_BORDER_COUNT, border_names, 0,
          "What fills the sides of the screen beside the picture.", border_help },
        { K_CHOICE, "Colours", &s->colours, EB_COLOURS_COUNT, colours_names, 0,
          "A different look for the whole game. The menus keep theirs.", colours_help },
        { K_CHOICE, "Day and night", &s->day_night, 2, onoff_names, 0,
          "Outdoors follows your real clock: dawn, sunset, dusk and night." },
        { K_CHOICE, "Picture width", &s->pic_width, 21, fit_names, 0,
          "Narrower, if your TV hides the picture's left and right edges." },
        { K_CHOICE, "Picture height", &s->pic_height, 21, fit_names, 0,
          "Shorter, if your TV hides the picture's top and bottom edges." },
#if EB_MENU_WIIU
        { K_CHOICE, "GamePad screen", &s->gamepad_view, 5, gamepad_view_names, 0,
          "What the GamePad shows.", gamepad_help },
#endif
        { K_CHOICE, "Show FPS", &s->show_fps, 2, onoff_names, 0, "Shows frames per second in the top left corner." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 12 + EB_MENU_WIIU
#ifndef __WIIU__
       + 1
#endif
    };
    display_all = pages[P_DISPLAY];
    view3d_all = pages[P_VIEW3D];

    p = &pages[P_SOUND];
    *p = (page_t){ "Sound", {
        { K_CHOICE, "Volume", &s->volume, 11, volume_names, 0, "Music and sound effects together." },
#if EB_MENU_WIIU
        { K_CHOICE, "Played by", &s->sound_engine, 2, sound_engine_names, 0,
          "What plays the music and sound effects.", sound_engine_help },
#endif
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
#if EB_MENU_WIIU
    }, 3 };
#else
    }, 2 };
#endif

    p = &pages[P_CONTROLS];
    *p = (page_t){ "Controls", {
        { K_BIND, "A   Menu, OK",       &s->bind[EB_BIND_A], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "B   Cancel", &s->bind[EB_BIND_B], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "X   Map",            &s->bind[EB_BIND_X], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "Y",                  &s->bind[EB_BIND_Y], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "L   Talk, Check",    &s->bind[EB_BIND_L], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "R   Bicycle bell",   &s->bind[EB_BIND_R], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "Start",              &s->bind[EB_BIND_START], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "Select",             &s->bind[EB_BIND_SELECT], 0, 0, 0, "Press A, then the button. One in use swaps with this one." },
        { K_BIND, "Enhanced Options",   &s->bind[EB_BIND_MENU], 0, 0, 0, "Opens and closes this menu. - and + together always do too." },
        { K_BIND, "Online (preview)",   &s->bind[EB_BIND_ONLINE], 0, 0, 0, "Opens and closes Online (preview) while you play." },
        { K_BIND, "Switch camera",      &s->bind[EB_BIND_CAMERA], 0, 0, 0, "While you play: Original, First person, Third person, in turn." },
        { K_CHOICE, "Left stick walks", &s->stick_moves, 2, onoff_names, 0, "Walk with the left stick as well as the D-pad." },
        { K_CHOICE, "Rumble", &s->rumble, 2, onoff_names, 0, "SMAAAAASH!! hits shake every connected controller that can rumble." },
        { K_ACTION, "Reset to default", 0, 0, 0, A_RESET_CONTROLS, "Put every button back where the game had it." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 15 };

    p = &pages[P_UPDATES];
    *p = (page_t){ "Updates", {
        { K_TEXT, installed_line, 0, 0, 0, 0, "" },
        { K_TEXT, launcher_line, 0, 0, 0, 0, "" },
        { K_TEXT, update_line, 0, 0, 0, 0, "" },
        { K_ACTION, "Check now", 0, 0, 0, A_CHECK_UPDATE, "Ask GitHub for the newest version now." },
        { K_ACTION, "Download and install", 0, 0, 0, A_INSTALL_UPDATE,
          "Gets the new version. Your game code, saves and settings are kept." },
        { K_CHOICE, "Check at start-up", &s->check_updates, 2, onoff_names, 0, "Look for a new version each time the game starts." },
        { K_PAGE, "View release notes", 0, 0, 0, P_NOTES, "Every version's changes and fixes, newest first." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 8 };

    p = &pages[P_NOTES];                               /* (drawn and driven by notes_draw, notes_update) */
    *p = (page_t){ "Release notes", {
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 1 };

    p = &pages[P_ADVANCED];
    *p = (page_t){ "Advanced", {
#if EB_MENU_WIIU
        { K_CHOICE, "Save logs to SD card", &s->save_logs, 2, onoff_names, 0, "Keeps a record of what happened in the logs folder (under 4 MB), for bug reports." },
#else
        { K_CHOICE, "Save logs to disk", &s->save_logs, 2, onoff_names, 0, "Keeps a record of what happened in the logs folder (under 4 MB), for bug reports." },
#endif
#if EB_MENU_WIIU
        { K_ACTION, "Test the graphics chip", 0, 0, 0, A_GPU_TEST, gpu_line },
        { K_ACTION, "Test the sound chip", 0, 0, 0, A_SND_TEST, snd_line },
#endif
        { K_PAGE, "About", 0, 0, 0, P_ABOUT, "The version, and how to open this menu." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
#if EB_MENU_WIIU
    }, 5 };
#else
    }, 3 };
#endif

    p = &pages[P_GAMEINFO];
    *p = (page_t){ "Game Session", {
        { K_TEXT, game_line1, 0, 0, 0, 0, "" },
        { K_TEXT, game_line2, 0, 0, 0, 0, "" },
        { K_TEXT, game_line3, 0, 0, 0, 0, "" },
        { K_TEXT, game_line4, 0, 0, 0, 0, "" },
        { K_TEXT, game_line5, 0, 0, 0, 0, "" },
        { K_TEXT, gs_online_game, 0, 0, 0, 0, "" },
        { K_TEXT, gs_online_addr, 0, 0, 0, 0, "" },
        { K_TEXT, gs_online_room, 0, 0, 0, 0, "" },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Play time is as of your last save." },
    }, 9 };
    gameinfo_all = pages[P_GAMEINFO];

    p = &profile_all;
    *p = (page_t){ pf_title, {
        { K_TEXT, pf_line[0], 0, 0, 0, 0, "" }, { K_TEXT, pf_line[1], 0, 0, 0, 0, "" },
        { K_TEXT, pf_line[2], 0, 0, 0, 0, "" }, { K_TEXT, pf_line[3], 0, 0, 0, 0, "" },
        { K_TEXT, pf_line[4], 0, 0, 0, 0, "" }, { K_TEXT, pf_line[5], 0, 0, 0, 0, "" },
        { K_TEXT, pf_line[6], 0, 0, 0, 0, "" }, { K_TEXT, pf_line[7], 0, 0, 0, 0, "" },
        { K_TEXT, pf_line[8], 0, 0, 0, 0, "" }, { K_TEXT, pf_line[9], 0, 0, 0, 0, "" },
        { K_TEXT, pf_line[10], 0, 0, 0, 0, "" }, { K_TEXT, pf_line[11], 0, 0, 0, 0, "" },
        { K_PAGE, pf_bosses, 0, 0, 0, P_PROFBOSS, "Each boss beaten and how often, in story order, then New Game+." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "As things are now in the save. They are kept when the game saves." },
    }, 14 };
    pages[P_PROFILE] = profile_all;

    p = &player_all;
    *p = (page_t){ pl_title, {
        { K_ACTION, "Whisper", 0, 0, 0, A_PL_WHISPER, "Say something to this player only (yourself: a note only you see)." },
        { K_ACTION, "View profile", 0, 0, 0, A_PL_PROFILE, "Their record: levels, play time, battles, bosses beaten and more." },
        { K_ACTION, "Trade", 0, 0, 0, A_PL_TRADE, trade_help_on },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to Online players." },
    }, 4 };
    pages[P_PLAYER] = player_all;

    p = &profboss_all;
    *p = (page_t){ pb_title, {
        { K_TEXT, pb_line[0], 0, 0, 0, 0, "" }, { K_TEXT, pb_line[1], 0, 0, 0, 0, "" },
        { K_TEXT, pb_line[2], 0, 0, 0, 0, "" }, { K_TEXT, pb_line[3], 0, 0, 0, 0, "" },
        { K_TEXT, pb_line[4], 0, 0, 0, 0, "" }, { K_TEXT, pb_line[5], 0, 0, 0, 0, "" },
        { K_TEXT, pb_line[6], 0, 0, 0, 0, "" }, { K_TEXT, pb_line[7], 0, 0, 0, 0, "" },
        { K_TEXT, pb_line[8], 0, 0, 0, 0, "" }, { K_TEXT, pb_line[9], 0, 0, 0, 0, "" },
        { K_ACTION, "Next page", 0, 0, 0, A_PB_NEXT, "The next bosses. R turns the page too." },
        { K_ACTION, "Previous page", 0, 0, 0, A_PB_PREV, "The bosses before. L turns back too." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "(NG+n) means beaten in New Game+ n. L and R turn the pages." },
    }, 13 };
    pages[P_PROFBOSS] = profboss_all;

    p = &pages[P_NEWGAME];
    *p = (page_t){ "Item Randomizer", {
        { K_ACTION, "Original game", 0, 0, 0, A_NG_ORIGINAL, "Every item where it always was." },
        { K_ACTION, "Shuffle", 0, 0, 0, A_NG_SHUFFLE, "The game's own items, in new places." },
        { K_ACTION, "Balanced", 0, 0, 0, A_NG_BALANCED, "Items swapped for ones of similar value." },
        { K_ACTION, "Chaos", 0, 0, 0, A_NG_CHAOS, "Anything (except key items), anywhere." },
        { K_TEXT, "Locked for this save once chosen.", 0, 0, 0, 0, "" },
    }, 5 };

    p = &pages[P_NGPLUS];
    *p = (page_t){ "You did it!  New Game+", {
        { K_TEXT, "Start again with your party's levels,", 0, 0, 0, 0, "" },
        { K_TEXT, "gear and money.", 0, 0, 0, 0, "" },
        { K_TEXT, "Enemies get tougher each time.", 0, 0, 0, 0, "" },
        { K_TEXT, "Levels now go up to 255.", 0, 0, 0, 0, "" },
        { K_ACTION, ngp_label[0], 0, 0, 0, A_NGP_SLOT1, "Set up New Game+ in this slot." },
        { K_ACTION, ngp_label[1], 0, 0, 0, A_NGP_SLOT2, "Set up New Game+ in this slot." },
        { K_ACTION, ngp_label[2], 0, 0, 0, A_NGP_SLOT3, "Set up New Game+ in this slot." },
        { K_ACTION, "Not now", 0, 0, 0, A_NGP_LATER, "Keep your saves as they are." },
    }, 8 };

    p = &pages[P_CONFIRM];
    *p = (page_t){ confirm_title, {
        { K_TEXT, confirm_line1, 0, 0, 0, 0, "" },
        { K_TEXT, confirm_line2, 0, 0, 0, 0, "" },
        { K_ACTION, "No", 0, 0, 0, A_BACK, "" },
        { K_ACTION, "Yes", 0, 0, 0, A_CONFIRM_YES, "" },
    }, 4 };

    /* asked as soon as "Download and install" has finished */
    p = &pages[P_UPDREADY];
    *p = (page_t){ "Update installed", {
        { K_TEXT, ready_line1, 0, 0, 0, 0, "" },
        { K_TEXT, ready_line2, 0, 0, 0, 0, "" },
        { K_ACTION, "Not now", 0, 0, 0, A_BACK, "Unsaved progress will be lost: save first." },
        { K_ACTION, ready_now, 0, 0, 0, A_UPD_NOW, "Unsaved progress will be lost: save first." },
    }, 4 };

    p = &pages[P_GAMEPLAY];
    *p = (page_t){ "Gameplay", {
        { K_CHOICE, "Instant text", &s->instant_text, 2, onoff_names, 0, "Each window of text appears at once instead of letter by letter." },
        { K_CHOICE, "Quick battle text", &s->quick_battle, 2, onoff_names, 0, "In battles, messages appear at once and move on after a moment." },
        { K_CHOICE, "Save when closing", &s->save_on_exit, 2, onoff_names, 0,
          "Closing keeps your progress; you start again where you last saved with Dad." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 4 };

    p = &pages[P_ABOUT];
    *p = (page_t){ "About", {
        { K_TEXT, "EarthBound Enhanced " EB_VERSION_STRING, 0, 0, 0, 0, "" },
        { K_TEXT, "Native port: the game runs as real code,", 0, 0, 0, 0, "" },
        { K_TEXT, "not in an emulator.", 0, 0, 0, 0, "" },
        { K_TEXT, info_line, 0, 0, 0, 0, "" },
        { K_TEXT, "Open this menu any time with the left", 0, 0, 0, 0, "" },
        { K_TEXT, "stick button, or - and + together.", 0, 0, 0, 0, "" },
        { K_TEXT, "In a game, Y opens Online (preview); the", 0, 0, 0, 0, "" },
        { K_TEXT, "right stick button switches the camera.", 0, 0, 0, 0, "" },
        { K_TEXT, "(Change them in Controls.)", 0, 0, 0, 0, "" },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "Back to the previous page." },
    }, 10 };
}

int eb_menu_init(const uint8_t *rom, size_t size)
{
    build_pages();
    if (!rom || size < FONT_GFX_OFF + 96 * 32) return 0;
    font_gfx = rom + FONT_GFX_OFF;
    font_w = rom + FONT_WIDTH_OFF;
    if (size >= TINY_GFX_OFF + 96 * 8) tiny_gfx = rom + TINY_GFX_OFF;
    return 1;
}

/* "Download and install" only when there is something to install */
static int install_possible(void)
{
    return upd_status()->state == UPD_AVAILABLE;
}

static int unselectable(const item_t *it)
{
    if (it->kind == K_TEXT) return 1;
    if (it->kind == K_ACTION && it->target == A_INSTALL_UPDATE && !install_possible()) return 1;
    /* no checking again while one downloads, or once it is installed */
    if (it->kind == K_ACTION && it->target == A_CHECK_UPDATE) {
        int st = upd_status()->state;
        if (st == UPD_DOWNLOADING || st == UPD_INSTALLED || st == UPD_CHECKING) return 1;
    }
    return 0;
}

static int first_selectable(int pg)
{
    for (int i = 0; i < pages[pg].n; i++) if (!unselectable(&pages[pg].items[i])) return i;
    return 0;
}

static void go_page(int pg)
{
    page = pg;
    if (unselectable(&pages[pg].items[cursor[pg]])) cursor[pg] = first_selectable(pg);
}

void eb_menu_open(void)
{
    active = 1;
    editing = 0;
    capturing = 0;
    saved_timer = 0;
    anim = 0;
    prev_pad = 0xFFFF;              /* ignore buttons still held from opening */
    cursor[P_MAIN] = 0;
    modal = 0;
    on_scanning = 0;                /* the frontend stops looking for games when the menu closes */
    if (pv_mode) pf_show_own();     /* (Player Profile: yours again) */
    filter_main();
    go_page(P_MAIN);
}

void eb_menu_open_online(void)
{
    eb_menu_open();
    if (!game_info_shown) return;                  /* (online play: only in a game) */
    cursor[P_ONLINE] = 0;
    filter_online();
    go_page(P_ONLINE);
}

static void open_modal(int pg)
{
    active = 1; editing = 0; capturing = 0; saved_timer = 0; anim = 0;
    prev_pad = 0xFFFF;
    modal = 1;
    cursor[pg] = 0;
    go_page(pg);
}

void eb_menu_open_newgame(void) { ng_mode = -1; open_modal(P_NEWGAME); }
int  eb_menu_newgame_mode(void) { return ng_mode; }
void eb_menu_open_ngplus(const char *s1, const char *s2, const char *s3)
{
    snprintf(ngp_label[0], sizeof ngp_label[0], "%s", s1);
    snprintf(ngp_label[1], sizeof ngp_label[1], "%s", s2);
    snprintf(ngp_label[2], sizeof ngp_label[2], "%s", s3);
    ngp_slot = -1;
    open_modal(P_NGPLUS);
}
int  eb_menu_ngplus_slot(void) { return ngp_slot; }

int eb_menu_active(void) { return active; }
const char *eb_menu_where(const char **item, const char **first)
{
    const page_t *p = &pages[page];
    if (item) *item = cursor[page] >= 0 && cursor[page] < p->n ? p->items[cursor[page]].label : "";
    if (first) *first = p->n ? p->items[0].label : "";
    return active ? p->title : "";
}

void eb_menu_trade_ask(const char *who)
{
    snprintf(tr_ask_line, sizeof tr_ask_line, "%s would like to trade with you.", who && who[0] ? who : "Someone");
    if (active && !modal && page != P_TRADEASK) { cursor[P_TRADEASK] = 1; go_page(P_TRADEASK); }
}
void eb_menu_open_trade_ask(void)
{
    eb_menu_open();
    cursor[P_TRADEASK] = 1;                        /* (on Accept) */
    go_page(P_TRADEASK);
}
void eb_menu_trade_wait(const char *who, int seconds)
{
    snprintf(tw_line, sizeof tw_line, "Waiting for %s to answer...", who && who[0] ? who : "them");
    if (seconds < 0) seconds = 0;
    snprintf(tw_secs, sizeof tw_secs, "%d second%s left", seconds, seconds == 1 ? "" : "s");
}
void eb_menu_open_trade_wait(void)
{
    if (modal) return;
    if (!active) eb_menu_open();
    cursor[P_TRADEWAIT] = 2;                       /* (on Cancel) */
    go_page(P_TRADEWAIT);
}
void eb_menu_open_trade(void)
{
    if (modal) return;
    if (!active) eb_menu_open();
    filter_page(P_TRADE, &trade_all, hide_trade);
    go_page(P_TRADE);
}
void eb_menu_trade_done(const char *who, const char *gave, const char *got)
{
    snprintf(td_line[0], sizeof td_line[0], "With: %s", who && who[0] ? who : "someone");
    snprintf(td_line[1], sizeof td_line[1], "You gave: %s", gave && gave[0] ? gave : "nothing");
    snprintf(td_line[2], sizeof td_line[2], "You got: %s", got && got[0] ? got : "nothing");
}
void eb_menu_open_trade_done(void)
{
    if (modal) return;
    if (!active) eb_menu_open();
    cursor[P_TRADEDONE] = 3;                       /* (on OK) */
    go_page(P_TRADEDONE);
}
void eb_menu_trade_off(void)
{
    if (active && !modal && (page == P_TRADE || page == P_TRADEASK || page == P_TRADEWAIT)) active = 0;
}
/* closed from outside (joined an online game: straight back to it); not
 * while the game's own setup asks something */
void eb_menu_close(void) { if (!modal) active = 0; }
/* someone else's profile on the Player Profile pages (pv_mode) */
void eb_menu_profile_wait(const char *title, const char *line)
{
    if (modal) return;
    pv_mode = 1;
    snprintf(pf_title, sizeof pf_title, "%s", title ? title : "");
    const char *l[1] = { line ? line : "" };
    pf_show(l, 1, "", NULL, 0);
    if (active && (page == P_PLAYER || page == P_PROFILE || page == P_PROFBOSS)) { filter_profile(); cursor[P_PROFILE] = 0; go_page(P_PROFILE); }
}
void eb_menu_show_profile_of(const char *title, const char *const *lines, int n, const char *bosses, const char *const *boss_lines, int nb)
{
    if (!pv_mode || strcmp(pf_title, title ? title : "")) return;   /* (gone back since, or another's asked for) */
    pf_tier = other_tier;
    pf_show(lines, n, bosses, boss_lines, nb);
}

static void back(void)
{
    if (modal) {                           /* questions in the game's setup */
        if (page == P_NEWGAME) { ng_mode = -2; active = 0; modal = 0; }   /* B: back to the window flavour */
        return;
    }
    if (page == P_MAIN) active = 0;
    else if (page == P_TRADEASK) {                                       /* B: no */
        if (on_hooks && on_hooks->trade) on_hooks->trade(EB_TRADE_DECLINE, 0, 0, 0);
        active = 0;
    }
    else if (page == P_TRADEDONE) active = 0;                            /* B: closes it, as A does */
    else if (page == P_TRADEWAIT) {                                      /* B: the request's off */
        if (on_hooks && on_hooks->trade) on_hooks->trade(EB_TRADE_CANCEL, 0, 0, 0);
        active = 0;
    }
    else if (page == P_ABOUT) go_page(P_ADVANCED);                       /* a page inside Advanced */
    else if (page == P_VIEW3D) go_page(P_DISPLAY);                       /* the camera: inside Display */
    else if (page == P_UPDREADY || page == P_NOTES) go_page(P_UPDATES);
    else if (page == P_ONLINE_LAN) { lan_scan(0); go_page(P_ONLINE); }
    else if (page == P_TRADE) {                                          /* B: the trade's off, for both */
        if (tr_locked) return;                                           /* (the swap is going through) */
        if (on_hooks && on_hooks->trade) on_hooks->trade(EB_TRADE_CANCEL, 0, 0, 0);
        if (page == P_TRADE) go_page(P_ONLINE);
    }
    else if (page == P_HOSTNET) go_page(P_ONLINE);                       /* a page inside Online */
    else if (page == P_PROFBOSS) { filter_profile(); go_page(P_PROFILE); }   /* inside Player Profile */
    else if (page == P_PROFILE && pv_mode) { filter_player(); go_page(P_PLAYER); }   /* someone's: back to them */
    else if (page == P_PLAYER) { filter_players(); go_page(P_PLAYERS); }
    else if (page == P_PLAYERS) { filter_online(); go_page(P_ONLINE); }
    else go_page(P_MAIN);
}

/* Opening Updates looks for a new version by itself (at most once a
 * minute, and not while one is found, downloading or installed). */
static void auto_check(void)
{
    static time_t last;
    int st = upd_status()->state;
    if (st != UPD_IDLE && st != UPD_UP_TO_DATE && st != UPD_ERROR) return;
    time_t now = time(NULL);
    if (last && now - last < 60) return;
    last = now;
    upd_check();
}

/* "Download and install" finished while the menu is open: ask about
 * restarting now. */
static void watch_install(void)
{
    static int last_state = -1;
    int st = upd_status()->state;
    if (active && st == UPD_INSTALLED && last_state != UPD_INSTALLED && last_state != -1 && !modal) {
        if (upd_status()->latest[0]) snprintf(ready_line1, sizeof ready_line1, "Version %s is ready.", upd_status()->latest);
        else snprintf(ready_line1, sizeof ready_line1, "The new version is ready.");
        snprintf(ready_line2, sizeof ready_line2, "%s", can_relaunch ? "Restart now to start using it?"
                                                                   : "Exit now? Then open the app again.");
        snprintf(ready_now, sizeof ready_now, "%s", can_relaunch ? "Restart now" : "Exit now");
        editing = 0;
        cursor[P_UPDREADY] = 2;                           /* "Not now" */
        page = P_UPDREADY;
        prev_pad = 0xFFFF;                                /* a held button does not answer it */
    }
    last_state = st;
}

/* ---- release notes ---------------------------------------------------------
 * The changelog (CHANGELOG.md, carried in the program: notes_data.c), every
 * version newest first: a heading for each version, its sections (Added,
 * Changed, Fixed) and their points, wrapped to the window, scrolled with
 * the D-pad. */
extern const unsigned char eb_release_notes[];
extern const unsigned int eb_release_notes_size;
enum { NL_TEXT, NL_VERSION, NL_SECTION };
#define NOTES_X 8
#define NOTES_W 240
#define NOTES_TEXT_W (NOTES_W - 30)
#define NOTES_ROW 11
static char *notes_text;                 /* the lines, one after another, each ended by a 0 */
static int *notes_at, notes_n, notes_cap, notes_top;
static uint8_t *notes_kind, *notes_x;
static size_t notes_used, notes_size;

/* a bigger block with the old one's contents (the engine has malloc and
 * free from the launcher, not realloc) */
static void *notes_grow(void *old, size_t used, size_t size)
{
    void *p = malloc(size);
    if (p && old) memcpy(p, old, used);
    if (p) free(old);
    return p;
}

static void notes_line(const char *s, int len, int kind, int x)
{
    if (notes_n == notes_cap) {
        int c = notes_cap ? notes_cap * 2 : 1024;
        int *a = notes_grow(notes_at, sizeof *a * (size_t)notes_n, sizeof *a * (size_t)c);
        if (a) notes_at = a;
        uint8_t *k = notes_grow(notes_kind, (size_t)notes_n, (size_t)c);
        if (k) notes_kind = k;
        uint8_t *xs = notes_grow(notes_x, (size_t)notes_n, (size_t)c);
        if (xs) notes_x = xs;
        if (!a || !k || !xs) return;
        notes_cap = c;
    }
    if (notes_used + (size_t)len + 1 > notes_size) {
        size_t c = notes_size ? notes_size * 2 : 65536;
        while (c < notes_used + (size_t)len + 1) c *= 2;
        char *t = notes_grow(notes_text, notes_used, c);
        if (!t) return;
        notes_text = t; notes_size = c;
    }
    memcpy(notes_text + notes_used, s, (size_t)len);
    notes_text[notes_used + (size_t)len] = 0;
    notes_at[notes_n] = (int)notes_used;
    notes_kind[notes_n] = (uint8_t)kind;
    notes_x[notes_n] = (uint8_t)x;
    notes_n++;
    notes_used += (size_t)len + 1;
}

/* a point (or a plain paragraph), its markdown taken out, wrapped to the
 * window: the first line with its dash, the rest under its words */
static void notes_para(const char *p, int indent, int bullet)
{
    char t[2048];
    int n = 0;
    for (int i = 0; p[i] && n < (int)sizeof t - 1; i++) {
        if (p[i] == '*' || p[i] == '`') continue;                 /* bold, code */
        if (p[i] == '[') {                                         /* [text](link): the text */
            const char *close = strchr(p + i, ']');
            if (close && close[1] == '(' && strchr(close, ')')) {
                for (const char *q = p + i + 1; q < close && n < (int)sizeof t - 1; q++) t[n++] = *q;
                i = (int)(strchr(close, ')') - p);
                continue;
            }
        }
        /* the game's font has its own signs at some of these codes ('>' and
         * '<' are quote marks, '_' a Greek letter): a menu path's " > "
         * shows as " / ", other angle brackets as round ones */
        char c = p[i];
        if (c == '>' && i > 0 && p[i - 1] == ' ' && p[i + 1] == ' ') c = '/';
        else if (c == '<') c = '(';
        else if (c == '>') c = ')';
        else if (c == '_') c = '-';
        else if (c == '\t') c = ' ';
        t[n++] = c;
    }
    t[n] = 0;
    int dash = bullet ? eb_text_width("- ") : 0;
    int first = 1;
    const char *s = t;
    while (*s) {
        while (*s == ' ') s++;
        if (!*s) break;
        int width = NOTES_TEXT_W - indent - dash, fit = 0, len = 0;
        char buf[256];
        for (;;) {
            int end = len;
            while (s[end] && s[end] != ' ') end++;
            if (end >= (int)sizeof buf - 3) break;
            memcpy(buf, s, (size_t)end); buf[end] = 0;
            if (eb_text_width(buf) > width) break;
            fit = end;
            if (!s[end]) break;
            len = end + 1;
        }
        if (!fit) { while (s[fit] && s[fit] != ' ' && fit < (int)sizeof buf - 3) fit++; }
        if (first && bullet) {
            char b[260];
            snprintf(b, sizeof b, "- %.*s", fit, s);
            notes_line(b, (int)strlen(b), NL_TEXT, indent);
        } else notes_line(s, fit, NL_TEXT, indent + dash);
        first = 0;
        s += fit;
    }
}

static void notes_build(void)
{
    if (notes_n || !eb_release_notes_size || !font_w) return;
    static const char *const months[12] = { "January", "February", "March", "April", "May", "June", "July",
                                            "August", "September", "October", "November", "December" };
    const char *src = (const char *)eb_release_notes, *end = src + eb_release_notes_size;
    char para[2048];
    int plen = 0, pind = 0, pbul = 0, started = 0;
#define FLUSH() do { if (plen) { para[plen] = 0; notes_para(para, pind, pbul); plen = 0; } } while (0)
    while (src < end && *src) {
        const char *nl = src;
        while (nl < end && *nl != '\n') nl++;
        if (nl == end) nl = NULL;
        int len = nl ? (int)(nl - src) : (int)(end - src);
        char line[1024];
        if (len > (int)sizeof line - 1) len = (int)sizeof line - 1;
        memcpy(line, src, (size_t)len); line[len] = 0;
        if (len && line[len - 1] == '\r') line[--len] = 0;
        src = nl ? nl + 1 : end;
        if (line[0] == '#' && line[1] == '#' && line[2] == ' ' && line[3] == '[') {                            /* a version: "## [0.9.7] - 2026-12-11" */
            FLUSH();
            started = 1;
            char ver[32] = "", head[96];
            const char *close = strchr(line + 4, ']');
            int vl = close ? (int)(close - (line + 4)) : 0;
            if (vl > 30) vl = 30;
            memcpy(ver, line + 4, (size_t)vl); ver[vl] = 0;
            int y = 0, mo = 0, d = 0;
            const char *dash = close ? strstr(close, "- ") : NULL;
            if (dash && sscanf(dash + 2, "%d-%d-%d", &y, &mo, &d) == 3 && mo >= 1 && mo <= 12)
                snprintf(head, sizeof head, "Version %s   %d %s %d", ver, d, months[mo - 1], y);
            else snprintf(head, sizeof head, "Version %s", ver);
            if (notes_n) notes_line("", 0, NL_TEXT, 0);
            notes_line(head, (int)strlen(head), NL_VERSION, 0);
            continue;
        }
        if (!started) continue;                                     /* (the file's own introduction) */
        if (line[0] == '#' && line[1] == '#' && line[2] == '#' && line[3] == ' ') { FLUSH(); notes_line(line + 4, (int)strlen(line + 4), NL_SECTION, 4); continue; }
        const char *t = line;
        int sp = 0;
        while (*t == ' ') { t++; sp++; }
        if (!*t) { FLUSH(); continue; }                             /* a blank line ends a point */
        if ((t[0] == '-' || t[0] == '*') && t[1] == ' ') {          /* a point (nested by its indent) */
            FLUSH();
            pind = 10 + (sp / 2) * 10; pbul = 1;
            t += 2;
        } else if (!plen) { pind = 10; pbul = 0; }                  /* a paragraph of its own */
        int tl = (int)strlen(t);
        if (plen && plen < (int)sizeof para - 1) para[plen++] = ' ';
        if (plen + tl > (int)sizeof para - 1) tl = (int)sizeof para - 1 - plen;
        memcpy(para + plen, t, (size_t)tl); plen += tl;
    }
    FLUSH();
#undef FLUSH
}

static int notes_rows(void) { return (EB_SCR_H - 8 - 26 - 22) / NOTES_ROW; }

static int notes_update(uint16_t press)
{
    notes_build();
    int rows = notes_rows(), max = notes_n - rows;
    if (max < 0) max = 0;
    if (press & EBM_UP) notes_top--;
    if (press & EBM_DOWN) notes_top++;
    if (press & EBM_LEFT) notes_top -= rows - 1;
    if (press & (EBM_RIGHT | EBM_A)) notes_top += rows - 1;
    if (press & (EBM_L | EBM_R)) {                                   /* the previous or next version */
        int d = (press & EBM_R) ? 1 : -1, i = notes_top + d;
        while (i > 0 && i < notes_n && notes_kind[i] != NL_VERSION) i += d;
        notes_top = i;
    }
    if (notes_top > max) notes_top = max;
    if (notes_top < 0) notes_top = 0;
    if (press & (EBM_B | EBM_START)) back();
    return 0;
}

static void notes_draw(uint16_t *out)
{
    notes_build();
    const int x = NOTES_X, w = NOTES_W, y = 4, h = EB_SCR_H - 8;
    window(out, x, y, w, h);
    eb_draw_text(out, x + 12, y + 7, "Release notes", C_GOLD);
    char pos[32];
    int rows = notes_rows();
    if (notes_n) {
        snprintf(pos, sizeof pos, "%d%%", notes_n > rows ? notes_top * 100 / (notes_n - rows) : 100);
        eb_draw_text(out, x + w - 14 - eb_text_width(pos), y + 7, pos, C_DIM);
    }
    fill(out, x + 8, y + 21, w - 16, 1, C_DIM);
    int ty = y + 26;
    if (!notes_n) eb_draw_text(out, x + 12, ty, "No release notes in this version.", C_GREY);
    for (int i = 0; i < rows && notes_top + i < notes_n; i++, ty += NOTES_ROW) {
        int l = notes_top + i, k = notes_kind[l];
        uint16_t c = k == NL_VERSION ? C_GOLD : k == NL_SECTION ? C_WHITE : C_GREY;
        eb_draw_text(out, x + 10 + notes_x[l], ty, notes_text + notes_at[l], c);
    }
    if (notes_n > rows) {                                           /* where in the notes */
        int bh = h - 50, th = bh * rows / notes_n;
        if (th < 6) th = 6;
        int tyb = y + 26 + (bh - th) * notes_top / (notes_n - rows);
        fill(out, x + w - 8, y + 26, 2, bh, C_WIN);
        fill(out, x + w - 8, tyb, 2, th, C_DIM);
    }
    int sy = y + h - 17;
    fill(out, x + 8, sy, w - 16, 1, C_DIM);
    eb_draw_text(out, x + 12, sy + 3, "D-pad: Scroll    L/R: Version    B: Back", C_DIM);
}

int eb_menu_update(uint16_t pad, int close_pressed)
{
    watch_install();
    if (!active) return 0;
    if (anim < 8) anim++;
    if (capturing) {
        if (close_pressed || --capture_timer <= 0) capturing = 0;   /* nothing pressed: keep the old button */
        return 0;
    }
    if (capture_result) { capture_result = 0; saved_timer = 90; return EB_MENU_CHANGED | EB_MENU_SAVE; }
    if (modal) close_pressed = 0;
    if (close_pressed) {
        int r = 0;
        if (editing) {                       /* closing mid-edit cancels the edit */
            item_t *e = &pages[page].items[cursor[page]];
            if (*e->value != edit_old) r = EB_MENU_CHANGED;
            *e->value = edit_old;
            editing = 0;
        }
        if (page == P_TRADE && !tr_locked && on_hooks && on_hooks->trade)   /* closing the Trade window: the trade's off, for both */
            on_hooks->trade(EB_TRADE_CANCEL, 0, 0, 0);
        active = 0;
        lan_scan(0);
        return r;
    }

    /* After opening, a button still held does nothing until it's let go;
     * the others work at once (one that stays held, a key a keyboard
     * reports held when it isn't, can't stop the menu answering) */
    if (prev_pad == 0xFFFF) { open_held = pad; prev_pad = 0; }
    open_held &= pad;
    pad &= (uint16_t)~open_held;
    uint16_t press = pad & (uint16_t)~prev_pad;
    if (pad && pad == prev_pad) {
        held_frames++;
        if (held_frames > 18 && (held_frames % 5) == 0)
            press |= pad & (EBM_UP | EBM_DOWN | EBM_LEFT | EBM_RIGHT);
    } else {
        held_frames = 0;
    }
    prev_pad = pad;

    if (page == P_NOTES) {
        if (touch_press) { press |= touch_press; touch_press = 0; }
        return notes_update(press);
    }
    if (page == P_DISPLAY) filter_display();
    if (page == P_VIEW3D) filter_view3d();
    if (page == P_ONLINE_LAN && on_state != EB_ONLINE_OFF) { lan_scan(0); go_page(P_ONLINE); }   /* joined (or can't) */
    if (page == P_HOSTNET && on_state != EB_ONLINE_OFF) go_page(P_ONLINE);
    if (page == P_ONLINE) filter_online();
    if (page == P_GAMEINFO) filter_gameinfo();
    if (page == P_PROFILE) filter_profile();
    if (page == P_PROFBOSS) filter_profboss();
    if (page == P_PLAYER) { if (pl_kind() < 0) { filter_players(); go_page(P_PLAYERS); } else filter_player(); }   /* (they left) */
    if (page == P_PLAYERS) { if (on_state != EB_ONLINE_IN_GAME) { filter_online(); go_page(P_ONLINE); } else filter_players(); }   /* (left the game) */
    if (page == P_PROFBOSS && (press & (EBM_L | EBM_R))) {   /* L and R turn the pages of bosses */
        int pages_n = pb_n ? (pb_n + PB_PER_PAGE - 1) / PB_PER_PAGE : 1;
        int to = pb_page + ((press & EBM_R) ? 1 : -1);
        if (to >= 0 && to < pages_n) {
            pb_page = to;
            pb_fill();
            filter_profboss();
        }
        press &= (uint16_t)~(EBM_L | EBM_R);
    }
    if (page == P_ONLINE_LAN) filter_lan();
    if (page == P_TRADE) filter_trade();
    page_t *p = &pages[page];
    int *cur = &cursor[page];
    if (touch_press) {                                   /* a tap on the GamePad */
        if (touch_cursor >= 0 && touch_cursor < p->n && !editing && !unselectable(&p->items[touch_cursor])) *cur = touch_cursor;
        press |= touch_press;
        touch_press = 0; touch_cursor = -1;
    }
    if (unselectable(&p->items[*cur])) *cur = first_selectable(page);   /* e.g. the update was just installed */
    item_t *it = &p->items[*cur];
    int result = 0;
    if (saved_timer) saved_timer--;

    if (editing) {
        /* Editing one setting: D-pad changes it (shown live), A keeps it,
         * B puts the old value back. */
        if (press & (EBM_LEFT | EBM_RIGHT | EBM_UP | EBM_DOWN)) {
            int d = (press & (EBM_RIGHT | EBM_DOWN)) ? 1 : -1;
            if (it->names == fit_names) {                  /* Picture width/height: Left smaller, Right bigger, 1% at a time, no wrap; Up and Down do nothing */
                int v = (press & (EBM_LEFT | EBM_RIGHT)) ? *it->value + ((press & EBM_LEFT) ? 1 : -1) : *it->value;
                if (v != *it->value && v >= 0 && v < it->count) { *it->value = v; result |= EB_MENU_CHANGED; }
            } else {
                *it->value = (*it->value + d + it->count) % it->count;
                result |= EB_MENU_CHANGED;
            }
        } else if (press & EBM_A) {
            editing = 0;
            if (page != P_TRADE) {                         /* (the Trade page's picks aren't settings) */
                saved_timer = 90;
                result |= EB_MENU_SAVE;
            } else if (on_hooks && on_hooks->trade) {     /* (picking who, even unchanged, starts a trade) */
                on_hooks->trade(EB_TRADE_PICK, tr_with, tr_item, tr_money);
            }
        } else if (press & (EBM_B | EBM_START)) {
            if (*it->value != edit_old) result |= EB_MENU_CHANGED;
            *it->value = edit_old;
            editing = 0;
        }
        return result;
    }

    if (press & EBM_UP) {
        do *cur = (*cur + p->n - 1) % p->n; while (unselectable(&p->items[*cur]));
    } else if (press & EBM_DOWN) {
        do *cur = (*cur + 1) % p->n; while (unselectable(&p->items[*cur]));
    } else if (press & EBM_A) {
        switch (it->kind) {
        case K_CHOICE:
            if (page == P_TRADE && tr_locked) break;       /* (the swap is going through) */
            if (item_forced(it)) break;                    /* (on while you play online) */
            editing = 1; edit_old = *it->value; break;
        case K_PAGE:
            if (it->target == P_ONLINE) filter_online();
            if (it->target == P_PLAYERS) { filter_players(); cursor[P_PLAYERS] = 0; }   /* (you, at the top) */
            if (it->target == P_GAMEINFO) filter_gameinfo();
            if (it->target == P_PROFILE) { if (page == P_MAIN && pv_mode) pf_show_own(); filter_profile(); }
            if (it->target == P_PROFBOSS) { pb_page = 0; pb_fill(); filter_profboss(); }
            if (it->target == P_ONLINE_LAN) { filter_lan(); lan_scan(1); }
            if (it->target == P_TRADE) filter_page(P_TRADE, &trade_all, hide_trade);
            if (it->target == P_HOSTNET) cursor[P_HOSTNET] = 3;     /* on Continue: A again hosts as set */
            go_page(it->target);
            if (it->target == P_UPDATES) auto_check();
            if (it->target == P_NOTES) notes_top = 0;                /* the newest version first */
            break;
        case K_BIND: capturing = 1; capture_timer = 5 * 60; capture_note = 0; break;
        case K_ACTION:
            if (it->target == A_RESUME) active = 0;
            else if (it->target == A_CHECK_UPDATE) upd_check();
            else if (it->target == A_INSTALL_UPDATE) { if (install_possible()) upd_install(); }
            else if (it->target == A_RESTART || it->target == A_EXIT) {
                confirm_action = it->target;
                int restart = it->target == A_RESTART;
                snprintf(confirm_title, sizeof confirm_title, "%s", restart ? "Restart the game?" : "Exit the game?");
                int inst = upd_status()->state == UPD_INSTALLED;
                int save_on = g_settings.save_on_exit || save_forced;
                if (save_on && can_save)
                    snprintf(confirm_line1, sizeof confirm_line1, "Your progress is saved first (slot %d).", save_slot);
                else if (save_on && save_slot >= 1 && save_slot <= 3)
                    snprintf(confirm_line1, sizeof confirm_line1, "Not saved: walk around first.");
                else if (!game_info_shown)                /* (the title or file screens: nothing to lose) */
                    snprintf(confirm_line1, sizeof confirm_line1, "%s", restart ? "Back to the title screen." : "The app closes.");
                else
                    snprintf(confirm_line1, sizeof confirm_line1, "Progress since your last save is lost.");
                if (restart && inst && !can_relaunch)
                    snprintf(confirm_line2, sizeof confirm_line2, "Not the update: use Exit and update.");
                else if (restart && inst)
                    snprintf(confirm_line2, sizeof confirm_line2, "Version %s starts after.", upd_status()->latest);
                else if (!restart && inst)
                    snprintf(confirm_line2, sizeof confirm_line2, "Then open it again for %s.", upd_status()->latest);
                else
                    confirm_line2[0] = 0;
                cursor[P_CONFIRM] = 2;                    /* "No" */
                page = P_CONFIRM;
            } else if (it->target >= A_NG_ORIGINAL && it->target <= A_NG_CHAOS) {
                ng_mode = EB_RANDO_ORIGINAL + (it->target - A_NG_ORIGINAL);
                active = 0; modal = 0;
            } else if (it->target >= A_NGP_SLOT1 && it->target <= A_NGP_LATER) {
                ngp_slot = it->target == A_NGP_LATER ? 0 : it->target - A_NGP_SLOT1 + 1;
                active = 0; modal = 0;
            } else if (it->target == A_GPU_TEST) {
                if (gpu_test_fn) gpu_test_fn(gpu_line, sizeof gpu_line);
                else snprintf(gpu_line, sizeof gpu_line, "Not available here.");
            } else if (it->target == A_SND_TEST) {
                if (snd_test_fn) snd_test_fn(snd_line, sizeof snd_line);
                else snprintf(snd_line, sizeof snd_line, "Not available here.");
            } else if (it->target == A_ON_HOST) {
                if (on_hooks && on_hooks->host) on_hooks->host();
                active = 0;                                 /* the game's name is typed in the chat box */
            } else if (it->target == A_ON_LEAVE) {
                if (on_hooks && on_hooks->leave) on_hooks->leave();
            } else if (it->target == A_ON_CHAT) {
                if (on_hooks && on_hooks->chat) on_hooks->chat();
                active = 0;
            } else if (it->target == A_TR_READY || it->target == A_TR_CANCEL) {
                int a = it->target == A_TR_READY ? EB_TRADE_READY : EB_TRADE_CANCEL;
                if (on_hooks && on_hooks->trade) on_hooks->trade(a, tr_with, tr_item, tr_money);
            } else if (it->target == A_TR_ACCEPT) {
                if (on_hooks && on_hooks->trade) on_hooks->trade(EB_TRADE_ACCEPT, 0, 0, 0);   /* (then the Trade page: eb_menu_open_trade) */
            } else if (it->target == A_PB_NEXT || it->target == A_PB_PREV) {
                pb_page += it->target == A_PB_NEXT ? 1 : -1;
                pb_fill();
                filter_profboss();
                cursor[P_PROFBOSS] = first_selectable(P_PROFBOSS);
            } else if (it->target == A_TR_DONEOK) {
                active = 0;
            } else if (it->target == A_TR_WAITCANCEL) {
                if (on_hooks && on_hooks->trade) on_hooks->trade(EB_TRADE_CANCEL, 0, 0, 0);
                active = 0;
            } else if (it->target == A_TR_DECLINE) {
                if (on_hooks && on_hooks->trade) on_hooks->trade(EB_TRADE_DECLINE, 0, 0, 0);
                active = 0;
            } else if (it->target >= A_ON_PLAYER0 && it->target <= A_ON_PLAYERN) {
                open_player(it->target - A_ON_PLAYER0);     /* (whisper, their profile, trade; you: your profile) */
            } else if (it->target == A_PL_TRADE) {
                if (!dimmed(it) && on_hooks && on_hooks->trade_with) on_hooks->trade_with(pl_line);   /* (then the Trade page) */
            } else if (it->target == A_PL_WHISPER) {
                if (on_hooks && on_hooks->whisper) on_hooks->whisper(pl_line);
                if (eb_chat_active()) active = 0;           /* typing to them */
            } else if (it->target == A_PL_PROFILE) {
                if (on_hooks && on_hooks->profile) on_hooks->profile(pl_line);   /* (eb_menu_profile_wait, then the lines) */
            } else if (it->target == A_ON_JOINADDR) {
                lan_scan(0);
                if (on_hooks && on_hooks->join_address) on_hooks->join_address();
                active = 0;                                 /* the address is typed in the chat box */
            } else if (it->target == A_ON_JOINCODE) {
                lan_scan(0);
                if (on_hooks && on_hooks->join_code) on_hooks->join_code();
                active = 0;                                 /* (the code too) */
            } else if (it->target >= A_ON_JOIN0 && it->target <= A_ON_JOIN5) {
                if (on_hooks && on_hooks->join) on_hooks->join(it->target - A_ON_JOIN0);   /* (before the list goes) */
                lan_scan(0);
                go_page(P_ONLINE);
            } else if (it->target == A_UPD_NOW) {
                request = can_relaunch ? EB_REQ_RESTART : EB_REQ_EXIT;
                active = 0;
            } else if (it->target == A_CONFIRM_YES) {
                request = confirm_action == A_RESTART ? EB_REQ_RESTART : EB_REQ_EXIT;
                active = 0;
            }
            else if (it->target == A_RESET_CONTROLS) {
                eb_settings d;
                eb_settings_defaults(&d);
                memcpy(g_settings.bind, d.bind, sizeof d.bind);
                g_settings.stick_moves = d.stick_moves;
                saved_timer = 90;
                result |= EB_MENU_CHANGED | EB_MENU_SAVE;
            } else back();
            break;
        default: break;
        }
    } else if (press & EBM_B) {
        back();
    } else if ((press & EBM_START) && !modal) {
        active = 0;
    }
    return result;
}

/* Greedy word wrap by pixel width into up to max lines; a line that still
 * does not fit is cut. Returns the number of lines. */
static int wrap_text(const char *t, int width, char lines[][64], int max)
{
    int n = 0;
    while (*t && n < max) {
        while (*t == ' ') t++;
        if (!*t) break;
        int len = 0, fit = 0;
        char buf[64];
        for (;;) {
            int end = len;
            while (t[end] && t[end] != ' ') end++;     /* the next word */
            if (end >= 63) break;
            memcpy(buf, t, (size_t)end); buf[end] = 0;
            if (eb_text_width(buf) > width) break;
            fit = end;
            if (!t[end]) break;
            len = end + 1;
        }
        if (!fit) {                                    /* one word longer than the line */
            while (t[fit] && t[fit] != ' ' && fit < 62) fit++;
        }
        memcpy(lines[n], t, (size_t)fit); lines[n][fit] = 0;
        n++;
        t += fit;
    }
    return n;
}

/* For tests: the options whose explanation does not fit the frame */
static int phrases_check(void (*report)(const char *page, const char *label, const char *text));
int eb_menu_check_help(void (*report)(const char *page, const char *label, const char *text))
{
    int bad = phrases_check(report);
    static const page_t *const all[] = { &online_all, &lan_all, &trade_all, &main_all, &display_all, &view3d_all, &gameinfo_all, &profile_all, &profboss_all, &player_all };
    for (int pg = 0; pg < P_COUNT + (int)(sizeof all / sizeof all[0]); pg++) {   /* every page fits its room */
        const page_t *p = pg < P_COUNT ? &pages[pg] : all[pg - P_COUNT];
        if (p->n > PAGE_ITEMS) { bad++; if (report) report(p->title ? p->title : "?", "(page)", "more options than a page has room for"); }
    }
    for (int pg = 0; pg < P_COUNT + (int)(sizeof all / sizeof all[0]); pg++) {   /* (the hidden options too) */
        const page_t *pp = pg < P_COUNT ? &pages[pg] : all[pg - P_COUNT];
        for (int i = 0; i < pp->n; i++) {
            const item_t *it = &pp->items[i];
            int nv = it->kind == K_CHOICE && it->value_help ? it->count : 1;
            for (int v = 0; v < nv; v++) {
                char lines[3][64];
                const char *h = it->help ? it->help : "";
                if (v == 0 && wrap_text(h, 216 - 24, lines, 3) > 2) { bad++; if (report) report(pp->title, it->label, h); }
                if (it->kind == K_CHOICE && it->value_help && wrap_text(it->value_help[v], 216 - 24, lines, 3) > 1) {
                    bad++; if (report) report(pp->title, it->label, it->value_help[v]);
                }
            }
        }
    }
    return bad;
}

/* tests: the release notes, every version with its heading, every line
 * inside the window; shot: draw the page scrolled to that line */
int eb_menu_check_notes(int *versions, int *lines, int top, uint16_t *shot, void (*report)(const char *line))
{
    notes_build();
    int bad = 0, v = 0;
    for (int i = 0; i < notes_n; i++) {
        if (notes_kind[i] == NL_VERSION) v++;
        if (10 + notes_x[i] + eb_text_width(notes_text + notes_at[i]) > NOTES_W - 12) {
            bad++;
            if (report) report(notes_text + notes_at[i]);
        }
    }
    if (versions) *versions = v;
    if (lines) *lines = notes_n;
    if (shot) {
        notes_top = top;
        notes_update(0);
        for (int i = 0; i < EB_SCR_W * EB_SCR_H; i++) shot[i] = RGB(60, 90, 60);
        notes_draw(shot);
    }
    return bad;
}

/* where the menu window, its rows and the explanation frame are (a: how
 * far it has slid in, 8 at rest) */
/* A page longer than the room above the explanation frame shows as many
 * options as fit, scrolled to keep the cursor in sight (arrows say there
 * is more); menu_first: the first option shown, menu_shown: how many. */
static int scroll_top[P_COUNT];
static int menu_shown_n(const page_t *p, int row, int fh)
{
    int fit = (EB_SCR_H - fh - 2 - 1 - 24 - 4) / row;
    return p->n < fit ? p->n : fit;
}
static void menu_layout(const page_t *p, int a, int *x, int *w, int *row, int *y, int *h, int *fy, int *fh)
{
    *x = 20; *w = 216; *row = p->n > 9 ? 12 : 14;
    int page_values = 0;                                 /* a page with value lines keeps the taller frame */
    for (int i = 0; i < p->n; i++) if (p->items[i].kind == K_CHOICE && p->items[i].value_help) page_values = 1;
    *fh = page_values ? 60 : 48;                         /* the explanation frame */
    *fy = EB_SCR_H - *fh - 2 + (8 - a) * 2;
    int n = menu_shown_n(p, *row, *fh);
    *h = 24 + n * *row + (n > 11 || n < p->n ? 4 : 8);
    *y = (EB_SCR_H - *fh - 2 - *h) / 2 - (8 - a) * 2;
    if (*y < 1) *y = 1;
}
/* the first option shown on the current page, the cursor kept in sight */
static int menu_first(const page_t *p, int row, int fh)
{
    int n = menu_shown_n(p, row, fh), *top = &scroll_top[page], c = cursor[page];
    if (n >= p->n) return *top = 0;
    if (c < *top) *top = c;
    if (c >= *top + n) *top = c - n + 1;
    if (*top == 1 && p->items[0].kind == K_TEXT) *top = 0;   /* (a heading line just above: shown too) */
    if (c >= *top + n) *top = c - n + 1;
    if (*top > p->n - n) *top = p->n - n;
    if (*top < 0) *top = 0;
    return *top;
}

/* a tap on the GamePad: an option is picked as if the cursor went there
 * and A was pressed; while one is being changed, its arrows change it and
 * anywhere else keeps it; outside the menu's frames, B (back) */
void eb_menu_touch(int tx, int ty)
{
    if (!active || capturing) return;
    if (page == P_NOTES) { touch_press = ty < EB_SCR_H / 3 ? EBM_UP : ty > EB_SCR_H * 2 / 3 ? EBM_DOWN : EBM_B; return; }
    const page_t *p = &pages[page];
    int x, w, row, y, h, fy, fh;
    menu_layout(p, 8, &x, &w, &row, &y, &h, &fy, &fh);
    int first = menu_first(p, row, fh), shown = menu_shown_n(p, row, fh);
    if (tx >= x && tx < x + w && ty >= y + 25 && ty < y + 25 + shown * row) {
        int i = (ty - (y + 25)) / row + first;
        if (i >= p->n) return;
        const item_t *it = &p->items[i];
        if (editing) {
            if (i == cursor[page] && it->kind == K_CHOICE) {
                int vx = x + w - 16 - eb_text_width(it->names[*it->value]);
                touch_press = tx >= x + w - 18 ? EBM_RIGHT : tx >= vx - 16 && tx < vx ? EBM_LEFT : EBM_A;
            } else touch_press = EBM_A;                  /* another line: keep the value */
            return;
        }
        if (unselectable(it)) return;
        touch_cursor = i;
        touch_press = EBM_A;
        return;
    }
    if (tx >= x && tx < x + w && ((ty >= y && ty < y + h) || (ty >= fy && ty < fy + fh))) return;   /* the frames themselves */
    touch_press = editing ? EBM_A : EBM_B;
}

/* a mouse: the option under the pointer gets the cursor (it only moved) */
void eb_menu_hover(int tx, int ty)
{
    if (!active || capturing || editing || page == P_NOTES) return;
    const page_t *p = &pages[page];
    int x, w, row, y, h, fy, fh;
    menu_layout(p, 8, &x, &w, &row, &y, &h, &fy, &fh);
    int first = menu_first(p, row, fh), shown = menu_shown_n(p, row, fh);
    if (!(tx >= x && tx < x + w && ty >= y + 25 && ty < y + 25 + shown * row)) return;
    int i = (ty - (y + 25)) / row + first;
    if (i >= 0 && i < p->n && !unselectable(&p->items[i])) cursor[page] = i;
}
/* the mouse wheel (up > 0): up and down the options, or a value while it
 * is being changed; the release notes scroll */
/* the right stick up (-1) or down (1): the release notes scroll */
void eb_menu_scroll(int d)
{
    if (!active || capturing || page != P_NOTES || !d) return;
    notes_build();
    int max = notes_n - notes_rows();
    notes_top += d;
    if (notes_top > max) notes_top = max;
    if (notes_top < 0) notes_top = 0;
}
void eb_menu_wheel(int dy)
{
    if (!active || capturing || !dy) return;
    if (editing) touch_press = dy > 0 ? EBM_RIGHT : EBM_LEFT;
    else touch_press = dy > 0 ? EBM_UP : EBM_DOWN;
}
/* the right mouse button: back (or keep the value being changed) */
void eb_menu_back_press(void)
{
    if (!active || capturing) return;
    touch_press = EBM_B;
}
/* Esc on a keyboard: back one page, as B (on the first page it closes);
 * while a button is being picked, that's called off */
void eb_menu_escape(void)
{
    if (!active || modal) return;
    if (capturing) { capturing = 0; capture_note = 0; prev_pad = 0xFFFF; return; }   /* (the old button kept) */
    touch_press = EBM_B;
}

#define TINY_W 6                                               /* (the small font: see the chat window) */
#define TINY_H 9
static void status_dot(uint16_t *buf, int x, int y, uint16_t c);
static void tiny_text(uint16_t *buf, int width, int x, int y, const char *s, uint16_t colour, uint16_t shadow);
#define C_ONLINE RGB(88, 216, 104)                 /* (the status dots: playing, away) */
#define C_AWAY   RGB(240, 200, 64)
void eb_menu_draw(uint16_t *out, const uint16_t *game)
{
    refresh_update_lines();
    if (page == P_DISPLAY) filter_display();
    if (page == P_VIEW3D) filter_view3d();
    if (page == P_ONLINE) filter_online();
    if (page == P_GAMEINFO) filter_gameinfo();
    if (page == P_PROFILE) filter_profile();
    if (page == P_PROFBOSS) filter_profboss();
    if (page == P_PLAYER) filter_player();
    if (page == P_PLAYERS) filter_players();
    if (page == P_ONLINE_LAN) filter_lan();
    if (page == P_TRADE) filter_trade();
    int keep = 256 - anim * 18;                 /* fade the game to ~44% */
    for (int i = 0; i < EB_SCR_W * EB_SCR_H; i++) out[i] = dim565(game[i], keep);
    if (page == P_NOTES) { notes_draw(out); return; }

    const page_t *p = &pages[page];
    /* the menu window, and under it a frame that explains the option the
     * cursor is on, with the buttons to use */
    const item_t *cur = &p->items[cursor[page]];
    int vline = cur->kind == K_CHOICE && cur->value_help && !(saved_timer && !editing);
    int x, w, row, y, h, fy, fh;
    menu_layout(p, anim, &x, &w, &row, &y, &h, &fy, &fh);
    window(out, x, y, w, h);

    /* title */
    eb_draw_text(out, x + 12, y + 7, p->title, C_GOLD);
    fill(out, x + 8, y + 21, w - 16, 1, C_DIM);

    int first = menu_first(p, row, fh), shown = menu_shown_n(p, row, fh);
    if (first > 0)                                       /* more above, more below: little arrows at the right */
        for (int i = 0; i < 4; i++) fill(out, x + w - 14 + 3 - i, y + 11 + i, 1 + 2 * i, 1, C_GREY);
    if (first + shown < p->n)
        for (int i = 0; i < 4; i++) fill(out, x + w - 14 + 3 - i, y + h - 4 - i, 1 + 2 * i, 1, C_GREY);
    int ty = y + 26;
    for (int i = first; i < first + shown; i++, ty += row) {
        const item_t *it = &p->items[i];
        int sel = i == cursor[page];
        if (sel) {
            fill(out, x + 6, ty - 1, w - 12, row, C_SEL);
            arrow_right(out, x + 9, ty + 2, C_WHITE);
        }
        if (page == P_PLAYERS && it->kind == K_ACTION && it->target >= A_ON_PLAYER0 && it->target <= A_ON_PLAYERN) {
            /* Online players: a dot (green, or yellow when away), the name,
             * a small "Online" or "Away", and on the right the rest */
            int k = it->target - A_ON_PLAYER0;
            uint16_t dc = on_away[k] ? C_AWAY : C_ONLINE;
            const char *label = on_away[k] ? "Away" : "Online";
            status_dot(out, x + 18, ty + 2, dc);
            int dx = x + w - 16 - eb_text_width(on_detail[k]);
            eb_draw_text(out, dx, ty, on_detail[k], sel ? C_WHITE : C_GREY);
            int nx = x + 29, room = dx - 6 - nx - 5 - (int)strlen(label) * TINY_W;   /* (the name, cut if it would run into the rest) */
            char name[48];
            snprintf(name, sizeof name, "%s", it->label);
            while (name[0] && eb_text_width(name) > room) name[strlen(name) - 1] = 0;
            eb_draw_text(out, nx, ty, name, on_you[k] >> 8 ? ng_565(on_you[k] >> 8) : on_you[k] & 1 ? C_GOLD : C_WHITE);   /* (New Game+: its colour) */
            tiny_text(out, draw_w, nx + eb_text_width(name) + 5, ty + 3, label, dc, sel ? C_SEL : RGB(8, 8, 24));
            continue;
        }
        uint16_t col = it->kind == K_TEXT ? C_GREY : unselectable(it) || item_forced(it) || dimmed(it) ? C_DIM : C_WHITE;
        eb_draw_text(out, x + (it->kind == K_TEXT ? 12 : 18), ty, it->label, col);
        if (pf_tier && it->kind == K_TEXT && it->label >= pf_line[0] && it->label <= pf_line[EB_PROFILE_LINES - 1]
            && !memcmp(it->label, "Game mode: ", 11))          /* the profile's game mode: in its New Game+ colour */
            eb_draw_text(out, x + 12 + eb_text_width("Game mode: "), ty, it->label + 11, ng_565(pf_tier));
        if (it->kind == K_CHOICE && item_forced(it)) {
            eb_draw_text(out, x + w - 16 - eb_text_width("On"), ty, "On", C_DIM);
        } else if (it->kind == K_CHOICE) {
            const char *v = it->names[*it->value];
            int vw = eb_text_width(v);
            int vx = x + w - 16 - vw;
            if (sel && editing) {            /* value box with arrows while editing */
                fill(out, vx - 12, ty - 1, x + w - 6 - (vx - 12), row, C_EDIT);
                eb_draw_text(out, vx, ty, v, C_GOLD);
                arrow_left(out, vx - 8, ty + 2, C_GOLD);
                arrow_right(out, x + w - 13, ty + 2, C_GOLD);
            } else {
                eb_draw_text(out, vx, ty, v, sel ? C_WHITE : C_GREY);
            }
        } else if (it->kind == K_BIND) {
            char v[48];
            if (sel && capturing) snprintf(v, sizeof v, "Press a button... %d", (capture_timer + 59) / 60);
            else bind_text(*it->value, v, sizeof v);
            int vx = x + w - 16 - eb_text_width(v);
            if (sel && capturing) {
                fill(out, vx - 4, ty - 1, x + w - 6 - (vx - 4), row, C_EDIT);
                eb_draw_text(out, vx, ty, v, C_GOLD);
            } else {
                eb_draw_text(out, vx, ty, v, sel ? C_WHITE : C_GREY);
            }
        } else if (it->kind == K_PAGE) {
            arrow_right(out, x + w - 14, ty + 2, sel ? C_WHITE : C_DIM);
        }
    }

    /* the explanation frame: what the option does (and its value), then
     * the buttons */
    window(out, x, fy, w, fh);
    char lines[2][64];
    int saved = saved_timer && !editing;
    int nl = wrap_text(saved ? "Saved." : item_forced(cur) ? save_forced_help : cur->help ? cur->help : "", w - 24, lines, 2);
    for (int i = 0; i < nl; i++) eb_draw_text(out, x + 12, fy + 7 + i * 12, lines[i], saved ? C_GOLD : C_GREY);
    if (vline) {                                         /* the value the option has (or is being set to) */
        char vl[1][64];
        if (wrap_text(cur->value_help[*cur->value], w - 24, vl, 1)) eb_draw_text(out, x + 12, fy + 30, vl[0], editing ? C_GOLD : C_WHITE);
    }
    int sy = fy + fh - 17;
    fill(out, x + 8, sy, w - 16, 1, C_DIM);
    const char *hint;
    if (capturing && capture_note) hint = "That one opens a menu: pick another";
    else if (capturing) hint = "Press the new button (waits 5 seconds)";
    else if (editing) hint = page == P_TRADE ? "D-pad: Change    A: Pick    B: Cancel" : "D-pad: Change    A: Save    B: Cancel";
    else if (cur->kind == K_BIND) hint = "A: Change button     B: Back";
    else if (cur->kind == K_CHOICE) hint = page == P_TRADE ? "A: Change     B: Back" : "A: Edit     B: Back";
    else hint = page == P_MAIN ? "A: Choose     B: Close" : "A: Choose     B: Back";
    eb_draw_text(out, x + 12, sy + 3, hint, editing ? C_GREY : C_DIM);
}

/* ------------------------------------------------------------- chat box
 * An on-screen keyboard in the game's style: D-pad to a letter, A types it,
 * B deletes (or closes an empty line), START sends. L and R move the
 * typing cursor along the line (R at its end: a space). "Phrases" lists
 * ready lines that send with one press. A real keyboard types too. */
static const char *const kb_rows[6] = {
    "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789.,!", "?'-:*()+/;\"=@",
};
enum { KB_ROWS = 6, KB_COLS = 13, KB_ACTIONS = 5 };
static const char *const kb_action_names[KB_ACTIONS] = { "Space", "Delete", "Phrases", "Emoji", "Send" };
#define KB_ACT_STEP 46                      /* the buttons along the bottom: this far apart */
/* the emoji (emoji.h): pages of two rows of ten (L and R turn them); A (or
 * a tap) puts one in the line, which isn't sent: you go on typing */
#define EMOJI_COLS 10
#define EMOJI_PAGE 20
#define EMOJI_PAGES ((EB_EMOJI_COUNT + EMOJI_PAGE - 1) / EMOJI_PAGE)
/* pages of 10 (two columns of five): Up and Down go on to the next page,
 * L and R (or the mouse wheel) turn a page */
#define PHRASE_PAGE 10
static const char *const phrases[] = {
    "Hi!", "Follow me!", "Wait for me!", "Over here!", "Ready?",
    "Let's go!", "Thanks!", "Okay!", "Be right back.", "Good game!",
    /* meeting up */
    "Where are you?", "On my way!", "Meet me here!", "Stay there!", "Meet in Onett!",
    "Meet in Twoson!", "Meet in Threed!", "Meet in Fourside!", "Meet in Summers!", "Let's team up!",
    /* trading */
    "Want to trade?", "Let's trade!", "What do you need?", "I can give money.", "Got any food?",
    "Come closer!", "Check my offer!", "Deal!", "No thanks.", "Nice trade!",
    /* out adventuring */
    "Help!", "Need healing!", "In a battle!", "Watch out!", "Nice one!",
    "Level up!", "Saving my game.", "Sorry!", "Ha ha!", "See you later!",
};
#define PHRASES ((int)(sizeof phrases / sizeof phrases[0]))
#define PHRASE_PAGES (PHRASES / PHRASE_PAGE)
#define CHAT_MAX 80
static int chat_on, chat_row, chat_col, chat_phrases, chat_pick, chat_held;
static int chat_emoji, emoji_pick;        /* the emoji are showing; the one picked */
static int chat_emoji_ok = 1;             /* emoji can go in this line (not a name, address or code) */
static void chat_phrase_page(int d) { chat_pick = (chat_pick + d * PHRASE_PAGE + PHRASES) % PHRASES; }
/* tests: every phrase inside its cell */
static int phrases_check(void (*report)(const char *page, const char *label, const char *text))
{
    int bad = 0;
    for (int i = 0; i < PHRASES; i++)
        if (eb_text_width(phrases[i]) > 104) { bad++; if (report) report("Chat phrases", phrases[i], phrases[i]); }
    return bad;
}
/* Enter on a keyboard: on a button along the bottom (Space, Delete,
 * Phrases, Emoji) it presses that button, as A does, every time; on the
 * letters (or Send) it sends the line */
static uint16_t chat_prev, chat_open_held;   /* (held when the box opened: nothing until let go) */
static char chat_buf[CHAT_MAX + 1], chat_out[CHAT_MAX + 1], chat_prompt[24] = "Say:";
static int chat_caret;                    /* the typing cursor: letters go in before chat_buf[chat_caret] */
static int at_hidden;                     /* ("@Name": Esc hid the names, until the line changes) */
static struct { int on, start, end, i; char prefix[24], buf[CHAT_MAX + 1]; } at_cyc;   /* the last name put in */

void eb_chat_open_as(const char *prompt, const char *initial)
{
    chat_on = 1;
    chat_row = chat_col = 0;
    chat_phrases = chat_pick = 0;
    chat_emoji = 0;
    chat_emoji_ok = 1;
    snprintf(chat_prompt, sizeof chat_prompt, "%s", prompt ? prompt : "Say:");
    snprintf(chat_buf, sizeof chat_buf, "%s", initial ? initial : "");
    chat_caret = (int)strlen(chat_buf);
    chat_prev = 0xFFFF;                         /* buttons still held from opening do nothing */
    at_hidden = 0;
    at_cyc.on = 0;
}
void eb_chat_open(void) { eb_chat_open_as("Say:", ""); }
void eb_chat_allow_emoji(int on) { chat_emoji_ok = on; if (!on) chat_emoji = 0; }
void eb_chat_close(void) { chat_on = 0; }
int  eb_chat_active(void) { return chat_on; }
const char *eb_chat_line(void) { return chat_out; }
const char *eb_chat_text(void) { return chat_buf; }

/* a character in at the cursor (the rest moves along), the cursor after it */
static void chat_insert(char c)
{
    int n = (int)strlen(chat_buf);
    if (n >= CHAT_MAX) return;
    if (chat_caret < 0 || chat_caret > n) chat_caret = n;
    memmove(chat_buf + chat_caret + 1, chat_buf + chat_caret, (size_t)(n - chat_caret + 1));
    chat_buf[chat_caret++] = c;
    at_hidden = 0;
}
/* a typed face (":)", "<3") or ":name:" ending at end, finished: the
 * emoji instead (not in a name, an address or a code). ended: a space
 * came after it, or the line is going */
static void chat_shortcut(int end, int ended)
{
    if (!chat_emoji_ok || end < 0) return;
    int start, e = eb_emoji_shortcut(chat_buf, end, ended, &start);
    if (e < 0) return;
    int n = (int)strlen(chat_buf);
    memmove(chat_buf + start + 1, chat_buf + end, (size_t)(n - end + 1));
    chat_buf[start] = (char)(EB_EMOJI_FIRST + e);
    if (chat_caret >= end) chat_caret -= end - start - 1;
}
static void chat_add(char c)
{
    if (c < 0x20 || c >= 0x7F) return;
    chat_insert(c);
    if (c == ' ') chat_shortcut(chat_caret - 1, 1);      /* (the word before it is over) */
    else chat_shortcut(chat_caret, 0);
}
static void chat_add_emoji(int i)
{
    if (i >= 0 && i < EB_EMOJI_COUNT) chat_insert((char)(EB_EMOJI_FIRST + i));
}
/* Delete: the character before the cursor */
static void chat_delete(void)
{
    int n = (int)strlen(chat_buf);
    if (chat_caret > n) chat_caret = n;
    if (chat_caret <= 0) return;
    memmove(chat_buf + chat_caret - 1, chat_buf + chat_caret, (size_t)(n - chat_caret + 1));
    chat_caret--;
    at_hidden = 0;
}
static int chat_send(const char *line)
{
    if (line == chat_buf) chat_shortcut((int)strlen(chat_buf), 1);   /* (a face at the very end) */
    const char *t = line;
    while (*t == ' ') t++;
    if (!*t) return 0;
    snprintf(chat_out, sizeof chat_out, "%s", line);
    chat_on = 0;
    return 1;
}

/* ---- "@Name": the players whose names start with what is typed after an
 * "@" (at the start of the line or after a space; a name may have spaces
 * in it). Tab or Y puts in the one picked ("@Paula "), and again the next
 * (as long as nothing else was typed); Enter puts in the one picked while
 * the list is up; Esc hides it (until the next letter). */
static char chat_names[EB_CHAT_NAMES_MAX][24];
static int chat_nnames;
void eb_chat_set_names(const char *const *names, int n)
{
    if (n > EB_CHAT_NAMES_MAX) n = EB_CHAT_NAMES_MAX;
    chat_nnames = 0;
    for (int i = 0; i < n; i++) if (names[i] && names[i][0]) snprintf(chat_names[chat_nnames++], sizeof chat_names[0], "%s", names[i]);
}
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int starts_with(const char *name, const char *p, int n)
{
    for (int i = 0; i < n; i++) if (!name[i] || lower((unsigned char)name[i]) != lower((unsigned char)p[i])) return 0;
    return 1;
}
/* the names starting with p (n letters): their numbers in chat_names */
static int at_matches(const char *p, int n, int *out)
{
    int k = 0;
    for (int i = 0; i < chat_nnames; i++) if (starts_with(chat_names[i], p, n)) out[k++] = i;
    return k;
}
/* the "@..." being typed: where its "@" is; -1 none (or no one fits) */
static int at_word(int *matches, int *nm)
{
    *nm = 0;
    if (!chat_on || chat_emoji || chat_phrases || !chat_emoji_ok || !chat_nnames) return -1;
    int n = (int)strlen(chat_buf), c = chat_caret < 0 || chat_caret > n ? n : chat_caret;
    for (int p = c - 1; p >= 0 && c - p <= 24; p--) {
        if (chat_buf[p] != '@' || (p > 0 && chat_buf[p - 1] != ' ')) continue;
        *nm = at_matches(chat_buf + p + 1, c - p - 1, matches);
        if (*nm) return p;
        int sp = 0;
        for (int k = p + 1; k < c; k++) sp |= chat_buf[k] == ' ';   /* (memchr: not in launcher 3) */
        if (sp) continue;                              /* ("@Big A": a name with a space?) */
        return -1;                                     /* (typed on past every name) */
    }
    return -1;
}
/* the name in at the "@" at start, in place of what's up to end: "@Name "
 * (a space after it, unless one is there), the cursor after the space */
static int at_put(int start, int end, const char *name)
{
    int n = (int)strlen(chat_buf), L = (int)strlen(name);
    int space = !(end < n && chat_buf[end] == ' ');
    if (n - (end - start) + 1 + L + space > CHAT_MAX) return 0;
    char t[CHAT_MAX + 1];
    snprintf(t, sizeof t, "@%s%s%s", name, space ? " " : "", chat_buf + end);
    memcpy(chat_buf + start, t, strlen(t) + 1);
    chat_caret = start + 1 + L + 1;
    return 1;
}
static int at_cycling(void) { return at_cyc.on && chat_caret == at_cyc.end && !strcmp(chat_buf, at_cyc.buf); }
/* Tab, Y, Enter (next: 0 the one picked, 1 the one after it), a tap (which: that one) */
static int at_complete(int next, int which)
{
    int m[EB_CHAT_NAMES_MAX], nm, start, i;
    const char *prefix;
    if (at_cycling()) {                                  /* again: the next one */
        nm = at_matches(at_cyc.prefix, (int)strlen(at_cyc.prefix), m);
        if (!nm) return 0;
        start = at_cyc.start;
        i = which >= 0 ? which : (at_cyc.i + next) % nm;
        prefix = at_cyc.prefix;
    } else {
        start = at_word(m, &nm);
        if (start < 0 || at_hidden) return 0;
        i = which >= 0 ? which : 0;
        snprintf(at_cyc.prefix, sizeof at_cyc.prefix, "%.*s", chat_caret - start - 1, chat_buf + start + 1);
        prefix = at_cyc.prefix;
    }
    if (i < 0 || i >= nm) return 0;
    char keep[24];
    snprintf(keep, sizeof keep, "%s", prefix);
    if (!at_put(start, chat_caret, chat_names[m[i]])) return 0;
    at_cyc.on = 1;
    at_cyc.start = start;
    at_cyc.end = chat_caret;
    at_cyc.i = i;
    snprintf(at_cyc.prefix, sizeof at_cyc.prefix, "%s", keep);
    snprintf(at_cyc.buf, sizeof at_cyc.buf, "%s", chat_buf);
    return 1;
}
int eb_chat_suggest(const char **names, int max, int *pick)
{
    int m[EB_CHAT_NAMES_MAX], nm, at = -1;
    if (!chat_on || chat_emoji || chat_phrases) return 0;
    if (at_cycling()) { nm = at_matches(at_cyc.prefix, (int)strlen(at_cyc.prefix), m); at = at_cyc.i; }
    else if (at_hidden || at_word(m, &nm) < 0) return 0;
    else at = 0;
    if (nm > max) nm = max;
    for (int i = 0; i < nm; i++) names[i] = chat_names[m[i]];
    if (pick) *pick = at < nm ? at : 0;
    return nm;
}
void eb_chat_pick_name(int i) { if (chat_on) at_complete(0, i); }
/* the list is up, a name not yet put in: Enter and Esc are the list's */
static int at_list_open(void)
{
    int m[EB_CHAT_NAMES_MAX], nm;
    return !at_hidden && !at_cycling() && at_word(m, &nm) >= 0;
}

void eb_chat_type(const char *utf8)
{
    if (!chat_on || !utf8) return;
    for (const unsigned char *u = (const unsigned char *)utf8; *u; u++)
        if (*u < 0x80) chat_add((char)*u);         /* other characters: the game's font has none */
}

static int chat_press_key(void);
int eb_chat_key(int key)
{
    if (!chat_on) return 0;
    size_t n = strlen(chat_buf);
    switch (key) {
    case EB_KEY_RETURN:                            /* only Esc closes the box */
        if (at_list_open()) { at_complete(0, -1); return 0; }   /* "@Pa": the name picked in */
        if (chat_emoji) { chat_add_emoji(emoji_pick); chat_emoji = 0; return 0; }   /* the emoji into the line (the cursor
                                                     * still on Emoji: Enter opens them again) */
        if (chat_phrases) return chat_send(phrases[chat_pick]) ? 1 : 0;
        if (chat_row == KB_ROWS) return chat_press_key();   /* on Space, Delete, Phrases, Emoji or Send: that button */
        return chat_send(chat_buf) ? 1 : 0;        /* (on the letters. An empty line: nothing to send, the box stays) */
    case EB_KEY_BACKSPACE: if (n) chat_delete(); return 0;
    case EB_KEY_TAB: at_complete(1, -1); return 0;   /* "@Pa": a name in (again: the next) */
    case EB_KEY_ESCAPE:
        if (at_list_open()) { at_hidden = 1; return 0; }   /* the names away */
        if (chat_emoji || chat_phrases) { chat_emoji = 0; chat_phrases = 0; return 0; }   /* back to the letters */
        chat_on = 0; return -1;
    }
    return 0;
}

/* A on the key under the cursor: a letter, Space, Delete, the phrases, Send */
static int chat_press_key(void)
{
    if (chat_row < KB_ROWS) {
        const char *row = kb_rows[chat_row];
        if (chat_col < (int)strlen(row)) chat_add(row[chat_col]);
    } else if (chat_col == 0) chat_add(' ');
    else if (chat_col == 1) chat_delete();
    else if (chat_col == 2) { chat_phrases = 1; chat_pick = 0; }
    else if (chat_col == 3) { if (chat_emoji_ok) { chat_emoji = 1; chat_phrases = 0; } }
    else return chat_send(chat_buf) ? 1 : 0;
    return 0;
}

int eb_chat_update(uint16_t pad)
{
    if (!chat_on) return 0;
    if (chat_prev == 0xFFFF) { chat_open_held = pad; chat_prev = 0; }
    chat_open_held &= pad;
    pad &= (uint16_t)~chat_open_held;
    uint16_t press = pad & (uint16_t)~chat_prev;
    if (pad && pad == chat_prev) {
        if (++chat_held > 18 && chat_held % 4 == 0) press |= pad & (EBM_UP | EBM_DOWN | EBM_LEFT | EBM_RIGHT | EBM_B | EBM_L | EBM_R);
    } else chat_held = 0;
    chat_prev = pad;

    if (chat_emoji) {                                /* D-pad: which one; A: in the line; B or X: the letters */
        if (press & EBM_LEFT) emoji_pick = (emoji_pick + EB_EMOJI_COUNT - 1) % EB_EMOJI_COUNT;
        if (press & EBM_RIGHT) emoji_pick = (emoji_pick + 1) % EB_EMOJI_COUNT;
        if (press & (EBM_UP | EBM_DOWN)) {                                     /* the other row, on this page */
            int first = emoji_pick / EMOJI_PAGE * EMOJI_PAGE, k = (emoji_pick - first + EMOJI_COLS) % EMOJI_PAGE;
            emoji_pick = first + k < EB_EMOJI_COUNT ? first + k : emoji_pick;
        }
        if (press & (EBM_L | EBM_R)) {                                         /* the page before or after, the same place */
            int d = (press & EBM_R) ? EMOJI_PAGE : (EMOJI_PAGES - 1) * EMOJI_PAGE;
            emoji_pick = (emoji_pick + d) % (EMOJI_PAGES * EMOJI_PAGE);
            if (emoji_pick >= EB_EMOJI_COUNT) emoji_pick = EB_EMOJI_COUNT - 1;
        }
        if (press & EBM_A) { chat_add_emoji(emoji_pick); chat_emoji = 0; }
        if (press & (EBM_B | EBM_X)) chat_emoji = 0;
        if (press & EBM_START) { if (chat_send(chat_buf)) return 1; }
        return 0;
    }
    if ((press & EBM_Y) && !chat_phrases) { at_complete(1, -1); return 0; }   /* Y: "@Pa" -> a name (again: the next) */
    if (press & EBM_X) {                             /* X: the emoji, from the letters or the phrases */
        if (chat_emoji_ok) { chat_emoji = 1; chat_phrases = 0; }
        return 0;
    }
    if (chat_phrases) {
        if (press & EBM_UP) chat_pick = (chat_pick + PHRASES - 2) % PHRASES;   /* (on into the page before) */
        if (press & EBM_DOWN) chat_pick = (chat_pick + 2) % PHRASES;
        if (press & (EBM_LEFT | EBM_RIGHT)) chat_pick ^= 1;
        if (press & EBM_L) chat_phrase_page(-1);
        if (press & EBM_R) chat_phrase_page(1);
        if (press & EBM_A) return chat_send(phrases[chat_pick]) ? 1 : 0;
        if (press & EBM_B) chat_phrases = 0;
        return 0;
    }
    int ncols = chat_row == KB_ROWS ? KB_ACTIONS : KB_COLS;
    if (press & EBM_UP) chat_row = (chat_row + KB_ROWS) % (KB_ROWS + 1);
    if (press & EBM_DOWN) chat_row = (chat_row + 1) % (KB_ROWS + 1);
    if (press & (EBM_UP | EBM_DOWN)) {               /* keep roughly the same place across */
        int nc = chat_row == KB_ROWS ? KB_ACTIONS : KB_COLS;
        if (nc != ncols) chat_col = nc == KB_ACTIONS ? chat_col * KB_ACTIONS / KB_COLS : chat_col * KB_COLS / KB_ACTIONS + 1;
        if (chat_col >= nc) chat_col = nc - 1;
        ncols = nc;
    }
    if (press & EBM_LEFT) chat_col = (chat_col + ncols - 1) % ncols;
    if (press & EBM_RIGHT) chat_col = (chat_col + 1) % ncols;
    if (press & EBM_START) {
        if (chat_send(chat_buf)) return 1;
        chat_on = 0;
        return -1;
    }
    if (press & EBM_L) { if (chat_caret > 0) chat_caret--; }   /* the typing cursor back along the line */
    if (press & EBM_R) {                             /* and on; at the end of the line, a space */
        if (chat_caret < (int)strlen(chat_buf)) chat_caret++;
        else chat_add(' ');
    }
    if (press & EBM_B) {
        size_t n = strlen(chat_buf);
        if (n) chat_delete();                        /* (the cursor at the start: nothing to delete) */
        else if (!chat_held) { chat_on = 0; return -1; }   /* B on an empty line closes (not while held) */
    }
    if (press & EBM_A) return chat_press_key();
    return 0;
}

/* where the chat box is in a picture `width` wide */
enum { CHAT_BW = EB_CHAT_BOX_W, CHAT_BH = 120 };
static void chat_box_at(int width, int *x, int *y) { *x = (width - CHAT_BW) / 2; *y = EB_SCR_H - CHAT_BH - 2; }

/* the mouse wheel over the chat box: the phrases' pages */
void eb_chat_wheel(int dy)
{
    if (chat_on && chat_phrases && dy) chat_phrase_page(dy > 0 ? -1 : 1);
}

int eb_chat_touch(int tx, int ty, int width)
{
    if (!chat_on) return 0;
    int x, y;
    chat_box_at(width, &x, &y);
    if (chat_emoji) {
        int first = emoji_pick / EMOJI_PAGE * EMOJI_PAGE;
        for (int i = first; i < first + EMOJI_PAGE && i < EB_EMOJI_COUNT; i++) {
            int px = x + 14 + ((i - first) % EMOJI_COLS) * 22, py = y + 28 + ((i - first) / EMOJI_COLS) * 26;
            if (tx >= px - 3 && tx < px + 19 && ty >= py - 3 && ty < py + 19) { emoji_pick = i; chat_add_emoji(i); chat_emoji = 0; return 0; }
        }
        if (tx >= x + CHAT_BW - 76 && tx < x + CHAT_BW && ty >= y + CHAT_BH - 38 && ty < y + CHAT_BH - 20) {   /* the page number: the next page */
            emoji_pick = (emoji_pick + EMOJI_PAGE) % (EMOJI_PAGES * EMOJI_PAGE);
            if (emoji_pick >= EB_EMOJI_COUNT) emoji_pick = EB_EMOJI_COUNT - 1;
            return 0;
        }
        if (!(tx >= x && tx < x + CHAT_BW && ty >= y && ty < y + CHAT_BH)) chat_emoji = 0;   /* outside: back to the letters */
        return 0;
    }
    if (chat_phrases) {
        int first = chat_pick / PHRASE_PAGE * PHRASE_PAGE;
        for (int i = 0; i < PHRASE_PAGE; i++) {
            int px = x + 12 + (i & 1) * 116, py = y + 26 + (i / 2) * 15;
            if (tx >= px - 4 && tx < px + 108 && ty >= py - 2 && ty < py + 13) { chat_pick = first + i; return chat_send(phrases[first + i]) ? 1 : 0; }
        }
        if (tx >= x + CHAT_BW - 76 && tx < x + CHAT_BW && ty >= y + CHAT_BH - 20 && ty < y + CHAT_BH) { chat_phrase_page(1); return 0; }   /* the page number: the next page */
        if (!(tx >= x && tx < x + CHAT_BW && ty >= y && ty < y + CHAT_BH)) chat_phrases = 0;   /* outside: back to the letters */
        return 0;
    }
    for (int r = 0; r < KB_ROWS; r++)
        for (int c = 0; kb_rows[r][c]; c++) {
            int px = x + 10 + c * 18, py = y + 24 + r * 13;
            if (tx >= px - 4 && tx < px + 14 && ty >= py - 1 && ty < py + 12) { chat_row = r; chat_col = c; return chat_press_key(); }
        }
    for (int a = 0; a < KB_ACTIONS; a++) {
        int px = x + 10 + a * KB_ACT_STEP, py = y + 24 + KB_ROWS * 13 + 3;
        if (tx >= px - 3 && tx < px + KB_ACT_STEP - 3 && ty >= py - 2 && ty < y + CHAT_BH) { chat_row = KB_ROWS; chat_col = a; return chat_press_key(); }   /* (down to the box's edge) */
    }
    return 0;
}

static int chat_idle_draw;                /* (the GamePad's Chat screen, the box closed: waiting for a tap) */
static void chat_box_draw(uint16_t *buf, int width, int x, int y, int w, int h, int cursor_on)
{
    draw_w = width;
    window(buf, x, y, w, h);
    /* the line being typed: as much as fits, with the typing cursor in it
     * (the part just before the cursor, if it's too long to show) */
    int pw = eb_text_width(chat_prompt) + eb_text_width(" ");
    int room = w - 24 - pw, n = (int)strlen(chat_buf);
    if (chat_caret < 0 || chat_caret > n) chat_caret = n;
    char part[CHAT_MAX + 1];
    int from = 0;
    for (;;) {                                       /* from where: the cursor in sight */
        snprintf(part, sizeof part, "%.*s", chat_caret - from, chat_buf + from);
        if (from >= chat_caret || eb_text_width(part) <= room) break;
        from++;
    }
    int cx = eb_text_width(part);
    int len = n - from;                              /* and on from there, as far as fits */
    for (;;) {
        snprintf(part, sizeof part, "%.*s", len, chat_buf + from);
        if (len <= chat_caret - from || eb_text_width(part) <= room) break;
        len--;
    }
    eb_draw_text(buf, x + 10, y + 7, chat_prompt, C_GOLD);
    eb_draw_text(buf, x + 10 + pw, y + 7, part, C_WHITE);
    if (chat_idle_draw) eb_draw_text(buf, x + 10 + pw, y + 7, "Tap a letter to type", C_DIM);
    /* the cursor: a thin line, blinking; in the gap before the next letter,
     * or just after the last one */
    if (cursor_on) fill(buf, x + 10 + pw + cx + (chat_caret < n ? -1 : 1), y + 7, 1, 11, C_WHITE);
    if (chat_emoji && !chat_idle_draw) {                                       /* the emoji, twice their size (a page of them) */
        int first = emoji_pick / EMOJI_PAGE * EMOJI_PAGE;
        for (int i = first; i < first + EMOJI_PAGE && i < EB_EMOJI_COUNT; i++) {
            int px = x + 14 + ((i - first) % EMOJI_COLS) * 22, py = y + 28 + ((i - first) / EMOJI_COLS) * 26;
            if (i == emoji_pick) fill(buf, px - 3, py - 3, 22, 22, C_SEL);
            for (int r = 0; r < EB_EMOJI_SIZE * 2; r++)
                for (int b = 0; b < EB_EMOJI_SIZE * 2; b++) {
                    uint32_t d = eb_emoji_dot(i, b / 2, r / 2);
                    if (d) put(buf, px + b, py + r, (uint16_t)((((d >> 16) & 0xF8) << 8) | (((d >> 8) & 0xFC) << 3) | ((d & 0xF8) >> 3)));
                }
        }
        char nm[32], code[24], pg[24];
        snprintf(nm, sizeof nm, "%s", eb_emoji_name(emoji_pick));
        eb_emoji_code(emoji_pick, code, sizeof code);           /* (and what to type for it) */
        eb_draw_text(buf, x + 12, y + h - 35, nm, C_GOLD);
        eb_draw_text(buf, x + 12 + eb_text_width(nm) + 8, y + h - 35, code, C_GREY);
        if (EMOJI_PAGES > 1) {
            snprintf(pg, sizeof pg, "L/R: %d of %d", first / EMOJI_PAGE + 1, EMOJI_PAGES);
            eb_draw_text(buf, x + w - 12 - eb_text_width(pg), y + h - 35, pg, C_GREY);
        }
        eb_draw_text(buf, x + 12, y + h - 17, EB_CHAT_HINT_EMOJI, C_GREY);
        draw_w = EB_SCR_W;
        return;
    }
    if (chat_phrases && !chat_idle_draw) {
        int first = chat_pick / PHRASE_PAGE * PHRASE_PAGE;
        for (int i = 0; i < PHRASE_PAGE; i++) {
            int px = x + 12 + (i & 1) * 116, py = y + 26 + (i / 2) * 15;
            if (first + i == chat_pick) fill(buf, px - 4, py - 2, 112, 14, C_SEL);
            eb_draw_text(buf, px, py, phrases[first + i], first + i == chat_pick ? C_GOLD : C_WHITE);
        }
        char pg[24];
        snprintf(pg, sizeof pg, "L/R: %d of %d", first / PHRASE_PAGE + 1, PHRASE_PAGES);
        eb_draw_text(buf, x + 12, y + h - 17, EB_CHAT_HINT_PHRASES, C_GREY);
        eb_draw_text(buf, x + w - 12 - eb_text_width(pg), y + h - 17, pg, C_GREY);
        draw_w = EB_SCR_W;
        return;
    }
    for (int r = 0; r < KB_ROWS; r++) {
        const char *row = kb_rows[r];
        for (int c = 0; row[c]; c++) {
            int px = x + 10 + c * 18, py = y + 24 + r * 13;
            char ch[2] = { row[c], 0 };
            int sel = r == chat_row && c == chat_col && !chat_idle_draw;
            if (sel) fill(buf, px - 3, py - 1, 15, 13, C_SEL);
            eb_draw_text(buf, px + (9 - eb_text_width(ch)) / 2, py, ch, sel ? C_GOLD : C_WHITE);
        }
    }
    for (int a = 0; a < KB_ACTIONS; a++) {
        int px = x + 10 + a * KB_ACT_STEP, py = y + 24 + KB_ROWS * 13 + 3;
        int sel = chat_row == KB_ROWS && chat_col == a && !chat_idle_draw;
        if (sel) fill(buf, px - 3, py - 1, KB_ACT_STEP - 4, 13, C_SEL);
        uint16_t col = sel ? C_GOLD : a == 3 && !chat_emoji_ok ? C_DIM : C_WHITE;   /* (no emoji here: Emoji dimmed) */
        eb_draw_text(buf, px + (KB_ACT_STEP - 10 - eb_text_width(kb_action_names[a])) / 2, py, kb_action_names[a], col);
    }
    draw_w = EB_SCR_W;
}

/* The box is the same picture from frame to frame until something in it
 * changes (a letter, the cursor moving or blinking): drawn once, then
 * copied. It is opaque but for its rounded corners, which are left alone. */
void eb_chat_draw(uint16_t *buf, int width)
{
    if (!chat_on) return;
    enum { BW = CHAT_BW, BH = CHAT_BH };
    int x, y;
    chat_box_at(width, &x, &y);
    static unsigned blink;
    int cursor_on = (blink++ / 20) % 2 == 0;
    static uint16_t cache[BW * BH];
    static char key[CHAT_MAX + 96], had[CHAT_MAX + 96];
    static int had_x = -1;
    snprintf(key, sizeof key, "%s|%s|%d,%d,%d,%d,%d,%d,%d,%d,%d", chat_prompt, chat_buf, chat_row, chat_col, chat_phrases, chat_pick, cursor_on, chat_emoji, emoji_pick, chat_emoji_ok, chat_caret);
    if (x != had_x || strcmp(key, had) != 0 || x < 0 || x + BW > width) {
        chat_box_draw(buf, width, x, y, BW, BH, cursor_on);
        if (x >= 0 && x + BW <= width) {
            for (int j = 0; j < BH; j++) memcpy(cache + j * BW, buf + (y + j) * width + x, BW * sizeof cache[0]);
            memcpy(had, key, sizeof had);
            had_x = x;
        } else had_x = -1;
        return;
    }
    for (int j = 0; j < BH; j++) {
        int c0 = j == 0 || j == BH - 1 ? 2 : j == 1 || j == BH - 2 ? 1 : 0;   /* the corners, as window() leaves them */
        memcpy(buf + (y + j) * width + x + c0, cache + j * BW + c0, (size_t)(BW - 2 * c0) * sizeof cache[0]);
    }
}

int eb_chat_box_hit(int x, int y, int width)
{
    int bx, by;
    chat_box_at(width, &bx, &by);
    return x >= bx && x < bx + CHAT_BW && y >= by && y < by + CHAT_BH;
}
/* GamePad screen "Chat": the dark screen, the chat box at the bottom (the
 * lines go over it on the layer, as while typing) */
void eb_draw_chat_screen(uint16_t *buf, int width, int has_lines)
{
    for (int j = 0; j < EB_SCR_H; j++) {                     /* a deep blue, a little lighter at the top */
        uint16_t c = RGB(14 + (EB_SCR_H - j) / 28, 16 + (EB_SCR_H - j) / 24, 34 + (EB_SCR_H - j) / 14);
        for (int i = 0; i < width; i++) buf[j * width + i] = c;
    }
    draw_w = width;
    if (!has_lines) {
        const char *t = "Nothing said yet.";
        eb_draw_text(buf, (width - eb_text_width(t)) / 2, 40, t, C_GREY);
        t = chat_on ? "Say hello!" : "Tap a letter to say hello.";
        eb_draw_text(buf, (width - eb_text_width(t)) / 2, 56, t, C_DIM);
    }
    draw_w = EB_SCR_W;
    if (chat_on) { eb_chat_draw(buf, width); return; }
    int x, y;
    chat_box_at(width, &x, &y);
    int keep_row = chat_row, keep_col = chat_col, keep_caret = chat_caret, keep_ok = chat_emoji_ok;
    chat_emoji_ok = 1;
    char keep_buf[CHAT_MAX + 1], keep_prompt[sizeof chat_prompt];
    memcpy(keep_buf, chat_buf, sizeof keep_buf);
    memcpy(keep_prompt, chat_prompt, sizeof keep_prompt);
    chat_buf[0] = 0; chat_caret = 0;
    snprintf(chat_prompt, sizeof chat_prompt, "Say:");
    chat_idle_draw = 1;
    chat_box_draw(buf, width, x, y, CHAT_BW, CHAT_BH, 0);
    chat_idle_draw = 0;
    memcpy(chat_buf, keep_buf, sizeof keep_buf);
    memcpy(chat_prompt, keep_prompt, sizeof keep_prompt);
    chat_row = keep_row; chat_col = keep_col; chat_caret = keep_caret; chat_emoji_ok = keep_ok;
}

/* GamePad screen "Online players" */
static void tiny_text(uint16_t *buf, int width, int x, int y, const char *s, uint16_t colour, uint16_t shadow);
#define PL_TOP 50
#define PL_ROW 15
static void status_dot(uint16_t *buf, int x, int y, uint16_t c)
{
    static const int span[7] = { 1, 2, 3, 3, 3, 2, 1 };       /* a round dot, 7 across */
    for (int r = 0; r < 7; r++) fill(buf, x + 3 - span[r], y + r, span[r] * 2 + 1, 1, c);
    fill(buf, x + 2, y + 1, 2, 1, RGB(248, 248, 248));         /* (a glint) */
}
void eb_draw_players_screen(uint16_t *buf, int width, const char *game, const eb_gp_player *pl, int n, int max)
{
    const uint16_t on = RGB(88, 216, 104), away = RGB(240, 200, 64);
    for (int j = 0; j < EB_SCR_H; j++)
        for (int i = 0; i < width; i++) buf[j * width + i] = RGB(14, 16, 34);
    draw_w = width;
    int x0 = (width - 240) / 2;
    window(buf, x0, 6, 240, 212);
    char t[48];
    snprintf(t, sizeof t, "Online players %d/%d", n, max > 0 ? max : EB_ONLINE_PLAYERS);
    eb_draw_text(buf, x0 + 12, 13, t, C_GOLD);
    snprintf(t, sizeof t, "%s", game ? game : "");
    while (t[0] && eb_text_width(t) > 216) t[strlen(t) - 1] = 0;
    eb_draw_text(buf, x0 + 12, 28, t, C_GREY);
    fill(buf, x0 + 10, 44, 220, 1, C_DIM);
    int rows = n > EB_PLAYERS_ROWS ? EB_PLAYERS_ROWS - 1 : n;  /* (more than fit: the last line says how many) */
    for (int i = 0; i < rows; i++) {
        int y = PL_TOP + i * PL_ROW;
        uint16_t dc = pl[i].away ? away : on;
        status_dot(buf, x0 + 12, y + 3, dc);
        const char *d = pl[i].detail ? pl[i].detail : "";
        const char *label = pl[i].away ? "Away" : "Online";
        int dx = x0 + 228 - eb_text_width(d);
        int room = dx - 6 - (x0 + 24) - 5 - (int)strlen(label) * TINY_W;   /* (the name, cut if it would run into the rest) */
        char name[24];
        snprintf(name, sizeof name, "%s", pl[i].name ? pl[i].name : "");
        while (name[0] && eb_text_width(name) > room) name[strlen(name) - 1] = 0;
        eb_draw_text(buf, x0 + 24, y, name, pl[i].you >> 8 ? ng_565(pl[i].you >> 8) : pl[i].you & 1 ? C_GOLD : C_WHITE);
        tiny_text(buf, width, x0 + 24 + eb_text_width(name) + 5, y + 3, label, dc, RGB(8, 8, 24));
        eb_draw_text(buf, dx, y, d, C_GREY);
    }
    if (n > rows) {
        snprintf(t, sizeof t, "...and %d more", n - rows);
        eb_draw_text(buf, x0 + 24, PL_TOP + rows * PL_ROW, t, C_GREY);
    }
    tiny_text(buf, width, x0 + 12, 202, EB_PLAYERS_HINT, C_DIM, RGB(8, 8, 24));
    draw_w = EB_SCR_W;
}
int eb_players_screen_hit(int x, int y)
{
    int x0 = (EB_SCR_W - 240) / 2;
    if (x < x0 + 6 || x >= x0 + 234 || y < PL_TOP - 2) return -1;
    int r = (y - (PL_TOP - 2)) / PL_ROW;
    return r < EB_PLAYERS_ROWS ? r : -1;
}

void eb_draw_chat_log(uint16_t *buf, int width, const char *const *lines, const int *fade, int n, int bottom)
{
    /* each line wrapped to the original picture's width, newest at the bottom */
    char wrapped[24][64];
    int wfade[24], nw = 0;
    for (int i = 0; i < n; i++) {
        char part[4][64];
        int k = wrap_text(lines[i], 236, part, 4);
        for (int j = 0; j < k; j++) {
            if (nw == 24) { memmove(wrapped, wrapped + 1, sizeof wrapped[0] * 23); memmove(wfade, wfade + 1, sizeof wfade[0] * 23); nw--; }
            memcpy(wrapped[nw], part[j], sizeof wrapped[nw]);     /* both 64: wrap_text ends each line */
            wfade[nw++] = fade[i];
        }
    }
    draw_w = width;
    int x = (width - EB_SCR_W) / 2 + 6, y = bottom;
    for (int i = nw - 1; i >= 0 && y >= 14; i--) {
        y -= 12;
        int f = wfade[i] < 0 ? 0 : wfade[i] > 256 ? 256 : wfade[i];
        if (!f) continue;
        int tw = eb_text_width(wrapped[i]);
        for (int j = y - 1; j < y + 11; j++)
            for (int q = x - 3; q < x + tw + 3; q++)
                if ((unsigned)q < (unsigned)width && (unsigned)j < EB_SCR_H) buf[j * width + q] = dim565(buf[j * width + q], 256 - f * 170 / 256);
        eb_draw_text(buf, x, y, wrapped[i], dim565(C_WHITE, f));
    }
    draw_w = EB_SCR_W;
}

/* The glass chat window: a small see-through panel at the bottom left with
 * the latest lines, newest at the bottom, coloured by kind (EB_GLASS_*). */
/* the small font, monospaced: 6 pixels a letter, 9 a line (TINY_W, TINY_H) */
/* the small letters, `scale` times as big (each dot a square) */
static void tiny_text_x(uint16_t *buf, int width, int x, int y, const char *s, uint16_t colour, uint16_t shadow, int scale)
{
    if (!tiny_gfx) return;
    for (; *s; s++, x += TINY_W * scale) {
        int g = (unsigned char)*s - 0x20;
        if (g <= 0 || g >= 96) continue;
        const uint8_t *gl = tiny_gfx + g * 8;
        for (int r = 0; r < 8 * scale; r++) {
            int yy = y + r;
            if ((unsigned)yy >= EB_SCR_H) continue;
            uint8_t bits = (uint8_t)~gl[r / scale];
            for (int c = 0; c < 6 * scale; c++) {
                if (!((bits << (c / scale)) & 0x80)) continue;
                int xx = x + c;
                if ((unsigned)xx < (unsigned)width) buf[yy * width + xx] = colour;
                if ((unsigned)(xx + 1) < (unsigned)width && yy + 1 < EB_SCR_H) {   /* a shadow below right, under no ink */
                    uint16_t *sp = &buf[(yy + 1) * width + xx + 1];
                    if (*sp != colour) *sp = shadow;
                }
            }
        }
    }
}
static void tiny_text(uint16_t *buf, int width, int x, int y, const char *s, uint16_t colour, uint16_t shadow)
{
    tiny_text_x(buf, width, x, y, s, colour, shadow, 1);
}
/* one line cut to lines of `cols` letters, at spaces where it can */
static int tiny_wrap(const char *s, int cols, char out[][48], int max)
{
    int n = 0;
    if (cols > 47) cols = 47;
    while (*s && n < max) {
        int len = (int)strlen(s);
        if (len <= cols) { memcpy(out[n], s, (size_t)len + 1); n++; break; }
        int cut = cols;
        while (cut > cols / 2 && s[cut] != ' ') cut--;
        if (s[cut] != ' ') cut = cols;
        memcpy(out[n], s, (size_t)cut); out[n][cut] = 0; n++;
        s += cut;
        while (*s == ' ') s++;
    }
    return n;
}
void eb_draw_tag(uint16_t *buf, int width, int x, int y, const char *text)
{
    int w = (int)strlen(text) * TINY_W + 6, h = TINY_H + 2;
    for (int j = y; j < y + h; j++) {
        if ((unsigned)j >= EB_SCR_H) continue;
        for (int q = x; q < x + w; q++) {
            if ((unsigned)q >= (unsigned)width) continue;
            if ((j == y || j == y + h - 1) && (q == x || q == x + w - 1)) continue;
            uint16_t *p = &buf[j * width + q];
            *p = *p == V3_SEE_THROUGH || *p == V3_GLASS ? V3_GLASS : (uint16_t)(((*p & 0xF7DE) >> 1) + ((RGB(16, 24, 56) & 0xF7DE) >> 1));
        }
    }
    tiny_text(buf, width, x + 3, y + 1, text, C_WHITE, RGB(8, 8, 24));
}
static int glass_x, glass_y, glass_w, glass_h;    /* where the chat window was last drawn */
int eb_chat_glass_hit(int x, int y)
{
    return glass_w && x >= glass_x && x < glass_x + glass_w && y >= glass_y && y < glass_y + glass_h;
}
/* one chat line cut to fit: small letters by count, the game's own by width */
static int glass_wrap(const char *s, int size, int cols, int pw, char out[][64], int max)
{
    if (size == 1) return wrap_text(s, pw - 8, out, max);
    char part[4][48];
    int k = tiny_wrap(s, cols, part, max < 4 ? max : 4);
    for (int j = 0; j < k; j++) memcpy(out[j], part[j], sizeof part[j]);
    return k;
}
void eb_draw_chat_glass(uint16_t *buf, int width, const char *const *lines, const int *kinds, int n, int rows,
                        int x, int bottom, int size)
{
    /* the letters grow with the window: the small ones; the game's own;
     * the small ones twice as big (fewer lines then, as they are taller) */
    int scale = size == 2 ? 2 : 1;
    int cols = size == 2 ? 20 : 26;
    int PW = size == 1 ? 200 : cols * TINY_W * scale + 6;
    int RH = size == 1 ? 12 : TINY_H * scale;
    if (size == 2 && rows > 4) rows = 4;
    char wrapped[24][64];
    int wkind[24], nw = 0;
    if (rows > 24) rows = 24;
    /* from the newest line back, only as many as fit */
    int first = n;
    for (int got = 0; first > 0 && got < rows; ) {
        char part[4][64];
        got += glass_wrap(lines[--first], size, cols, PW, part, 4);
    }
    for (int i = first; i < n; i++) {
        char part[4][64];
        int k = glass_wrap(lines[i], size, cols, PW, part, 4);
        for (int j = 0; j < k; j++) {
            if (nw == 24) { memmove(wrapped, wrapped + 1, sizeof wrapped[0] * 23); memmove(wkind, wkind + 1, sizeof wkind[0] * 23); nw--; }
            memcpy(wrapped[nw], part[j], sizeof wrapped[nw]);
            wkind[nw++] = kinds[i];
        }
    }
    if (rows > nw) rows = nw;
    if (rows <= 0) return;
    int h = rows * RH + 4, y = bottom - h;
    glass_x = x; glass_y = y; glass_w = PW; glass_h = h;   /* (for a tap or a click on it) */
    /* the glass: half the picture behind, half a deep blue; over the
     * GPU's 3D view (V3_SEE_THROUGH there) the graphics chip blends it */
    const uint16_t navy = RGB(16, 24, 56);
    for (int j = y; j < y + h; j++) {
        if ((unsigned)j >= EB_SCR_H) continue;
        for (int q = x; q < x + PW; q++) {
            if ((unsigned)q >= (unsigned)width) continue;
            if ((j == y || j == y + h - 1) && (q == x || q == x + PW - 1)) continue;   /* round the corners */
            uint16_t *p = &buf[j * width + q];
            *p = *p == V3_SEE_THROUGH || *p == V3_GLASS ? V3_GLASS : (uint16_t)(((*p & 0xF7DE) >> 1) + ((navy & 0xF7DE) >> 1));
        }
    }
    static const uint16_t colours[10] = { C_WHITE, RGB(184, 184, 200), RGB(255, 168, 216) /* to one player */, C_GOLD /* news */,
        RGB(152, 232, 120), RGB(120, 200, 248), RGB(208, 160, 248), RGB(248, 128, 96) /* news from New Game+ 1, 2, 3, 4 and on */,
        RGB(72, 240, 72), RGB(255, 72, 72) /* SMAAAAASH!!: the party's (green), an enemy's (red) */ };
    const uint16_t shadow = RGB(8, 8, 24);
    for (int i = 0; i < rows; i++) {
        int w = nw - rows + i;
        if (size == 1) {
            draw_w = width;
            eb_draw_text(buf, x + 4, y + 3 + i * RH, wrapped[w], colours[wkind[w] >= 0 && wkind[w] < 10 ? wkind[w] : 0]);
            draw_w = EB_SCR_W;
        } else tiny_text_x(buf, width, x + 3, y + 2 + i * RH, wrapped[w], colours[wkind[w] >= 0 && wkind[w] < 10 ? wkind[w] : 0], shadow, scale);
    }
}

void eb_draw_name_tag(uint16_t *buf, int width, int cx, int bottom, const char *name, int tier)
{
    int tw = eb_text_width(name), x = cx - tw / 2, y = bottom - 11;
    draw_w = width;
    for (int j = y - 1; j < y + 11; j++)
        for (int q = x - 2; q < x + tw + 2; q++)
            if ((unsigned)q < (unsigned)width && (unsigned)j < EB_SCR_H) buf[j * width + q] = dim565(buf[j * width + q], 110);
    eb_draw_text(buf, x, y, name, tier > 0 ? ng_565(tier) : C_GOLD);   /* (New Game+: its colour) */
    draw_w = EB_SCR_W;
}
