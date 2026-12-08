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
#include "updater.h"
#include "selfbuild.h"
#include "selfupdate.h"
#include "dsp.h"
#include "platform.h"
#include "rominfo.h"
#include "profiles.h"
#include "randomizer.h"
#include "version.h"

#include <SDL.h>

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
static int sharp_factor = 3;
static int perf_reset;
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
static uint16_t frame_buf[256 * 224];   /* game picture plus overlays */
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
#define JMP_PROFILE 4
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
static char sram_path[256] = EB_SRAM_FILE;      /* the profile's save file */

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
    memcpy(sram_copy, g_sram, sizeof g_sram);
}

static void sram_flush(void)
{
    if (memcmp(sram_copy, g_sram, sizeof g_sram) == 0) return;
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
}

/* ----------------------------------------------------------------- input */
#define MAX_PADS 8
static SDL_GameController *pads[MAX_PADS];

/* SNES joypad register layout ($4218/$4219) */
enum { J_R = 0x0010, J_L = 0x0020, J_X = 0x0040, J_A = 0x0080, J_RIGHT = 0x0100, J_LEFT = 0x0200,
       J_DOWN = 0x0400, J_UP = 0x0800, J_START = 0x1000, J_SELECT = 0x2000, J_Y = 0x4000, J_B = 0x8000 };

static void pad_added(int index)
{
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i]) continue;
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

/* Physical buttons held on one controller, as EB_PB_* bits. */
static uint32_t pad_raw(SDL_GameController *c)
{
    uint32_t m = 0;
    for (int b = 0; b <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT; b++)
        if (SDL_GameControllerGetButton(c, (SDL_GameControllerButton)b)) m |= 1u << b;
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) m |= EB_PBIT(EB_PB_ZL);
    if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) m |= EB_PBIT(EB_PB_ZR);
    return m;
}

static uint32_t all_pads_raw(void)
{
    uint32_t m = 0;
    for (int i = 0; i < MAX_PADS; i++) if (pads[i]) m |= pad_raw(pads[i]);
    return m;
}

static uint16_t read_input(void)
{
    static const uint16_t snes_bit[EB_BIND_COUNT] = { J_A, J_B, J_X, J_Y, J_L, J_R, J_START, J_SELECT };
    uint16_t b = 0;
    for (int i = 0; i < MAX_PADS; i++) {
        SDL_GameController *c = pads[i];
        if (!c) continue;
        uint32_t raw = pad_raw(c);
        for (int k = 0; k < EB_BIND_COUNT; k++)
            if (raw & (uint32_t)g_settings.bind[k]) b |= snes_bit[k];
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_UP)) b |= J_UP;
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_DOWN)) b |= J_DOWN;
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_LEFT)) b |= J_LEFT;
        if (raw & (1u << SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= J_RIGHT;
        if (g_settings.stick_moves) {
            const int dead = 12000;
            int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
            int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
            if (x < -dead) b |= J_LEFT;
            if (x > dead) b |= J_RIGHT;
            if (y < -dead) b |= J_UP;
            if (y > dead) b |= J_DOWN;
        }
    }
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    if (k[SDL_SCANCODE_UP]) b |= J_UP;
    if (k[SDL_SCANCODE_DOWN]) b |= J_DOWN;
    if (k[SDL_SCANCODE_LEFT]) b |= J_LEFT;
    if (k[SDL_SCANCODE_RIGHT]) b |= J_RIGHT;
    if (k[SDL_SCANCODE_X]) b |= J_A;
    if (k[SDL_SCANCODE_Z]) b |= J_B;
    if (k[SDL_SCANCODE_S]) b |= J_X;
    if (k[SDL_SCANCODE_A]) b |= J_Y;
    if (k[SDL_SCANCODE_Q]) b |= J_L;
    if (k[SDL_SCANCODE_W]) b |= J_R;
    if (k[SDL_SCANCODE_RETURN]) b |= J_START;
    if (k[SDL_SCANCODE_RSHIFT]) b |= J_SELECT;
    if ((b & J_UP) && (b & J_DOWN)) b &= (uint16_t)~(J_UP | J_DOWN);
    if ((b & J_LEFT) && (b & J_RIGHT)) b &= (uint16_t)~(J_LEFT | J_RIGHT);
    return b;
}

/* The Enhanced Options button: right stick click on any controller, or
 * Select and Start (- and + on Wii U) together. */
static uint32_t all_pads_raw(void);
static int menu_combo(uint16_t snes)
{
    (void)snes;
    /* always the controller's own - and + (or the right stick), whatever the
     * game buttons are remapped to */
    uint32_t raw = all_pads_raw();
    if ((raw & EB_PBIT(EB_PB_MINUS)) && (raw & EB_PBIT(EB_PB_PLUS))) return 1;
    if (raw & EB_PBIT(EB_PB_RSTICK)) return 1;
    return 0;
}

static void audio_frame(void);
static void present(const uint16_t *px, int width);
static void present_game(const uint16_t *center);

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

static void open_menu(void)
{
    eb_settings before = g_settings;
    eb_log("menu: Enhanced Options opened");
    eb_menu_open();
    int combo_prev = 1;
    while (eb_menu_active()) {
        int close = 0;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: quit_requested = 1; break;
            case SDL_CONTROLLERDEVICEADDED: pad_added(e.cdevice.which); break;
            case SDL_CONTROLLERDEVICEREMOVED: pad_removed(e.cdevice.which); break;
            case SDL_KEYDOWN:
                if (e.key.keysym.scancode == SDL_SCANCODE_F1 || e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) close = 1;
                break;
            default: break;
            }
        }
        if (quit_requested) break;
        /* The menu uses the controller's own buttons, never the game's
         * remapping: A is OK, B is back, + closes. Directions come from the
         * D-pad, stick and keyboard as usual. */
        uint16_t pad = read_input() & (uint16_t)(J_UP | J_DOWN | J_LEFT | J_RIGHT);
        {
            uint32_t raw = all_pads_raw();
            if (raw & EB_PBIT(EB_PB_A)) pad |= J_A;
            if (raw & EB_PBIT(EB_PB_B)) pad |= J_B;
            if (raw & EB_PBIT(EB_PB_PLUS)) pad |= J_START;
            const Uint8 *k = SDL_GetKeyboardState(NULL);
            if (k[SDL_SCANCODE_X] || k[SDL_SCANCODE_RETURN]) pad |= J_A;
            if (k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_BACKSPACE]) pad |= J_B;
        }
        int combo = menu_combo(pad);
        if (combo && !combo_prev) close = 1;
        combo_prev = combo;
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
        if (eb_menu_update(combo ? 0 : pad, close) & EB_MENU_SAVE) {
            if (eb_settings_save(EB_SETTINGS_FILE) == 0) eb_log("menu: setting saved");
            else eb_log("menu: ERROR could not write %s", EB_SETTINGS_FILE);
        }
        {   /* picture size changed: show it now, behind the menu */
            int m = g_settings.picture_size == EB_SIZE_WIDE ? EB_WIDE_MARGIN : 0;
            if (m != g_wide_margin) {
                g_wide_margin = m;
                rerender_frame();
                wide_wait = 0;
            }
        }
        if (g_settings.save_logs != log_saving) { log_saving = g_settings.save_logs; eb_log_set_saving(log_saving); }
        upd_tick();
        eb_menu_draw(frame_buf, g_frame);
        present_game(frame_buf);
    }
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
    audio_settle = 90;           /* the queue emptied while paused: refilling is not an underrun */
    input_hold = 1;
    perf_reset = 1;
    switch (eb_menu_take_request()) {
    case EB_REQ_EXIT:
        eb_log("menu: exit chosen");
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
            sram_flush();
            /* new launcher (if any) put in place, then the app opened again */
            if (!lu_apply(1)) SYSRelaunchTitle(0, NULL);
            system_exit = 1;
            quit_requested = 1;
            break;
        }
#endif
        eb_log("menu: restarting the game");
        longjmp(exit_jmp, JMP_RESTART);
    case EB_REQ_PROFILE:
        longjmp(exit_jmp, JMP_PROFILE);
    default: break;
    }
    if (quit_requested) longjmp(exit_jmp, JMP_QUIT);
}

/* ---------------------------------------------------------------- video */
static void make_textures(void)
{
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 256, 224);
    /* Sharp smoothing: blow the picture up by a whole number first (crisp),
     * then let the GPU smooth only the last, fractional step. */
    SDL_DisplayMode dm;
    int max_h = (SDL_GetDesktopDisplayMode(0, &dm) == 0 && dm.h > out_h) ? dm.h : out_h;
    sharp_factor = (max_h + 223) / 224;
    if (sharp_factor < 2) sharp_factor = 2;
    if (sharp_factor > 6) sharp_factor = 6;
    tex_sharp = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 256 * sharp_factor, 224 * sharp_factor);
    tex_wide = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, EB_WIDE_W, 224);
    tex_sharp_wide = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                                       EB_WIDE_W * sharp_factor, 224 * sharp_factor);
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
    SDL_Rect r = { (out_w - w) / 2, (out_h - h) / 2, w, h };
    return r;
}

/* px is width x 224: 256 (normal) or EB_WIDE_W (widescreen). */
static void present(const uint16_t *px, int width)
{
    int wide = width == EB_WIDE_W && tex_wide;
    SDL_Texture *t = wide ? tex_wide : tex;
    SDL_Texture *ts = wide ? tex_sharp_wide : tex_sharp;
    SDL_UpdateTexture(t, NULL, px, (wide ? EB_WIDE_W : 256) * 2);
#ifndef __WIIU__
    SDL_GetRendererOutputSize(ren, &out_w, &out_h);
#endif
    SDL_Rect dst = picture_rect(wide ? EB_WIDE_W : 256);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);

    /* ambient side borders: the picture shrunk to 16x14, then blown up softly */
    if (g_settings.border == EB_BORDER_AMBIENT && dst.w < out_w && tex_glow) {
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        if (SDL_SetRenderTarget(ren, tex_glow) == 0) {
            SDL_RenderCopy(ren, t, NULL, NULL);
            SDL_SetRenderTarget(ren, NULL);
            SDL_SetTextureScaleMode(tex_glow, SDL_ScaleModeLinear);
            SDL_SetTextureColorMod(tex_glow, 90, 90, 90);
            SDL_RenderCopy(ren, tex_glow, NULL, NULL);
        }
    }

    int smooth = g_settings.smoothing;
    if (smooth == EB_SMOOTH_SHARP && ts && SDL_SetRenderTarget(ren, ts) == 0) {
        SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
        SDL_RenderCopy(ren, t, NULL, NULL);
        SDL_SetRenderTarget(ren, NULL);
        SDL_SetTextureScaleMode(ts, SDL_ScaleModeLinear);
        SDL_RenderCopy(ren, ts, NULL, &dst);
    } else {
        SDL_SetTextureScaleMode(t, smooth == EB_SMOOTH_OFF ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
        SDL_RenderCopy(ren, t, NULL, &dst);
    }

    if (g_settings.scanlines != EB_SCAN_OFF && tex_scan) {
        SDL_SetTextureAlphaMod(tex_scan, g_settings.scanlines == EB_SCAN_LIGHT ? 70 : 140);
        SDL_RenderCopy(ren, tex_scan, NULL, &dst);
    }
    SDL_RenderPresent(ren);            /* vsync paces the game at 60 Hz */
}

/* Shows the game. center is a 256x224 picture (the game, or the game with
 * the menu drawn on it). In widescreen the sides come from the wide render,
 * darkened too while the menu is open. */
static int toast_frames;          /* "update available" notice still showing */
static char toast_text[80];

static void present_game(const uint16_t *center)
{
    int toast = toast_frames > 0 && !eb_menu_active();
    if (g_settings.picture_size != EB_SIZE_WIDE || !tex_wide || g_wide_margin != EB_WIDE_MARGIN || wide_wait) {
        if ((g_settings.show_fps || toast) && !eb_menu_active()) {
            if (center != frame_buf) memcpy(frame_buf, center, sizeof frame_buf);
            if (g_settings.show_fps) eb_draw_fps(frame_buf, 256, fps_now);
            if (toast) eb_draw_toast(frame_buf, 256, toast_text);
            center = frame_buf;
        }
        present(center, 256);
        return;
    }
    memcpy(wide_buf, g_frame_wide, sizeof wide_buf);
    if (eb_menu_active()) eb_dim(wide_buf, sizeof wide_buf / 2);
    if (center != g_frame)
        for (int y = 0; y < 224; y++)
            memcpy(&wide_buf[y * EB_WIDE_W + EB_WIDE_MARGIN], &center[y * 256], 256 * 2);
    if (g_settings.show_fps && !eb_menu_active()) eb_draw_fps(wide_buf, EB_WIDE_W, fps_now);
    if (toast) eb_draw_toast(wide_buf, EB_WIDE_W, toast_text);
    present(wide_buf, EB_WIDE_W);
}

/* -------------------------------------------------------------- per frame */
void hw_frame_hook(void)
{
    int want_menu = 0;
    if (wide_wait > 0) wide_wait--;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT: quit_requested = 1; break;
        case SDL_CONTROLLERDEVICEADDED: pad_added(e.cdevice.which); break;
        case SDL_CONTROLLERDEVICEREMOVED: pad_removed(e.cdevice.which); break;
        case SDL_KEYDOWN:
            if (e.key.keysym.scancode == SDL_SCANCODE_F11) {
                Uint32 fl = SDL_GetWindowFlags(win);
                SDL_SetWindowFullscreen(win, (fl & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            }
            if (e.key.keysym.scancode == SDL_SCANCODE_F1 || e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) want_menu = 1;
            break;
        default: break;
        }
    }
    if (quit_requested) longjmp(exit_jmp, 1);

    static uint16_t last;
    static int combo_prev;
    uint16_t pad = read_input();
    int combo = menu_combo(pad);
    if (combo && !combo_prev) want_menu = 1;
    combo_prev = combo;
    if (want_menu) {
        open_menu();
        pad = 0;
    }
    if (input_hold) {
        if (read_input() == 0 && !menu_combo(0)) input_hold = 0;
        pad = 0;
    }
    if (combo) pad &= (uint16_t)~(J_SELECT | J_START);
    if (pad != last) { eb_log("input: %04X", pad); last = pad; }
    g_hw.pad[0] = pad;
    audio_frame();

    /* updates: look once, a few seconds in (the network connects in the
     * background at start-up), and say so briefly if there is one */
    {   /* once per run (not again after Restart game) */
        static int checked;
        if (!checked && g_hw.frame >= 300) { checked = 1; if (g_settings.check_updates) upd_check(); }
    }
    upd_tick();
    {
        static int last_state = -1;
        int sstate = upd_status()->state;
        if (sstate != last_state && sstate == UPD_INSTALLED) {
            snprintf(toast_text, sizeof toast_text, "%s",
#ifdef __WIIU__
                     (SYSRelaunchTitle || lu_available()) ? "Update installed: see Restart and update" :
#endif
                     "Update installed: see Exit and update");
            toast_frames = 6 * 60;
        }
        if (sstate != last_state && sstate == UPD_AVAILABLE && !eb_menu_active()) {
            if (!strcmp(upd_status()->latest, EB_VERSION_STRING))
                snprintf(toast_text, sizeof toast_text, "Launcher update: see Enhanced Options");
            else
                snprintf(toast_text, sizeof toast_text, "Update %s available: see Enhanced Options", upd_status()->latest);
            toast_frames = 6 * 60;
        }
        if (sstate != last_state) eb_log("updater: %s", upd_status_text());
        last_state = sstate;
        if (toast_frames > 0) toast_frames--;
    }
    present_game(g_frame);

    static Uint32 t30, t0;
    if (perf_reset) { t30 = t0 = 0; perf_reset = 0; }   /* time in the menu is not game time */
    if ((g_hw.frame % 30) == 0) {
        Uint32 now = SDL_GetTicks();
        if (t30 && now > t30) fps_now = 30000.0 / (now - t30);
        t30 = now;
    }
    if ((g_hw.frame % 60) == 0) {
        sram_flush();
        Uint32 now = SDL_GetTicks();
        if (t0 && (g_hw.frame % 600) == 0) eb_log("perf: %.1f fps", 600000.0 / (now - t0));
        if ((g_hw.frame % 600) == 0) t0 = now;
    }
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

static void audio_frame(void)
{
    static int16_t in[4096 * 2];
    static int16_t out[8192 * 2];
    size_t n = hw_audio_read(in, 4096);
    if (!audio_dev || n == 0) return;

    Uint32 queued = SDL_GetQueuedAudioSize(audio_dev) / 4;       /* frames */
    /* Keep ~80 ms queued. If the game falls a little behind (a slow frame),
     * the queue shrinks and playback is slowed by up to 3% to bridge it,
     * smoothly, instead of running dry and crackling. */
    Uint32 target = (Uint32)(audio_rate / 12);
    static double adjust_s = 1.0;
    double want = 1.0 + 0.03 * ((double)target - (double)queued) / (double)target;
    if (want < 0.97) want = 0.97;
    if (want > 1.03) want = 1.03;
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
/* Switch to profile idx: its save file, and for randomizer profiles a copy
 * of the ROM in memory with the item layout applied. The ROM file and the
 * built game code are the same for every profile. */
static uint8_t *rando_rom;
static const uint8_t *use_profile(int idx, const uint8_t *orig, size_t len)
{
    if (idx < 0 || idx >= prof_count()) idx = 0;
    const eb_profile_t *p = prof_get(idx);
    g_settings.profile = idx;
    prof_save_path(idx, sram_path, sizeof sram_path);
    if (p->rando.mode == EB_RANDO_ORIGINAL) {
        eb_log("profile: %s", p->label);
        return orig;
    }
    if (!rando_rom) rando_rom = malloc(len);
    if (!rando_rom) { eb_log("profile: ERROR out of memory, playing the original layout"); return orig; }
    memcpy(rando_rom, orig, len);
    eb_rando_result r;
    if (eb_rando_apply(rando_rom, len, &p->rando, &r) != 0) {
        eb_log("profile: ERROR randomizer refused this ROM, playing the original layout");
        return orig;
    }
    eb_log("profile: %s (boxes %u, shop slots %u, drops %u changed; save %s)", p->label,
           r.gift_boxes, r.shop_slots, r.enemy_drops, sram_path);
    return rando_rom;
}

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

int eb_engine_main(int argc, char **argv)
{
    (void)argc; (void)argv;
#ifndef __WIIU__
    {   /* PC: everything (rom/, saves/, logs/) lives next to the program */
        char *base = SDL_GetBasePath();
        if (base) { if (chdir(base) != 0) { /* keep the current folder */ } SDL_free(base); }
    }
#endif
    eb_log_init();
    eb_log("native build: translated game code, no emulation");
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
    win = SDL_CreateWindow("EarthBound Enhanced", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, out_w, out_h, SDL_WINDOW_RESIZABLE);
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
    lu_cleanup();
#ifdef __WIIU__
    eb_menu_set_can_relaunch(SYSRelaunchTitle != NULL || lu_available());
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
            prof_load();
            const uint8_t *game_rom = use_profile(g_settings.profile, rom + info.offset, info.size);
            hw_reset(game_rom);
            sram_load();
            for (;;) {
                int why = setjmp(exit_jmp);
                if (why == 0) hw_run();
                if (why == JMP_RESTART || why == JMP_PROFILE) {   /* from power-on, saves kept */
                    sram_flush();
                    if (audio_dev) SDL_ClearQueuedAudio(audio_dev);
                    if (why == JMP_PROFILE) {
                        game_rom = use_profile(eb_menu_requested_profile(), rom + info.offset, info.size);
                        if (eb_settings_save(EB_SETTINGS_FILE) != 0) eb_log("profile: could not save settings");
                    }
                    hw_reset(game_rom);
                    sram_load();
                    input_hold = 1;
                    perf_reset = 1;
                    toast_frames = 0;
                    continue;
                }
                eb_log("leaving game (%s) after %u frames", why == JMP_QUIT ? "quit" : "error", g_hw.frame);
                break;
            }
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
    if (tex_sharp_wide) SDL_DestroyTexture(tex_sharp_wide);
    if (tex_sharp) SDL_DestroyTexture(tex_sharp);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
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
