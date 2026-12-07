/* M1 game frontend (SDL2): Wii U, Windows, Linux; Android later.
 *
 * Loads the verified ROM, runs the game core at 60 Hz, shows it 4:3 on the
 * TV (and GamePad on Wii U), plays audio, maps controllers to the SNES pad,
 * and keeps the game's battery save in saves/earthbound.srm.
 */
#include "ebcore.h"
#include "platform.h"
#include "rominfo.h"
#include "version.h"

#include <SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIN_W 1280
#define WIN_H 720
#define OUT_RATE 48000

/* ------------------------------------------------------------- saves --- */
static uint8_t *sram_copy;
static size_t sram_size;

static void sram_load(void)
{
    uint8_t *sram = eb_core_sram(&sram_size);
    if (!sram || !sram_size) { eb_log("save: game has no battery RAM?"); return; }
    sram_copy = malloc(sram_size);
    FILE *f = fopen(EB_SRAM_FILE, "rb");
    if (f) {
        size_t got = fread(sram, 1, sram_size, f);
        fclose(f);
        eb_log("save: loaded %u bytes from %s", (unsigned)got, EB_SRAM_FILE);
    } else {
        eb_log("save: no save file yet (%s)", EB_SRAM_FILE);
    }
    memcpy(sram_copy, sram, sram_size);
}

/* Write only when the game changed its save RAM (i.e. after saving at a phone). */
static void sram_flush_if_changed(void)
{
    uint8_t *sram = eb_core_sram(NULL);
    if (!sram || !sram_copy || memcmp(sram, sram_copy, sram_size) == 0) return;
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s.tmp", EB_SRAM_FILE);
    FILE *f = fopen(tmp, "wb");
    if (!f) { eb_log("save: ERROR cannot write %s", tmp); return; }
    size_t w = fwrite(sram, 1, sram_size, f);
    fclose(f);
    if (w != sram_size) { eb_log("save: ERROR short write"); return; }
    remove(EB_SRAM_FILE);
    rename(tmp, EB_SRAM_FILE);   /* never leave a half-written save */
    memcpy(sram_copy, sram, sram_size);
    eb_log("save: written (%u bytes)", (unsigned)sram_size);
}

/* ------------------------------------------------------------- input --- */
#define MAX_PADS 8
static SDL_GameController *pads[MAX_PADS];

static void pad_added(int index)
{
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i]) continue;
        pads[i] = SDL_GameControllerOpen(index);
        if (pads[i])
            eb_log("input: controller %d connected: %s", i + 1, SDL_GameControllerName(pads[i]));
        return;
    }
}

static void pad_removed(SDL_JoystickID id)
{
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) {
            eb_log("input: controller %d disconnected", i + 1);
            SDL_GameControllerClose(pads[i]);
            pads[i] = NULL;
        }
    }
}

/* All connected controllers drive player 1 (any pad can play). Buttons use
 * their printed labels: A is A, B is B, as on a SNES pad. */
static uint16_t read_input(void)
{
    uint16_t b = 0;
    for (int i = 0; i < MAX_PADS; i++) {
        SDL_GameController *c = pads[i];
        if (!c) continue;
#define BTN(sdl, snes) if (SDL_GameControllerGetButton(c, sdl)) b |= snes
        BTN(SDL_CONTROLLER_BUTTON_A, EB_PAD_A);
        BTN(SDL_CONTROLLER_BUTTON_B, EB_PAD_B);
        BTN(SDL_CONTROLLER_BUTTON_X, EB_PAD_X);
        BTN(SDL_CONTROLLER_BUTTON_Y, EB_PAD_Y);
        BTN(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, EB_PAD_L);
        BTN(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, EB_PAD_R);
        BTN(SDL_CONTROLLER_BUTTON_START, EB_PAD_START);
        BTN(SDL_CONTROLLER_BUTTON_BACK, EB_PAD_SELECT);
        BTN(SDL_CONTROLLER_BUTTON_DPAD_UP, EB_PAD_UP);
        BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN, EB_PAD_DOWN);
        BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT, EB_PAD_LEFT);
        BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, EB_PAD_RIGHT);
#undef BTN
        /* left stick acts as the D-pad (8 directions) */
        const int dead = 12000;
        int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
        int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        if (x < -dead) b |= EB_PAD_LEFT;
        if (x > dead) b |= EB_PAD_RIGHT;
        if (y < -dead) b |= EB_PAD_UP;
        if (y > dead) b |= EB_PAD_DOWN;
        /* ZL/ZR as L/R too */
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) b |= EB_PAD_L;
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) b |= EB_PAD_R;
    }
    /* PC keyboard */
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    if (k[SDL_SCANCODE_UP]) b |= EB_PAD_UP;
    if (k[SDL_SCANCODE_DOWN]) b |= EB_PAD_DOWN;
    if (k[SDL_SCANCODE_LEFT]) b |= EB_PAD_LEFT;
    if (k[SDL_SCANCODE_RIGHT]) b |= EB_PAD_RIGHT;
    if (k[SDL_SCANCODE_X]) b |= EB_PAD_A;
    if (k[SDL_SCANCODE_Z]) b |= EB_PAD_B;
    if (k[SDL_SCANCODE_S]) b |= EB_PAD_X;
    if (k[SDL_SCANCODE_A]) b |= EB_PAD_Y;
    if (k[SDL_SCANCODE_Q]) b |= EB_PAD_L;
    if (k[SDL_SCANCODE_W]) b |= EB_PAD_R;
    if (k[SDL_SCANCODE_RETURN]) b |= EB_PAD_START;
    if (k[SDL_SCANCODE_RSHIFT]) b |= EB_PAD_SELECT;

    /* a real SNES pad can't press opposite directions at once */
    if ((b & EB_PAD_UP) && (b & EB_PAD_DOWN)) b &= (uint16_t)~(EB_PAD_UP | EB_PAD_DOWN);
    if ((b & EB_PAD_LEFT) && (b & EB_PAD_RIGHT)) b &= (uint16_t)~(EB_PAD_LEFT | EB_PAD_RIGHT);
    return b;
}

/* ------------------------------------------------------------- error ---- */
static void show_error_and_wait(SDL_Renderer *r, const char *msg)
{
    eb_log("FATAL: %s", msg);
    /* No font yet in M1: a red screen plus the log tells the story. */
    SDL_Event e;
    for (int t = 0; t < 600; t++) {
        while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT) return;
        SDL_SetRenderDrawColor(r, 120, 0, 0, 255);
        SDL_RenderClear(r);
        SDL_RenderPresent(r);
    }
}

/* The core logs through a plain (non-variadic) callback. */
static void core_log(const char *msg) { eb_log("%s", msg); }

/* -------------------------------------------------------------- main ---- */
int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    eb_log_init();

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        eb_log("SDL_Init failed: %s", SDL_GetError());
        eb_log_shutdown();
        return 1;
    }
    SDL_version v;
    SDL_GetVersion(&v);
    eb_log("SDL %d.%d.%d, video driver %s", v.major, v.minor, v.patch, SDL_GetCurrentVideoDriver());

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");   /* crisp pixels */
    SDL_Window *win = SDL_CreateWindow("EarthBound", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       WIN_W, WIN_H, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren) {
        eb_log("window/renderer failed: %s", SDL_GetError());
        SDL_Quit();
        eb_log_shutdown();
        return 1;
    }
    SDL_RenderSetLogicalSize(ren, WIN_W, WIN_H);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 512, 478);

    /* ROM */
    FILE *f = fopen(EB_ROM_FILE, "rb");
    if (!f) { show_error_and_wait(ren, "ROM not found - run ebpatch on your PC"); goto out; }
    fseek(f, 0, SEEK_END);
    long rom_len = ftell(f);
    rewind(f);
    uint8_t *rom = (rom_len > 0 && rom_len < 8 * 1024 * 1024) ? malloc((size_t)rom_len) : NULL;
    if (!rom || fread(rom, 1, (size_t)rom_len, f) != (size_t)rom_len) { fclose(f); show_error_and_wait(ren, "ROM read error"); goto out; }
    fclose(f);
    eb_rom_info info;
    if (!eb_rom_identify(rom, (size_t)rom_len, &info)) { show_error_and_wait(ren, "ROM is not EarthBound (USA)"); goto out; }
    eb_log("ROM: verified (%s)", info.sha1);

    eb_core_init(core_log);
    if (eb_core_load(rom + info.offset, info.size) != 0) { show_error_and_wait(ren, "core failed to load ROM"); goto out; }
    sram_load();

    /* Audio: 32040 Hz from the core, resampled to the device rate */
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = OUT_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    SDL_AudioStream *stream = NULL;
    if (dev) {
        stream = SDL_NewAudioStream(AUDIO_S16SYS, 2, EB_CORE_SAMPLE_RATE, AUDIO_S16SYS, 2, have.freq);
        SDL_PauseAudioDevice(dev, 0);
        eb_log("audio: %d Hz, buffer %d", have.freq, have.samples);
    } else {
        eb_log("audio: unavailable (%s)", SDL_GetError());
    }

    for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) pad_added(i);

    eb_log("running");
    int running = 1;
    unsigned long frame = 0;
    uint16_t last_buttons = 0;
    static int16_t abuf[4096 * 2];
    static int16_t outbuf[8192 * 2];
    Uint32 fps_t0 = SDL_GetTicks();
    unsigned fps_frames = 0;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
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

        uint16_t buttons = read_input();
        if (buttons != last_buttons) {
            eb_log("input: snes %03X", buttons);
            last_buttons = buttons;
        }
        eb_core_set_input(0, buttons);
        eb_core_run_frame();
        frame++;

        /* audio */
        size_t n;
        while ((n = eb_core_audio_read(abuf, 4096)) > 0) {
            if (stream) SDL_AudioStreamPut(stream, abuf, (int)(n * 4));
        }
        if (stream && dev) {
            int avail;
            while ((avail = SDL_AudioStreamAvailable(stream)) > 0) {
                int got = SDL_AudioStreamGet(stream, outbuf, avail < (int)sizeof outbuf ? avail : (int)sizeof outbuf);
                if (got <= 0) break;
                /* keep latency bounded (~100 ms): drop if the device fell behind */
                if (SDL_GetQueuedAudioSize(dev) < (Uint32)(have.freq * 4 / 10))
                    SDL_QueueAudio(dev, outbuf, (Uint32)got);
            }
        }

        /* video: 4:3, full height, centred */
        unsigned w, h;
        size_t pitch;
        const uint16_t *px = eb_core_frame(&w, &h, &pitch);
        SDL_Rect src = { 0, 0, (int)w, (int)h };
        SDL_UpdateTexture(tex, &src, px, (int)pitch);
        int dh = WIN_H, dw = WIN_H * 4 / 3;
        SDL_Rect dst = { (WIN_W - dw) / 2, 0, dw, dh };
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, &src, &dst);
        SDL_RenderPresent(ren);

        if ((frame % 60) == 0) sram_flush_if_changed();
        fps_frames++;
        if (SDL_GetTicks() - fps_t0 >= 10000) {
            eb_log("perf: %.1f fps", fps_frames * 1000.0 / (SDL_GetTicks() - fps_t0));
            fps_t0 = SDL_GetTicks();
            fps_frames = 0;
        }
    }

    sram_flush_if_changed();
    eb_log("exit after %lu frames", frame);
    if (dev) SDL_CloseAudioDevice(dev);
    if (stream) SDL_FreeAudioStream(stream);
    eb_core_shutdown();
out:
    for (int i = 0; i < MAX_PADS; i++) if (pads[i]) SDL_GameControllerClose(pads[i]);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    eb_log_shutdown();
    return 0;
}
