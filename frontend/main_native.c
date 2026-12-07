/* Native EarthBound frontend (Wii U / PC), SDL2.
 *
 * Runs the translated game (no emulation). The game's own main loop runs
 * inside hw_run(); once per frame, at vblank, hw_frame_hook() presents the
 * picture, reads controllers and handles quitting. Leaving the game uses a
 * longjmp back here, so shutdown always happens on the main path (this is
 * what fixes the "Close Software" hang of 0.1.0).
 */
#include "snes_hw.h"
#include "dsp.h"
#include "platform.h"
#include "rominfo.h"
#include "version.h"

#include <SDL.h>

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIN_W 1280
#define WIN_H 720

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static jmp_buf exit_jmp;
static int quit_requested;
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
static void sram_load(void)
{
    FILE *f = fopen(EB_SRAM_FILE, "rb");
    if (f) {
        size_t got = fread(g_sram, 1, sizeof g_sram, f);
        fclose(f);
        eb_log("save: loaded %u bytes", (unsigned)got);
    } else {
        eb_log("save: no save file yet");
    }
    memcpy(sram_copy, g_sram, sizeof g_sram);
}

static void sram_flush(void)
{
    if (memcmp(sram_copy, g_sram, sizeof g_sram) == 0) return;
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s.tmp", EB_SRAM_FILE);
    FILE *f = fopen(tmp, "wb");
    if (!f) { eb_log("save: ERROR cannot write %s", tmp); return; }
    size_t w = fwrite(g_sram, 1, sizeof g_sram, f);
    fclose(f);
    if (w != sizeof g_sram) { eb_log("save: ERROR short write"); return; }
    remove(EB_SRAM_FILE);
    rename(tmp, EB_SRAM_FILE);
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

static uint16_t read_input(void)
{
    uint16_t b = 0;
    for (int i = 0; i < MAX_PADS; i++) {
        SDL_GameController *c = pads[i];
        if (!c) continue;
#define BTN(sdl, bit) if (SDL_GameControllerGetButton(c, sdl)) b |= bit
        BTN(SDL_CONTROLLER_BUTTON_A, J_A); BTN(SDL_CONTROLLER_BUTTON_B, J_B);
        BTN(SDL_CONTROLLER_BUTTON_X, J_X); BTN(SDL_CONTROLLER_BUTTON_Y, J_Y);
        BTN(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, J_L); BTN(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, J_R);
        BTN(SDL_CONTROLLER_BUTTON_START, J_START); BTN(SDL_CONTROLLER_BUTTON_BACK, J_SELECT);
        BTN(SDL_CONTROLLER_BUTTON_DPAD_UP, J_UP); BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN, J_DOWN);
        BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT, J_LEFT); BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, J_RIGHT);
#undef BTN
        const int dead = 12000;
        int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
        int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        if (x < -dead) b |= J_LEFT;
        if (x > dead) b |= J_RIGHT;
        if (y < -dead) b |= J_UP;
        if (y > dead) b |= J_DOWN;
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) b |= J_L;
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) b |= J_R;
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

static void audio_frame(void);

/* -------------------------------------------------------------- per frame */
void hw_frame_hook(void)
{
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
            break;
        default: break;
        }
    }
    if (quit_requested) longjmp(exit_jmp, 1);

    static uint16_t last;
    uint16_t pad = read_input();
    if (pad != last) { eb_log("input: %04X", pad); last = pad; }
    g_hw.pad[0] = pad;
    audio_frame();

    SDL_UpdateTexture(tex, NULL, g_frame, 256 * 2);
    int dh = WIN_H, dw = WIN_H * 4 / 3;
    SDL_Rect dst = { (WIN_W - dw) / 2, 0, dw, dh };
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, &dst);
    SDL_RenderPresent(ren);            /* vsync paces the game at 60 Hz */

    if ((g_hw.frame % 60) == 0) {
        sram_flush();
        static Uint32 t0;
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
    Uint32 target = (Uint32)(audio_rate / 15);                    /* ~66 ms */
    double adjust = 1.0 + 0.005 * ((double)target - (double)queued) / (double)target;
    if (adjust < 0.99) adjust = 0.99;
    if (adjust > 1.01) adjust = 1.01;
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
    rs_last[0] = in[(n - 1) * 2];
    rs_last[1] = in[(n - 1) * 2 + 1];
    if (queued > (Uint32)audio_rate / 4) SDL_ClearQueuedAudio(audio_dev);   /* fell far behind: resync */
    SDL_QueueAudio(audio_dev, out, (Uint32)(o * 4));
}

/* ------------------------------------------------------------------ main */
int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    eb_log_init();
    eb_log("native build: translated game code, no emulation");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        eb_log("SDL_Init failed: %s", SDL_GetError());
        eb_log_shutdown();
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    win = SDL_CreateWindow("EarthBound Enhanced", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, WIN_W, WIN_H, SDL_WINDOW_RESIZABLE);
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren) { eb_log("renderer failed: %s", SDL_GetError()); SDL_Quit(); eb_log_shutdown(); return 1; }
    SDL_RenderSetLogicalSize(ren, WIN_W, WIN_H);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 256, 224);
    audio_open();

    uint8_t *rom = NULL;
    FILE *f = fopen(EB_ROM_FILE, "rb");
    long n = 0;
    if (f) { fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); }
    if (f && n > 0 && n < 8 * 1024 * 1024 && (rom = malloc((size_t)n)) && fread(rom, 1, (size_t)n, f) == (size_t)n) {
        fclose(f);
        eb_rom_info info;
        if (eb_rom_identify(rom, (size_t)n, &info)) {
            eb_log("ROM: verified");
            for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) pad_added(i);
            hw_reset(rom + info.offset);
            sram_load();
            int why = setjmp(exit_jmp);
            if (why == 0) hw_run();
            eb_log("leaving game (%s) after %u frames", why == 1 ? "quit" : "error", g_hw.frame);
            sram_flush();
        } else {
            eb_log("ROM is not EarthBound (USA)");
        }
    } else {
        if (f) fclose(f);
        eb_log("ROM not found at %s - run ebpatch on your PC", EB_ROM_FILE);
    }

    if (audio_dev) SDL_CloseAudioDevice(audio_dev);
    for (int i = 0; i < MAX_PADS; i++) if (pads[i]) SDL_GameControllerClose(pads[i]);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    eb_log_shutdown();
    SDL_Quit();
    free(rom);
    return 0;
}
