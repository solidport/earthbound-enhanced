/* Native EarthBound frontend (Wii U / PC), SDL2.
 *
 * Runs the translated game (no emulation). The game's own main loop runs
 * inside hw_run(); once per frame, at vblank, hw_frame_hook() presents the
 * picture, reads controllers and handles quitting. Leaving the game uses a
 * longjmp back here, so shutdown always happens on the main path (this is
 * what fixes the "Close Software" hang of 0.1.0).
 */
#include "snes_hw.h"
#include "eb_game.h"
#include "enhanced.h"
#include "looks.h"
#include "townmap.h"
extern uint8_t g_wram[0x20000];          /* the game's RAM (cpu65.h, included further down) */
#include "updater.h"
#include "gpu.h"
#include "v3scene.h"
#include "hwsnd.h"
#include "dsp.h"
#include "dsp_hw.h"
#include "selfbuild.h"
#include "selfupdate.h"
#include "dsp.h"
#include "platform.h"
#include "rominfo.h"
#include "saves.h"
#include "ngplus.h"
#include "savefix.h"
#include "levels.h"
#include "randomizer.h"
#include "version.h"
#include "splash.h"
#include "online.h"
#include "inventory.h"
#include "rematch.h"
#include "playerprofile.h"
extern int g_wide_battle;              /* widescreen.c: a battle on screen */
#include "walk3d.h"

#include <SDL.h>

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>
#ifndef __WIIU__
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif
#endif

/* Output size. On Wii U this is the TV mode set in System Settings
 * (1920x1080, 1280x720 or 854x480), so a 1080p TV gets a true 1080p picture.
 * On PC it follows the window (and the desktop when full screen). */
static int out_w = 1280, out_h = 720;
static SDL_Rect tv_dst = { 0, 0, 1280, 720 };   /* where the TV picture was drawn, and how wide it was (for the mouse) */
static int tv_pic_w = 256;
static int sharp_factor = 3;
static int perf_reset;
static Uint64 hw_ticks[4];          /* GPU frames: drawing, the overlay, the GamePad, the flip */
static int wide_wait;             /* widescreen just turned on: no wide frame drawn yet */

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;          /* the game picture, 256x224 */
static SDL_Texture *tex_sharp;    /* whole-number enlargement for "Sharp" smoothing */
static SDL_Texture *tex_wide;     /* widescreen picture, EB_WIDE_W x 224 */
static SDL_Texture *tex_sharp_wide;
static uint16_t wide_buf[EB_WIDE_W * 224];
static SDL_Texture *tex_glow;     /* tiny copy for the ambient side borders */
static SDL_Texture *tex_scan;     /* scanline pattern */
/* Wii U, "GamePad screen: Original 2D": the TV window draws only on the TV
 * and this one only on the GamePad (it presents first and leaves the swap
 * to the TV window). */
static SDL_Window *win_drc;
static SDL_Renderer *ren_drc;
/* Advanced > Test the graphics chip */
static int gpu_test_from_menu(char *out, size_t cap)
{
    gpu_init(ren);
    return gpu_self_test(out, cap);
}
static SDL_Texture *tex_drc, *tex_drc_wide;
static SDL_Texture *drc_set[4][3];   /* [wide*2 + smooth][in turn]: see NOVER below */
static int drc_i;
static SDL_Texture *tex_filt;      /* the picture after the pixel filter (made when first needed) */
/* Each picture texture comes twice, one drawn pixel-sharp (nearest) and one
 * smooth (linear), each set once: on the Wii U, SDL keeps a texture bound
 * between draws and does not apply a changed scale mode to it, so switching
 * one texture's mode (Smoothing Soft to Off) could be ignored. */
static SDL_Texture *tex_l, *tex_wide_l, *tex_drc_l, *tex_drc_wide_l, *tex_filt_l;
static SDL_Texture *stream_tex(SDL_Renderer *r, int w, int h, int linear)
{
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (t) SDL_SetTextureScaleMode(t, linear ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    return t;
}
static int tex_filt_w, tex_filt_h;
static SDL_Texture *pic_set[4][3];       /* [wide*2 + smooth][in turn] */
static int pic_i;
static uint16_t filt_buf[EB_WIDE_W * 3 * 224 * 3] __attribute__((aligned(16)));
static const uint16_t *drc_px;            /* this frame's GamePad picture (NULL: the TV's) */
static int gp_screen;                     /* the GamePad shows its own screen: 3 Players, 4 Chat (0: neither) */
#ifdef __WIIU__
static int gp_pic_w = 256;                  /* the GamePad's picture: its width (256, or EB_WIDE_W) and where it sits (touch) */
static SDL_Rect gp_dst = { 107, 0, 640, 480 };
static int gp_mirrors_tv = 1;          /* the GamePad shows the TV's picture (not the town map or the plain 2D one) */
static void touched(float fx, float fy);
static void kbd_poll(int *want_menu);
static void mouse_poll(void);
static int pointer_shown(void);
static void pointer_draw(uint16_t *buf, int width);
#else
static void sdl_mouse(const SDL_Event *e);
#endif
static int drc_w;
static uint16_t frame_buf[256 * 224];   /* game picture plus overlays */
/* A page flip rebuilds the file list behind a still picture of the old one,
 * so the player sees a clean swap instead of the game reprinting it. */
static int hold_frames, hold_panel;     /* hold_panel: the slot window stays up too */
static int goods_hold;                  /* Goods being opened again for a page turned: the still picture of the list */
static uint16_t held_frame[256 * 224], held_wide[EB_WIDE_W * 224];
static int input_hold;            /* ignore the pad until all buttons are let go */
static double fps_now = 60.0;
static jmp_buf exit_jmp;
static int quit_requested;
static int system_exit;          /* Wii U: the system was asked to close the app; wait for it */

/* Wii U system calls that newer launchers provide (NULL with older ones).
 * Restart without them is done inside the game; Exit then leaves it to SDL. */
#ifdef __WIIU__
extern int32_t SYSRelaunchTitle(uint32_t argc, char *argv[]) __attribute__((weak));
extern void SYSLaunchMenu(void) __attribute__((weak));
#endif
#define JMP_QUIT    1
#define JMP_ERROR   2
#define JMP_RESTART 3
static uint8_t sram_copy[sizeof g_sram];

/* --------------------------------------------------------------- logging */
void hw_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    eb_log("%s", buf);
}

void hw_fatal(void)
{
    eb_log("game stopped by the native runtime (see lines above)");
    longjmp(exit_jmp, 2);
}

/* ----------------------------------------------------------------- saves */
static char sram_path[256] = EB_SRAM_FILE;      /* the save page's file (saves.c) */
static char page_banner[40];                    /* "L  Page 2 of 8  R" on the file screen */
static int toast_frames;          /* "update available" notice still showing */
static char toast_text[80];
static int toast_is_update;         /* the toast says an update is available */
static int leaving;               /* exiting or restarting the app: no more notices */
static int cur_page = 1;                        /* save page, 1..EB_SAVE_PAGES */
static uint16_t view3d_input(uint16_t pad);
static int in_game;                              /* a save is being played (out on the map once since the file screen) */
/* the player's own game is on the map: started or loaded from the file
 * screen in this run, and no title or demo scene since (the title's demo
 * scenes run on the map too, with a party of their own) */
static int playing, seen_file_screen;
#define WR_MUSIC_TRACK   0xB53B          /* CURRENT_MUSIC_TRACK */
#define MUSIC_ATTRACT    157             /* MUSIC::ATTRACT_MODE: the title's demo scenes */
#define MUSIC_TITLE      175             /* MUSIC::TITLE_SCREEN */
static void refresh_game_info(void);
#define WR_FOCUS_WINDOW  0x8958          /* CURRENT_FOCUS_WINDOW */
#define WR_SAVE_SLOT     0xB4A1          /* CURRENT_SAVE_SLOT, 1..3 */
static int can_save_here(void);
static int save_here(void);
static void save_on_leave(const char *why);
static int can_save_here(void);
static int snapshot_ready(void);
static void snapshot_frame(void);
static int save_locked;
static void text_options(int in_game);
static void rumble_frame(void);
static void rumble_now(void);
static void rumble_stop_check(int now);
static int current_slot(void);
static int play_time_text(int slot, char *out, size_t cap);
#define SLOT_PANEL_Y 86
static char slot_info1[48], slot_info2[48], slot_info3[48], slot_info4[48];
static int file_list_ready;                     /* the file list is on screen (not fading in) */
static int keep_cursor;                         /* put the file cursor back after a slot's menu */     /* window under the file list: the slot under the cursor */
static int keep_toast;                          /* show the toast after a restart too */

static void sram_load(void)
{
    FILE *f = fopen(sram_path, "rb");
#ifdef EB_OLD_DATA_ROOT
    if (!f && !strcmp(sram_path, EB_SRAM_FILE) && (f = fopen(EB_OLD_DATA_ROOT "/saves/earthbound.srm", "rb")))
        eb_log("save: using the save from the old earthbound-wiiu folder (new saves go to earthbound-enhanced)");
#endif
    if (f) {
        size_t got = fread(g_sram, 1, sizeof g_sram, f);
        fclose(f);
        eb_log("save: loaded %u bytes", (unsigned)got);
    } else {
        memset(g_sram, 0, sizeof g_sram);        /* new profile: empty save slots */
        eb_log("save: no save file yet (%s)", sram_path);
    }
    int fixed = eb_save_fix_shifted(g_sram, sizeof g_sram);     /* (before 0.9.15, Save when closing put the flags 6 bytes early) */
    if (fixed) eb_log("save: %d save(s) had the story's flags 6 bytes early (Save when closing before 0.9.15): put right", fixed);
    memcpy(sram_copy, g_sram, sizeof g_sram);
}

/* The save as the game starts (power-on or Restart game), next to the log,
 * so a session can be played back from the same point. */
static void replay_mark_start(void)
{
    FILE *f = fopen(EB_LOG_DIR "/replay-start.srm", "wb");
    if (f) { fwrite(g_sram, 1, sizeof g_sram, f); fclose(f); }
    eb_log("replay: start (frame %u, save %s, wide margin %d, page %d)", g_hw.frame, sram_path, g_wide_margin, cur_page);
}

static void sram_flush(void)
{
    if (memcmp(sram_copy, g_sram, sizeof g_sram) == 0) return;
    for (int sl = 1; sl <= 3; sl++) {             /* note when each changed slot was saved */
        size_t at = (size_t)(sl - 1) * 0xA00;
        if (memcmp(sram_copy + at, g_sram + at, 0xA00) == 0) continue;
        int used = 0;
        for (size_t i = 32; i < 0x500 && !used; i++) used = g_sram[at + i] != 0;   /* past the block header */
        saves_time_set(cur_page, sl, used ? (long long)time(NULL) : 0);
    }
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s.tmp", sram_path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { eb_log("save: ERROR cannot write %s", tmp); return; }
    size_t w = fwrite(g_sram, 1, sizeof g_sram, f);
    fclose(f);
    if (w != sizeof g_sram) { eb_log("save: ERROR short write"); return; }
    remove(sram_path);
    rename(tmp, sram_path);
    memcpy(sram_copy, g_sram, sizeof g_sram);
    eb_log("save: written");
    inv_flush();                                  /* the second page of goods that goes with it */
}

/* ----------------------------------------------------------------- input */
#define MAX_PADS 8
static SDL_GameController *pads[MAX_PADS];

/* SNES joypad register layout ($4218/$4219) */
enum { J_R = 0x0010, J_L = 0x0020, J_X = 0x0040, J_A = 0x0080, J_RIGHT = 0x0100, J_LEFT = 0x0200,
       J_DOWN = 0x0400, J_UP = 0x0800, J_START = 0x1000, J_SELECT = 0x2000, J_Y = 0x4000, J_B = 0x8000 };

static uint32_t pad_free[MAX_PADS];     /* each controller's buttons seen let go since it connected */
static uint8_t pad_told[MAX_PADS];
static void pad_added(int index)
{
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i]) continue;
        pad_free[i] = 0;
        pad_told[i] = 0;
        pads[i] = SDL_GameControllerOpen(index);
        if (pads[i]) eb_log("input: controller %d connected: %s", i + 1, SDL_GameControllerName(pads[i]));
        return;
    }
}

static void pad_removed(SDL_JoystickID id)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) {
            eb_log("input: controller %d disconnected", i + 1);
            SDL_GameControllerClose(pads[i]);
            pads[i] = NULL;
        }
}

/* Physical buttons held on one controller, as EB_PB_* bits. A button
 * already held when the controller connected counts once it has been let
 * go (so one held from before, or reported held when it isn't, can't
 * stand in for a press). */
static uint32_t pad_raw(SDL_GameController *c)
{
    uint32_t m = 0;
    for (int b = 0; b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT; b++)
        if (SDL_GameControllerGetButton(c, (SDL_GameControllerButton)b)) m |= 1u << b;
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) m |= EB_PBIT(EB_PB_ZL);
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) m |= EB_PBIT(EB_PB_ZR);
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i] != c) continue;
        pad_free[i] |= ~m;
        if ((m & ~pad_free[i]) && !pad_told[i]) {
            pad_told[i] = 1;
            eb_log("input: controller %d: buttons %X held since it connected: they count once let go", i + 1, (unsigned)(m & ~pad_free[i]));
        }
        m &= pad_free[i];
        break;
    }
    return m;
}

/* A keyboard key used as a button (the computer's, or a USB keyboard on the
 * Wii U). It counts once it has been seen let go since start-up: a USB
 * keyboard's receiver on the Wii U can report a key held that nobody is
 * pressing, which held Start (and A in the menu) from the first frame, so
 * the menu answered nothing and closed as it opened. On the Wii U a key held
 * without a break for 3 seconds is taken as stuck too, until it's let go
 * (not the arrows and the camera keys, which are held to move). */
static int key_held(SDL_Scancode sc)
{
    static uint8_t freed[SDL_NUM_SCANCODES], told[SDL_NUM_SCANCODES];
    static Uint32 since[SDL_NUM_SCANCODES];
    if ((int)sc <= 0 || (int)sc >= SDL_NUM_SCANCODES) return 0;
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    if (!k || !k[sc]) { freed[sc] = 1; since[sc] = 0; told[sc] = 0; return 0; }
    Uint32 now = SDL_GetTicks();
    if (!since[sc]) since[sc] = now | 1;
    if (!freed[sc]) {
        if (!told[sc]) { told[sc] = 1; eb_log("keyboard: key %d held since start-up: it counts once let go", (int)sc); }
        return 0;
    }
#ifdef __WIIU__
    int moves = sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT
             || sc == SDL_SCANCODE_COMMA || sc == SDL_SCANCODE_PERIOD || sc == SDL_SCANCODE_PAGEUP || sc == SDL_SCANCODE_PAGEDOWN;
    if (!moves && now - since[sc] > 3000) {
        if (!told[sc]) { told[sc] = 1; eb_log("keyboard: key %d held for 3 seconds: taken as stuck until let go", (int)sc); }
        return 0;
    }
#endif
    return 1;
}

static uint32_t all_pads_raw(void)
{
    uint32_t m = 0;
    for (int i = 0; i < MAX_PADS; i++) if (pads[i]) m |= pad_raw(pads[i]);
    return m;
}

static uint16_t read_input(void)
{
    static const uint16_t snes_bit[EB_BIND_GAME] = { J_A, J_B, J_X, J_Y, J_L, J_R, J_START, J_SELECT };
    uint16_t b = 0;
    for (int i = 0; i < MAX_PADS; i++) {
        SDL_GameController *c = pads[i];
        if (!c) continue;
        uint32_t raw = pad_raw(c);
        for (int k = 0; k < EB_BIND_GAME; k++)                 /* (the port's own buttons: never the game's) */
            if (raw & (uint32_t)g_settings.bind[k]) b |= snes_bit[k];
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_UP)) b |= J_UP;
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_DOWN)) b |= J_DOWN;
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_LEFT)) b |= J_LEFT;
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= J_RIGHT;
        if (g_settings.stick_moves) {
            const int dead = 12000;
            int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
            int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
            /* eight even sectors of 45 degrees (tan 22.5 = 0.414), so a
             * stick pushed a little off straight still goes straight */
            int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
            if (ax > dead || ay > dead) {
                if (ax * 1000 > ay * 414) b |= x < 0 ? J_LEFT : J_RIGHT;
                if (ay * 1000 > ax * 414) b |= y < 0 ? J_UP : J_DOWN;
            }
        }
    }
    if (key_held(SDL_SCANCODE_UP)) b |= J_UP;
    if (key_held(SDL_SCANCODE_DOWN)) b |= J_DOWN;
    if (key_held(SDL_SCANCODE_LEFT)) b |= J_LEFT;
    if (key_held(SDL_SCANCODE_RIGHT)) b |= J_RIGHT;
    if (key_held(SDL_SCANCODE_X)) b |= J_A;
    if (key_held(SDL_SCANCODE_Z)) b |= J_B;
    if (key_held(SDL_SCANCODE_S)) b |= J_X;
    if (key_held(SDL_SCANCODE_A)) b |= J_Y;
    if (key_held(SDL_SCANCODE_Q)) b |= J_L;
    if (key_held(SDL_SCANCODE_W)) b |= J_R;
    if (key_held(SDL_SCANCODE_RETURN)) b |= J_START;
    if (key_held(SDL_SCANCODE_RSHIFT)) b |= J_SELECT;
    if ((b & J_UP) && (b & J_DOWN)) b &= (uint16_t)~(J_UP | J_DOWN);
    if ((b & J_LEFT) && (b & J_RIGHT)) b &= (uint16_t)~(J_LEFT | J_RIGHT);
    return b;
}

/* The Enhanced Options button (Controls; the left stick button at first)
 * on any controller, or Select and Start (- and + on Wii U) together,
 * whatever the game buttons are remapped to. */
static uint32_t all_pads_raw(void);
static int menu_combo(uint16_t snes)
{
    (void)snes;
    uint32_t raw = all_pads_raw();
    if ((raw & EB_PBIT(EB_PB_MINUS)) && (raw & EB_PBIT(EB_PB_PLUS))) return 1;
    if (raw & (uint32_t)g_settings.bind[EB_BIND_MENU]) return 1;
    return 0;
}
/* Online (preview) straight away: its button (Controls; Y at first) */
static int online_combo(void)
{
    return (all_pads_raw() & (uint32_t)g_settings.bind[EB_BIND_ONLINE]) != 0;
}
/* the camera's button (Controls; the right stick button at first) */
static int camera_combo(void)
{
    return (all_pads_raw() & (uint32_t)g_settings.bind[EB_BIND_CAMERA]) != 0;
}
/* the camera's button: Original, First person, Third person, in turn
 * (saved, as the menu would) */
static void switch_camera(void)
{
    static const int next[EB_VIEW_COUNT] = { EB_VIEW_FIRST, EB_VIEW_ORIGINAL, EB_VIEW_THIRD };   /* after Original, Third, First */
    static const char *const name[EB_VIEW_COUNT] = { "Original", "Third person", "First person" };
    int v = g_settings.view3d >= 0 && g_settings.view3d < EB_VIEW_COUNT ? g_settings.view3d : 0;
    g_settings.view3d = next[v];
    snprintf(toast_text, sizeof toast_text, "Camera: %s", name[g_settings.view3d]);
    toast_frames = 2 * 60;
    toast_is_update = 0;
    eb_log("camera: %s (its button)", name[g_settings.view3d]);
    if (eb_settings_save(EB_SETTINGS_FILE) != 0) eb_log("camera: ERROR could not write %s", EB_SETTINGS_FILE);
}
/* a menu's own button closes it again, unless the menu needs that button
 * itself (A chooses, B goes back) */
/* a key, a tap or the mouse: someone's there (online: not away) */
static int is_activity(const SDL_Event *e)
{
    return e->type == SDL_KEYDOWN || e->type == SDL_TEXTINPUT || e->type == SDL_FINGERDOWN
        || e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEMOTION || e->type == SDL_MOUSEWHEEL;
}
static int closes_menu(int bind)
{
    return !(g_settings.bind[bind] & (EB_PBIT(EB_PB_A) | EB_PBIT(EB_PB_B)));
}
/* the right stick pushed up or down, as steps (-1 up, 1 down, 0 none): one
 * at once, then more while it's held, faster the further it's pushed */
static int rstick_steps(void)
{
    static int held, dir;
    int best = 0, bx = 0;
    for (int i = 0; i < MAX_PADS; i++) {
        if (!pads[i]) continue;
        int y = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_RIGHTY);
        int x = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_RIGHTX);
        if ((y < 0 ? -y : y) > (best < 0 ? -best : best)) { best = y; bx = x; }
    }
    int ay = best < 0 ? -best : best, ax = bx < 0 ? -bx : bx;
    if (ay < 16000 || ay < ax) { held = 0; return 0; }          /* (mostly up or down, past halfway) */
    int d = best < 0 ? -1 : 1;
    if (d != dir) held = 0;
    dir = d;
    held++;
    int every = ay > 29000 ? 3 : 7;
    if (held == 1 || (held > 18 && (held - 18) % every == 0)) return d;
    return 0;
}
static int menu_at_online;            /* the next Enhanced Options opens at Online (preview) */
static const char *menu_online_why = "its button";

static void audio_frame(void);
static void present(const uint16_t *px, int width);
#ifndef __WIIU__
static void screen_mode_toggle(void);
#endif
static int hw3d_frame;
static int gpu_failed;               /* the graphics chip could not draw the 3D view: the CPU does, this session */               /* this frame's 3D world is drawn by the graphics chip; px holds only what is on top */
static void present_game(const uint16_t *center);
static void stack_check(void);
static int on_fiber;

/* Draw the paused frame again from the current picture state, e.g. after
 * the picture size changed in the menu. The game stops at the start of
 * vblank, so its tile maps, scroll and colour tables are those of the frame
 * on screen; HDMA is replayed from the top so per-line effects match. */
static void rerender_frame(void)
{
    hw_hdma_init();
    for (unsigned y = 0; y <= 224; y++) {
        hw_hdma_line(y);
        ppu_render_line((int)y);
    }
}

static int log_saving;
static int audio_settle;         /* frames after a pause in which an empty audio buffer is expected */

enum { MENU_OPTIONS, MENU_NEWGAME, MENU_NGPLUS };
static eb_settings menu_before;
static int menu_combo_prev, menu_online_prev;   /* the buttons that open the menu, as they were (held when it opened: not a close) */
static int live_menu;            /* the menu open over a running game (while a save is played: the game goes on) */
static void menu_begin(int kind)
{
    menu_before = g_settings;
    ppu_redraw_full();                           /* the menu sits over the 2D picture: all of it */
    g_ppu_skip_map = 0;
    if (kind == MENU_OPTIONS) {
        eb_log("menu: Enhanced Options opened%s", live_menu ? " (the game goes on)" : "");
        refresh_game_info();
        if (playing) pp_menu_refresh();
        eb_menu_set_can_save(can_save_here() || snapshot_ready(), current_slot());
        eb_menu_set_save_forced(save_locked);
        eb_menu_show_game_info(in_game);
        if (menu_at_online == 2 && in_game) { eb_log("menu: opened at the trade question: %s", menu_online_why); eb_menu_open_trade_ask(); }
        else if (menu_at_online == 3 && in_game) { eb_log("menu: opened at Trade: %s", menu_online_why); eb_menu_open_trade(); }
        else if (menu_at_online && in_game) { eb_log("menu: opened at Online (preview): %s", menu_online_why); eb_menu_open_online(); }
        else eb_menu_open();
        menu_at_online = 0;
    }
    else if (kind == MENU_NEWGAME) { eb_log("new game: asking about the randomizer"); eb_menu_open_newgame(); }
    else eb_log("new game+: offering it");                    /* opened by the caller with its labels */
    menu_combo_prev = 1;
    menu_online_prev = 1;
}
/* one frame of the menu: its buttons, and what changing a setting needs at once */
static void menu_step(int close)
{
    /* The menu uses the controller's own buttons, never the game's
     * remapping: A is OK, B is back, + closes. Directions come from the
     * D-pad, stick and keyboard as usual. */
    uint16_t pad = read_input() & (uint16_t)(J_UP | J_DOWN | J_LEFT | J_RIGHT);
    {
        uint32_t raw = all_pads_raw();
        if (raw & EB_PBIT(EB_PB_A)) pad |= J_A;
        if (raw & EB_PBIT(EB_PB_B)) pad |= J_B;
        if (raw & EB_PBIT(EB_PB_PLUS)) pad |= J_START;
        if (raw & (EB_PBIT(EB_PB_L) | EB_PBIT(EB_PB_ZL))) pad |= J_L;   /* (the release notes: a version back) */
        if (raw & (EB_PBIT(EB_PB_R) | EB_PBIT(EB_PB_ZR))) pad |= J_R;   /* (and on) */
        if (key_held(SDL_SCANCODE_X) || key_held(SDL_SCANCODE_RETURN)) pad |= J_A;
        if (key_held(SDL_SCANCODE_Q)) pad |= J_L;
        if (key_held(SDL_SCANCODE_W)) pad |= J_R;
        if (key_held(SDL_SCANCODE_Z) || key_held(SDL_SCANCODE_BACKSPACE)) pad |= J_B;
    }
    {   /* a button moved in the menu: not away (online) */
        static uint32_t raw_was;
        static uint16_t pad_was;
        uint32_t raw = all_pads_raw();
        if (raw != raw_was || pad != pad_was) online_activity();
        raw_was = raw; pad_was = pad;
    }
    int capturing_now = eb_menu_capturing();        /* (a button being assigned: never a close) */
    int combo = menu_combo(pad);
    if (combo && !menu_combo_prev && !capturing_now && closes_menu(EB_BIND_MENU)) close = 1;
    menu_combo_prev = combo;
    {   /* the Online button again: closes it too; the right stick scrolls the release notes */
        int oc = online_combo();
        if (oc && !menu_online_prev && in_game && !capturing_now && closes_menu(EB_BIND_ONLINE)) close = 1;
        menu_online_prev = oc;
        int st = rstick_steps();
        if (st) eb_menu_scroll(st);
    }
    {   /* remapping: hand the first newly pressed button to the menu */
        static uint32_t raw_prev;
        uint32_t raw = all_pads_raw();
        if (eb_menu_capturing()) {
            uint32_t fresh = raw & ~raw_prev;
            for (int pb = 0; pb < EB_PB_COUNT && fresh; pb++)
                if (fresh & EB_PBIT(pb)) {
                    eb_menu_capture(pb);
                    if (!eb_menu_capturing()) { eb_log("controls: assigned button %d", pb); break; }
                }
            pad = 0;
        }
        raw_prev = raw;
    }
    int rumble_was = g_settings.rumble;
    /* (while its button is held, the stick it's on doesn't move the
     * cursor; anything else held when it opened waits until let go) */
    uint16_t mpad = combo && closes_menu(EB_BIND_MENU) ? (uint16_t)(pad & ~(J_UP | J_DOWN | J_LEFT | J_RIGHT)) : pad;
    if (eb_menu_update(mpad, close) & EB_MENU_SAVE) {
        if (eb_settings_save(EB_SETTINGS_FILE) == 0) eb_log("menu: setting saved");
        else eb_log("menu: ERROR could not write %s", EB_SETTINGS_FILE);
    }
    if (g_settings.rumble && !rumble_was) rumble_now();   /* switched on: a shake to show which controllers can */
    rumble_stop_check(0);
    {   /* picture size changed: show it now, behind the menu */
        int m = g_settings.picture_size == EB_SIZE_WIDE ? EB_WIDE_MARGIN : 0;
        if (m != g_wide_margin) {
            g_wide_margin = m;
            if (!live_menu) rerender_frame();          /* (running: the next frame has it) */
            wide_wait = 0;
        }
    }
    if (g_settings.save_logs != log_saving) { log_saving = g_settings.save_logs; eb_log_set_saving(log_saving); }
}
static void menu_end(void);
static void open_menu_kind(int kind)
{
    menu_begin(kind);
    dsp_hw_pause();                               /* the sound chip's notes wait with the game */
    while (eb_menu_active()) {
        int close = 0;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (is_activity(&e)) online_activity();
            switch (e.type) {
            case SDL_QUIT: quit_requested = 1; break;
            case SDL_CONTROLLERDEVICEADDED: pad_added(e.cdevice.which); break;
            case SDL_CONTROLLERDEVICEREMOVED: pad_removed(e.cdevice.which); break;
            case SDL_KEYDOWN:
#ifndef __WIIU__
                if (e.key.keysym.scancode == SDL_SCANCODE_F11) screen_mode_toggle();
#endif
                if (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) eb_menu_escape();   /* back a page (the first: closes) */
                else if (e.key.keysym.scancode == SDL_SCANCODE_F1 || e.key.keysym.scancode == SDL_SCANCODE_TAB) close = 1;
                break;
#ifdef __WIIU__
            case SDL_FINGERDOWN: touched(e.tfinger.x, e.tfinger.y); break;
#else
            case SDL_MOUSEMOTION: case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEWHEEL: sdl_mouse(&e); break;
#endif
            default: break;
            }
        }
#ifdef __WIIU__
        kbd_poll(&close);
        mouse_poll();
#endif
        if (quit_requested) break;
        online_paused(in_game);
        menu_step(close);
        upd_tick();
        eb_menu_draw(frame_buf, g_frame);
        present_game(frame_buf);
    }
    menu_end();
}
static void menu_end(void)
{
    eb_settings before = menu_before;
    if (memcmp(&before, &g_settings, sizeof before) != 0) {
        eb_log("menu: settings changed (size %d, smoothing %d, scanlines %d, border %d, volume %d, fps %d)",
               g_settings.picture_size, g_settings.smoothing, g_settings.scanlines, g_settings.border,
               g_settings.volume, g_settings.show_fps);
        if (eb_settings_save(EB_SETTINGS_FILE) != 0) eb_log("menu: ERROR could not write %s", EB_SETTINGS_FILE);
    }
    {
        int m = g_settings.picture_size == EB_SIZE_WIDE ? EB_WIDE_MARGIN : 0;
        if (m != g_wide_margin) { g_wide_margin = m; wide_wait = 1; }
    }
    eb_log("menu: closed");
    toast_frames = 0;            /* the menu has shown it all: no notice left over from while it was open */
    audio_settle = 90;           /* the queue emptied while paused: refilling is not an underrun */
    input_hold = 1;
    perf_reset = 1;
    int req = eb_menu_take_request();
    switch (req) {
    case EB_REQ_EXIT:
        eb_log("menu: exit chosen");
        save_on_leave("exit");
        leaving = 1;
        sram_flush();
        lu_apply(0);                 /* a new launcher waiting: put it in place now */
#ifdef __WIIU__
        if (SYSLaunchMenu) { SYSLaunchMenu(); system_exit = 1; }
#endif
        quit_requested = 1;
        break;
    case EB_REQ_RESTART:
#ifdef __WIIU__
        if (upd_status()->state == UPD_INSTALLED && (lu_available() || SYSRelaunchTitle)) {
            eb_log("menu: restarting the app to start the update");
            save_on_leave("restart for the update");
            leaving = 1;
            sram_flush();
            /* new launcher (if any) put in place, then the app opened again */
            if (!lu_apply(1)) SYSRelaunchTitle(0, NULL);
            system_exit = 1;
            quit_requested = 1;
            break;
        }
#endif
        eb_log("menu: restarting the game");
        save_on_leave("restart");
        longjmp(exit_jmp, JMP_RESTART);
    default: break;
    }
    if (quit_requested) longjmp(exit_jmp, JMP_QUIT);
}

/* ------------------------------------------------------------- splash
 * After the game's logos, while it waits to go on (game_hooks.c calls this
 * where its logo screen returns): solidport, then the version (splash.c).
 * The game stands still meanwhile, as in the menu. A button skips it, and
 * then the game's opening too, as a button does during the logos (the log
 * says so, for replays). Not shown when the logos were skipped. */
static int splash_over;                           /* the logos and the splash are behind us (or were skipped) */
static int menu_after_splash;                     /* the Enhanced Options button pressed during the splash */
static int splash_run(int logos_skipped)
{
    if (logos_skipped) { splash_over = 1; return 0; }
    char ver[24];
    snprintf(ver, sizeof ver, "v%s", EB_VERSION_STRING);
    int width = g_settings.picture_size == EB_SIZE_WIDE && tex_wide ? EB_WIDE_W : 256;
    static uint16_t buf[EB_WIDE_W * 224];
    eb_log("splash: solidport, %s", ver);
    dsp_hw_pause();                               /* the sound chip waits with the game */
    hw3d_frame = 0;
    int skip_at = -1, held = read_input() != 0;   /* a button still held from the logos counts once let go */
    int menu_held = menu_combo(0);
    for (int f = 0; !eb_splash_done(f, skip_at); f++) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) quit_requested = 1;
            else if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
            else if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        }
        if (quit_requested) longjmp(exit_jmp, JMP_QUIT);
        uint16_t pad = read_input();
        if (!pad) held = 0;
        else if (!held && skip_at < 0) {
            skip_at = f;
            eb_log("replay: splash skipped (frame %u)", g_hw.frame);
        }
        /* the Enhanced Options button: the splash goes, and the menu opens
         * as soon as the game goes on (not a few seconds later) */
        int mc = menu_combo(0);
        if (mc && !menu_held && !menu_after_splash) {
            menu_after_splash = 1;
            if (skip_at < 0) { skip_at = f; eb_log("replay: splash skipped (frame %u)", g_hw.frame); }
        }
        menu_held = mc;
        int b = eb_splash_brightness(f, skip_at);
        eb_splash_draw(buf, width, b, ver, b > 0 ? ppu_conv(b) : NULL);
        present(buf, width);
    }
    audio_settle = 90;                            /* the sound queue emptied meanwhile: not an underrun */
    perf_reset = 1;
    splash_over = 1;
    if (skip_at >= 0) input_hold = 1;             /* the button that skipped it doesn't reach the game */
    return skip_at >= 0;
}

/* ---------------------------------------------------------------- video */
static void make_textures(void)
{
    tex = stream_tex(ren, 256, 224, 0);
    tex_l = stream_tex(ren, 256, 224, 1);
    /* Sharp smoothing: blow the picture up by a whole number first (crisp),
     * then let the GPU smooth only the last, fractional step. */
    SDL_DisplayMode dm;
    int max_h = (SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.h > out_h) ? dm.h : out_h;
    sharp_factor = (max_h + 223) / 224;
    if (sharp_factor < 2) sharp_factor = 2;
    if (sharp_factor > 6) sharp_factor = 6;
    tex_sharp = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 256 * sharp_factor, 224 * sharp_factor);
    tex_wide = stream_tex(ren, EB_WIDE_W, 224, 0);
    tex_wide_l = stream_tex(ren, EB_WIDE_W, 224, 1);
    pic_set[0][0] = tex; pic_set[1][0] = tex_l; pic_set[2][0] = tex_wide; pic_set[3][0] = tex_wide_l;
    for (int i = 1; i < 3; i++) {                  /* used in turn: see NOVER */
        pic_set[0][i] = stream_tex(ren, 256, 224, 0);
        pic_set[1][i] = stream_tex(ren, 256, 224, 1);
        pic_set[2][i] = stream_tex(ren, EB_WIDE_W, 224, 0);
        pic_set[3][i] = stream_tex(ren, EB_WIDE_W, 224, 1);
    }
    tex_sharp_wide = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                                       EB_WIDE_W * sharp_factor, 224 * sharp_factor);
    if (tex_sharp) SDL_SetTextureScaleMode(tex_sharp, SDL_ScaleModeLinear);
    if (tex_sharp_wide) SDL_SetTextureScaleMode(tex_sharp_wide, SDL_ScaleModeLinear);
    tex_glow = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 16, 14);
    if (tex_sharp) eb_log("video: sharp smoothing at %dx", sharp_factor);
    else eb_log("video: no render targets (%s); Sharp falls back to Soft", SDL_GetError());

    /* scanlines: one transparent row, one dark row, per game line */
    tex_scan = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STATIC, 1, 448);
    if (tex_scan) {
        static Uint32 px[448];
        for (int i = 0; i < 448; i++) px[i] = (i & 1) ? 0x000000FF : 0x00000000;
        SDL_UpdateTexture(tex_scan, NULL, px, 4);
        SDL_SetTextureBlendMode(tex_scan, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex_scan, SDL_ScaleModeNearest);
    }
}

static SDL_Rect picture_rect(int width)
{
    int w, h;
    int size = g_settings.picture_size;
    if (size == EB_SIZE_WIDE && width == 256) size = EB_SIZE_4_3;   /* wide picture not ready yet */
    switch (size) {
    case EB_SIZE_PIXEL: {
        int k = out_w / 256 < out_h / 224 ? out_w / 256 : out_h / 224;
        if (k < 1) k = 1;
        w = 256 * k; h = 224 * k;               /* 4x (1024x896) on a 1080p TV */
        break;
    }
    case EB_SIZE_SQUARE:  h = out_h; w = out_h * 256 / 224; break;
    case EB_SIZE_STRETCH:
    case EB_SIZE_WIDE:    w = out_w; h = out_h; break;
    default:              h = out_h; w = out_h * 4 / 3; break;
    }
    if (w > out_w) { h = h * out_w / w; w = out_w; }
    /* Picture width and height (Display): smaller, for a TV that hides its
     * edges (each on its own, 100% down to 80%) */
    int pw = g_settings.pic_width >= 0 && g_settings.pic_width <= 20 ? g_settings.pic_width : 0;
    int ph = g_settings.pic_height >= 0 && g_settings.pic_height <= 20 ? g_settings.pic_height : 0;
    w = w * (100 - pw) / 100;
    h = h * (100 - ph) / 100;
    SDL_Rect r = { (out_w - w) / 2, (out_h - h) / 2, w, h };
    return r;
}

/* The online chat window: drawn at the screen's own resolution on a layer
 * of its own over the picture (chatlayer.c), so its letters can be smaller
 * than the game's and stay sharp. Drawn again only when it changes. */
static uint32_t *ui_px;
static int ui_px_cap;
static SDL_Texture *ui_tex[2];                /* the TV's, the GamePad's */
static int ui_tw[2], ui_th[2];
static uint32_t ui_sig[2];
static void ui_layer(SDL_Renderer *r, int screen, SDL_Rect dst, int pic_w, int gp_chat)
{
    eb_chat_view v;
    unsigned version = 0;
    eb_chat_rect rc;
    int older = 0, newer = 0;
    int have = gp_chat ? online_chat_view_gamepad(&v, &version) : online_chat_view(&v, &version);   /* (GamePad screen Chat: all of it, over the box) */
    if (gp_chat) version ^= 0x40000000u;
    if (!r || !have || !eb_chat_layer(&v, pic_w, dst.w, dst.h, NULL, &rc, &older, &newer)
        || rc.w <= 0 || rc.h <= 0) {
        eb_chat_layer_remember(screen, NULL, pic_w, dst.w, dst.h, 0, 0);
        return;
    }
    eb_chat_layer_remember(screen, &rc, pic_w, dst.w, dst.h, older, newer);
    if (!ui_tex[screen] || ui_tw[screen] < rc.w || ui_th[screen] < rc.h) {
        if (ui_tex[screen]) SDL_DestroyTexture(ui_tex[screen]);
        int tw = (rc.w + 63) & ~63, th = (rc.h + 63) & ~63;
        ui_tex[screen] = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, tw, th);
        if (!ui_tex[screen]) { ui_tw[screen] = ui_th[screen] = 0; return; }
        SDL_SetTextureBlendMode(ui_tex[screen], SDL_BLENDMODE_BLEND);
        ui_tw[screen] = tw; ui_th[screen] = th;
        ui_sig[screen] = 0;
    }
    uint32_t sig = 2166136261u;
    uint32_t parts[6] = { version, (uint32_t)rc.w, (uint32_t)rc.h, (uint32_t)dst.w, (uint32_t)dst.h, (uint32_t)pic_w };
    for (int i = 0; i < 6; i++) sig = (sig ^ parts[i]) * 16777619u;
    sig |= 1;
    if (sig != ui_sig[screen]) {
        int need = rc.w * rc.h;
        if (need > ui_px_cap) {                     /* (malloc, not realloc: the launcher's own) */
            uint32_t *p = (uint32_t *)malloc((size_t)need * 4);
            if (!p) return;
            free(ui_px);
            ui_px = p; ui_px_cap = need;
        }
        eb_chat_layer(&v, pic_w, dst.w, dst.h, ui_px, &rc, NULL, NULL);
        SDL_Rect area = { 0, 0, rc.w, rc.h };
        if (SDL_UpdateTexture(ui_tex[screen], &area, ui_px, rc.w * 4) != 0) return;
        ui_sig[screen] = sig;
    }
    SDL_Rect src = { 0, 0, rc.w, rc.h }, to = { dst.x + rc.x, dst.y + rc.y, rc.w, rc.h };
    SDL_RenderCopy(r, ui_tex[screen], &src, &to);
}

static void present_drc(const uint16_t *px, int width)
{
    int wide = width == EB_WIDE_W;
    int lin = g_settings.smoothing != EB_SMOOTH_OFF;
    drc_i = (drc_i + 1) % 3;
    SDL_Texture *t = drc_set[wide * 2 + lin][drc_i];
    if (!t) t = wide ? (lin ? tex_drc_wide_l : tex_drc_wide) : (lin ? tex_drc_l : tex_drc);
    if (!t) return;
    SDL_UpdateTexture(t, NULL, px, width * 2);
    int ow = 854, oh = 480, h = oh, w = wide ? ow : oh * 4 / 3;
    SDL_Rect dst = { (ow - w) / 2, (oh - h) / 2, w, h };
#ifdef __WIIU__
    gp_pic_w = width; gp_dst = dst;          /* (for the touch screen) */
#endif
    SDL_SetRenderDrawColor(ren_drc, 0, 0, 0, 255);
    SDL_RenderClear(ren_drc);
    SDL_RenderCopy(ren_drc, t, NULL, &dst);
#ifdef __WIIU__
    if (gp_mirrors_tv || gp_screen == 4) ui_layer(ren_drc, 1, dst, width, gp_screen == 4);   /* the chat window too, where it is the TV's picture (or the Chat screen) */
    else eb_chat_layer_remember(1, NULL, width, dst.w, dst.h, 0, 0);
#endif
    SDL_RenderPresent(ren_drc);
}

/* The 3D world from the graphics chip, then what stays on top of it (text,
 * windows, other sprites: px, where it is not V3_SEE_THROUGH) */
/* three of each streaming texture, used in turn: SDL's Wii U renderer
 * waits for the GPU to finish with a texture before it can be written
 * again, so writing the one just drawn stalled every frame by several ms */
#define NOVER 3
static SDL_Texture *tex_over_set[NOVER];
static uint8_t over_clear[NOVER][224];     /* rows of each that are all see-through */
static int over_i;
static int tex_over_w;
/* The game's own fixed-colour maths over the 3D picture (every battle swirl,
 * green, red, the plain one and the bosses', and fades and tints; see
 * V3_FX_EXACT): drawn by the GPU's blending, the colour subtracted, then the
 * colour added, then the halving (a multiply by one half), each where the
 * game does it. Three of each texture, used in turn as above. */
enum { FX_SUB, FX_ADD, FX_HALF, FX_PASSES };
static SDL_Texture *tex_fx_set[FX_PASSES][NOVER];
static uint8_t fx_neutral[FX_PASSES][NOVER][224];   /* rows of each left with no effect */
static uint32_t fx_sig[FX_PASSES][NOVER][224];      /* what each row of each holds otherwise (0: not known) */
static SDL_BlendMode fx_mode[FX_PASSES];
static int fx_ok = -1;                              /* the renderer blends that way (else: a tint) */
static int fx_w;
#ifdef __WIIU__
/* launcher 3 does not give the engine SDL_ComposeCustomBlendMode: weak, and
 * when it is missing the mode is packed as SDL packs it (SDL_render.c's
 * SDL_COMPOSE_BLENDMODE; a custom mode is kept as it is) */
extern __typeof__(SDL_ComposeCustomBlendMode) SDL_ComposeCustomBlendMode __attribute__((weak));
#endif
static SDL_BlendMode fx_blend(SDL_BlendFactor src, SDL_BlendFactor dst, SDL_BlendOperation op)
{
#ifdef __WIIU__
    if (!SDL_ComposeCustomBlendMode)
        return (SDL_BlendMode)((Uint32)op | (Uint32)src << 4 | (Uint32)dst << 8 |
                               (Uint32)SDL_BLENDOPERATION_ADD << 16 | (Uint32)SDL_BLENDFACTOR_ZERO << 20 | (Uint32)SDL_BLENDFACTOR_ONE << 24);
#endif
    /* (the alpha left as it is) */
    return SDL_ComposeCustomBlendMode(src, dst, op, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
}
static int fx_textures(int width)
{
    if (fx_ok >= 0 && fx_w == width) return fx_ok;
    fx_mode[FX_SUB] = fx_blend(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_REV_SUBTRACT);
    fx_mode[FX_ADD] = fx_blend(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    fx_mode[FX_HALF] = fx_blend(SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_SRC_COLOR, SDL_BLENDOPERATION_ADD);
    fx_ok = 1;
    for (int p = 0; p < FX_PASSES; p++)
        for (int i = 0; i < NOVER; i++) {
            if (tex_fx_set[p][i]) SDL_DestroyTexture(tex_fx_set[p][i]);
            tex_fx_set[p][i] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, width, 224);
            if (!tex_fx_set[p][i] || SDL_SetTextureBlendMode(tex_fx_set[p][i], fx_mode[p]) != 0) fx_ok = 0;
            memset(fx_neutral[p][i], 0, sizeof fx_neutral[p][i]);
            memset(fx_sig[p][i], 0, sizeof fx_sig[p][i]);
        }
    fx_w = width;
    if (fx_ok) eb_log("gpu: colour effects over the 3D view blended by the GPU");
    else eb_log("gpu: colour effects over the 3D view as tints (%s)", SDL_GetError());
    return fx_ok;
}
static int present_hw3d(const uint16_t *px, int width)
{
    static int fails, drawn;
    /* the 3D picture's size: 4x the game's (1408 wide) when the GPU keeps
     * up, smaller for a while where it does not (thick woods): the time
     * the flip waits for the GPU says which */
    static int scale = 4, slow, fast;
    static double flip_ms;
    Uint64 q0 = SDL_GetPerformanceCounter();
    SDL_Texture *world = gpu_v3_draw(&g_v3_scene, scale, g_settings.v3_smooth);
    int drawn_scale = scale;
    Uint64 q1 = SDL_GetPerformanceCounter();
    hw_ticks[0] += q1 - q0;
    if (!world) {
        /* not drawn: the CPU draws the 3D view from now on (logged) */
        if (++fails == 3) { eb_log("gpu: the 3D view could not be drawn by the graphics chip; the CPU draws it this session"); gpu_failed = 1; }
        return 0;
    }
    if (!drawn++) eb_log("gpu: first 3D frame drawn by the graphics chip (%dx%d)", g_v3_scene.width, g_v3_scene.height);
    if (!tex_over_set[0] || tex_over_w != width) {
        for (int i = 0; i < NOVER; i++) {
            if (tex_over_set[i]) SDL_DestroyTexture(tex_over_set[i]);
            tex_over_set[i] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, width, 224);
            if (!tex_over_set[i]) return 0;
            SDL_SetTextureBlendMode(tex_over_set[i], SDL_BLENDMODE_BLEND);
            memset(over_clear[i], 0, sizeof over_clear[i]);
        }
        tex_over_w = width;
    }
    over_i = (over_i + 1) % NOVER;
    SDL_Texture *tex_over = tex_over_set[over_i];
    SDL_SetTextureScaleMode(tex_over, g_settings.smoothing == EB_SMOOTH_OFF ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    /* every 16-bit colour as RGBA, see-through clear: one table look-up a pixel */
    static uint32_t *lut;
    if (!lut && (lut = malloc(65536 * sizeof *lut)) != NULL)
        for (uint32_t c = 0; c < 65536; c++) {
            uint32_t r = c >> 11, g = (c >> 5) & 63, b = c & 31;
            lut[c] = c == V3_SEE_THROUGH ? 0 : c == V3_GLASS ? 0x10183880u
                   : ((r << 3 | r >> 2) << 24) | ((g << 2 | g >> 4) << 16) | ((b << 3 | b >> 2) << 8) | 0xFF;
        }
    void *pix; int pitch;
    int blend_fx = fx_textures(width), fx_used = 0;
    if (lut && SDL_LockTexture(tex_over, NULL, &pix, &pitch) == 0) {
        uint8_t *clr = over_clear[over_i];
        for (int y = 0; y < 224; y++) {
            uint32_t *o = (uint32_t *)((uint8_t *)pix + (size_t)y * pitch);
            const uint16_t *s = px + (size_t)y * width;
            /* a row with nothing on top of the 3D view (most of them):
             * cleared once, then left alone */
            int x = 0;
            const uint32_t *fx = g_v3_fxrow[y] ? g_v3_fx + (size_t)y * width : NULL;
            while (x < width && s[x] == V3_SEE_THROUGH) x++;
            if (x == width && !fx) {
                if (!clr[y]) { memset(o, 0, (size_t)width * 4); clr[y] = 1; }
                continue;
            }
            clr[y] = 0;
            for (x = 0; x < width; x += 4) {
                o[x] = lut[s[x]]; o[x + 1] = lut[s[x + 1]]; o[x + 2] = lut[s[x + 2]]; o[x + 3] = lut[s[x + 3]];
            }
            if (fx)                                    /* colour effects (the battle swirls) over the 3D picture */
                for (x = 0; x < width; x++) {
                    uint32_t e = fx[x];
                    if (!e || s[x] != V3_SEE_THROUGH) continue;
                    if (!V3_FX_IS_EXACT(e)) { o[x] = e; continue; }
                    if (blend_fx) { fx_used |= 1 << ((e & V3_FX_SUB) ? FX_SUB : FX_ADD) | ((e & V3_FX_HALF) ? 1 << FX_HALF : 0); continue; }
                    /* the renderer cannot blend that way: a tint, what it does to a mid grey */
                    o[x] = (uint32_t)fx_exact8(128, (int)(e >> 24), e) << 24 | (uint32_t)fx_exact8(128, (int)(e >> 16) & 255, e) << 16
                         | (uint32_t)fx_exact8(128, (int)(e >> 8) & 255, e) << 8 | 128;
                }
        }
        SDL_UnlockTexture(tex_over);
    }
    /* the fixed-colour maths, one texture for each kind used this frame */
    for (int p = 0; p < FX_PASSES; p++) {
        if (!(fx_used & 1 << p)) continue;
        SDL_Texture *t = tex_fx_set[p][over_i];
        SDL_SetTextureScaleMode(t, g_settings.smoothing == EB_SMOOTH_OFF ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
        if (SDL_LockTexture(t, NULL, &pix, &pitch) != 0) { fx_used &= ~(1 << p); continue; }
        uint8_t *neu = fx_neutral[p][over_i];
        uint32_t *sig = fx_sig[p][over_i];
        uint32_t none = p == FX_HALF ? 0xFFFFFFFFu : 0x000000FFu;   /* times one; nothing added or taken */
        static uint32_t row[PPU_WIDE_MAX];
        for (int y = 0; y < 224; y++) {
            uint32_t *o = (uint32_t *)((uint8_t *)pix + (size_t)y * pitch);
            const uint32_t *fx = g_v3_fxrow[y] ? g_v3_fx + (size_t)y * width : NULL;
            if (!fx) {
                if (!neu[y]) { for (int x = 0; x < width; x++) o[x] = none; neu[y] = 1; }
                continue;
            }
            /* a dark cave darkens every frame alike: a row is only written
             * to the texture when it differs from what that one holds */
            const uint16_t *s = px + (size_t)y * width;
            uint32_t h = 2166136261u;
            for (int x = 0; x < width; x++) {
                uint32_t e = fx[x], v = none;
                if (e && V3_FX_IS_EXACT(e) && s[x] == V3_SEE_THROUGH) {
                    if (p == FX_HALF) { if (e & V3_FX_HALF) v = 0x808080FFu; }
                    else if (((e & V3_FX_SUB) != 0) == (p == FX_SUB)) v = (e & 0xFFFFFF00u) | 0xFF;
                }
                row[x] = v;
                h = (h ^ v) * 16777619u;
            }
            h |= 1;                                          /* (0: not known) */
            if (!neu[y] && sig[y] == h) continue;
            memcpy(o, row, (size_t)width * 4);
            neu[y] = 0; sig[y] = h;
        }
        SDL_UnlockTexture(t);
    }
    Uint64 q2 = SDL_GetPerformanceCounter();
    hw_ticks[1] += q2 - q1;
#ifndef __WIIU__
    SDL_GetRendererOutputSize(ren, &out_w, &out_h);
#endif
    SDL_Rect dst = picture_rect(width);
    tv_dst = dst; tv_pic_w = width;
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_Rect src = { 0, 0, g_v3_scene.width * drawn_scale, g_v3_scene.height * drawn_scale };   /* the texture may be a little wider */
    SDL_RenderCopy(ren, world, &src, &dst);
    for (int p = 0; p < FX_PASSES; p++)                        /* subtracted, added, halved: in the SNES's order */
        if (fx_used & 1 << p) SDL_RenderCopy(ren, tex_fx_set[p][over_i], NULL, &dst);
    SDL_RenderCopy(ren, tex_over, NULL, &dst);
    if (g_settings.scanlines != EB_SCAN_OFF && tex_scan) {
        SDL_SetTextureAlphaMod(tex_scan, g_settings.scanlines == EB_SCAN_LIGHT ? 70 : 140);
        SDL_RenderCopy(ren, tex_scan, NULL, &dst);
    }
    ui_layer(ren, 0, dst, width, 0);                            /* the chat window */
    Uint64 q3 = SDL_GetPerformanceCounter();
    SDL_RenderPresent(ren);
    Uint64 fl = SDL_GetPerformanceCounter() - q3;
    hw_ticks[3] += fl;
    flip_ms += ((double)fl * 1000.0 / (double)SDL_GetPerformanceFrequency() - flip_ms) * 0.05;
    if (flip_ms > 6.0) { fast = 0; if (++slow > 45 && scale > 2) { scale--; slow = 0; eb_log("gpu: 3D picture %dx the game's: the GPU was behind", scale); } }
    else if (flip_ms < 1.5) { slow = 0; if (++fast > 600 && scale < 4) { scale++; fast = 0; eb_log("gpu: 3D picture %dx the game's again", scale); } }
    else { slow = 0; fast = 0; }
    return 1;
}

#ifndef __WIIU__
/* PC: the game runs at the SNES's 60.0988 frames a second whatever the
 * monitor's refresh rate. On a 60 Hz display vsync paces it, as before.
 * On a faster one (120, 144, 165 Hz), a slower one, or where the driver
 * ignores vsync, each frame waits here for its turn instead; otherwise the
 * game, its music and its sound run as fast as the display refreshes. */
#define EB_SNES_FPS 60.0988
static Uint64 pace_waited;                    /* all the waits here (not counted as time going to the screens) */
static void pc_pace(void)
{
    static int state = -1;                    /* -1 not set up, 0 off (headless), 1 on */
    static int timed, vsync_on = 1, frames, first = 1, forced;
    static Uint64 freq, period, next, win_t0, waited;
    if (state < 0) {
        const char *drv = SDL_GetCurrentVideoDriver();
        const char *f = getenv("EB_PACE");    /* tests: 0 never, 1 always, 2 as decided below (also headless) */
        state = f ? atoi(f) != 0 : !(drv && (!strcmp(drv, "dummy") || !strcmp(drv, "offscreen") || !strcmp(drv, "headless")));
        forced = f && atoi(f) == 1;
        freq = SDL_GetPerformanceFrequency();
        period = (Uint64)((double)freq / EB_SNES_FPS + 0.5);
        frames = 119;                         /* the first frame looks at the display's rate */
    }
    if (!state) return;
    Uint64 now = SDL_GetPerformanceCounter();
    if (!win_t0) win_t0 = now;
    /* every 2 seconds: the display's refresh rate decides; a rate above
     * 61.5 frames a second (not counting the waits here) means vsync is
     * not holding the game back, so the timer does */
    if (++frames >= 120) {
        SDL_DisplayMode m;
        int di = win ? SDL_GetWindowDisplayIndex(win) : 0;
        int hz = (di >= 0 && SDL_GetCurrentDisplayMode(di, &m) == 0) ? m.refresh_rate : 0;
        double busy = (double)(now - win_t0 - waited) / (double)freq;
        double fps = first ? 0.0 : busy > 0 ? frames / busy : 1000.0;   /* (the first look: the display's rate alone) */
        first = 0;
        int want = (hz && (hz < 59 || hz > 61)) || fps > 61.5 || forced;
        if (want != timed) {
            timed = want;
            if (timed) eb_log("video: display at %d Hz (%.0f frames a second): a timer keeps the game at 60.1", hz, fps);
            else eb_log("video: display at %d Hz: vsync keeps the game at 60", hz);
            next = 0;
        }
#if SDL_VERSION_ATLEAST(2, 0, 18)
        {   /* below 59 Hz vsync would slow the game down: off there */
            int vs = !(hz && hz < 59);
            if (vs != vsync_on && SDL_RenderSetVSync(ren, vs) == 0) { vsync_on = vs; eb_log("video: vsync %s", vs ? "on" : "off"); }
        }
#endif
        frames = 0; win_t0 = now; waited = 0;
    }
    if (!timed) return;
    if (!next || now > next + 3 * period) next = now;     /* first frame, or far behind (a load): start again */
    next += period;
    Uint64 w0 = now;
    while (now < next) {
        Uint64 left_us = (next - now) * 1000000u / freq;
        SDL_Delay(left_us > 2000 ? (Uint32)((left_us - 1500) / 1000) : 0);   /* sleep most of it, then the last bit finely */
        now = SDL_GetPerformanceCounter();
    }
    waited += now - w0;
    pace_waited += now - w0;
}
#endif

#ifndef __WIIU__
/* PC: full screen or a window, as Display > Display mode has it (F11
 * switches it too, and it's kept). The window starts as a window */
static void screen_mode_sync(void)
{
    static int shown;
    int want = g_settings.fullscreen != 0;
    if (!win || want == shown) return;
    if (SDL_SetWindowFullscreen(win, want ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) == 0) eb_log("video: %s", want ? "full screen" : "in a window");
    else eb_log("video: ERROR could not switch to %s: %s", want ? "full screen" : "a window", SDL_GetError());
    shown = want;                                    /* (once: not again every frame if it failed) */
}
static void screen_mode_toggle(void)
{
    g_settings.fullscreen = !g_settings.fullscreen;
    screen_mode_sync();
    if (eb_settings_save(EB_SETTINGS_FILE) != 0) eb_log("video: ERROR could not write %s", EB_SETTINGS_FILE);
}
#endif

/* px is width x 224: 256 (normal) or EB_WIDE_W (widescreen). */
static void present(const uint16_t *px, int width)
{
#ifndef __WIIU__
    screen_mode_sync();
    pc_pace();
#endif
    rumble_stop_check(0);
    int next_2d = 0;                                 /* the next frame's 2D picture will be shown */
    if (ren_drc) {
        int flat = (g_settings.gamepad_view || hw3d_frame) && drc_px;   /* "Original 2D" while the TV shows 3D (always when the GPU draws it), or the town map */
#ifdef __WIIU__
        gp_mirrors_tv = !flat;                       /* (taps on players and the chat window: only where they are seen) */
#endif
        Uint64 d0 = SDL_GetPerformanceCounter();
        /* while the TV shows the 3D view, the GamePad's 2D picture is sent
         * every other frame (30 a second): about 1.5 ms a frame for the game */
        static unsigned drc_n;
        const uint16_t *dp = flat ? drc_px : px;
        int is_2d = dp == g_frame || dp == g_frame_wide;
        if (!hw3d_frame || (++drc_n & 1)) {
            if (is_2d) ppu_redraw_full();            /* (left out of it: drawn now) */
            int dw = flat ? drc_w : width;
            if (flat && eb_chat_active() && gp_screen != 4) {   /* the chat keyboard on the GamePad too: it can be tapped (the Chat screen has its own) */
                static uint16_t gp_buf[EB_WIDE_W * 224];
                memcpy(gp_buf, dp, (size_t)dw * 224 * 2);
                eb_chat_draw(gp_buf, dw);
                dp = gp_buf;
            }
            present_drc(dp, dw);
        }
        next_2d = is_2d && (!hw3d_frame || !(drc_n & 1));
        if (hw3d_frame) hw_ticks[2] += SDL_GetPerformanceCounter() - d0;
    }
    /* the map layers can be left out of the next 2D picture while the TV
     * shows the 3D view and nothing else shows it (ppu_render.c) */
    g_ppu_skip_map = hw3d_frame && !next_2d && !eb_menu_active();
    if (hw3d_frame) {
        if (present_hw3d(px, width)) return;
        ppu_redraw_full();
        px = width == EB_WIDE_W ? g_frame_wide : g_frame;            /* not drawn: the 2D picture this once */
    }
    int wide = width == EB_WIDE_W && tex_wide;
    SDL_Texture *ts = wide ? tex_sharp_wide : tex_sharp;
    int pw = wide ? EB_WIDE_W : 256, ph = 224;
    /* the picture, as a pixel-sharp texture (tn) and a smooth one (tl); each
     * is filled only if it is drawn this frame */
    SDL_Texture *tn = wide ? tex_wide : tex, *tl = wide ? tex_wide_l : tex_l;
    pic_i = (pic_i + 1) % 3;
    if (pic_set[wide * 2][pic_i]) tn = pic_set[wide * 2][pic_i];
    if (pic_set[wide * 2 + 1][pic_i]) tl = pic_set[wide * 2 + 1][pic_i];
    const uint16_t *src = px;
    int ff = looks_filter_factor();
    if (ff > 1) {                                  /* pixel filter: a bigger picture, edges rounded */
        int fw = pw * ff, fh = 224 * ff;
        if (!tex_filt || tex_filt_w != fw || tex_filt_h != fh) {
            if (tex_filt) SDL_DestroyTexture(tex_filt);
            if (tex_filt_l) SDL_DestroyTexture(tex_filt_l);
            tex_filt = stream_tex(ren, fw, fh, 0);
            tex_filt_l = stream_tex(ren, fw, fh, 1);
            tex_filt_w = fw; tex_filt_h = fh;
        }
        if (tex_filt && tex_filt_l) {
            looks_filter(px, pw, 224, filt_buf);
            src = filt_buf; pw = fw; ph = fh;
            tn = tex_filt; tl = tex_filt_l;
            ts = NULL;                             /* already enlarged: no Sharp step */
        }
    }
    int filled_n = 0, filled_l = 0;
#define PIC_NEAR() (filled_n ? tn : (filled_n = 1, SDL_UpdateTexture(tn, NULL, src, pw * 2), tn))
#define PIC_LIN()  (filled_l ? tl : (filled_l = 1, SDL_UpdateTexture(tl, NULL, src, pw * 2), tl))
    (void)ph;
#ifndef __WIIU__
    SDL_GetRendererOutputSize(ren, &out_w, &out_h);
#endif
    SDL_Rect dst = picture_rect(wide ? EB_WIDE_W : 256);
    tv_dst = dst; tv_pic_w = wide ? EB_WIDE_W : 256;
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);

    /* ambient side borders: the picture shrunk to 16x14, then blown up softly */
    int bordered = dst.w < out_w && g_settings.picture_size != EB_SIZE_STRETCH && g_settings.picture_size != EB_SIZE_WIDE;
    if (g_settings.border == EB_BORDER_AMBIENT && bordered && tex_glow && tl) {
        SDL_Texture *g = PIC_LIN();
        if (SDL_SetRenderTarget(ren, tex_glow) == 0) {
            SDL_RenderCopy(ren, g, NULL, NULL);
            SDL_SetRenderTarget(ren, NULL);
            SDL_SetTextureScaleMode(tex_glow, SDL_ScaleModeLinear);
            SDL_SetTextureColorMod(tex_glow, 90, 90, 90);
            SDL_RenderCopy(ren, tex_glow, NULL, NULL);
        }
    }

    int smooth = g_settings.smoothing;
    if (src == filt_buf && smooth == EB_SMOOTH_SHARP) smooth = EB_SMOOTH_SOFT;   /* the filter did the sharp part */
    if (!tl) smooth = EB_SMOOTH_OFF;
    if (smooth == EB_SMOOTH_SHARP && ts && SDL_SetRenderTarget(ren, ts) == 0) {
        SDL_RenderCopy(ren, PIC_NEAR(), NULL, NULL);
        SDL_SetRenderTarget(ren, NULL);
        SDL_RenderCopy(ren, ts, NULL, &dst);
    } else {
        SDL_RenderCopy(ren, smooth == EB_SMOOTH_OFF ? PIC_NEAR() : PIC_LIN(), NULL, &dst);
    }
#undef PIC_NEAR
#undef PIC_LIN

    if (g_settings.scanlines != EB_SCAN_OFF && tex_scan) {
        SDL_SetTextureAlphaMod(tex_scan, g_settings.scanlines == EB_SCAN_LIGHT ? 70 : 140);
        SDL_RenderCopy(ren, tex_scan, NULL, &dst);
    }
    ui_layer(ren, 0, dst, wide ? EB_WIDE_W : 256, 0);              /* the chat window */
    SDL_RenderPresent(ren);            /* vsync paces the game at 60 Hz */
}

/* Shows the game. center is a 256x224 picture (the game, or the game with
 * the menu drawn on it). In widescreen the sides come from the wide render,
 * darkened too while the menu is open. */

/* GamePad screen "Town map": the map of the town Ness is in (only once he
 * has the Town map item, as the X button asks), with his marker; elsewhere
 * the GamePad shows the TV picture */
#define ITEM_TOWN_MAP 0xCA
static int party_has_item(int item)
{
    int n = g_wram[0x97F5 + 175];                          /* player_controlled_party_count */
    for (int i = 0; i < n && i < 6; i++) {
        int id = g_wram[0x97F5 + 122 + i];                 /* party_members */
        if (id < 1 || id > 4) continue;
        const uint8_t *items = &g_wram[0x99CE + (id - 1) * 94 + 35];
        for (int k = 0; k < 14; k++) if (items[k] == item) return 1;
    }
    return 0;
}

/* GamePad screens "Players" and "Chat" (online): their own pictures; not
 * in an online game, a note saying so; the menu open, or no save being
 * played, the TV's picture (so the menu and the title can be tapped) */
static void drc_online_screen(void)
{
    static uint16_t gp_buf[256 * 224];
    int view = g_settings.gamepad_view;
    gp_screen = 0;
    drc_px = NULL;
    if (!in_game || eb_menu_active()) return;
    if (!online_can_chat()) {
        for (int i = 0; i < 256 * 224; i++) gp_buf[i] = 0x0841;
        eb_draw_panel(gp_buf, 256, 84, view == 3 ? "Players" : "Chat", "Host or join a game (Online)",
                      view == 3 ? "to see everyone here." : "to chat here.", "", 0);
        drc_px = gp_buf; drc_w = 256;
        return;
    }
    if (view == 3) online_draw_players(gp_buf);
    else {
        eb_chat_view v;
        unsigned ver;
        eb_draw_chat_screen(gp_buf, 256, online_chat_view_gamepad(&v, &ver) && v.n > 0);
    }
    gp_screen = view;
    drc_px = gp_buf; drc_w = 256;
}

static void drc_town_map(void)
{
    gp_screen = 0;
    if ((g_settings.gamepad_view == 3 || g_settings.gamepad_view == 4) && ren_drc) { drc_online_screen(); return; }
    if (g_settings.gamepad_view != 2 || !ren_drc) return;
    static uint16_t map_buf[256 * 224];
    static unsigned last_check;
    static int has_map;
    drc_px = NULL;                                         /* the TV picture unless there is a map */
    if (!in_game || !g_wide_overworld || eb_menu_active()) return;
    if (g_hw.frame - last_check > 60 || last_check > g_hw.frame) { has_map = party_has_item(ITEM_TOWN_MAP); last_check = g_hw.frame; }
    int x = (int16_t)(g_wram[0x97F5 + 130] | g_wram[0x97F5 + 131] << 8), y = (int16_t)(g_wram[0x97F5 + 134] | g_wram[0x97F5 + 135] << 8);
    if (!has_map || !townmap_draw(map_buf, x, y, g_hw.frame, ppu_conv(15))) {
        /* say why there is no map, on a quiet dark screen */
        for (int i = 0; i < 256 * 224; i++) map_buf[i] = 0x0841;
        eb_draw_panel(map_buf, 256, 84, "Town map", has_map ? "No town map for this place." : "Find a Town map to see it here.", "", "", 0);
    }
    drc_px = map_buf; drc_w = 256;
}

static void present_game(const uint16_t *center)
{
    /* an "update available" notice is stale once the update is on its way
     * or installed (it could otherwise show while the app restarts for it) */
    if (toast_frames > 0 && toast_is_update && (upd_status()->state != UPD_AVAILABLE || leaving)) toast_frames = 0;
    int toast = (toast_frames > 0 || page_banner[0]) && !eb_menu_active() && !leaving;
    const char *toast_msg = toast_frames > 0 ? toast_text : page_banner;
    int panel = slot_info1[0] && !eb_menu_active();
    const uint16_t *wide_src = g_frame_wide;
    if ((hold_frames > 0 || goods_hold) && center == g_frame) { center = held_frame; wide_src = held_wide; if (!hold_panel || goods_hold) panel = 0; }
    drc_px = NULL;
    hw3d_frame = g_v3_ready && g_v3_hw && g_v3_scene.ready && center == g_frame;
    {
        static int said;
        if (g_v3_hw && g_v3_ready && !hw3d_frame && !said && !eb_menu_active()) {
            said = 1;
            eb_log("gpu: a 3D frame not given to the GPU (scene %d, picture %s)", g_v3_scene.ready, center == g_frame ? "game" : "other");
        }
    }
    if (g_v3_ready && center == g_frame && g_wide_margin == EB_WIDE_MARGIN) {   /* 3D view */
        wide_src = g_v3_frame;
        drc_px = g_frame_wide; drc_w = EB_WIDE_W;                 /* GamePad (if split): the 2D picture */
    }
    if (g_settings.picture_size != EB_SIZE_WIDE || !tex_wide || g_wide_margin != EB_WIDE_MARGIN || wide_wait) {
        if (g_v3_ready && center == g_frame && g_wide_margin == 0) { center = g_v3_frame; drc_px = g_frame; drc_w = 256; }
        drc_town_map();
        if ((g_settings.show_fps || toast || panel || online_has_overlay() || inv_has_overlay()) && !eb_menu_active()) {
            int showing_3d = center == g_v3_frame;
            if (center != frame_buf) memcpy(frame_buf, center, sizeof frame_buf);
            online_draw(frame_buf, 256, showing_3d);
            inv_draw(frame_buf, 256);
            if (panel) eb_draw_panel(frame_buf, 256, SLOT_PANEL_Y, slot_info1, slot_info2, slot_info3, slot_info4, 0);
            if (g_settings.show_fps) eb_draw_fps(frame_buf, 256, fps_now);
            if (toast) eb_draw_toast(frame_buf, 256, toast_msg);
            center = frame_buf;
        }
#ifdef __WIIU__
        if (pointer_shown()) {                                     /* a USB mouse's pointer */
            if (center != frame_buf) memcpy(frame_buf, center, sizeof frame_buf);
            pointer_draw(frame_buf, 256);
            center = frame_buf;
        }
#endif
        present(center, 256);
        return;
    }
    drc_town_map();
    memcpy(wide_buf, wide_src, sizeof wide_buf);
    if (eb_menu_active()) eb_dim(wide_buf, sizeof wide_buf / 2);
    if (center != g_frame && center != held_frame && center != g_v3_frame)
        for (int y = 0; y < 224; y++)
            memcpy(&wide_buf[y * EB_WIDE_W + EB_WIDE_MARGIN], &center[y * 256], 256 * 2);
    if (!eb_menu_active()) { online_draw(wide_buf, EB_WIDE_W, wide_src == g_v3_frame); inv_draw(wide_buf, EB_WIDE_W); }
    if (g_settings.show_fps && !eb_menu_active()) eb_draw_fps(wide_buf, EB_WIDE_W, fps_now);
    if (panel) eb_draw_panel(wide_buf, EB_WIDE_W, SLOT_PANEL_Y, slot_info1, slot_info2, slot_info3, slot_info4, 0);
    if (toast) eb_draw_toast(wide_buf, EB_WIDE_W, toast_msg);
#ifdef __WIIU__
    if (pointer_shown()) pointer_draw(wide_buf, EB_WIDE_W);
#endif
    present(wide_buf, EB_WIDE_W);
}

/* --------------------------------------------------- save pages and slots
 * The game's file screen shows three slots. L and R flip between pages of
 * three (saves.c); each slot remembers the randomizer (and New Game+ cycle)
 * chosen when it was started. WRAM addresses are from ebsrc's symbol map. */
#define WR_FILES_PRESENT 0xB49E          /* SAVE_FILES_PRESENT[3] */
#define WIN_FILE_MAIN    0x13            /* WINDOW::FILE_SELECT_MAIN */
#define WIN_FILE_SLOT    0x14            /* the slot's Continue / Copy / Delete / Set Up */
#define WIN_FILE_MUSIC   0x19            /* WINDOW::FILE_SELECT_MUSIC_MODE */
#define WIN_FILE_FLAVOUR 0x32            /* WINDOW::FILE_SELECT_FLAVOUR_CHOICE */
#define WIN_NAMING_BOX   0x1A            /* WINDOW::FILE_SELECT_NAMING_NAME_BOX */
#define WIN_NAMING_KEYBOARD 0x1C         /* WINDOW::FILE_SELECT_NAMING_KEYBOARD */

#include "cpu65.h"                       /* g_rom */

static const uint8_t *orig_rom;   /* what the game reads: the ROM and the longer experience table (levels.h) */
static size_t orig_len;           /* the ROM's part of it (the randomizer and New Game+ change that) */
static size_t orig_img_len;       /* all of it */
static uint8_t *rando_rom;
static eb_rando_settings applied;
static int applied_set, slot_key = -1;

static void erase_slot(int slot);
static uint16_t wram16(uint32_t a) { return (uint16_t)(g_wram[a] | g_wram[a + 1] << 8); }
static int current_slot(void) { return g_wram[WR_SAVE_SLOT]; }

static void replay_snapshot_page(int page)
{
    static unsigned done;                          /* each page once per run */
    if (done & (1u << page)) return;
    done |= 1u << page;
    char p[256];
    snprintf(p, sizeof p, EB_LOG_DIR "/replay-page%d.srm", page);
    FILE *f = fopen(p, "wb");
    if (f) { fwrite(g_sram, 1, sizeof g_sram, f); fclose(f); }
}

/* Make the ROM the game reads match the slot being played: its randomizer
 * layout and, in New Game+, tougher enemies. */
static int applied_ngplus;
int eb_game_ngplus(void) { return applied_ngplus; }   /* the save being played: its New Game+ cycle (0: the original game) */
static void apply_slot(const eb_rando_settings *r, int ngplus)
{
    /* levels past 99 in New Game+ (levels.h); the original stops at 99 */
    g_eb_max_level = ngplus ? EB_LEVEL_LIMIT_NGPLUS : EB_LEVEL_LIMIT_ORIGINAL;
    if (applied_set && !memcmp(&applied, r, sizeof applied) && applied_ngplus == ngplus) return;
    applied = *r;
    applied_ngplus = ngplus;
    applied_set = 1;
    eb_log("replay: randomizer %d,%08X,%d,%d,%d,%d (frame %u)", (int)r->mode, (unsigned)r->seed,
           r->gift_boxes, r->shops, r->enemy_drops, ngplus, g_hw.frame);
    if (r->mode == EB_RANDO_ORIGINAL && !ngplus) { g_rom = orig_rom; return; }
    if (!rando_rom) rando_rom = malloc(orig_img_len);
    if (!rando_rom) { eb_log("randomizer: ERROR out of memory, original layout"); g_rom = orig_rom; return; }
    memcpy(rando_rom, orig_rom, orig_img_len);
    if (r->mode != EB_RANDO_ORIGINAL) {
        eb_rando_result res;
        if (eb_rando_apply(rando_rom, orig_len, r, &res) != 0) {
            eb_log("randomizer: ERROR not applied, original layout");
            memcpy(rando_rom, orig_rom, orig_img_len);
        } else {
            char code[12];
            eb_rando_seed_code(r->seed, code);
            eb_log("randomizer: %s %s (boxes %u, shop slots %u, drops %u changed)", saves_mode_name(r->mode), code,
                   res.gift_boxes, res.shop_slots, res.enemy_drops);
        }
    }
    if (ngplus) {
        int n = eb_ngplus_scale_enemies(rando_rom, orig_len, ngplus);
        int f = eb_ngplus_factor10(ngplus);
        eb_log("new game+: cycle %d, %d enemies x%d.%d", ngplus, n, f / 10, f % 10);
    }
    g_rom = rando_rom;
}

/* Boss rematches (rematch.h) put their text and their tougher enemies into
 * the image the game reads: a copy of it, so the original stays as it is.
 * With the original layout that copy is made now; with the randomizer or
 * New Game+ the game already reads one. */
uint8_t *eb_rom_writable(size_t *len)
{
    if (!orig_rom) return NULL;
    if (!rando_rom || g_rom != rando_rom) {
        if (!rando_rom) rando_rom = malloc(orig_img_len);
        if (!rando_rom) return NULL;
        memcpy(rando_rom, orig_rom, orig_img_len);       /* (the game was reading the original: the same) */
        g_rom = rando_rom;
        eb_log("rematch: the game reads a copy of the ROM image now");
    }
    *len = orig_len;
    return rando_rom;
}

static void refresh_game_info(void)
{
    char l1[48], l2[48] = "", l3[48] = "", l4[48] = "", l5[48] = "";
    int slot = g_wram[WR_SAVE_SLOT];
    if (slot >= 1 && slot <= 3) {
        eb_slot_meta m;
        saves_get(cur_page, slot, &m);
        snprintf(l1, sizeof l1, "Save: page %d, slot %d", cur_page, slot);
        if (!play_time_text(slot, l5, sizeof l5)) snprintf(l5, sizeof l5, "Play time: not saved yet");
        if (m.ngplus == 1) snprintf(l2, sizeof l2, "Game mode: New Game+");
        else if (m.ngplus > 1) snprintf(l2, sizeof l2, "Game mode: NG+%d", m.ngplus);
        else snprintf(l2, sizeof l2, "Game mode: Original (first play)");
        if (m.rando.mode != EB_RANDO_ORIGINAL) {
            char code[12];
            eb_rando_seed_code(m.rando.seed, code);
            snprintf(l3, sizeof l3, "Randomizer mode: %s", saves_mode_name(m.rando.mode));
            snprintf(l4, sizeof l4, "Randomizer seed: %s", code);
        } else {
            snprintf(l3, sizeof l3, "Randomizer mode: Off");
            snprintf(l4, sizeof l4, "Randomizer seed: none");
        }
    } else {
        snprintf(l1, sizeof l1, "Save page %d of %d", cur_page, EB_SAVE_PAGES);
        snprintf(l2, sizeof l2, "No save loaded yet");
    }
    eb_menu_set_game_info(l1, l5, l2, l3, l4);
}

/* the save page in g_sram and the file the game saves to */
static void set_page(int page, int log_it)
{
    if (page < 1 || page > EB_SAVE_PAGES) page = 1;
    cur_page = page;
    saves_page_path(page, sram_path, sizeof sram_path);
    g_settings.save_page = page;
    if (log_it) {
        sram_load();
        {   /* a page never used: three empty slots, as the game makes them */
            int blank = 1;
            for (size_t i = 0; i < sizeof g_sram && blank; i++) if (g_sram[i]) blank = 0;
            if (blank) for (int sl = 1; sl <= 3; sl++) erase_slot(sl);
        }
        replay_snapshot_page(page);
        eb_log("replay: page %d (frame %u)", page, g_hw.frame);
    }
    refresh_game_info();
}

static eb_ngplus_carry ngp_end;          /* the party as the credits started */
static int ngp_state, ngp_timer;         /* 0 playing, 1 credits running, 2 after them, 3 done */
static eb_ngplus_carry ngp_new;          /* being applied to a new game */
static int ngp_apply, ngp_apply_wait, ngp_saw_confirm;

/* after power-on / Restart game: nothing chosen yet */
static void slot_reset(void)
{
    keep_cursor = 0;
    ngp_state = 0;
    ngp_apply = 0;
    pp_ngplus_end();
    applied_set = 0;
    slot_key = -1;
    eb_rando_settings off;
    memset(&off, 0, sizeof off);
    apply_slot(&off, 0);
}

static uint32_t fresh_seed(void)
{
    uint32_t x = (uint32_t)SDL_GetTicks() * 2654435761u ^ (uint32_t)time(NULL) ^ g_hw.frame * 0x9E3779B9u;
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    return x ? x : 1;
}

/* ------------------------------------------------------------ New Game+ */
#define WR_IRQ_CALLBACK       0x0020     /* IRQ_CALLBACK (bank C0 address) */
#define IRQ_CREDITS           0xF41E     /* CREDITS_SCROLL_FRAME */
#define IRQ_OVERWORLD         0xDC4E     /* PROCESS_OVERWORLD_TASKS */
#define WIN_NAMING_CONFIRM    0x24       /* FILE_SELECT_NAMING_CONFIRMATION_MESSAGE ("Are you sure?") */


static void ngp_path(int page, int slot, char *out, size_t cap)
{
    snprintf(out, cap, "%s/ngplus-page%d-slot%d.bin", EB_SAVE_DIR, page, slot);
}

static int ngp_load(int page, int slot, eb_ngplus_carry *c)
{
    char p[256];
    ngp_path(page, slot, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    size_t got = fread(c, 1, sizeof *c, f);
    fclose(f);
    return got == sizeof *c && c->magic == EB_NGP_MAGIC;
}

static int ngp_store(int page, int slot, const eb_ngplus_carry *c)
{
    char p[256];
    ngp_path(page, slot, p, sizeof p);
    FILE *f = fopen(p, "wb");
    if (!f) return -1;
    size_t w = fwrite(c, 1, sizeof *c, f);
    return fclose(f) == 0 && w == sizeof *c ? 0 : -1;
}

/* the game's own erase: each slot is two 0x500-byte blocks at the start of
 * SRAM, an empty one holds just the signature */
static void erase_slot(int slot)
{
    static const char sig[] = "HAL Laboratory, inc.";
    for (int b = (slot - 1) * 2; b < slot * 2; b++) {
        memset(g_sram + b * 0x500, 0, 0x500);
        memcpy(g_sram + b * 0x500, sig, sizeof sig - 1);
    }
}

static int slot_in_use(int slot)
{
    const uint8_t *b = g_sram + (slot - 1) * 2 * 0x500;
    for (int i = 0x20; i < 0x500; i++) if (b[i]) return 1;
    return 0;
}

static void ngplus_frame(void)
{
    uint16_t irq = wram16(WR_IRQ_CALLBACK);
    if (ngp_state == 0 && irq == IRQ_CREDITS) {
        int slot = g_wram[WR_SAVE_SLOT];
        eb_slot_meta m;
        saves_get(cur_page, slot, &m);
        eb_ngplus_capture(&ngp_end, g_wram, m.ngplus + 1);
        pp_ngplus_capture();                        /* (the bosses beaten go on too) */
        ngp_state = 1;
        eb_log("new game+: the credits started; party captured (Ness level %u)",
               ngp_end.chars[0][5]);
    } else if (ngp_state == 1 && irq != IRQ_CREDITS) {
        ngp_state = 2;
        ngp_timer = 0;
    } else if (ngp_state == 2 && ++ngp_timer >= 5 * 60) {
        ngp_state = 3;
        char l[3][48];
        for (int s = 1; s <= 3; s++)
            snprintf(l[s - 1], sizeof l[0], "Slot %d: %s", s, slot_in_use(s) ? "in use (replaces it)" : "empty");
        eb_menu_open_ngplus(l[0], l[1], l[2]);
        open_menu_kind(MENU_NGPLUS);
        int slot = eb_menu_ngplus_slot();
        if (slot >= 1 && slot <= 3) {
            if (ngp_store(cur_page, slot, &ngp_end) != 0) { eb_log("new game+: ERROR could not write its file"); return; }
            pp_ngplus_store(cur_page, slot);
            eb_slot_meta m;
            memset(&m, 0, sizeof m);
            m.ngplus = (int)ngp_end.cycle;
            saves_set(cur_page, slot, &m);
            erase_slot(slot);
            sram_flush();
            eb_log("new game+: cycle %d ready in page %d slot %d; restarting", m.ngplus, cur_page, slot);
            snprintf(toast_text, sizeof toast_text, "New Game+ is ready in slot %d!", slot);
            toast_frames = 6 * 60;
            toast_is_update = 0;
            keep_toast = 1;
            longjmp(exit_jmp, JMP_RESTART);
        }
        eb_log("new game+: not now");
    }

    /* a New Game+ being started: put the party back once the game has set
     * up the new file ("Are you sure? Yep" closes the naming windows) */
    if (ngp_apply) {
        uint16_t focus = wram16(WR_FOCUS_WINDOW);
        if (focus == WIN_NAMING_CONFIRM) ngp_saw_confirm = 1;
        if (ngp_saw_confirm && focus == 0xFFFF) {
            if (++ngp_apply_wait >= 30) {
                eb_ngplus_apply(&ngp_new, g_wram, orig_rom);
                ngp_apply = 0;
                pp_ngplus_end();
                eb_log("replay: ngplus applied (frame %u)", g_hw.frame);
                eb_log("new game+: party back (Ness level %u)%s", ngp_new.chars[0][5],
                       ngp_new.gear ? ", with gear and money" : "");
            }
        } else ngp_apply_wait = 0;
    }
}

/* The slot under the file screen's cursor: its New Game+ cycle and item
 * randomizer, in a window under the list. The menu keeps the window's text
 * cursor on the highlighted line (window_stats::text_y, found through
 * OPEN_WINDOW_TABLE), and the file list has one slot per line. */
#define WR_OPEN_WINDOW_TABLE 0x88E4
#define WR_WINDOW_STATS      0x8650
#define WINDOW_STATS_SIZE    82
#define WS_TEXT_Y            16
/* Play time stored in a slot's save: the game's frame counter (TIMER,
 * counted in every frame's NMI) as it was when the game saved, so it stops
 * at the save. Of the slot's two copies, the first one whose checksums
 * match is used, as the game does. -1: no save. */
#define GS_TIMER (32 + 468)                       /* save block: header, then GAME_STATE::timer */
static long slot_play_frames(int slot)
{
    if (slot < 1 || slot > 3) return -1;
    for (int c = 0; c < 2; c++) {
        const uint8_t *b = g_sram + ((slot - 1) * 2 + c) * 0x500;
        unsigned add = 0, xo = 0;
        for (int i = 32; i < 0x500; i += 2) { add += b[i] + b[i + 1]; xo ^= (unsigned)(b[i] | b[i + 1] << 8); }
        if ((add & 0xFFFF) != (unsigned)(b[28] | b[29] << 8) || xo != (unsigned)(b[30] | b[31] << 8)) continue;
        return (long)((uint32_t)b[GS_TIMER] | (uint32_t)b[GS_TIMER + 1] << 8 | (uint32_t)b[GS_TIMER + 2] << 16 | (uint32_t)b[GS_TIMER + 3] << 24);
    }
    return -1;
}

/* "Play time: 12h 05m" */
static int play_time_text(int slot, char *out, size_t cap)
{
    long f = slot_play_frames(slot);
    if (f < 0) return 0;
    long min = (long)((double)f / 60.0988 / 60.0);     /* the SNES runs 60.0988 frames a second */
    snprintf(out, cap, "Play time: %ldh %02ldm", min / 60, min % 60);
    return 1;
}

/* ------------------------------------------------- text speed options */
/* Instant text: the game waits SELECTED_TEXT_SPEED + 1 frames after each
 * letter (print_letter and two copies of it), counting down after INX; at
 * $FFFF the INX gives 0 and no wait at all, so a window's text is drawn in
 * one go at its next frame, through the game's own window drawing (the
 * game's INSTANT_PRINTING flag is not used: it also skips frames, which
 * input loops depend on). Quick battle text: in a battle the letters come
 * at once too, and messages move on after TEXT_SPEED_BASED_WAIT frames (30
 * per speed step; 0 means wait for a button, kept as it is). Both are put
 * back from the save's text speed. */
#define WR_TEXT_SPEED_SEL  0x9625        /* SELECTED_TEXT_SPEED, word */
#define WR_TEXT_WAIT       0x964B        /* TEXT_SPEED_BASED_WAIT, word */
#define WR_BATTLE_MODE     0x9643        /* BATTLE_MODE_FLAG, set by MAIN_BATTLE_ROUTINE */
#define GS_TEXT_SPEED      (0x97F5 + 193)
static void text_options(int in_game)
{
    static int applied;                              /* the game's values were changed: put them back when both are off */
    int speed = g_wram[GS_TEXT_SPEED];               /* 1 fast, 2 medium, 3 slow */
    if (!in_game || speed < 1 || speed > 3) return;
    int want = g_settings.instant_text || g_settings.quick_battle;
    if (!want && !applied) return;                   /* untouched: the game's own values */
    applied = want;
    int quick = g_settings.quick_battle && g_wram[WR_BATTLE_MODE];   /* (in a battle) */
    static int was_quick = -1;
    if (quick != was_quick) {
        if (was_quick >= 0 && g_settings.quick_battle) eb_log("text: quick battle text %s", quick ? "on (a battle)" : "off (the battle is over)");
        was_quick = quick;
    }
    uint16_t sel = g_settings.instant_text || quick ? 0xFFFF : (uint16_t)(speed - 1);
    g_wram[WR_TEXT_SPEED_SEL] = (uint8_t)sel; g_wram[WR_TEXT_SPEED_SEL + 1] = (uint8_t)(sel >> 8);
    uint16_t wait = speed == 3 ? 0 : (uint16_t)(30 * speed);
    if (quick && wait) wait = 15;
    g_wram[WR_TEXT_WAIT] = (uint8_t)wait; g_wram[WR_TEXT_WAIT + 1] = (uint8_t)(wait >> 8);
}

/* -------------------------------------------------------------- rumble */
/* A SMAAAAASH!! hit shakes the controller: the game's sound-effect queue
 * (SOUND_EFFECT_QUEUE, 8 entries, end index at $CA) is read as it fills. */
#define WR_SFX_QUEUE     0x1AC2
#define WR_SFX_QUEUE_END 0x00CA
#define SFX_SMAAAAASH     31
#ifdef __WIIU__
extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));
static int32_t (*vpad_motor)(int chan, const uint8_t *pattern, uint8_t length);
static void (*wpad_motor)(int chan, int on);                 /* Wii U Pro Controller, Wii Remote */
static int32_t (*wpad_probe)(int chan, uint32_t *ext);
static void (*wpad_enable_motor)(int on);                     /* the controllers' motors, all at once */
static int (*wpad_motor_enabled)(void);
static Uint32 wpad_off_at;                                    /* when to stop the controllers' motors (ms) */
#endif
/* every controller that can shake: the GamePad, Pro Controllers and Wii
 * Remotes (also with a Nunchuk or Classic Controller plugged in: the
 * Remote has the motor), and on a computer any controller SDL can shake */
static void rumble_now(void)
{
    if (!g_settings.rumble) return;
#ifdef __WIIU__
    static int looked;
    if (!looked) {
        looked = 1;
        void *m = NULL;
        if (OSDynLoad_Acquire && OSDynLoad_FindExport && OSDynLoad_Acquire("vpad.rpl", &m) == 0 && m)
            OSDynLoad_FindExport(m, 0, "VPADControlMotor", (void **)&vpad_motor);
        m = NULL;
        if (OSDynLoad_Acquire && OSDynLoad_FindExport && OSDynLoad_Acquire("padscore.rpl", &m) == 0 && m) {
            OSDynLoad_FindExport(m, 0, "WPADControlMotor", (void **)&wpad_motor);
            OSDynLoad_FindExport(m, 0, "WPADProbe", (void **)&wpad_probe);
            OSDynLoad_FindExport(m, 0, "WPADEnableMotor", (void **)&wpad_enable_motor);
            OSDynLoad_FindExport(m, 0, "WPADIsMotorEnabled", (void **)&wpad_motor_enabled);
        }
        /* the controllers' motors are switched off as a whole until a game
         * switches them on: without this only the GamePad ever shook */
        int was = wpad_motor_enabled ? wpad_motor_enabled() : -1;
        if (wpad_enable_motor) wpad_enable_motor(1);
        eb_log("rumble: GamePad motor %s, controllers %s (their motors were %s, now %s)", vpad_motor ? "ready" : "not found",
               wpad_motor && wpad_probe ? "ready" : "not found", was < 0 ? "unknown" : was ? "on" : "off",
               wpad_motor_enabled ? (wpad_motor_enabled() ? "on" : "off") : "unknown");
    }
    if (vpad_motor) {
        static const uint8_t pattern[15] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xF0 };   /* 36/120 s */
        vpad_motor(0, pattern, 36);
    }
    if (wpad_motor) {
        static int said;
        char seen[64] = "";
        int k = 0;
        for (int ch = 0; ch < 4; ch++) {
            uint32_t ext = 0;
            int32_t r = wpad_probe ? wpad_probe(ch, &ext) : 0;
            if (r == -1) continue;                   /* (WPAD_ERROR_NO_CONTROLLER) */
            wpad_motor(ch, 1);                       /* (also when busy: the command waits its turn) */
            if (k < (int)sizeof seen - 16) k += snprintf(seen + k, sizeof seen - (size_t)k, " %d:%d/%u", ch + 1, (int)r, (unsigned)ext);
        }
        if (said < 3) { said++; eb_log("rumble: controllers shaken (channel:answer/kind):%s", k ? seen : " none connected"); }
        wpad_off_at = SDL_GetTicks() + 300;
        if (!wpad_off_at) wpad_off_at = 1;
    }
#endif
    for (int i = 0; i < MAX_PADS; i++) if (pads[i]) SDL_GameControllerRumble(pads[i], 0xC000, 0xFFFF, 300);
}

/* the controllers' motors only switch on and off: off again after 0.3 s,
 * checked every picture (also while the menu is open), and when leaving */
static void rumble_stop_check(int now)
{
#ifdef __WIIU__
    if (wpad_off_at && (now || (Sint32)(SDL_GetTicks() - wpad_off_at) >= 0)) {
        for (int ch = 0; ch < 4; ch++) wpad_motor(ch, 0);
        wpad_off_at = 0;
    }
#else
    (void)now;
#endif
}

/* ---- keyboards: the computer's, or a USB one in the Wii U (nsyskbd, found
 * at run time). The same keys on both: while a chat line is being typed,
 * they type it; otherwise Enter opens the chat (online), Tab the Online
 * page (Tab again: closes the menu), Esc or F1 the menu. */
enum { KEY_ENTER = 1, KEY_ESC, KEY_BACKSPACE, KEY_TAB, KEY_F1, KEY_PGUP, KEY_PGDN };
static void key_pressed(int key, int *want_menu)
{
    if (online_chat_open()) {
        if (key == KEY_ENTER) online_key(EB_KEY_RETURN);
        else if (key == KEY_BACKSPACE) online_key(EB_KEY_BACKSPACE);
        else if (key == KEY_ESC) online_key(EB_KEY_ESCAPE);
        else if (key == KEY_TAB) online_key(EB_KEY_TAB);          /* "@Pa": a name in */
        else if (key == KEY_PGUP) online_chat_scroll(4);      /* back through the chat */
        else if (key == KEY_PGDN) online_chat_scroll(-4);
        return;
    }
    if (key == KEY_ENTER && in_game && !live_menu && !eb_menu_active() && online_can_chat()) { online_open_chat(); return; }
    if (key == KEY_TAB && in_game) {
        *want_menu = 1;
        if (!live_menu && !eb_menu_active()) { menu_at_online = 1; menu_online_why = "the Tab key"; }
        return;
    }
    if (key == KEY_ESC && eb_menu_active()) { eb_menu_escape(); return; }   /* back a page (the first: closes) */
    if (key == KEY_ESC || key == KEY_F1) *want_menu = 1;
}
#ifdef __WIIU__
typedef struct { uint8_t channel, hid, pad_[2]; int32_t down; uint8_t unknown[4]; uint16_t utf16, pad2; } kbd_event_t;   /* KBDKeyEvent */
typedef struct { uint8_t hid, down; uint16_t ch; } kbd_key_t;
static kbd_key_t kbd_q[64];                 /* from the keyboard library's thread to the game's frame */
static volatile uint32_t kbd_head, kbd_tail;
static volatile int kbd_plugged;
static void kbd_attach(void *e) { (void)e; kbd_plugged++; }
static void kbd_detach(void *e) { (void)e; if (kbd_plugged > 0) kbd_plugged--; }
static void kbd_event(kbd_event_t *e)
{
    uint32_t h = kbd_head;
    if (h - kbd_tail >= 64) return;          /* (the game hasn't looked: dropped) */
    kbd_q[h & 63].hid = e->hid;
    kbd_q[h & 63].down = e->down ? 1 : 0;
    kbd_q[h & 63].ch = e->utf16;
    __sync_synchronize();
    kbd_head = h + 1;
}
static void kbd_init(void)
{
    static int done;
    if (done) return;
    done = 1;
    void *m = NULL;
    int (*setup)(void (*)(void *), void (*)(void *), void (*)(kbd_event_t *)) = NULL;
    if (!OSDynLoad_Acquire || !OSDynLoad_FindExport || OSDynLoad_Acquire("nsyskbd.rpl", &m) != 0 || !m
        || OSDynLoad_FindExport(m, 0, "KBDSetup", (void **)&setup) != 0 || !setup) {
        eb_log("keyboard: no USB keyboard library");
        return;
    }
    int r = setup(kbd_attach, kbd_detach, kbd_event);
    if (r == 0) eb_log("keyboard: a USB keyboard can type in the chat");
    else eb_log("keyboard: USB keyboards come through SDL (%d)", r);
}
/* the keys pressed since the last look: to key_pressed, letters to the chat */
static void kbd_poll(int *want_menu)
{
    kbd_init();
    static int was_plugged;
    if (kbd_plugged != was_plugged) { eb_log("keyboard: %d plugged in", kbd_plugged); was_plugged = kbd_plugged; }
    while (kbd_tail != kbd_head) {
        __sync_synchronize();
        kbd_key_t k = kbd_q[kbd_tail & 63];
        kbd_tail = kbd_tail + 1;
        if (!k.down) continue;
        switch (k.hid) {
        case 0x28: case 0x58: key_pressed(KEY_ENTER, want_menu); continue;   /* Enter, keypad Enter */
        case 0x29: key_pressed(KEY_ESC, want_menu); continue;
        case 0x2A: key_pressed(KEY_BACKSPACE, want_menu); continue;
        case 0x2B: key_pressed(KEY_TAB, want_menu); continue;
        case 0x4B: key_pressed(KEY_PGUP, want_menu); continue;   /* Page Up, Page Down */
        case 0x4E: key_pressed(KEY_PGDN, want_menu); continue;
        case 0x3A: key_pressed(KEY_F1, want_menu); continue;
        default: break;
        }
        if (online_chat_open() && k.ch >= 0x20 && k.ch < 0x7F) {
            char t[2] = { (char)k.ch, 0 };
            online_text(t);
        }
    }
}

static void touched(float fx, float fy)
{
    int tx = (int)(fx * 854.0f), ty = (int)(fy * 480.0f);
    if (tx < gp_dst.x || tx >= gp_dst.x + gp_dst.w || gp_dst.w <= 0) return;
    int px = (tx - gp_dst.x) * gp_pic_w / gp_dst.w, py = ty * 224 / 480;
    online_activity();
    if (eb_menu_active()) eb_menu_touch(px - (gp_pic_w == EB_WIDE_W ? EB_WIDE_MARGIN : 0), py);
    else if (online_chat_open()) online_touch(1, px, py, gp_pic_w);
    else if (gp_screen == 3) online_players_tap(px, py);           /* Players: a player's page */
    else if (gp_screen == 4) online_chat_screen_tap(px, py, gp_pic_w);   /* Chat: a key opens the box and types */
    else if (gp_mirrors_tv && !online_glass_tap(1, px, py)) online_player_tap(px, py, gp_pic_w);   /* the chat window: the box opens; a player: Online, on them (not on the town map) */
}
#endif

/* ---- the mouse: the computer's, or a USB one in the Wii U (nsyshid, found
 * at run time). Over the Enhanced Options the option under the pointer
 * gets the cursor, the left button chooses it (as a tap on the GamePad
 * does), the right one goes back, the wheel goes up and down. Over the chat
 * box the left button presses its keys, the wheel turns the phrases'
 * pages; a click on the chat window opens the box. */
static int ptr_x = 128, ptr_y = 112;       /* in the 256-wide game picture (a wide one's sides: below 0, past 255) */
static Uint32 ptr_moved_at;
static int pic_margin(int pic_w) { return pic_w == EB_WIDE_W ? EB_WIDE_MARGIN : 0; }
static void pointer_move(int x, int y)
{
    int m = pic_margin(tv_pic_w);
    if (x < -m) x = -m;
    if (x > 255 + m) x = 255 + m;
    if (y < 0) y = 0;
    if (y > 223) y = 223;
    if (x == ptr_x && y == ptr_y) return;
    ptr_x = x; ptr_y = y;
    ptr_moved_at = SDL_GetTicks();
    if (eb_menu_active()) eb_menu_hover(x, y);
}
static void pointer_button(int right)
{
    int m = pic_margin(tv_pic_w);
    if (eb_menu_active()) { if (right) eb_menu_back_press(); else eb_menu_touch(ptr_x, ptr_y); return; }
    if (right) return;
    if (online_chat_open()) online_touch(0, ptr_x + m, ptr_y, tv_pic_w);
    else if (!online_glass_tap(0, ptr_x + m, ptr_y)) online_player_tap(ptr_x + m, ptr_y, tv_pic_w);
}
static void pointer_wheel(int dy)
{
    int m = pic_margin(tv_pic_w);
    if (eb_menu_active()) eb_menu_wheel(dy);
    else if (online_chat_wheel(ptr_x + m, ptr_y, dy)) return;   /* over the chat window: back through it, or on */
    else if (online_chat_open()) eb_chat_wheel(dy);
}
#ifndef __WIIU__
/* the computer's mouse, from where it is in the window */
static void sdl_mouse(const SDL_Event *e)
{
    int mx, my;
    if (e->type == SDL_MOUSEMOTION) { mx = e->motion.x; my = e->motion.y; }
    else if (e->type == SDL_MOUSEBUTTONDOWN) { mx = e->button.x; my = e->button.y; }
    else if (e->type == SDL_MOUSEWHEEL) { pointer_wheel(e->wheel.y); return; }
    else return;
    int ww = 0, wh = 0;
    SDL_GetWindowSize(win, &ww, &wh);
    if (ww <= 0 || wh <= 0 || tv_dst.w <= 0 || tv_dst.h <= 0) return;
    int rx = mx * out_w / ww, ry = my * out_h / wh;           /* (the window may count in points, the picture in pixels) */
    int px = (rx - tv_dst.x) * tv_pic_w / tv_dst.w, py = (ry - tv_dst.y) * 224 / tv_dst.h;
    pointer_move(px - pic_margin(tv_pic_w), py);
    if (e->type == SDL_MOUSEBUTTONDOWN && (e->button.button == SDL_BUTTON_LEFT || e->button.button == SDL_BUTTON_RIGHT))
        pointer_button(e->button.button == SDL_BUTTON_RIGHT);
}
#else
typedef struct { uint32_t handle, inst; uint16_t vid, pid; uint8_t iface, sub_class, protocol, pad_; uint16_t rx_size, tx_size; } hid_device_t;   /* HIDDevice */
typedef struct hid_client hid_client_t;
typedef int32_t (*hid_attach_fn)(hid_client_t *, hid_device_t *, int32_t attach);
struct hid_client { hid_client_t *next; hid_attach_fn attach; };                                            /* HIDClient */
typedef void (*hid_done_fn)(uint32_t handle, int32_t error, uint8_t *buf, uint32_t n, void *ctx);
static int32_t (*hid_setup)(void);
static int32_t (*hid_add_client)(hid_client_t *, hid_attach_fn);
static int32_t (*hid_set_protocol)(uint32_t, uint8_t, uint8_t, hid_done_fn, void *);
static int32_t (*hid_read)(uint32_t, uint8_t *, uint32_t, hid_done_fn, void *);
static hid_client_t hid_client;
static volatile uint32_t mouse_handle;     /* the USB mouse in use (0: none plugged in) */
static uint8_t *mouse_buf;                 /* (64-byte aligned, as the system wants) */
static uint32_t mouse_size;
static volatile int32_t mouse_dx, mouse_dy, mouse_wheel;
static volatile uint32_t mouse_presses;    /* buttons pressed since the game last looked */
static uint8_t mouse_buttons;
/* from the system's thread: each report adds up until the game's next frame */
static void mouse_read_done(uint32_t handle, int32_t error, uint8_t *b, uint32_t n, void *ctx)
{
    (void)ctx;
    if (handle != mouse_handle || error < 0) return;        /* (unplugged) */
    if (n >= 3) {
        __atomic_fetch_add(&mouse_dx, (int8_t)b[1], __ATOMIC_RELAXED);
        __atomic_fetch_add(&mouse_dy, (int8_t)b[2], __ATOMIC_RELAXED);
        if (n >= 4) __atomic_fetch_add(&mouse_wheel, (int8_t)b[3], __ATOMIC_RELAXED);
        __atomic_fetch_or(&mouse_presses, (uint32_t)(b[0] & ~mouse_buttons), __ATOMIC_RELAXED);
        mouse_buttons = b[0];
    }
    hid_read(handle, mouse_buf, mouse_size, mouse_read_done, NULL);
}
static void mouse_protocol_done(uint32_t handle, int32_t error, uint8_t *b, uint32_t n, void *ctx)
{
    (void)error; (void)b; (void)n; (void)ctx;
    if (handle == mouse_handle) hid_read(handle, mouse_buf, mouse_size, mouse_read_done, NULL);
}
/* a USB device plugged in or out: a mouse (the boot kind, which every mouse
 * speaks: buttons, then how far it moved) is taken; the rest left alone */
static int32_t mouse_attach(hid_client_t *c, hid_device_t *d, int32_t attach)
{
    (void)c;
    if (!attach) {
        if (d->handle == mouse_handle) mouse_handle = 0;
        return 0;
    }
    if (mouse_handle || d->sub_class != 1 || d->protocol != 2 || !mouse_buf) return 0;
    mouse_size = d->rx_size && d->rx_size <= 64 ? d->rx_size : 64;
    mouse_buttons = 0;
    mouse_handle = d->handle;
    hid_set_protocol(d->handle, d->iface, 0, mouse_protocol_done, NULL);   /* the boot reports */
    return 1;
}
static void mouse_init(void)
{
    static int done;
    if (done) return;
    done = 1;
    void *m = NULL;
    if (!OSDynLoad_Acquire || !OSDynLoad_FindExport || OSDynLoad_Acquire("nsyshid.rpl", &m) != 0 || !m
        || OSDynLoad_FindExport(m, 0, "HIDSetup", (void **)&hid_setup) != 0 || !hid_setup
        || OSDynLoad_FindExport(m, 0, "HIDAddClient", (void **)&hid_add_client) != 0 || !hid_add_client
        || OSDynLoad_FindExport(m, 0, "HIDSetProtocol", (void **)&hid_set_protocol) != 0 || !hid_set_protocol
        || OSDynLoad_FindExport(m, 0, "HIDRead", (void **)&hid_read) != 0 || !hid_read) {
        eb_log("mouse: no USB library");
        return;
    }
    static uint8_t *raw;
    if (!raw) raw = malloc(64 + 64);
    if (!raw) return;
    mouse_buf = (uint8_t *)(((uintptr_t)raw + 63) & ~(uintptr_t)63);
    int32_t r = hid_setup();
    int32_t a = hid_add_client(&hid_client, mouse_attach);
    eb_log("mouse: a USB mouse can point in the menus (%d, %d)", (int)r, (int)a);
}
/* what the USB mouse did since the last look */
static void mouse_poll(void)
{
    mouse_init();
    static uint32_t was;
    if (mouse_handle != was) { eb_log("mouse: %s", mouse_handle ? "plugged in" : "unplugged"); was = mouse_handle; }
    if (!mouse_handle) return;
    int32_t dx = __atomic_exchange_n(&mouse_dx, 0, __ATOMIC_RELAXED);
    int32_t dy = __atomic_exchange_n(&mouse_dy, 0, __ATOMIC_RELAXED);
    int32_t wh = __atomic_exchange_n(&mouse_wheel, 0, __ATOMIC_RELAXED);
    uint32_t pr = __atomic_exchange_n(&mouse_presses, 0, __ATOMIC_RELAXED);
    static int fx, fy;                         /* quarter pixels, so slow moves still count */
    if (dx || dy) {
        if (dx > 6 || dx < -6) dx *= 2;        /* (faster moves go further) */
        if (dy > 6 || dy < -6) dy *= 2;
        fx += dx; fy += dy;
        int sx = fx / 4, sy = fy / 4;
        fx -= sx * 4; fy -= sy * 4;
        pointer_move(ptr_x + sx, ptr_y + sy);
        ptr_moved_at = SDL_GetTicks();
    }
    if (dx || dy || wh || pr) online_activity();
    if (wh) pointer_wheel(wh);
    if (pr & 1) pointer_button(0);
    if (pr & 2) pointer_button(1);
}
/* the pointer, drawn over the picture whenever a USB mouse is plugged in
 * (in the game, to click the chat window; in the menus) and never without one */
static int pointer_shown(void)
{
    return mouse_handle != 0;
}
static void pointer_draw(uint16_t *buf, int width)
{
    static const char *const arrow[] = {
        "X", "XX", "X.X", "X..X", "X...X", "X....X", "X.....X", "X......X", "X....XXXX", "X..X..X", "X.X X..X", "XX  X..X", "     X..X", "     XXX",
    };
    int x0 = ptr_x + pic_margin(width);
    for (int r = 0; r < (int)(sizeof arrow / sizeof arrow[0]); r++) {
        int y = ptr_y + r;
        if (y < 0 || y >= 224) continue;
        for (int c = 0; arrow[r][c]; c++) {
            int x = x0 + c;
            if (x < 0 || x >= width || arrow[r][c] == ' ') continue;
            buf[y * width + x] = arrow[r][c] == 'X' ? 0x0000 : 0xFFFF;
        }
    }
}
#endif

static void rumble_frame(void)
{
    static int idx = -1;

    int end = g_wram[WR_SFX_QUEUE_END] & 7;
    if (idx < 0) idx = end;
    while (idx != end) {
        if ((g_wram[WR_SFX_QUEUE + idx] & 0x7F) == SFX_SMAAAAASH) rumble_now();
        idx = (idx + 1) & 7;
    }
}

/* ---------------------------------------------------------- save here */
/* The game's own save (SAVE_GAME_BLOCK) done from here: GAME_STATE (with
 * the play-time counter), the six characters and the event flags go into
 * both of the slot's blocks with their checksums. Only while walking
 * freely: the tests the game's main loop makes before it lets you open the
 * menu, plus no window, no special movement and no camera script. */
#define WR_GAME_STATE      0x97F5
#define WR_PARTY_CHARS     0x99CE
#define WR_EVENT_FLAGS     0x9C08
#define WR_TIMER           0x00A7
#define SAVE_GS_SIZE       EB_SAVE_GS_SIZE     /* USA GAME_STATE, up to text_flavour (savefix.h) */
#define SAVE_CHARS_SIZE    EB_SAVE_CHARS_SIZE  /* six char_structs of 95 bytes, as the game saves them */
#define SAVE_FLAGS_SIZE    EB_SAVE_FLAGS_SIZE
static int can_save_here(void)
{
    int slot = g_wram[WR_SAVE_SLOT];
    if (slot < 1 || slot > 3 || !g_wide_overworld || !playing) return 0;   /* (not the title's demo scenes) */
    if (wram16(WR_FOCUS_WINDOW) != 0xFFFF) return 0;
    static const uint16_t zero[] = { 0x4DC2 /* BATTLE_MODE */, 0x5D60 /* BATTLE_SWIRL_COUNTDOWN */,
        0x4DBA /* ENEMY_HAS_BEEN_TOUCHED */, 0x5D74 /* INPUT_DISABLE_FRAME_COUNTER */,
        0x5D9A /* PENDING_INTERACTIONS */, 0x9F3F /* PSI_TELEPORT_DESTINATION */,
        WR_GAME_STATE + 142 /* walking_style */, WR_GAME_STATE + 144 /* special_game_state */,
        WR_GAME_STATE + 176 /* camera_mode */, WR_GAME_STATE + 178 /* auto_scroll_frames */ };
    for (size_t i = 0; i < sizeof zero / sizeof zero[0]; i++) if (wram16(zero[i])) return 0;
    if (wram16(0x5E02) != wram16(0x5E04)) return 0;  /* CURRENT/NEXT_QUEUED_INTERACTION */
    return 1;
}

/* What "Save when closing" keeps: your progress (levels, goods, money, the
 * story) as you have it, but the place you start from is where you last
 * saved with Dad (where the game would also bring you after a game over):
 * the game's own continue point, RESPAWN_X/Y, which the phone call sets
 * just before it saves and loading a save sets to where it was made. The
 * spot itself (to the fraction, the way the party faced, the ground there)
 * comes from the slot's save when that is where it was made. */
#define WR_RESPAWN_X       0x9D1F
#define WR_RESPAWN_Y       0x9D21
#define GS_POS             128      /* leader x (fraction, whole), y (fraction, whole), the ground, the way faced: 12 bytes */
#define GS_POS_SIZE        12
static int16_t rd16s(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static void at_last_save(uint8_t *gs, int slot)
{
    static const char sig[] = "HAL Laboratory, inc.";
    const uint8_t *old = NULL;
    for (int c = 0; c < 2 && !old; c++) {
        const uint8_t *b = g_sram + ((slot - 1) * 2 + c) * 0x500;
        if (!memcmp(b, sig, sizeof sig - 1) && eb_save_checksum_ok(b)) old = b + 32;
    }
    int16_t rx = (int16_t)wram16(WR_RESPAWN_X), ry = (int16_t)wram16(WR_RESPAWN_Y);
    if (old && rd16s(old + 130) == rx && rd16s(old + 134) == ry) {
        memcpy(gs + GS_POS, old + GS_POS, GS_POS_SIZE);            /* where it was saved, just as it was */
    } else if (rx || ry) {                                         /* (the game's continue point is elsewhere: there) */
        memset(gs + GS_POS, 0, 8);
        gs[130] = (uint8_t)rx; gs[131] = (uint8_t)((uint16_t)rx >> 8);
        gs[134] = (uint8_t)ry; gs[135] = (uint8_t)((uint16_t)ry >> 8);
    } else if (old) memcpy(gs + GS_POS, old + GS_POS, GS_POS_SIZE);
}

/* the game as it was the last moment you were walking around freely (this
 * game, this slot), with the place already the last save's: what is kept
 * when the game is closed in a battle, a scene or a menu */
static uint8_t snap_gs[SAVE_GS_SIZE], snap_chars[SAVE_CHARS_SIZE], snap_flags[SAVE_FLAGS_SIZE];
static ei_pages_t snap_pages;            /* the second page of goods, taken with the rest */
static int snap_slot;                    /* 0: none */
static int snap_dead;                    /* a game over is in it (taken once: the money halved) */
static int party_down;                   /* the whole party knocked out: a game over (snapshot_frame) */
static unsigned snap_frame;
/* Back at the last save is the game's own "Continue?" Yes after a game over
 * (GAME_OVER at C4C718), which the story allows for almost anywhere; it
 * also clears event flags 1 to 10, the scripts' short-lived ones (a door
 * clears 1 to 9): the show ticket handed in, an answer just given. So the
 * kept progress has them cleared too, and loads just as a continue would. */
static void as_back_at_save(uint8_t *flags) { flags[0] = 0; flags[1] &= (uint8_t)~0x03; }
/* and a game over kept as the game's continue has it: the money carried
 * halved (rounded up), the leader up again with full HP, no PP and nothing
 * wrong, the others still down (the money only once: see snapshot_frame) */
#define GS_MONEY      60                 /* GAME_STATE::money_carried (4 bytes) */
#define GS_PARTY      122                /* GAME_STATE::party_members[6] */
#define CH_SIZE       95
#define CH_MAX_HP     0x0A
#define CH_AILMENTS   0x0E               /* (the six the continue clears) */
#define CH_HP         0x45               /* HP (rolling, then target) */
#define CH_PP         0x4B
static void as_continued_chars(const uint8_t *gs, uint8_t *chars)
{
    int c = gs[GS_PARTY];
    if (c < 1 || c > 6) return;
    uint8_t *ch = chars + (c - 1) * CH_SIZE;
    memset(ch + CH_AILMENTS, 0, 6);
    ch[CH_HP] = ch[CH_HP + 2] = ch[CH_MAX_HP];
    ch[CH_HP + 1] = ch[CH_HP + 3] = ch[CH_MAX_HP + 1];
    memset(ch + CH_PP, 0, 4);
}
/* closed in a battle that wasn't won: the party knocked out, as the game
 * has it after losing one (and then the continue, as above) */
#define GS_PARTY_N    175                /* GAME_STATE::party_count */
static void as_knocked_out(const uint8_t *gs, uint8_t *chars)
{
    for (int i = 0; i < gs[GS_PARTY_N] && i < 6; i++) {
        int c = gs[GS_PARTY + i];
        if (c < 1 || c > 4) continue;                    /* (the four; not a guest) */
        uint8_t *ch = chars + (c - 1) * CH_SIZE;
        ch[CH_AILMENTS] = 1;                             /* unconscious */
        memset(ch + CH_HP, 0, 4);
    }
}
static void as_continued_money(uint8_t *gs)
{
    uint32_t m = (uint32_t)gs[GS_MONEY] | (uint32_t)gs[GS_MONEY + 1] << 8 | (uint32_t)gs[GS_MONEY + 2] << 16 | (uint32_t)gs[GS_MONEY + 3] << 24;
    m = (m >> 1) + (m & 1);
    for (int i = 0; i < 4; i++) gs[GS_MONEY + i] = (uint8_t)(m >> (8 * i));
}
static void snapshot_take(void)
{
    int slot = g_wram[WR_SAVE_SLOT];
    memcpy(snap_gs, &g_wram[WR_GAME_STATE], SAVE_GS_SIZE);
    memcpy(snap_gs + 468, &g_wram[WR_TIMER], 4);                 /* GAME_STATE::timer = TIMER, as the game saves it */
    memcpy(snap_chars, &g_wram[WR_PARTY_CHARS], SAVE_CHARS_SIZE);
    memcpy(snap_flags, &g_wram[WR_EVENT_FLAGS], SAVE_FLAGS_SIZE);
    snap_pages = *inv_pages();
    at_last_save(snap_gs, slot);
    as_back_at_save(snap_flags);
    snap_slot = slot;
    snap_dead = 0;
    snap_frame = g_hw.frame;
}
/* In a battle (and at a game over) the party as it is now: HP, PP, what's
 * wrong with them, the goods used; the rest (the story, the money) is as
 * it was when the battle began, so nothing half-done in a scene is kept.
 * how: 0 as it is, 1 a game over (the party is down), 2 closed in a battle
 * not won: knocked out, then the same as a game over */
static void snapshot_party(int how)
{
    memcpy(snap_chars, &g_wram[WR_PARTY_CHARS], SAVE_CHARS_SIZE);
    memcpy(snap_gs + 468, &g_wram[WR_TIMER], 4);
    snap_pages = *inv_pages();
    if (how) {
        if (how == 2) as_knocked_out(snap_gs, snap_chars);
        if (!snap_dead) { as_continued_money(snap_gs); snap_dead = 1; }
        as_continued_chars(snap_gs, snap_chars);
    }
    snap_frame = g_hw.frame;
}
static void snapshot_forget(void) { snap_slot = 0; }
/* (out of the game it lasts only to the moment of leaving it: see snapshot_frame) */
static int snapshot_ready(void) { return snap_slot >= 1 && snap_slot <= 3 && (!playing || snap_slot == current_slot()); }

static int snapshot_write(void)
{
    int slot = snap_slot;
    if (slot < 1 || slot > 3) return 0;
    static const char sig[] = "HAL Laboratory, inc.";
    for (int c = 0; c < 2; c++) {
        uint8_t *b = g_sram + ((slot - 1) * 2 + c) * 0x500;
        if (memcmp(b, sig, sizeof sig - 1) != 0) { memset(b, 0, 32); memcpy(b, sig, sizeof sig - 1); }
        memcpy(b + 32, snap_gs, SAVE_GS_SIZE);
        memcpy(b + 32 + SAVE_GS_SIZE, snap_chars, SAVE_CHARS_SIZE);
        memcpy(b + 32 + SAVE_GS_SIZE + SAVE_CHARS_SIZE, snap_flags, SAVE_FLAGS_SIZE);
        eb_save_checksum(b);
    }
    inv_saved_now(cur_page, slot, &snap_pages);          /* (the second page of goods, and the files kept with it) */
    sram_flush();
    eb_log("save: progress saved (slot %d, back at the last save %d,%d; as of frame %u%s)", slot,
           rd16s(snap_gs + 130), rd16s(snap_gs + 134), snap_frame, snap_dead ? ", with the game over" : "");
    return 1;
}

/* your progress into the slot: as it is now when walking around freely,
 * else as it was the last time you were */
static int save_here(void)
{
    if (can_save_here() && !party_down) snapshot_take();
    else if (!snapshot_ready()) return 0;
    else {
        /* closed in a battle: won (no enemy left up), as it is; else a
         * knockout, kept as a game over would be */
        int won = pp_leave_battle();                     /* (-1: no battle on) */
        if (won == 1) snapshot_party(0);
        else if (won == 0) { snapshot_party(2); eb_log("save: closed in a battle: kept as a knockout (a game over)"); }
    }
    return snapshot_write();
}

/* Played online this time: "Save when closing" stays on (and can't be
 * turned off) until the game is restarted, so nothing done online (a trade,
 * say) can be undone by closing without saving and loading the old save */
static int save_on_exit_on(void) { return g_settings.save_on_exit || save_locked; }

/* "Save when closing" (off at first; always on after playing online, until
 * a restart): Exit, Restart and closing the app (HOME, the window) save your
 * progress, once; and so does going back to the title after a game over. */
static void save_on_leave(const char *why)
{
    static unsigned done_at = ~0u;
    if (!save_on_exit_on() || done_at == g_hw.frame) return;
    done_at = g_hw.frame;
    if (save_here()) { eb_log("save: saved on %s", why); snapshot_forget(); }
    else if (current_slot() >= 1 && current_slot() <= 3) eb_log("save: not saved on %s (not walked around yet)", why);
}

/* each frame: playing online locks "Save when closing" on; walking around
 * freely, the progress to keep is taken; the whole party down (a game
 * over) is noted, so that going back to the title from it saves first */
static void snapshot_frame(void)
{
    static int was_playing;
    int wiped = party_down;
    if (playing && online_can_chat() && !save_locked) {
        save_locked = 1;
        eb_log("save: playing online, so Save when closing stays on until the game is restarted");
    }
    eb_menu_set_save_forced(save_locked);
    if (playing) {
        int n = g_wram[WR_GAME_STATE + 175], alive = 0, any = 0;   /* (the four in the party: down is status 1) */
        for (int i = 0; i < n && i < 6; i++) {
            int c = g_wram[WR_GAME_STATE + 122 + i];
            if (c < 1 || c > 4) continue;
            any = 1;
            alive += g_wram[WR_PARTY_CHARS + (c - 1) * 95 + 14] != 1;
        }
        wiped = party_down = any && !alive;
        if ((g_hw.frame & 7) == 0) {
            if (can_save_here() && !wiped) snapshot_take();
            else if ((wram16(0x4DC2 /* BATTLE_MODE */) || wiped) && snapshot_ready()) snapshot_party(wiped);
        }
    } else if (was_playing) {                          /* left the game (not by Exit or Restart, which saved) */
        if (wiped) save_on_leave("going back to the title after a game over");   /* ("Continue?" No) */
        party_down = 0;
        snapshot_forget();                             /* (the end of the game, or a New Game+ ready: nothing kept) */
    }
    was_playing = playing;
}

/* When the slot on the current page was last saved, as "09/Dec/2026, 21:40".
 * Saves from before this was recorded show the save file's own time. */
static int slot_saved_text(int slot, char *out, size_t cap)
{
    long long t = saves_time_get(cur_page, slot);
    if (!t) {
        struct stat st;
        if (stat(sram_path, &st) != 0) return 0;
        t = (long long)st.st_mtime;
    }
    time_t tt = (time_t)t;
    struct tm *tm = localtime(&tt);
    if (!tm) return 0;
    static const char *const mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    snprintf(out, cap, "%02d/%s/%04d, %02d:%02d", tm->tm_mday, mon[tm->tm_mon % 12], tm->tm_year + 1900, tm->tm_hour, tm->tm_min);
    return 1;
}

static void slot_panel(void)
{
    static int last_key = -1;
    static unsigned last_frame;
    uint16_t idx = wram16(WR_OPEN_WINDOW_TABLE + WIN_FILE_MAIN * 2);
    if (idx == 0xFFFF || idx > 40) { slot_info1[0] = slot_info2[0] = slot_info3[0] = slot_info4[0] = 0; return; }
    int slot = wram16(WR_WINDOW_STATS + idx * WINDOW_STATS_SIZE + WS_TEXT_Y) + 1;
    if (slot < 1 || slot > 3) return;
    int key = cur_page * 4 + slot;              /* files are read only when the cursor moves (or once a second) */
    if (key == last_key && g_hw.frame - last_frame < 60 && slot_info1[0]) return;
    last_key = key;
    last_frame = g_hw.frame;
    slot_info1[0] = slot_info2[0] = slot_info3[0] = slot_info4[0] = 0;
    eb_slot_meta m;
    saves_get(cur_page, slot, &m);
    eb_ngplus_carry c;
    int ready = ngp_load(cur_page, slot, &c);
    if (!g_wram[WR_FILES_PRESENT + slot - 1]) {         /* the game's own view of the slot */
        if (ready) {
            snprintf(slot_info1, sizeof slot_info1, "Slot %d: New Game+ %u is ready", slot, (unsigned)c.cycle);
            snprintf(slot_info2, sizeof slot_info2, "Start a new game here to play it");
        } else {
            snprintf(slot_info1, sizeof slot_info1, "Slot %d: empty", slot);
        }
        return;
    }
    if (m.ngplus) snprintf(slot_info1, sizeof slot_info1, "Slot %d: New Game+ %d", slot, m.ngplus);
    else snprintf(slot_info1, sizeof slot_info1, "Slot %d: Original game", slot);
    char when[32];
    if (slot_saved_text(slot, when, sizeof when)) snprintf(slot_info2, sizeof slot_info2, "Date: %s", when);
    play_time_text(slot, slot_info3, sizeof slot_info3);
    if (m.rando.mode != EB_RANDO_ORIGINAL)
        snprintf(slot_info4, sizeof slot_info4, "Randomizer: %s Mode", saves_mode_name(m.rando.mode));
    else
        snprintf(slot_info4, sizeof slot_info4, "Randomizer: Off");
}

/* Back on the file list after a slot's menu (B on Continue/Copy/Delete,
 * on text speed, or a page flip), the game builds the list anew with the
 * cursor on slot 1. Its own menu backup (RESTORE_MENU_BACKUP, used after
 * the Goods help window) puts the cursor back where it was instead. */
#define WR_RESTORE_MENU_BACKUP 0x5E79
#define WR_INSTANT_PRINTING    0x9622
#define WR_MENU_BACKUP_TEXT_X  0x9684
#define WR_MENU_BACKUP_TEXT_Y  0x9686
#define WR_MENU_BACKUP_CURRENT 0x9688
#define WR_MENU_BACKUP_SELECTED 0x968A
#define WR_MENU_OPTIONS        0x89D4
#define MENU_OPTION_SIZE       45
static int keep_left, keep_cur, keep_sel, keep_tx, keep_ty;
static unsigned keep_frame;
static void wram16_put(uint32_t a, uint16_t v) { g_wram[a] = (uint8_t)v; g_wram[a + 1] = (uint8_t)(v >> 8); }

static void file_cursor_remember(void)
{
    uint16_t idx = wram16(WR_OPEN_WINDOW_TABLE + WIN_FILE_MAIN * 2);
    if (idx == 0xFFFF || idx > 40) return;
    uint32_t ws = WR_WINDOW_STATS + idx * WINDOW_STATS_SIZE;
    int sel = wram16(ws + WS_TEXT_Y);
    uint16_t cur = wram16(ws + 43);                         /* window_stats::current_option: first option */
    if (sel < 0 || sel > 2 || cur > 200) return;
    uint32_t o = WR_MENU_OPTIONS + cur * MENU_OPTION_SIZE;
    for (int i = 0; i < sel; i++) {
        uint16_t next = wram16(o + 2);
        if (next > 200) return;
        o = WR_MENU_OPTIONS + next * MENU_OPTION_SIZE;
    }
    keep_cur = cur; keep_sel = sel;
    keep_tx = wram16(o + 8); keep_ty = wram16(o + 10);
    keep_cursor = 1; keep_left = 0; keep_frame = g_hw.frame;
}

static void file_cursor_restore(uint16_t focus)
{
    if (!keep_cursor) return;
    if (g_hw.frame - keep_frame > 20 * 60) { keep_cursor = 0; return; }
    if (focus != WIN_FILE_MAIN && focus != 0xFFFF) {
        keep_left = 1;
        if (focus >= WIN_NAMING_BOX) keep_cursor = 0;      /* off to naming or into the game */
        return;
    }
    if (keep_left && focus == WIN_FILE_MAIN) {
        wram16_put(WR_MENU_BACKUP_CURRENT, (uint16_t)keep_cur);
        wram16_put(WR_MENU_BACKUP_SELECTED, (uint16_t)keep_sel);
        wram16_put(WR_MENU_BACKUP_TEXT_X, (uint16_t)keep_tx);
        wram16_put(WR_MENU_BACKUP_TEXT_Y, (uint16_t)keep_ty);
        g_wram[WR_RESTORE_MENU_BACKUP] = 0xFF;
        keep_cursor = 0;
    }
}

/* Per frame: page flips on the file screen, the randomizer question after
 * the window flavour of a new game, and the slot's randomizer. Returns the
 * pad the game should see. */
static uint16_t saves_frame(uint16_t pad)
{
    static uint16_t prev_pad;
    static int flip, flip_wait;
    static uint16_t last_real = 0xFFFF;       /* last focused window (0xFFFF: none, skipped) */
    static int ask_on_flavour, ask_wait, confirm_flavour, held_back;
    uint16_t focus = wram16(WR_FOCUS_WINDOW);
    uint16_t pressed = (uint16_t)(pad & ~prev_pad);
    {
        int sl = g_wram[WR_SAVE_SLOT];
        int was_in = in_game;
        if (focus == WIN_FILE_MAIN || sl < 1 || sl > 3) in_game = 0;      /* file screen, title, restart */
        else if (g_wide_overworld) in_game = 1;
        if (focus == WIN_FILE_MAIN) seen_file_screen = 1;
        uint16_t music = wram16(WR_MUSIC_TRACK);
        if (music == MUSIC_ATTRACT || music == MUSIC_TITLE || !in_game) playing = 0;
        else if (!was_in && in_game && seen_file_screen) { playing = 1; seen_file_screen = 0; snapshot_forget(); }
    }
    prev_pad = pad;
    uint16_t prev_real = last_real;
    if (focus != 0xFFFF) last_real = focus;
    file_cursor_restore(focus);
    int ng_slot = g_wram[WR_SAVE_SLOT];
    int new_file = ng_slot >= 1 && ng_slot <= 3 && !g_wram[WR_FILES_PRESENT + ng_slot - 1];
    int was_naming = prev_real >= WIN_NAMING_BOX && prev_real <= WIN_NAMING_KEYBOARD;

    /* The Item Randomizer question sits between the window flavour and
     * naming. It opens over the flavour menu when A picks a flavour (the A
     * is held back); answering it confirms the flavour for the game, B just
     * closes it. B on the empty first name goes back through the game's
     * setup windows to the flavour; the question then opens by itself. */
    if (held_back) {                            /* the A that opened the question: until let go */
        if (pad & (J_A | J_L | J_B)) pad &= (uint16_t)~(J_A | J_L | J_B);
        else held_back = 0;
    }
    if (confirm_flavour) {                      /* hand the held-back A to the game */
        if (++confirm_flavour <= 3) return 0;
        if (confirm_flavour <= 6) return J_A;
        confirm_flavour = 0;
        return 0;
    }
    if (new_file && was_naming && focus == WIN_FILE_MAIN) {
        ask_on_flavour = 1; ask_wait = 0;
        eb_log("new game: back from naming, to the randomizer question");
    }
    int ask = 0;
    if (new_file && focus == WIN_FILE_FLAVOUR) {
        if (ask_on_flavour && ++ask_wait >= 20) { ask = 1; ask_on_flavour = 0; }   /* once the window is drawn */
        else if (pressed & (J_A | J_L)) ask = 1;
        if (ask_on_flavour || ask) pad = 0;
    } else if (ask_on_flavour && focus != WIN_FILE_MAIN && focus != 0xFFFF && focus != 0x18 && focus != WIN_FILE_MUSIC) {
        ask_on_flavour = 0;                     /* went somewhere else */
    }
    if (ask) {
        int slot = ng_slot;
        held_back = 1;
        open_menu_kind(MENU_NEWGAME);
        int mode = eb_menu_newgame_mode();
        if (mode < 0) {                          /* B: stay on the flavour menu */
            eb_log("new game: back to the window flavour");
            return 0;
        }
        eb_slot_meta m;
        memset(&m, 0, sizeof m);
        if (mode > EB_RANDO_ORIGINAL) {
            eb_rando_defaults(&m.rando, fresh_seed());
            m.rando.mode = (eb_rando_mode)mode;
        }
        ngp_apply = 0;
        pp_ngplus_end();
        if (ngp_load(cur_page, slot, &ngp_new)) {          /* this slot was set up for New Game+ */
            ngp_new.gear = 1;                              /* gear and money always come too */
            ngp_store(cur_page, slot, &ngp_new);
            m.ngplus = (int)ngp_new.cycle;
            ngp_apply = 1; ngp_apply_wait = 0; ngp_saw_confirm = 0;
            pp_ngplus_begin(cur_page, slot);       /* (its record: the bosses beaten before) */
        }
        if (saves_set(cur_page, slot, &m) != 0) eb_log("saves: ERROR could not write slots.ini");
        char lab[40];
        saves_label(&m, lab, sizeof lab);
        eb_log("new game: page %d slot %d, %s", cur_page, slot, lab);
        slot_key = -1;                            /* apply below */
        confirm_flavour = 1;
        return 0;
    }

    /* 1. flipping: rebuild the file list by opening and closing a slot's
     *    menu (the game re-reads the slots when that menu closes) */
    if (flip) {
        uint16_t out = 0;
        if (++flip_wait > 120) { flip = 0; hold_frames = 0; eb_log("saves: page flip timed out"); }
        else if (flip == 1) { file_cursor_remember(); out = J_A; flip = 2; flip_wait = 0; }
        else if (flip == 2) { if (focus != WIN_FILE_MAIN) { flip = 3; } }
        else if (flip == 3) { out = J_B; flip = 4; }
        else if (flip == 4) { if (focus == WIN_FILE_MAIN && flip_wait > 2) flip = 0; }
        return out;
    }
    if (focus == WIN_FILE_MAIN && (pressed & (J_A | J_L))) file_cursor_remember();
    /* Opening a slot (A) and backing out (B): the game rebuilds the whole
     * list, reprinting it for a moment with the row still highlighted.
     * Keep showing the list as it was when A was pressed until the rebuilt
     * one is up; with the cursor kept on the slot, they look the same. */
    static int list_snap;                        /* held_frame has the list as A was pressed */
    static int keep_until_menu;
    static char snap_info1[sizeof slot_info1], snap_info2[sizeof slot_info2], snap_info3[sizeof slot_info3], snap_info4[sizeof slot_info4];
    if (focus == WIN_FILE_MAIN && file_list_ready && (pressed & (J_A | J_L)) && !hold_frames) {
        memcpy(held_frame, g_frame, sizeof held_frame);
        memcpy(held_wide, g_frame_wide, sizeof held_wide);
        memcpy(snap_info1, slot_info1, sizeof snap_info1);
        memcpy(snap_info2, slot_info2, sizeof snap_info2);
        memcpy(snap_info3, slot_info3, sizeof snap_info3);
        memcpy(snap_info4, slot_info4, sizeof snap_info4);
        list_snap = 1;
    } else if (focus != WIN_FILE_MAIN && focus != WIN_FILE_SLOT && focus != 0xFFFF) {
        list_snap = 0;                           /* went on (Copy, Delete, Set Up, playing) */
    }
    if (focus == WIN_FILE_SLOT && (pressed & J_B) && list_snap) {
        hold_frames = 90; hold_panel = 1; list_snap = 0;
        memcpy(slot_info1, snap_info1, sizeof slot_info1);
        memcpy(slot_info2, snap_info2, sizeof slot_info2);
        memcpy(slot_info3, snap_info3, sizeof slot_info3);
        memcpy(slot_info4, snap_info4, sizeof slot_info4);
        snprintf(page_banner, sizeof page_banner, "L  Page %d of %d  R", cur_page, EB_SAVE_PAGES);
    }
    if (hold_frames && focus != WIN_FILE_MAIN && focus != WIN_FILE_SLOT && focus != 0xFFFF) hold_frames = 0;
    {   /* The slot window and page line, only while the list is on screen
         * and waiting for the player: the game prints the list with
         * INSTANT_PRINTING set (its text cursor visits every line then, and
         * the window is shown only once it is done); the menu clears it. */
        static int ready_frames;
        if (hold_frames > 0 && (--hold_frames == 0 || (!hold_panel && focus != WIN_FILE_MAIN))) hold_frames = 0;
        int now = focus == WIN_FILE_MAIN && !g_wram[WR_INSTANT_PRINTING] && g_ppu.reg[0x00] == 0x0F;
        /* The picture lags the game by a frame: wait until the list has
         * been drawn before showing anything beside it. */
        ready_frames = now ? ready_frames + 1 : 0;
        int ready = ready_frames >= 2;
        /* A on a slot: its menu takes a few frames to appear; keep the slot
         * window up until it does, so nothing blinks in between */
        static int settle;
        settle = g_wram[WR_INSTANT_PRINTING] ? 0 : settle + 1;
        keep_until_menu = focus == WIN_FILE_SLOT && list_snap && settle < 2;
        if (ready) slot_panel();
        else if (!(hold_frames && hold_panel) && !keep_until_menu) slot_info1[0] = slot_info2[0] = slot_info3[0] = slot_info4[0] = 0;
        if (!ready && !hold_frames && !keep_until_menu) page_banner[0] = 0;
        file_list_ready = ready;
        if (ready) hold_frames = 0;              /* the new list is up: let it show */
    }
    if (focus == WIN_FILE_MAIN) {
        if (file_list_ready || hold_frames) snprintf(page_banner, sizeof page_banner, "L  Page %d of %d  R", cur_page, EB_SAVE_PAGES);
        /* L and R, or left and right on the D-pad or left stick (the list
         * goes up and down only; a diagonal push is moving the cursor) */
        uint16_t side = (pad & (J_UP | J_DOWN)) ? 0 : (uint16_t)(pressed & (J_LEFT | J_RIGHT));
        if ((pressed & (J_L | J_R)) || side) {
            int np = cur_page + ((pressed & (J_R | J_RIGHT)) ? 1 : -1);
            if (np < 1) np = EB_SAVE_PAGES;
            if (np > EB_SAVE_PAGES) np = 1;
            sram_flush();
            set_page(np, 1);
            if (eb_settings_save(EB_SETTINGS_FILE) != 0) eb_log("saves: could not save the page in settings");
            eb_log("saves: page %d", np);
            /* every slot "present" so the game takes the same short path
             * (slot menu, then back) whatever the old page had there */
            g_wram[WR_FILES_PRESENT] = g_wram[WR_FILES_PRESENT + 1] = g_wram[WR_FILES_PRESENT + 2] = 1;
            flip = 1; flip_wait = 0;
            memcpy(held_frame, g_frame, sizeof held_frame);
            memcpy(held_wide, g_frame_wide, sizeof held_wide);
            hold_frames = 150; hold_panel = 0;    /* at most 2.5 s, whatever happens */
            list_snap = 0;
            slot_info1[0] = slot_info2[0] = slot_info3[0] = slot_info4[0] = 0;
            snprintf(page_banner, sizeof page_banner, "L  Page %d of %d  R", cur_page, EB_SAVE_PAGES);
            return 0;
        }
        pad &= (uint16_t)~(J_L | J_R | J_LEFT | J_RIGHT);   /* L would confirm in the game's menus */
    } else if (!hold_frames && !keep_until_menu) {
        page_banner[0] = 0;
    }

    ngplus_frame();

    /* 3. the slot being played decides the item layout */
    int slot = g_wram[WR_SAVE_SLOT];
    int key = (slot >= 1 && slot <= 3) ? cur_page * 4 + slot : 0;
    if (key != slot_key) {
        slot_key = key;
        inv_slot(cur_page, key ? slot : 0, key && slot_in_use(slot));
        eb_slot_meta m;
        saves_get(cur_page, key ? slot : 0, &m);
        apply_slot(&m.rando, m.ngplus);
        refresh_game_info();
        if (key && slot_in_use(slot) && !ngp_apply) {
            /* an existing save in a New Game+ slot: its party was carried
             * over and saved, the carry file is no longer needed */
            char np[256];
            ngp_path(cur_page, slot, np, sizeof np);
            remove(np);
            pp_ngplus_done(cur_page, slot);
        }
    }
    return pad;
}

/* -------------------------------------------------------------- per frame */
static Uint64 online_frame_ticks;         /* this frame: online play's own work (for slow-frame notes) */
void hw_frame_hook(void)
{
    stack_check();
    int want_menu = 0;
    if (wide_wait > 0) wide_wait--;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (is_activity(&e)) online_activity();
        switch (e.type) {
        case SDL_QUIT: quit_requested = 1; break;
        case SDL_CONTROLLERDEVICEADDED: pad_added(e.cdevice.which); break;
        case SDL_CONTROLLERDEVICEREMOVED: pad_removed(e.cdevice.which); break;
        case SDL_KEYDOWN: {
            SDL_Scancode sc = e.key.keysym.scancode;
#ifndef __WIIU__
            if (sc == SDL_SCANCODE_F11) screen_mode_toggle();
#endif
            if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) key_pressed(KEY_ENTER, &want_menu);
            else if (sc == SDL_SCANCODE_ESCAPE) key_pressed(KEY_ESC, &want_menu);
            else if (sc == SDL_SCANCODE_BACKSPACE) key_pressed(KEY_BACKSPACE, &want_menu);
            else if (sc == SDL_SCANCODE_TAB) key_pressed(KEY_TAB, &want_menu);
            else if (sc == SDL_SCANCODE_F1) key_pressed(KEY_F1, &want_menu);
            else if (sc == SDL_SCANCODE_PAGEUP) key_pressed(KEY_PGUP, &want_menu);
            else if (sc == SDL_SCANCODE_PAGEDOWN) key_pressed(KEY_PGDN, &want_menu);
            else if (sc == SDL_SCANCODE_T && !online_chat_open() && online_can_chat() && in_game && !live_menu) online_open_chat();
            break;
        }
        case SDL_TEXTINPUT:
            if (online_chat_open()) online_text(e.text.text);
            break;
#ifdef __WIIU__
        case SDL_FINGERDOWN: touched(e.tfinger.x, e.tfinger.y); break;
#else
        case SDL_MOUSEMOTION: case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEWHEEL: sdl_mouse(&e); break;
#endif
        default: break;
        }
    }
#ifdef __WIIU__
    kbd_poll(&want_menu);
    mouse_poll();
#endif
    if (quit_requested) longjmp(exit_jmp, 1);

    static uint16_t last;
    static int combo_prev;
    uint16_t pad = read_input();
    int chat = online_chat_open();                       /* (the chat box has its own buttons) */
    int combo = menu_combo(pad);
    if (combo && !combo_prev && !live_menu && !chat) want_menu = 1;
    if (menu_after_splash) { menu_after_splash = 0; if (!live_menu && !chat) want_menu = 1; }   /* (pressed during the splash) */
    combo_prev = combo;
    {
        static int ocombo_prev, ccombo_prev;
        int oc = online_combo();
        if (oc && !ocombo_prev && !live_menu && !want_menu && in_game && !chat) { want_menu = 1; menu_at_online = 1; menu_online_why = "its button"; }
        ocombo_prev = oc;
        int cc = camera_combo();
        if (cc && !ccombo_prev && !live_menu && !want_menu && in_game && !chat && !eb_menu_active()) switch_camera();
        ccombo_prev = cc;
        {
            int req = online_take_menu_request();
            if (req && !live_menu && !want_menu && in_game) {
                want_menu = 1; menu_at_online = req;
                menu_online_why = req == 2 ? "someone asks to trade" : req == 3 ? "the trade is on" : "online (joining by address, or a player picked)";
            }
        }
    }
    if (live_menu) {
        /* online, the menu sits over the running game: the world (and
         * everyone in it) goes on, the party just stands */
        menu_step(want_menu);                  /* (F1 or Esc again: close) */
        want_menu = 0;
        pad = 0;
        if (!eb_menu_active()) { live_menu = 0; menu_end(); }
    }
    /* behind the menu the game's picture is dimmed and half hidden: drawn
     * every other frame (the game itself plays every frame, the same as
     * when its picture is drawn) */
    g_hw.skip_render = live_menu && eb_menu_active() && (g_hw.frame & 1);
    if (want_menu) {
        if (online_can_chat() || in_game) { live_menu = 1; menu_begin(MENU_OPTIONS); }   /* a save being played (online or not): the game goes on behind it */
        else open_menu_kind(MENU_OPTIONS);
        pad = 0;
    }
    if (input_hold) {
        if (read_input() == 0 && !menu_combo(0)) input_hold = 0;
        pad = 0;
    }
    if (combo) pad &= (uint16_t)~(J_SELECT | J_START);
    if (online_chat_open()) {
        /* the controllers' own buttons, as in the menu (A types, B deletes,
         * + sends); the keyboard types letters instead. The game stands. */
        uint16_t cp = read_input() & (uint16_t)(J_UP | J_DOWN | J_LEFT | J_RIGHT);
        uint32_t raw = all_pads_raw();
        if (raw & EB_PBIT(EB_PB_A)) cp |= J_A;
        if (raw & EB_PBIT(EB_PB_B)) cp |= J_B;
        if (raw & EB_PBIT(EB_PB_PLUS)) cp |= J_START;
        if (raw & EB_PBIT(EB_PB_X)) cp |= J_X;          /* the emoji */
        if (raw & EB_PBIT(EB_PB_Y)) cp |= J_Y;          /* "@Pa": a name in */
        if (raw & EB_PBIT(EB_PB_L)) cp |= J_L;          /* the typing cursor, the phrases' pages */
        if (raw & EB_PBIT(EB_PB_R)) cp |= J_R;
        if (raw & EB_PBIT(EB_PB_ZL)) cp |= EBM_ZL;      /* back through the chat, and on */
        if (raw & EB_PBIT(EB_PB_ZR)) cp |= EBM_ZR;
        online_chat_input(cp);
        pad = 0;
        if (!online_chat_open()) input_hold = 1;      /* buttons held to send or close don't reach the game */
    }
    if (in_game && !live_menu && !eb_menu_active()) pad = online_talk_input(pad);   /* A on another player: Online on them */
    if (!live_menu && !eb_menu_active()) {
        /* the right stick, up and down: back through the chat and on (in
         * the 3D views it's the camera's, unless the chat box is open) */
        int st = rstick_steps();
        if (st && (online_chat_open() || g_settings.view3d == EB_VIEW_ORIGINAL)) online_chat_stick(st);
    }
    pad = saves_frame(pad);
    snapshot_frame();
    pad = view3d_input(pad);
    inv_watch(cur_page, in_game);
    pp_frame(playing);
    pad = inv_pad(pad, in_game, g_wide_battle);
    {   /* Goods closing and opening again for a page turned: a still picture
         * of the list meanwhile, let go a few frames after it's back (the
         * picture is a frame behind the game) */
        static int after, same;
        static uint32_t last_print;
        if (inv_redrawing() && in_game && !g_wide_battle && !eb_menu_active()) {
            if (!goods_hold) {
                memcpy(held_frame, g_frame, sizeof held_frame);
                memcpy(held_wide, g_frame_wide, sizeof held_wide);
                goods_hold = 1;
            }
            after = 0; same = 0; last_print = 0;
        } else if (goods_hold) {
            /* back: once the new list has been written and finished printing
             * (more in it than when it was emptied, and no more written for
             * a few frames; or nothing changing for a while: it was there
             * already), at most two seconds on */
            int ink = inv_goods_ink(g_frame);                 /* (the written part of the list, inside the window) */
            static int least;
            if (after == 0 || ink < least) least = ink;       /* (the window as it was emptied for the new list) */
            same = (uint32_t)ink == last_print ? same + 1 : 0;
            last_print = (uint32_t)ink;
            ++after;
            if (after >= 120 || (after >= 3 && same >= 6 && ink >= least + 20) || same >= 24) {
                goods_hold = 0;
                eb_log("goods: the list shown again %d frames on (still %d, written %d, empty %d)", after, same, ink, least);
            }
        }
    }
    /* with the frame number, so tools/native/replay.py can play a session
     * back exactly (the game is deterministic given its inputs) */
    if (pad != last) { eb_log("input: %04X (frame %u)", pad, g_hw.frame); last = pad; }
    {   /* a button (or stick) moved: not away (online) */
        static uint32_t raw_was;
        static uint16_t pad_was;
        uint32_t raw = all_pads_raw();
        uint16_t now_pad = read_input();
        if (raw != raw_was || now_pad != pad_was) online_activity();
        raw_was = raw; pad_was = now_pad;
    }
    {
        static int last_margin = -1;
        if (g_wide_margin != last_margin) { eb_log("replay: wide margin %d (frame %u)", g_wide_margin, g_hw.frame); last_margin = g_wide_margin; }
    }
    g_hw.pad[0] = pad;
    audio_frame();
    Uint64 on0 = SDL_GetPerformanceCounter();
    online_frame(in_game);
    online_frame_ticks = SDL_GetPerformanceCounter() - on0;

    /* updates: look once, a few seconds in (the network connects in the
     * background at start-up) and after the logos and the splash, which
     * hold the game still (a notice shown before them came back after
     * them: twice), and say so briefly if there is one */
    {   /* once per run (not again after Restart game) */
        static int checked;
        if (!checked && g_hw.frame >= 300 && (splash_over || g_hw.frame >= 60 * 60)) { checked = 1; if (g_settings.check_updates) upd_check(); }
    }
    upd_tick();
    looks_frame(g_wide_overworld && !g_wide_indoors);
    text_options(in_game);
    rumble_frame();
    {
        static int last_state = -1;
        int sstate = upd_status()->state;
        if (sstate != last_state && sstate == UPD_INSTALLED && !eb_menu_active()) {
            snprintf(toast_text, sizeof toast_text, "%s",
#ifdef __WIIU__
                     (SYSRelaunchTitle || lu_available()) ? "Update installed: see Restart and update" :
#endif
                     "Update installed: see Exit and update");
            toast_frames = 6 * 60;
            toast_is_update = 0;
        }
        if (sstate != last_state && sstate == UPD_AVAILABLE && !eb_menu_active()) {
            if (!strcmp(upd_status()->latest, EB_VERSION_STRING))
                snprintf(toast_text, sizeof toast_text, "Launcher update: see Enhanced Options");
            else
                snprintf(toast_text, sizeof toast_text, "Update %s available: see Enhanced Options", upd_status()->latest);
            toast_frames = 6 * 60;
            toast_is_update = 1;
        }
        if (sstate != last_state) eb_log("updater: %s", upd_status_text());
        last_state = sstate;
        if (toast_frames > 0) toast_frames--;
    }
    {
        static int clock_set;
        if (!clock_set) { clock_set = 1; g_v3_clock = (uint64_t (*)(void))SDL_GetPerformanceCounter; }
    }
    Uint64 p0 = SDL_GetPerformanceCounter();
#ifndef __WIIU__
    Uint64 pw0 = pace_waited;
#endif
    if (live_menu && eb_menu_active()) {            /* the menu over the running game */
        eb_menu_draw(frame_buf, g_frame);
        present_game(frame_buf);
    } else present_game(g_frame);
    static Uint64 present_ticks;
    Uint64 present_now = SDL_GetPerformanceCounter() - p0;
    present_ticks += present_now;
#ifndef __WIIU__
    present_ticks -= pace_waited - pw0;           /* waiting for the frame's turn is not drawing */
#endif

    static Uint32 t30, t0;
    /* the slowest frame in each 10 seconds, and how many missed their turn */
    static Uint64 frame_t, worst;
    static int slow;
    {
        Uint64 tn = SDL_GetPerformanceCounter();
        if (frame_t && !perf_reset) {
            Uint64 d = tn - frame_t, hz = SDL_GetPerformanceFrequency();
            if (d > worst) worst = d;
            if (d > hz / 55) slow++;
            static Uint32 noted;                   /* a frame a tenth of a second long: where it went (now and then) */
            if (d > hz / 10 && SDL_GetTicks() - noted > 5000) {
                noted = SDL_GetTicks();
                eb_log("perf: a slow frame, %.0f ms: to the screens %.1f ms, online %.1f ms, the rest the game",
                       d * 1000.0 / hz, present_now * 1000.0 / hz, online_frame_ticks * 1000.0 / hz);
            }
        }
        frame_t = tn;
    }
    if (perf_reset) { t30 = t0 = 0; perf_reset = 0; g_v3_ticks = 0; present_ticks = 0; memset(hw_ticks, 0, sizeof hw_ticks); g_ppu_ticks = 0; g_spc_ticks = 0; worst = 0; slow = 0; }   /* time in the menu is not game time */
    if ((g_hw.frame % 30) == 0) {
        Uint32 now = SDL_GetTicks();
        if (t30 && now > t30) fps_now = 30000.0 / (now - t30);
        t30 = now;
    }
    if ((g_hw.frame % 60) == 0) {
        sram_flush();
        Uint32 now = SDL_GetTicks();
        if (t0 && (g_hw.frame % 600) == 0) {
            /* where a frame's time goes, as an average: the 3D view and the
             * picture going to the screens; the rest is the game itself and
             * its 2D picture */
            double f = (double)SDL_GetPerformanceFrequency() * 600.0 / 1000.0;
            if (g_v3_ticks) eb_log("perf: %.1f fps (a frame: 3D view %.1f ms, to the screens %.1f ms, of %.1f ms)", 600000.0 / (now - t0), g_v3_ticks / f, present_ticks / f, (now - t0) / 600.0);
            else eb_log("perf: %.1f fps (a frame: to the screens %.1f ms, of %.1f ms)", 600000.0 / (now - t0), present_ticks / f, (now - t0) / 600.0);
            eb_log("perf: the 2D picture %.1f ms a frame, the sound chip %.1f ms; slowest frame %.1f ms, %d frames slower than 55 fps",
                   g_ppu_ticks / f, g_spc_ticks / f, worst * 1000.0 / (double)SDL_GetPerformanceFrequency(), slow);
            if (hw_ticks[0]) eb_log("perf: to the screens with the GPU: drawing %.1f ms, overlay %.1f ms, GamePad %.1f ms, flip %.1f ms",
                                    hw_ticks[0] / f, hw_ticks[1] / f, hw_ticks[2] / f, hw_ticks[3] / f);
        }
        if ((g_hw.frame % 600) == 0) { t0 = now; g_v3_ticks = 0; present_ticks = 0; memset(hw_ticks, 0, sizeof hw_ticks); g_ppu_ticks = 0; g_spc_ticks = 0; worst = 0; slow = 0; }
    }
}

/* ------------------------------------------------------------- log writer */
/* Writing to the SD card can take many milliseconds; a background thread
 * does it so the game never waits on it (a frame that waits is a dropped
 * frame, and the music slows to cover it). */
static SDL_mutex *log_mx[2];
static volatile int log_run;              /* set and cleared by the game thread only */
static void log_lock(int w) { SDL_LockMutex(log_mx[w]); }
static void log_unlock(int w) { SDL_UnlockMutex(log_mx[w]); }
static void log_writer_loop(void) { while (log_run) { eb_log_write_pending(); SDL_Delay(200); } }
#ifdef __WIIU__
/* The engine's code lives in the codegen area, which only the app's own
 * core may run code from. SDL starts threads on any core (one crashed on
 * core 0), so this thread is made with coreinit, pinned to our core. */
extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));
#define LOG_STACK (64u << 10)
#define OSTHREAD_SIZE 0x6A0
static uint8_t *log_thread_mem;
static void *log_os_thread;
static int (*os_join)(void *thread, int *result);
static int log_writer_os(int argc, const char **argv) { (void)argc; (void)argv; log_writer_loop(); return 0; }
static int log_thread_create(void)
{
    void *ci = NULL;
    int (*create)(void *, int (*)(int, const char **), int, const char **, void *, uint32_t, int32_t, uint8_t) = NULL;
    int (*resume)(void *) = NULL;
    uint32_t (*core_id)(void) = NULL;
    void *(*cur)(void) = NULL;
    int32_t (*prio)(void *) = NULL;
    if (!OSDynLoad_Acquire || !OSDynLoad_FindExport || OSDynLoad_Acquire("coreinit.rpl", &ci) != 0 || !ci) return 0;
    OSDynLoad_FindExport(ci, 0, "OSCreateThread", (void **)&create);
    OSDynLoad_FindExport(ci, 0, "OSResumeThread", (void **)&resume);
    OSDynLoad_FindExport(ci, 0, "OSJoinThread", (void **)&os_join);
    OSDynLoad_FindExport(ci, 0, "OSGetCoreId", (void **)&core_id);
    OSDynLoad_FindExport(ci, 0, "OSGetCurrentThread", (void **)&cur);
    OSDynLoad_FindExport(ci, 0, "OSGetThreadPriority", (void **)&prio);
    if (!create || !resume || !os_join || !core_id || !cur || !prio) return 0;
    log_thread_mem = malloc(OSTHREAD_SIZE + LOG_STACK + 64);
    if (!log_thread_mem) return 0;
    uint8_t *th = (uint8_t *)(((uintptr_t)log_thread_mem + 15) & ~(uintptr_t)15);
    memset(th, 0, OSTHREAD_SIZE);
    uint8_t *stack_top = (uint8_t *)(((uintptr_t)th + OSTHREAD_SIZE + LOG_STACK) & ~(uintptr_t)15);
    int32_t p = prio(cur()) + 1;                  /* a little below the game */
    if (p > 31) p = 31;
    uint8_t affinity = (uint8_t)(1u << core_id());  /* OS_THREAD_ATTRIB_AFFINITY_CPUn */
    if (!create(th, log_writer_os, 0, NULL, stack_top, LOG_STACK, p, affinity)) { free(log_thread_mem); log_thread_mem = NULL; return 0; }
    log_os_thread = th;
    resume(th);
    return 1;
}
static void log_thread_join(void)
{
    int r;
    os_join(log_os_thread, &r);
    log_os_thread = NULL;
    free(log_thread_mem);
    log_thread_mem = NULL;
}
#else
static SDL_Thread *log_thr;
static int log_writer_sdl(void *u) { (void)u; log_writer_loop(); return 0; }
static int log_thread_create(void) { log_thr = SDL_CreateThread(log_writer_sdl, "log writer", NULL); return log_thr != NULL; }
static void log_thread_join(void) { SDL_WaitThread(log_thr, NULL); log_thr = NULL; }
#endif
static int log_thread_on;
static void log_writer_start(void)
{
    log_mx[0] = SDL_CreateMutex();
    log_mx[1] = SDL_CreateMutex();
    if (!log_mx[0] || !log_mx[1]) return;
    log_run = 1;
    eb_log_set_async(log_lock, log_unlock);
    log_thread_on = log_thread_create();
    if (!log_thread_on) { log_run = 0; eb_log_set_async(NULL, NULL); eb_log("log: no writer thread, writing directly"); }
}
static void log_writer_stop(void)
{
    if (!log_thread_on) return;
    log_run = 0;
    log_thread_join();
    log_thread_on = 0;
    eb_log_write_pending();
    eb_log_set_async(NULL, NULL);
}

/* ------------------------------------------------------------- 3D view */
/* Third and first person look around freely with the right stick, and
 * walking follows the view. Characters seen from a turned camera show the
 * side they turn to it (view3d.c draws them from the ROM). */
#define WR_LEADER_DIR (0x97F5 + 138)             /* GAME_STATE::leader_direction, 0 = up, clockwise */
/* atan2 without the maths library (launcher 3 has none): ~0.005 rad */
static float v_atan2(float y, float x)
{
    const float PI = 3.14159265f;
    float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (ax < 1e-9f && ay < 1e-9f) return 0;
    float a = ax > ay ? ay / ax : ax / ay, s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = PI / 2 - r;
    if (x < 0) r = PI - r;
    return y < 0 ? -r : r;
}

/* square root without the maths library (launcher 3 has none) */
static float v_sqrt(float v)
{
    if (v <= 0) return 0;
    float r = v > 1 ? v : 1;
    for (int i = 0; i < 12; i++) r = 0.5f * (r + v / r);
    return r;
}

/* the right stick (or , . and PgUp PgDn on a keyboard), -1..1 each way.
 * A round dead zone, with the stick's travel past it used in full (no jump
 * at its edge); a push close to straight sideways turns only and close to
 * straight up or down tilts only (a thumb's wobble), anything between does
 * both (free look); and a gentle curve: small pushes for fine aiming, a full
 * push turns fast */
static void view3d_look_input(float *turn, float *tilt)
{
    float tx = 0, ty = 0;
    if (online_chat_open()) { *turn = *tilt = 0; return; }      /* (the right stick and Page Up/Down: the chat's then) */
    const float DZ = 0.16f;
    for (int i = 0; i < MAX_PADS; i++) {
        if (!pads[i]) continue;
        float x = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f;
        float y = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
        float m = v_sqrt(x * x + y * y);
        if (m < DZ) continue;                                    /* dead zone */
        float k = (m > 1 ? 1 : m - DZ) / (1 - DZ) / m;
        x *= k; y *= k;
        float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        if (ay < ax * 0.25f) y = 0;                              /* nearly straight sideways: turn only */
        else if (ax < ay * 0.25f) x = 0;                         /* nearly straight up or down: tilt only */
        tx = x; ty = y;
    }
    if (key_held(SDL_SCANCODE_COMMA)) tx = -1;
    if (key_held(SDL_SCANCODE_PERIOD)) tx = 1;
    if (key_held(SDL_SCANCODE_PAGEUP)) ty = -1;
    if (key_held(SDL_SCANCODE_PAGEDOWN)) ty = 1;
    float ax = tx < 0 ? -tx : tx, ay = ty < 0 ? -ty : ty;
    *turn = tx * (0.35f + 0.65f * ax);                           /* between straight and squared */
    *tilt = ty * (0.35f + 0.65f * ay);
}

/* Third and first person look around freely: the right stick turns the view
 * and tilts it up and down, at any angle. Walking follows the view: the left
 * stick or the D-pad pushes relative to where you look, and never turns the
 * camera (frontend/walk3d.c). */
static void v3_note(const char *line) { eb_log("%s", line); }

static uint16_t view3d_input(uint16_t pad)
{
    static const uint16_t dir_bits[8] = { J_UP, J_UP | J_RIGHT, J_RIGHT, J_DOWN | J_RIGHT, J_DOWN, J_DOWN | J_LEFT, J_LEFT, J_UP | J_LEFT };
    static int was_first = -1, away = 1000;
    static float yaw, pitch;
    static eb_walk_state walk = { -1, -1, -1, -1, -1 };
    const float PI4 = 0.785398163f, TWO_PI = 6.28318531f;
    static const int runtime_mode[EB_VIEW_COUNT] = { 0, 2, 3 };   /* Original, Third person, First person */
    int view = g_settings.view3d >= 0 && g_settings.view3d < EB_VIEW_COUNT ? g_settings.view3d : 0;
    g_v3_mode = runtime_mode[view];
    int first = view == EB_VIEW_FIRST, free_look = view != EB_VIEW_ORIGINAL;
    /* start level, facing Ness's way at first: when the view is turned on
     * or changed, and when the map comes back after a while away (a save
     * loaded, a battle); then the 3D view turns it to a right angle with
     * room for the camera (as it does by itself after a door) */
    away = g_v3_ready ? 0 : away + 1;
    if (free_look && (was_first != view || away > 20)) {
        yaw = (g_wram[WR_LEADER_DIR] & 7) * PI4;
        pitch = 0;
        eb_walk3d_reset(&walk);
        g_v3_pick_heading = 1;                                  /* the 3D view picks a right angle with room for the camera */
    }
    /* the 3D view chose a heading (after a door, a battle, a load): take
     * it. A push held through the door keeps Ness going the same way until
     * it is let go, though "up" now points elsewhere (walk3d.c) */
    if (g_v3_heading_picked) {
        g_v3_heading_picked = 0;
        if (free_look) {
            yaw = g_v3_yaw;
            eb_walk3d_new_heading(&walk);
        }
    }
    was_first = view;
    g_v3_face = -1;
    g_v3_smooth = g_settings.v3_smooth;
    g_v3_shadows = g_settings.v3_shadows;
    g_v3_note = v3_note;
    /* the graphics chip draws the 3D world, unless the player chose the CPU
     * or it cannot be used (then the CPU, as before) */
    g_v3_backend = (view != EB_VIEW_ORIGINAL && g_settings.renderer == 1 && !gpu_failed) ? gpu_v3_backend(ren) : NULL;
    g_v3_hw = g_v3_backend != NULL;
    if (!free_look) { g_v3_pitch = 0; g_v3_yaw = 0; return pad; }

    int walking = g_wide_overworld && !eb_menu_active() && wram16(WR_FOCUS_WINDOW) == 0xFFFF;
    float turn = 0;
    if (walking) {
        float tilt;
        view3d_look_input(&turn, &tilt);
        yaw += turn * 0.075f;                                   /* full stick: about 0.7 of a turn a second */
        pitch += tilt * 0.022f;
        float up = first ? -0.45f : -0.30f, down = first ? 0.60f : 0.40f;   /* first person: 15 up, 45 down */
        if (pitch < up) pitch = up;
        if (pitch > down) pitch = down;
    }
    while (yaw >= TWO_PI) yaw -= TWO_PI;
    while (yaw < 0) yaw += TWO_PI;
    g_v3_yaw = yaw;
    g_v3_pitch = pitch;

    /* walking (no window open): the direction, relative to the view. Not in
     * a story scene where the game moves its own camera (an officer leading
     * you, say): the game takes no walking then, and Ness keeps his own way */
    if (!walking || g_v3_scripted) { eb_walk3d(&walk, &yaw, turn != 0, -1, NULL); g_v3_yaw = yaw; return pad; }
    float rel = -1;                                             /* radians clockwise from straight ahead */
    if (g_settings.stick_moves) {
        for (int i = 0; i < MAX_PADS && rel < 0; i++) {
            if (!pads[i]) continue;
            float x = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
            float y = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
            if (x * x + y * y < 0.37f * 0.37f) continue;
            rel = v_atan2(x, -y);                               /* 0 = up, clockwise */
            if (rel < 0) rel += TWO_PI;
        }
    }
    if (rel < 0) {                                              /* the D-pad (or keys): eight ways */
        uint16_t dirs = pad & (J_UP | J_DOWN | J_LEFT | J_RIGHT);
        for (int i = 0; i < 8; i++) if (dirs == dir_bits[i]) rel = i * PI4;
    }
    int face;
    int dir = eb_walk3d(&walk, &yaw, turn != 0, rel, &face);
    g_v3_yaw = yaw;
    if (dir < 0) return pad;
    g_v3_face = face;                                           /* Ness faces where you push, as seen from the camera */
    return (uint16_t)((pad & ~(J_UP | J_DOWN | J_LEFT | J_RIGHT)) | dir_bits[dir & 7]);
}

/* ----------------------------------------------------------------- audio */
/* The native sound chip produces 32 kHz stereo. Each frame we resample it
 * to the device rate and queue it. The resampling ratio is nudged by how
 * full the queue is, so small clock differences (the game runs at 60.1 Hz,
 * the TV at 60 Hz) never cause gaps or a growing delay. */
static SDL_AudioDeviceID audio_dev;
static int audio_rate = 48000;
static double rs_pos;                    /* fractional read position */
static int16_t rs_last[2];

static void audio_open(void)
{
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = 48000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (audio_dev) {
        audio_rate = have.freq;
        SDL_PauseAudioDevice(audio_dev, 0);
        eb_log("audio: open (%d Hz)", have.freq);
    } else {
        eb_log("audio: unavailable (%s)", SDL_GetError());
    }
}

/* the sound chip plays the game's sound (Sound: Played by) */
static int snd_chip;
static int sound_chip_frame(void)
{
    int want = g_settings.sound_engine == 1;
    if (want && !snd_chip) {
        static int said;
        const hws_backend *b = (const hws_backend *)hwsnd_backend();
        if (b) {
            g_hws = b; g_dsp_hw = 1; snd_chip = 1;
            eb_log("sound: played by the sound chip");
        } else if (!said) { said = 1; eb_log("sound: the sound chip cannot be used, the CPU plays it"); }
    } else if (!want && snd_chip) {
        dsp_hw_stop();
        g_dsp_hw = 0; g_hws = NULL; snd_chip = 0;
        hwsnd_release();
        audio_settle = 30;
        eb_log("sound: played by the CPU");
    }
    if (!snd_chip) return 0;
    int vol = g_settings.volume;
    dsp_hw_frame(vol >= 10 ? 256 : vol * vol * 256 / 100);
    if ((g_hw.frame % 3600) == 0) { char st[128]; dsp_hw_stats(st, sizeof st); eb_log("sound chip: %s", st); }
    return 1;
}

static void audio_frame(void)
{
    static int16_t in[4096 * 2];
    static int16_t out[8192 * 2];
    if (sound_chip_frame()) { hw_audio_read(in, 4096); return; }   /* (nothing is mixed: nothing to queue) */
    size_t n = hw_audio_read(in, 4096);
    if (!audio_dev || n == 0) return;

    Uint32 queued = SDL_GetQueuedAudioSize(audio_dev) / 4;       /* frames */
    /* Keep ~80 ms queued. If the game falls a little behind (a slow frame),
     * the queue shrinks and playback is slowed by up to 1.5% to bridge it,
     * smoothly, instead of running dry and crackling. (More than that is
     * heard as the music going flat.) */
    Uint32 target = (Uint32)(audio_rate / 12);
    static double adjust_s = 1.0;
    double want = 1.0 + 0.015 * ((double)target - (double)queued) / (double)target;
    if (want < 0.985) want = 0.985;
    if (want > 1.015) want = 1.015;
    adjust_s += (want - adjust_s) * 0.1;                          /* glide, no sudden pitch jumps */
    double adjust = adjust_s;
    double step = (double)DSP_RATE / (double)audio_rate / adjust;   /* input frames per output frame */

    size_t o = 0;
    while (rs_pos < (double)n && o < 8192) {
        size_t i = (size_t)rs_pos;
        double f = rs_pos - (double)i;
        const int16_t *p0 = i == 0 ? rs_last : &in[(i - 1) * 2];
        const int16_t *p1 = &in[i * 2];
        out[o * 2] = (int16_t)(p0[0] + (p1[0] - p0[0]) * f);
        out[o * 2 + 1] = (int16_t)(p0[1] + (p1[1] - p0[1]) * f);
        o++;
        rs_pos += step;
    }
    rs_pos -= (double)n;
    int vol = g_settings.volume;
    if (vol < 10) {
        int gain = vol * vol * 256 / 100;          /* gentle curve: 50% sounds like half */
        for (size_t k = 0; k < o * 2; k++) out[k] = (int16_t)(out[k] * gain >> 8);
    }
    rs_last[0] = in[(n - 1) * 2];
    rs_last[1] = in[(n - 1) * 2 + 1];
    if (queued > (Uint32)audio_rate / 3) SDL_ClearQueuedAudio(audio_dev);   /* far too much queued (after a pause): resync */
    if (audio_settle > 0) audio_settle--;
    else if (queued < 64 && g_hw.frame > 120) {      /* empty at start-up and after a pause is normal */
        static Uint32 underruns;
        if ((++underruns & 63) == 1) eb_log("audio: buffer ran dry (%u times)", underruns);
    }
    SDL_QueueAudio(audio_dev, out, (Uint32)(o * 4));
}

/* ------------------------------------------------------------------ main */
/* Engine entry. On Wii U the launcher loads this engine and the game code
 * as modules and calls it; elsewhere main() below calls it directly. */
/* The ROM: rom/earthbound.sfc, or else the first .sfc/.smc in rom/ (players
 * may keep whatever name their file has). */
static FILE *open_rom(char *path, size_t cap)
{
    snprintf(path, cap, "%s", EB_ROM_FILE);
    FILE *f = fopen(path, "rb");
    if (f) return f;
    DIR *d = opendir(EB_DATA_ROOT "/rom");
    if (!d) return NULL;
    struct dirent *e;
    while (!f && (e = readdir(d))) {
        size_t l = strlen(e->d_name);
        const char *x = l > 4 ? e->d_name + l - 4 : "";
        if (strcmp(x, ".sfc") && strcmp(x, ".SFC") && strcmp(x, ".smc") && strcmp(x, ".SMC")) continue;
        snprintf(path, cap, "%s/rom/%s", EB_DATA_ROOT, e->d_name);
        f = fopen(path, "rb");
    }
    closedir(d);
    return f;
}

const uint32_t eb_engine_abi = EB_ABI_HASH;   /* checked against the game code */
int eb_launcher_version;                      /* set by the Wii U launcher, 0 if built in */

/* How deep the game's nested calls go on the native stack: logged in
 * steps, so a deep spot shows up in the log. */
static uintptr_t stack_base;
static void stack_check(void)
{
    static uintptr_t deepest;
    char here;
    uintptr_t d = stack_base > (uintptr_t)&here ? stack_base - (uintptr_t)&here : 0;
    if (stack_base && d > deepest + 16 * 1024) {
        deepest = d;
        eb_log("stack: %u KB in use (frame %u)", (unsigned)(d / 1024), g_hw.frame);
    }
}

static int engine_body(int argc, char **argv);

#ifdef __WIIU__
/* The game's code nests native calls deeply during scripted scenes (its
 * own stack tricks become nested calls). The app's thread stack is small,
 * and running past it overwrote memory next to it: the picture filled with
 * junk tiles in story transitions (e.g. Mum sending Ness to bed). So the
 * engine runs on its own 4 MB stack, through coreinit's fibers. */
extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));
#define ENGINE_STACK (4u << 20)
static int fiber_argc, fiber_rc;
static unsigned app_stack_kb;
static char **fiber_argv;
static int32_t engine_fiber(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    (void)a; (void)b; (void)c; (void)d;
    on_fiber = 1;
    fiber_rc = engine_body(fiber_argc, fiber_argv);
    return fiber_rc;
}
#endif

int eb_engine_main(int argc, char **argv)
{
#ifdef __WIIU__
    void *coreinit = NULL;
    /* OSSwitchFiberEx: the same as OSSwitchFiber, with arguments; the Cemu
     * emulator has only this one */
    int32_t (*switch_fiber)(uint32_t, uint32_t, uint32_t, uint32_t, int32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t), void *) = NULL;
    if (OSDynLoad_Acquire && OSDynLoad_FindExport && OSDynLoad_Acquire("coreinit.rpl", &coreinit) == 0 && coreinit)
        OSDynLoad_FindExport(coreinit, 0, "OSSwitchFiberEx", (void **)&switch_fiber);
    {   /* the app thread's own stack, for the log (OSThread: stackStart at
         * 0x394, stackEnd at 0x398, from wut) */
        void *(*cur_thread)(void) = NULL;
        if (coreinit) OSDynLoad_FindExport(coreinit, 0, "OSGetCurrentThread", (void **)&cur_thread);
        const uint8_t *t = cur_thread ? cur_thread() : NULL;
        if (t) {
            uint32_t start, end;
            memcpy(&start, t + 0x394, 4);
            memcpy(&end, t + 0x398, 4);
            app_stack_kb = start > end ? (start - end) / 1024 : (end - start) / 1024;
        }
    }
    uint8_t *stack = switch_fiber ? malloc(ENGINE_STACK + 64) : NULL;   /* malloc: every launcher has it */
    if (stack) {
        fiber_argc = argc; fiber_argv = argv;
        uintptr_t top = ((uintptr_t)stack + ENGINE_STACK) & ~(uintptr_t)63;
        switch_fiber(0, 0, 0, 0, engine_fiber, (void *)top);
        free(stack);
        return fiber_rc;
    }
#endif
    return engine_body(argc, argv);
}

static int engine_body(int argc, char **argv)
{
    (void)argc; (void)argv;
    {
        char here;
        stack_base = (uintptr_t)&here;
    }
#ifndef __WIIU__
    {   /* PC: everything (rom/, saves/, logs/) lives next to the program */
        char *base = SDL_GetBasePath();
        if (base) { if (chdir(base) != 0) { /* keep the current folder */ } SDL_free(base); }
    }
#endif
    eb_log_init();
    eb_log("native build: translated game code, no emulation");
#ifdef __WIIU__
    eb_log("stack: %s (the app thread has %u KB)", on_fiber ? "4 MB of its own" : "the app thread's", app_stack_kb);
#ifdef __WIIU__
    {   /* which core and priority the game runs at (other threads, the network's, must not crowd it) */
        void *ci = NULL;
        uint32_t (*core_id)(void) = NULL;
        void *(*cur)(void) = NULL;
        int32_t (*prio)(void *) = NULL;
        if (OSDynLoad_Acquire && OSDynLoad_FindExport && OSDynLoad_Acquire("coreinit.rpl", &ci) == 0 && ci) {
            OSDynLoad_FindExport(ci, 0, "OSGetCoreId", (void **)&core_id);
            OSDynLoad_FindExport(ci, 0, "OSGetCurrentThread", (void **)&cur);
            OSDynLoad_FindExport(ci, 0, "OSGetThreadPriority", (void **)&prio);
            if (core_id && cur && prio) eb_log("threads: the game runs on core %u at priority %d", (unsigned)core_id(), (int)prio(cur()));
        }
    }
#endif
#endif
    if (eb_launcher_version)
        eb_log("modules: engine + game code (built %s), launcher v%d", g_game ? g_game->built : "?", eb_launcher_version);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        eb_log("SDL_Init failed: %s", SDL_GetError());
        eb_log_shutdown();
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
#ifdef __WIIU__
    {
        SDL_DisplayMode dm;
        if (SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.w > 0 && dm.h > 0) { out_w = dm.w; out_h = dm.h; }
    }
#endif
    Uint32 win_flags = SDL_WINDOW_RESIZABLE;
#ifdef __WIIU__
    {   /* the GamePad gets its own picture, so it can keep the original 2D
         * view while the TV shows 3D; the setting takes effect at once */
        {
            win_drc = SDL_CreateWindow("EarthBound Enhanced (GamePad)", 0, 0, 854, 480,
                                       SDL_WINDOW_WIIU_GAMEPAD_ONLY | SDL_WINDOW_WIIU_PREVENT_SWAP);
            ren_drc = win_drc ? SDL_CreateRenderer(win_drc, -1, SDL_RENDERER_ACCELERATED) : NULL;
            if (ren_drc) {
                tex_drc = stream_tex(ren_drc, 256, 224, 0);
                tex_drc_wide = stream_tex(ren_drc, EB_WIDE_W, 224, 0);
                tex_drc_l = stream_tex(ren_drc, 256, 224, 1);
                tex_drc_wide_l = stream_tex(ren_drc, EB_WIDE_W, 224, 1);
                drc_set[0][0] = tex_drc; drc_set[2][0] = tex_drc_wide; drc_set[1][0] = tex_drc_l; drc_set[3][0] = tex_drc_wide_l;
                for (int i = 1; i < 3; i++) {
                    drc_set[0][i] = stream_tex(ren_drc, 256, 224, 0);
                    drc_set[2][i] = stream_tex(ren_drc, EB_WIDE_W, 224, 0);
                    drc_set[1][i] = stream_tex(ren_drc, 256, 224, 1);
                    drc_set[3][i] = stream_tex(ren_drc, EB_WIDE_W, 224, 1);
                }
                win_flags |= SDL_WINDOW_WIIU_TV_ONLY;
                eb_log("video: separate GamePad picture");
            } else {
                eb_log("video: no separate GamePad picture (%s)", SDL_GetError());
                if (win_drc) SDL_DestroyWindow(win_drc);
                win_drc = NULL;
            }
        }
    }
#endif
    win = SDL_CreateWindow("EarthBound Enhanced", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, out_w, out_h, win_flags);
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);   /* no graphics driver: still play */
    if (!ren) { eb_log("renderer failed: %s", SDL_GetError()); SDL_Quit(); eb_log_shutdown(); return 1; }
    SDL_GetRendererOutputSize(ren, &out_w, &out_h);
    eb_log("video: output %dx%d", out_w, out_h);
    {
        char info[64];
        snprintf(info, sizeof info, "Picture output: %d x %d", out_w, out_h);
        eb_menu_set_info(info);
    }
    if (eb_settings_load(EB_SETTINGS_FILE)) eb_log("settings: loaded %s", EB_SETTINGS_FILE);
#ifdef EB_OLD_DATA_ROOT
    else if (eb_settings_load(EB_OLD_DATA_ROOT "/settings.ini")) eb_log("settings: from the old earthbound-wiiu folder");
#endif
    else eb_log("settings: defaults (no %s yet)", EB_SETTINGS_FILE);
    log_saving = g_settings.save_logs;
    eb_log_start_file(log_saving);
    log_writer_start();
    lu_cleanup();
#ifdef __WIIU__
    eb_menu_set_can_relaunch(SYSRelaunchTitle != NULL || lu_available());
    eb_menu_set_hw_tests(gpu_test_from_menu, hwsnd_self_test);
#endif
    make_textures();
    g_wide_margin = g_settings.picture_size == EB_SIZE_WIDE ? EB_WIDE_MARGIN : 0;
    audio_open();

    uint8_t *rom = NULL;
    char rom_path[512];
    FILE *f = open_rom(rom_path, sizeof rom_path);
    long n = 0;
    if (f) { fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); }
    if (f && n > 0 && n < 8 * 1024 * 1024 && (rom = malloc((size_t)n)) && fread(rom, 1, (size_t)n, f) == (size_t)n) {
        fclose(f);
        eb_rom_info info;
        if (eb_rom_identify(rom, (size_t)n, &info)) {
            eb_log("ROM: verified");
            if (!eb_menu_init(rom + info.offset, info.size)) eb_log("menu: font not found");
            online_init(EB_VERSION_STRING);
            rematch_init();
            pp_init();                                 /* (after rematch_init: both hear about the saves) */
            g_eb_logos_done = splash_run;
            int self_built = 0;
            if (!g_game) {
                /* no game.elf (or an older one): make the game code from the ROM now */
                memset(frame_buf, 0, sizeof frame_buf);
                const char *msg = "Preparing EarthBound...";
                eb_draw_text(frame_buf, (256 - eb_text_width(msg)) / 2, 104, msg, 0xFFFF);
                for (int i = 0; i < 2; i++) present(frame_buf, 256);
                if (eb_selfbuild(rom + info.offset, info.size) == 0) self_built = 1;
                else {
                    memset(frame_buf, 0, sizeof frame_buf);
                    const char *e1 = "Couldn't prepare the game code.";
                    const char *e2 = eb_selfbuild_possible() ? "See logs/latest.log" : "Copy the launcher from the latest Wii U ZIP.";
                    eb_draw_text(frame_buf, (256 - eb_text_width(e1)) / 2, 96, e1, 0xFFFF);
                    eb_draw_text(frame_buf, (256 - eb_text_width(e2)) / 2, 112, e2, 0xFFFF);
                    for (int i = 0; i < 600 && !quit_requested; i++) {
                        SDL_Event e;
                        while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT) quit_requested = 1;
                        present(frame_buf, 256);
                    }
                    goto no_game;
                }
            }
            /* code built here always fits the engine, so any engine update applies */
            upd_init(EB_VERSION_STRING, self_built ? 0 : (g_game ? g_game->abi : 0), eb_launcher_version);
            for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) pad_added(i);
            /* the image the game reads: the ROM, then the longer
             * experience table for levels past 99 (levels.h) */
            {
                uint8_t *img = eb_levels_rom_image(rom + info.offset, info.size);
                if (img) { orig_rom = img; orig_img_len = EB_ROM_IMAGE_LEN; }
                else if (info.size == EB_ROM_LEN) {
                    eb_log("levels: ERROR no memory for the game's ROM image");
                    goto no_game;
                } else { orig_rom = rom + info.offset; orig_img_len = info.size; }
            }
            orig_len = info.size;
#ifdef EB_DEV_TESTS
            {   /* development builds only: EB_DEV_PATCH="offset=bytes;..." (hex) changes the
                 * game's data in memory after the ROM was checked, to set up a test (a
                 * line of text that adds party members, say) */
                const char *pp = getenv("EB_DEV_PATCH");
                while (pp && *pp) {
                    unsigned long off = strtoul(pp, (char **)&pp, 16);
                    if (*pp++ != '=') break;
                    while (pp[0] && pp[1] && pp[0] != ';' && off < orig_img_len) {
                        unsigned v; sscanf(pp, "%2x", &v);
                        ((uint8_t *)orig_rom)[off++] = (uint8_t)v; pp += 2;
                    }
                    if (*pp == ';') pp++;
                    eb_log("dev: ROM patched up to %lX", off);
                }
            }
#endif
            {
                int moved = saves_init();
                if (moved) eb_log("saves: %d randomizer profile(s) from 0.4.23 are now save pages", moved);
            }
            set_page(g_settings.save_page >= 1 && g_settings.save_page <= EB_SAVE_PAGES ? g_settings.save_page : 1, 0);
            hw_reset(orig_rom);
            slot_reset();
            sram_load();
            replay_mark_start();
            for (;;) {
                int why = setjmp(exit_jmp);
                if (why == 0) hw_run();
                if (why == JMP_RESTART) {          /* from power-on, saves kept */
                    save_locked = 0;               /* (Save when closing: as set again; it saved first) */
                    snapshot_forget();
                    sram_flush();
                    if (audio_dev) SDL_ClearQueuedAudio(audio_dev);
                    hw_reset(orig_rom);
                    slot_reset();
                    sram_load();
                    replay_mark_start();
                    input_hold = 1;
                    perf_reset = 1;
                    if (!keep_toast) toast_frames = 0;
                    keep_toast = 0;
                    continue;
                }
                rumble_stop_check(1);
                if (why == JMP_QUIT) save_on_leave("closing");
                eb_log("leaving game (%s) after %u frames", why == JMP_QUIT ? "quit" : "error", g_hw.frame);
                break;
            }
            online_shutdown();                    /* the others are told */
            sram_flush();
        } else {
            eb_log("ROM is not EarthBound (USA): %s", rom_path);
#ifndef __WIIU__
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "EarthBound Enhanced",
                "The file in the \"rom\" folder is not EarthBound (USA). Please use your own EarthBound (USA) ROM.", win);
#endif
        }
no_game:;
    } else {
        if (f) fclose(f);
        eb_log("ROM not found: put your EarthBound (USA) ROM in the rom folder (%s/rom/)", EB_DATA_ROOT);
#ifndef __WIIU__
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "EarthBound Enhanced",
            "Put your EarthBound (USA) ROM in the \"rom\" folder next to this program (any name ending in .sfc), then start the game again.", win);
#endif
    }

    if (!system_exit) lu_apply(0);   /* closed from HOME: a waiting launcher still goes in */
    if (system_exit) {
        /* Exit / restart asked the system to close the app: keep answering
         * it (SDL does, while polling) until it says we may go */
        Uint32 t0 = SDL_GetTicks();
        int done = 0;
        while (!done && SDL_GetTicks() - t0 < 10000) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT) done = 1;
            SDL_RenderClear(ren);
            SDL_RenderPresent(ren);
        }
        eb_log("closing: %s", done ? "the system is ready" : "timed out waiting for the system");
    }
    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    for (int i = 0; i < MAX_PADS; i++) if (pads[i]) SDL_GameControllerClose(pads[i]);
    if (tex_scan) SDL_DestroyTexture(tex_scan);
    if (tex_glow) SDL_DestroyTexture(tex_glow);
    if (tex_wide) SDL_DestroyTexture(tex_wide);
    for (int v = 0; v < 4; v++) for (int i = 1; i < 3; i++) if (pic_set[v][i]) SDL_DestroyTexture(pic_set[v][i]);
    if (tex_sharp_wide) SDL_DestroyTexture(tex_sharp_wide);
    if (tex_sharp) SDL_DestroyTexture(tex_sharp);
    if (tex_drc) SDL_DestroyTexture(tex_drc);
    if (tex_drc_wide) SDL_DestroyTexture(tex_drc_wide);
    if (tex_drc_l) SDL_DestroyTexture(tex_drc_l);
    if (tex_drc_wide_l) SDL_DestroyTexture(tex_drc_wide_l);
    for (int v = 0; v < 4; v++) for (int i = 1; i < 3; i++) if (drc_set[v][i]) SDL_DestroyTexture(drc_set[v][i]);
    for (int i = 0; i < NOVER; i++) if (tex_over_set[i]) SDL_DestroyTexture(tex_over_set[i]);
    for (int p = 0; p < FX_PASSES; p++) for (int i = 0; i < NOVER; i++) if (tex_fx_set[p][i]) SDL_DestroyTexture(tex_fx_set[p][i]);
    if (tex_l) SDL_DestroyTexture(tex_l);
    if (tex_wide_l) SDL_DestroyTexture(tex_wide_l);
    if (tex_filt_l) SDL_DestroyTexture(tex_filt_l);
    if (ren_drc) SDL_DestroyRenderer(ren_drc);
    if (win_drc) SDL_DestroyWindow(win_drc);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    log_writer_stop();
    eb_log_shutdown();
    SDL_Quit();
    free(rom);
    return 0;
}

#ifndef EB_ENGINE_MODULE
int main(int argc, char **argv)
{
    return eb_engine_main(argc, argv);
}
#endif
