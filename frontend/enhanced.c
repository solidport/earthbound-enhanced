/* Enhanced Options: settings file and the in-game options menu. */
#include "enhanced.h"
#include "version.h"
#include "updater.h"
#include "selfupdate.h"
#include "profiles.h"
#include <time.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

eb_settings g_settings;

const char *const eb_size_names[EB_SIZE_COUNT] = { "4:3 (TV)", "Pixel perfect", "Square pixels", "16:9 Stretch",
                                                   "16:9 Widescreen" };
const char *const eb_smooth_names[EB_SMOOTH_COUNT] = { "Off", "Sharp", "Soft" };
static const char *const scan_names[EB_SCAN_COUNT] = { "Off", "Light", "Strong" };
static const char *const border_names[EB_BORDER_COUNT] = { "Black", "Ambient" };
static const char *const onoff_names[2] = { "Off", "On" };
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
    s->bind[EB_BIND_Y] = EB_PBIT(EB_PB_Y);
    s->bind[EB_BIND_L] = EB_PBIT(EB_PB_L) | EB_PBIT(EB_PB_ZL);
    s->bind[EB_BIND_R] = EB_PBIT(EB_PB_R) | EB_PBIT(EB_PB_ZR);
    s->bind[EB_BIND_START] = EB_PBIT(EB_PB_PLUS);
    s->bind[EB_BIND_SELECT] = EB_PBIT(EB_PB_MINUS);
    s->stick_moves = 1;
    s->check_updates = 1;
    s->save_logs = 1;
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
    { "stick_moves",  offsetof(eb_settings, stick_moves),  2 },
    { "check_updates", offsetof(eb_settings, check_updates), 2 },
    { "save_logs",    offsetof(eb_settings, save_logs),    2 },
    { "profile",      offsetof(eb_settings, profile),      EB_MAX_PROFILES },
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
        int v = (int)strtol(eq + 1, NULL, 0);
        for (int i = 0; i < NKEYS; i++)
            if (strcmp(k, keys[i].key) == 0 && v >= 0 && v < keys[i].count)
                *(int *)((char *)&g_settings + keys[i].off) = v;
    }
    fclose(f);
    return 1;
}

int eb_settings_save(const char *path)
{
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "; EarthBound Enhanced settings. Change these in the game:\n"
               "; open Enhanced Options with the right stick button, or - and + together.\n"
               "[enhanced]\n");
    for (int i = 0; i < NKEYS; i++)
        fprintf(f, "%s = %d\n", keys[i].key, *(const int *)((const char *)&g_settings + keys[i].off));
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
static const uint8_t *font_gfx, *font_w;

static int glyph_index(char c)
{
    int g = (unsigned char)c - 0x20;
    return (g < 0 || g >= 96) ? 0 : g;
}

int eb_text_width(const char *s)
{
    int w = 0;
    if (!font_w) return 0;
    for (; *s; s++) w += font_w[glyph_index(*s)] + 1;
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
enum { P_MAIN, P_DISPLAY, P_SOUND, P_CONTROLS, P_INTERFACE, P_UPDATES, P_ADVANCED, P_ABOUT, P_CONFIRM, P_PROFILES, P_NEWPROF, P_COUNT };
enum { A_RESUME, A_BACK, A_RESET_CONTROLS, A_CHECK_UPDATE, A_INSTALL_UPDATE, A_RESTART, A_EXIT,
       A_CONFIRM_YES, A_SWITCH_PROFILE, A_NEW_SEED, A_CREATE_PROFILE };

typedef struct {
    int kind;
    const char *label;
    int *value;                     /* K_CHOICE */
    int count;
    const char *const *names;
    int target;                     /* K_PAGE page / K_ACTION action */
    const char *help;
} item_t;

typedef struct {
    const char *title;
    item_t items[12];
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
static int confirm_action, request, can_relaunch;
/* profiles page */
static char prof_line1[40] = "", prof_line2[48] = "", newseed_line[32] = "";
static int prof_pick, prof_error, requested_profile = -1;
static int np_mode = 1, np_boxes = 1, np_shops = 1, np_drops = 1;      /* new profile: Balanced, all on */
static uint32_t np_seed;
static const char *const np_mode_names[3] = { "Shuffle", "Balanced", "Chaos" };
static const char *const rando_help[3] = { "The game's own items, in new places.", "Items swapped for ones of similar value.",
                                           "Anything (except key items), anywhere." };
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
    snprintf(launcher_line, sizeof launcher_line, "%s",
             upd_newer_launcher() && !lu_available() ? "Optional: newer launcher in the Wii U ZIP" : "");
    snprintf(exit_label, sizeof exit_label, "%s", installed && !can_relaunch ? "Exit and update" : "Exit game");
    snprintf(restart_label, sizeof restart_label, "%s",
             u->state == UPD_INSTALLED && can_relaunch ? "Restart and update" : "Restart game");
}

void eb_menu_set_can_relaunch(int yes) { can_relaunch = yes; }

int eb_menu_requested_profile(void) { return requested_profile; }

static void new_seed(void)
{
    static uint32_t n;
    uint32_t x = (uint32_t)time(NULL) ^ (++n * 0x9E3779B9u) ^ (uint32_t)(uintptr_t)&n;
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    np_seed = x;
    char code[12];
    eb_rando_seed_code(np_seed, code);
    snprintf(newseed_line, sizeof newseed_line, "Seed: %s", code);
}

static void refresh_profile_lines(void)
{
    const eb_profile_t *p = prof_get(g_settings.profile);
    snprintf(prof_line1, sizeof prof_line1, "Playing: %s", p->label);
    if (prof_error) snprintf(prof_line2, sizeof prof_line2, "Couldn't create it (max %d, or exists).", EB_MAX_PROFILES - 1);
    else if (p->rando.mode == EB_RANDO_ORIGINAL) snprintf(prof_line2, sizeof prof_line2, "No randomizer");
    else
        snprintf(prof_line2, sizeof prof_line2, "Locked: %s%s%s", p->rando.gift_boxes ? "boxes " : "",
                 p->rando.shops ? "shops " : "", p->rando.enemy_drops ? "drops" : "");
    page_t *pp = &pages[P_PROFILES];
    pp->items[2].names = prof_labels();
    pp->items[2].count = prof_count();
    if (prof_pick >= prof_count()) prof_pick = 0;
    pages[P_NEWPROF].items[0].help = rando_help[np_mode];
    if (!np_seed) new_seed();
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
static int editing, edit_old, saved_timer;  /* A on a setting edits it; A again saves */
static int capturing, capture_timer, capture_result; /* waiting for a button to assign */

static const char *pb_name(int pb)
{
    switch (pb) {
    case EB_PB_A: return "A";       case EB_PB_B: return "B";
    case EB_PB_X: return "X";       case EB_PB_Y: return "Y";
    case EB_PB_MINUS: return "-";   case EB_PB_PLUS: return "+";
    case EB_PB_LSTICK: return "L-stick";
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
    /* the D-pad, HOME and the right stick (this menu's button) can't be assigned */
    if (pb < 0 || pb >= EB_PB_COUNT || pb == EB_PB_HOME || pb == EB_PB_RSTICK || (pb >= 11 && pb <= 20)) return;
    item_t *it = &pages[page].items[cursor[page]];
    int bit = EB_PBIT(pb);
    /* a button does one job: take it away from any other SNES button */
    for (int i = 0; i < EB_BIND_COUNT; i++) g_settings.bind[i] &= ~bit;
    *it->value = bit;
    capturing = 0;
    capture_result = 1;
    prev_pad = 0xFFFF;                       /* ignore that press in the menu */
}

static void build_pages(void)
{
    eb_settings *s = &g_settings;
    page_t *p;

    p = &pages[P_MAIN];
    *p = (page_t){ "Enhanced Options", {
        { K_ACTION, "Back to the game", 0, 0, 0, A_RESUME, "Close this menu. Settings are saved." },
        { K_PAGE, "Display", 0, 0, 0, P_DISPLAY, "Picture size, smoothing and screen effects." },
        { K_PAGE, "Sound", 0, 0, 0, P_SOUND, "Volume." },
        { K_PAGE, "Controls", 0, 0, 0, P_CONTROLS, "Choose which button does what." },
        { K_PAGE, "Interface", 0, 0, 0, P_INTERFACE, "On-screen information." },
        { K_PAGE, "Profiles and randomizer", 0, 0, 0, P_PROFILES, "Separate save sets; item randomizer." },
        { K_PAGE, updates_label, 0, 0, 0, P_UPDATES, "Check for and install new versions." },
        { K_PAGE, "Advanced", 0, 0, 0, P_ADVANCED, "Log files." },
        { K_PAGE, "About", 0, 0, 0, P_ABOUT, "Version and help." },
        { K_ACTION, restart_label, 0, 0, 0, A_RESTART, "Start again from the title screen." },
        { K_ACTION, exit_label, 0, 0, 0, A_EXIT, "Close EarthBound Enhanced." },
    }, 10 };

    p = &pages[P_DISPLAY];
    *p = (page_t){ "Display", {
        { K_CHOICE, "Picture size", &s->picture_size, EB_SIZE_COUNT, eb_size_names, 0,
          "Widescreen shows more of the world at 16:9." },
        { K_CHOICE, "Smoothing", &s->smoothing, EB_SMOOTH_COUNT, eb_smooth_names, 0,
          "Sharp keeps pixels clean with smooth edges." },
        { K_CHOICE, "Scanlines", &s->scanlines, EB_SCAN_COUNT, scan_names, 0,
          "Dark lines between rows, like an old TV." },
        { K_CHOICE, "Side borders", &s->border, EB_BORDER_COUNT, border_names, 0,
          "Ambient fills the sides with a soft glow." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 5 };

    p = &pages[P_SOUND];
    *p = (page_t){ "Sound", {
        { K_CHOICE, "Volume", &s->volume, 11, volume_names, 0, "Music and sound effects." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 2 };

    p = &pages[P_CONTROLS];
    *p = (page_t){ "Controls", {
        { K_BIND, "A   Menu, OK",       &s->bind[EB_BIND_A], 0, 0, 0, "A, then press the button to use." },
        { K_BIND, "B   Cancel", &s->bind[EB_BIND_B], 0, 0, 0, "A, then press the button to use." },
        { K_BIND, "X   Map",            &s->bind[EB_BIND_X], 0, 0, 0, "A, then press the button to use." },
        { K_BIND, "Y",                  &s->bind[EB_BIND_Y], 0, 0, 0, "A, then press the button to use." },
        { K_BIND, "L   Talk, Check",    &s->bind[EB_BIND_L], 0, 0, 0, "A, then press the button to use." },
        { K_BIND, "R   Bicycle bell",   &s->bind[EB_BIND_R], 0, 0, 0, "A, then press the button to use." },
        { K_BIND, "Start",              &s->bind[EB_BIND_START], 0, 0, 0, "A, then press the button to use." },
        { K_BIND, "Select",             &s->bind[EB_BIND_SELECT], 0, 0, 0, "A, then press the button to use." },
        { K_CHOICE, "Left stick walks", &s->stick_moves, 2, onoff_names, 0, "Use the stick as well as the D-pad." },
        { K_ACTION, "Reset to default", 0, 0, 0, A_RESET_CONTROLS, "Put every button back as it was." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 11 };

    p = &pages[P_UPDATES];
    *p = (page_t){ "Updates", {
        { K_TEXT, installed_line, 0, 0, 0, 0, "" },
        { K_TEXT, update_line, 0, 0, 0, 0, "" },
        { K_ACTION, "Check now", 0, 0, 0, A_CHECK_UPDATE, "Ask GitHub for the newest version." },
        { K_ACTION, "Download and install", 0, 0, 0, A_INSTALL_UPDATE,
          "Your game code, saves and settings are kept." },
        { K_CHOICE, "Check at start-up", &s->check_updates, 2, onoff_names, 0, "Look for updates each time you play." },
        { K_TEXT, launcher_line, 0, 0, 0, 0, "" },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 7 };

    p = &pages[P_ADVANCED];
    *p = (page_t){ "Advanced", {
#ifdef __WIIU__
        { K_CHOICE, "Save logs to SD card", &s->save_logs, 2, onoff_names, 0, "logs folder, kept under 4 MB." },
#else
        { K_CHOICE, "Save logs to disk", &s->save_logs, 2, onoff_names, 0, "logs folder, kept under 4 MB." },
#endif
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 2 };

    p = &pages[P_PROFILES];
    *p = (page_t){ "Profiles", {
        { K_TEXT, prof_line1, 0, 0, 0, 0, "" },
        { K_TEXT, prof_line2, 0, 0, 0, 0, "" },
        { K_CHOICE, "Profile", &prof_pick, 1, NULL, 0, "Each profile has its own saves." },
        { K_ACTION, "Play this profile", 0, 0, 0, A_SWITCH_PROFILE, "Restarts the game with that profile." },
        { K_PAGE, "New randomizer profile", 0, 0, 0, P_NEWPROF, "Item Randomizer with a fresh save set." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 6 };

    p = &pages[P_NEWPROF];
    *p = (page_t){ "New randomizer profile", {
        { K_CHOICE, "Mode", &np_mode, 3, np_mode_names, 0, "" },
        { K_CHOICE, "Gift boxes", &np_boxes, 2, onoff_names, 0, "Randomize what is inside presents." },
        { K_CHOICE, "Shops", &np_shops, 2, onoff_names, 0, "Randomize what shops sell." },
        { K_CHOICE, "Enemy drops", &np_drops, 2, onoff_names, 0, "Randomize what enemies leave behind." },
        { K_TEXT, newseed_line, 0, 0, 0, 0, "" },
        { K_ACTION, "New seed", 0, 0, 0, A_NEW_SEED, "Roll a different layout." },
        { K_ACTION, "Create and play", 0, 0, 0, A_CREATE_PROFILE, "Settings lock once created." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 8 };

    p = &pages[P_CONFIRM];
    *p = (page_t){ confirm_title, {
        { K_TEXT, confirm_line1, 0, 0, 0, 0, "" },
        { K_TEXT, confirm_line2, 0, 0, 0, 0, "" },
        { K_ACTION, "No", 0, 0, 0, A_BACK, "" },
        { K_ACTION, "Yes", 0, 0, 0, A_CONFIRM_YES, "" },
    }, 4 };

    p = &pages[P_INTERFACE];
    *p = (page_t){ "Interface", {
        { K_CHOICE, "FPS counter", &s->show_fps, 2, onoff_names, 0, "Frames per second, top left." },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 2 };

    p = &pages[P_ABOUT];
    *p = (page_t){ "About", {
        { K_TEXT, "EarthBound Enhanced " EB_VERSION_STRING, 0, 0, 0, 0, "" },
        { K_TEXT, "Native port: the game runs as real code,", 0, 0, 0, 0, "" },
        { K_TEXT, "not in an emulator.", 0, 0, 0, 0, "" },
        { K_TEXT, info_line, 0, 0, 0, 0, "" },
        { K_TEXT, "Open this menu any time with the right", 0, 0, 0, 0, "" },
        { K_TEXT, "stick button, or - and + together.", 0, 0, 0, 0, "" },
        { K_ACTION, "Back", 0, 0, 0, A_BACK, "" },
    }, 7 };
}

int eb_menu_init(const uint8_t *rom, size_t size)
{
    build_pages();
    if (!rom || size < FONT_GFX_OFF + 96 * 32) return 0;
    font_gfx = rom + FONT_GFX_OFF;
    font_w = rom + FONT_WIDTH_OFF;
    return 1;
}

static int first_selectable(int pg)
{
    for (int i = 0; i < pages[pg].n; i++) if (pages[pg].items[i].kind != K_TEXT) return i;
    return 0;
}

static void go_page(int pg)
{
    page = pg;
    if (pages[pg].items[cursor[pg]].kind == K_TEXT) cursor[pg] = first_selectable(pg);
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
    prof_error = 0;
    prof_pick = g_settings.profile;
    refresh_profile_lines();
    go_page(P_MAIN);
}

int eb_menu_active(void) { return active; }

static void back(void)
{
    if (page == P_MAIN) active = 0;
    else if (page == P_NEWPROF) go_page(P_PROFILES);
    else if (page == P_CONFIRM && confirm_action == A_SWITCH_PROFILE) go_page(P_PROFILES);
    else if (page == P_CONFIRM && confirm_action == A_CREATE_PROFILE) go_page(P_NEWPROF);
    else go_page(P_MAIN);
}

int eb_menu_update(uint16_t pad, int close_pressed)
{
    if (!active) return 0;
    if (anim < 8) anim++;
    if (capturing) {
        if (close_pressed || --capture_timer <= 0) capturing = 0;   /* nothing pressed: keep the old button */
        return 0;
    }
    if (capture_result) { capture_result = 0; saved_timer = 90; return EB_MENU_CHANGED | EB_MENU_SAVE; }
    if (close_pressed) {
        int r = 0;
        if (editing) {                       /* closing mid-edit cancels the edit */
            item_t *e = &pages[page].items[cursor[page]];
            if (*e->value != edit_old) r = EB_MENU_CHANGED;
            *e->value = edit_old;
            editing = 0;
        }
        active = 0;
        return r;
    }

    /* After opening, ignore everything until the buttons are let go. */
    if (prev_pad == 0xFFFF) {
        if (pad) return 0;
        prev_pad = 0;
    }
    uint16_t press = pad & (uint16_t)~prev_pad;
    if (pad && pad == prev_pad) {
        held_frames++;
        if (held_frames > 18 && (held_frames % 5) == 0)
            press |= pad & (EBM_UP | EBM_DOWN | EBM_LEFT | EBM_RIGHT);
    } else {
        held_frames = 0;
    }
    prev_pad = pad;

    page_t *p = &pages[page];
    int *cur = &cursor[page];
    item_t *it = &p->items[*cur];
    int result = 0;
    if (saved_timer) saved_timer--;

    if (editing) {
        /* Editing one setting: D-pad changes it (shown live), A keeps it,
         * B puts the old value back. */
        if (press & (EBM_LEFT | EBM_RIGHT | EBM_UP | EBM_DOWN)) {
            int d = (press & (EBM_RIGHT | EBM_DOWN)) ? 1 : -1;
            *it->value = (*it->value + d + it->count) % it->count;
            result |= EB_MENU_CHANGED;
        } else if (press & EBM_A) {
            editing = 0;
            saved_timer = 90;
            result |= EB_MENU_SAVE;
        } else if (press & (EBM_B | EBM_START)) {
            if (*it->value != edit_old) result |= EB_MENU_CHANGED;
            *it->value = edit_old;
            editing = 0;
        }
        return result;
    }

    if (press & EBM_UP) {
        do *cur = (*cur + p->n - 1) % p->n; while (p->items[*cur].kind == K_TEXT);
    } else if (press & EBM_DOWN) {
        do *cur = (*cur + 1) % p->n; while (p->items[*cur].kind == K_TEXT);
    } else if (press & EBM_A) {
        switch (it->kind) {
        case K_CHOICE: editing = 1; edit_old = *it->value; break;
        case K_PAGE: go_page(it->target); break;
        case K_BIND: capturing = 1; capture_timer = 5 * 60; break;
        case K_ACTION:
            if (it->target == A_RESUME) active = 0;
            else if (it->target == A_CHECK_UPDATE) upd_check();
            else if (it->target == A_INSTALL_UPDATE) upd_install();
            else if (it->target == A_RESTART || it->target == A_EXIT) {
                confirm_action = it->target;
                int restart = it->target == A_RESTART;
                snprintf(confirm_title, sizeof confirm_title, "%s", restart ? "Restart the game?" : "Exit the game?");
                int inst = upd_status()->state == UPD_INSTALLED;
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
            } else if (it->target == A_SWITCH_PROFILE || it->target == A_CREATE_PROFILE) {
                confirm_action = it->target;
                if (it->target == A_SWITCH_PROFILE && prof_pick == g_settings.profile) { page = P_MAIN; active = 0; }
                else {
                    snprintf(confirm_title, sizeof confirm_title, "%s",
                             it->target == A_CREATE_PROFILE ? "Create this profile?" : "Switch profile?");
                    snprintf(confirm_line1, sizeof confirm_line1, "Progress since your last save is lost.");
                    snprintf(confirm_line2, sizeof confirm_line2, "%s",
                             it->target == A_CREATE_PROFILE ? "Its settings can't be changed later." : "The game restarts.");
                    cursor[P_CONFIRM] = 2;
                    page = P_CONFIRM;
                }
            } else if (it->target == A_NEW_SEED) {
                new_seed();
            } else if (it->target == A_CONFIRM_YES) {
                if (confirm_action == A_SWITCH_PROFILE) {
                    requested_profile = prof_pick;
                    request = EB_REQ_PROFILE;
                } else if (confirm_action == A_CREATE_PROFILE) {
                    eb_rando_settings r;
                    eb_rando_defaults(&r, np_seed);
                    r.mode = (eb_rando_mode)(EB_RANDO_SHUFFLE + np_mode);
                    r.gift_boxes = (uint8_t)np_boxes; r.shops = (uint8_t)np_shops; r.enemy_drops = (uint8_t)np_drops;
                    int idx = prof_add(&r);
                    if (idx < 0) {                      /* list full, or this exact one exists */
                        prof_error = 1;
                        page = P_PROFILES;
                        return 0;
                    }
                    requested_profile = idx;
                    prof_pick = idx;
                    np_seed = 0;
                    request = EB_REQ_PROFILE;
                } else request = confirm_action == A_RESTART ? EB_REQ_RESTART : EB_REQ_EXIT;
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
    } else if (press & EBM_START) {
        active = 0;
    }
    return result;
}

void eb_menu_draw(uint16_t *out, const uint16_t *game)
{
    refresh_update_lines();
    refresh_profile_lines();
    int keep = 256 - anim * 18;                 /* fade the game to ~44% */
    for (int i = 0; i < EB_SCR_W * EB_SCR_H; i++) out[i] = dim565(game[i], keep);

    const page_t *p = &pages[page];
    const int x = 20, w = 216, row = p->n > 9 ? 13 : 14;
    int h = 24 + p->n * row + 6 + 34;
    int y = (EB_SCR_H - h) / 2 - (8 - anim) * 2;
    window(out, x, y, w, h);

    /* title */
    eb_draw_text(out, x + 12, y + 7, p->title, C_GOLD);
    fill(out, x + 8, y + 21, w - 16, 1, C_DIM);

    int ty = y + 26;
    for (int i = 0; i < p->n; i++, ty += row) {
        const item_t *it = &p->items[i];
        int sel = i == cursor[page];
        if (sel) {
            fill(out, x + 6, ty - 1, w - 12, row, C_SEL);
            arrow_right(out, x + 9, ty + 2, C_WHITE);
        }
        uint16_t col = it->kind == K_TEXT ? C_GREY : C_WHITE;
        eb_draw_text(out, x + (it->kind == K_TEXT ? 12 : 18), ty, it->label, col);
        if (it->kind == K_CHOICE) {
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

    /* help line and button hints */
    int hy = y + h - 36;
    fill(out, x + 8, hy, w - 16, 1, C_DIM);
    const char *help = p->items[cursor[page]].help;
    if (saved_timer && !editing) eb_draw_text(out, x + 12, hy + 5, "Saved.", C_GOLD);
    else eb_draw_text(out, x + 12, hy + 5, help ? help : "", C_GREY);
    const char *hint;
    if (capturing) hint = "Press the new button (waits 5 seconds)";
    else if (editing) hint = "D-pad: Change    A: Save    B: Cancel";
    else if (p->items[cursor[page]].kind == K_BIND) hint = "A: Change button     B: Back";
    else if (p->items[cursor[page]].kind == K_CHOICE) hint = "A: Edit     B: Back";
    else hint = page == P_MAIN ? "A: Choose     B: Close" : "A: Choose     B: Back";
    eb_draw_text(out, x + 12, hy + 18, hint, editing ? C_GREY : C_DIM);
}
