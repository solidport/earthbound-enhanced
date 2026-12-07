/* eb_core backed by the Snes9x libretro core, statically linked. */
#include "ebcore.h"
#include "libretro.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static eb_core_log_fn log_fn;
static uint16_t pad_state[2];
static const uint16_t *frame_ptr;
static unsigned frame_w = 256, frame_h = 224;
static size_t frame_pitch = 512;
static uint16_t blank_frame[256 * 224];
static bool loaded;

/* audio ring: ~0.5 s of stereo */
#define AUDIO_RING_FRAMES 16384
static int16_t audio_ring[AUDIO_RING_FRAMES * 2];
static size_t audio_head, audio_tail;   /* in frames */

static void logf_(const char *fmt, ...)
{
    if (!log_fn) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    size_t n = strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
    log_fn(buf);
}

/* ------------------------------------------------------ libretro hooks -- */
static void RETRO_CALLCONV retro_log_cb(enum retro_log_level level, const char *fmt, ...)
{
    if (!log_fn || level < RETRO_LOG_WARN) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    logf_("core: %s", buf);
}

static bool env_cb(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((struct retro_log_callback *)data)->log = retro_log_cb;
        return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *(bool *)data = true;
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *(const char **)data = NULL;   /* we manage saves ourselves */
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE:
        return false;                  /* core defaults */
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
        *(int *)data = 3;              /* video + audio */
        return true;
    default:
        return false;
    }
}

static void video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
    if (!data) return;                 /* dupe: keep previous frame */
    frame_ptr = (const uint16_t *)data;
    frame_w = w; frame_h = h; frame_pitch = pitch;
}

static size_t audio_batch_cb(const int16_t *data, size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        size_t next = (audio_head + 1) % AUDIO_RING_FRAMES;
        if (next == audio_tail) audio_tail = (audio_tail + 1) % AUDIO_RING_FRAMES;  /* drop oldest */
        audio_ring[audio_head * 2] = data[i * 2];
        audio_ring[audio_head * 2 + 1] = data[i * 2 + 1];
        audio_head = next;
    }
    return frames;
}

static void audio_cb(int16_t l, int16_t r)
{
    int16_t s[2] = { l, r };
    audio_batch_cb(s, 1);
}

static void input_poll_cb(void) {}

static int16_t input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id)
{
    (void)index;
    if (port > 1 || device != RETRO_DEVICE_JOYPAD) return 0;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
        /* libretro joypad ids: B Y SELECT START UP DOWN LEFT RIGHT A X L R */
        return (int16_t)pad_state[port];
    }
    if (id > 11) return 0;
    return (pad_state[port] >> id) & 1;
}

/* ---------------------------------------------------------------- API --- */
extern "C" int eb_core_init(eb_core_log_fn log)
{
    log_fn = log;
    retro_set_environment(env_cb);
    retro_set_video_refresh(video_cb);
    retro_set_audio_sample(audio_cb);
    retro_set_audio_sample_batch(audio_batch_cb);
    retro_set_input_poll(input_poll_cb);
    retro_set_input_state(input_state_cb);
    retro_init();
    struct retro_system_info info;
    memset(&info, 0, sizeof info);
    retro_get_system_info(&info);
    logf_("core: %s %s", info.library_name ? info.library_name : "?",
          info.library_version ? info.library_version : "?");
    return 0;
}

extern "C" int eb_core_load(const uint8_t *rom, size_t len)
{
    struct retro_game_info game;
    memset(&game, 0, sizeof game);
    game.path = "earthbound.sfc";
    game.data = rom;
    game.size = len;
    if (!retro_load_game(&game)) {
        logf_("core: retro_load_game failed");
        return -1;
    }
    retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    struct retro_system_av_info av;
    retro_get_system_av_info(&av);
    logf_("core: loaded, %.3f fps, %.0f Hz audio", av.timing.fps, av.timing.sample_rate);
    loaded = true;
    return 0;
}

extern "C" void eb_core_unload(void)
{
    if (loaded) retro_unload_game();
    loaded = false;
    frame_ptr = NULL;
}

extern "C" void eb_core_shutdown(void)
{
    eb_core_unload();
    retro_deinit();
}

extern "C" void eb_core_set_input(unsigned port, uint16_t buttons)
{
    if (port < 2) pad_state[port] = buttons;
}

extern "C" void eb_core_run_frame(void)
{
    if (loaded) retro_run();
}

extern "C" const uint16_t *eb_core_frame(unsigned *w, unsigned *h, size_t *pitch)
{
    if (!frame_ptr) {
        *w = 256; *h = 224; *pitch = 512;
        return blank_frame;
    }
    *w = frame_w; *h = frame_h; *pitch = frame_pitch;
    return frame_ptr;
}

extern "C" size_t eb_core_audio_available(void)
{
    return (audio_head + AUDIO_RING_FRAMES - audio_tail) % AUDIO_RING_FRAMES;
}

extern "C" size_t eb_core_audio_read(int16_t *out, size_t max_frames)
{
    size_t n = 0;
    while (n < max_frames && audio_tail != audio_head) {
        out[n * 2] = audio_ring[audio_tail * 2];
        out[n * 2 + 1] = audio_ring[audio_tail * 2 + 1];
        audio_tail = (audio_tail + 1) % AUDIO_RING_FRAMES;
        n++;
    }
    return n;
}

extern "C" uint8_t *eb_core_wram(void)
{
    return (uint8_t *)retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
}

extern "C" uint8_t *eb_core_sram(size_t *size)
{
    if (size) *size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    return (uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
}

extern "C" size_t eb_core_state_size(void) { return retro_serialize_size(); }
extern "C" int eb_core_state_save(void *buf, size_t size) { return retro_serialize(buf, size) ? 0 : -1; }
extern "C" int eb_core_state_load(const void *buf, size_t size) { return retro_unserialize(buf, size) ? 0 : -1; }
