/* Wii U hardware engine: the audio DSP through AX (sndcore2), found at
 * run time like GX2 (docs/HARDWARE.md). For now: a test that plays a short
 * chime on one AX voice of its own, next to the game's sound. */
#include "hwsnd.h"
#include "platform.h"
#include <stdio.h>

#ifndef __WIIU__
int hwsnd_self_test(char *out, size_t cap) { if (cap) snprintf(out, cap, "Sound chip test: Wii U only"); return 0; }
const void *hwsnd_backend(void) { return NULL; }
void hwsnd_release(void) {}
#else

#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include <sndcore2/core.h>
#include <sndcore2/device.h>
#include <sndcore2/voice.h>
#include "dsp_hw.h"

extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));

#define AX_FUNCS(X) \
    X(AXIsInit) X(AXGetInputSamplesPerSec) X(AXAcquireVoice) X(AXFreeVoice) X(AXVoiceBegin) X(AXVoiceEnd) \
    X(AXSetVoiceType) X(AXSetVoiceVe) X(AXSetVoiceDeviceMix) X(AXSetVoiceOffsets) X(AXSetVoiceSrcType) \
    X(AXSetVoiceSrcRatio) X(AXSetVoiceState) X(AXIsVoiceRunning) X(AXSetVoicePriority)
#define AX_PTR(name) static __typeof__(name) *p_##name;
AX_FUNCS(AX_PTR)
static void (*p_DCFlushRange)(void *addr, uint32_t size);

static int find_ax(void)
{
    static int done = -1;
    if (done >= 0) return done;
    done = 0;
    void *ax = NULL, *ci = NULL;
    if (!OSDynLoad_Acquire || !OSDynLoad_FindExport || OSDynLoad_Acquire("sndcore2.rpl", &ax) != 0 || !ax) {
        eb_log("sound chip: sndcore2.rpl not reachable");
        return 0;
    }
    int missing = 0;
#define AX_FIND(name) \
    if (OSDynLoad_FindExport(ax, 0, #name, (void **)&p_##name) != 0 || !p_##name) { eb_log("sound chip: %s missing", #name); missing++; }
    AX_FUNCS(AX_FIND)
    if (OSDynLoad_Acquire("coreinit.rpl", &ci) == 0 && ci)
        OSDynLoad_FindExport(ci, 0, "DCFlushRange", (void **)&p_DCFlushRange);
    if (missing || !p_DCFlushRange) return 0;
    done = 1;
    return 1;
}

/* a little two-note chime, made here: 0.45 s at 32 kHz, the SNES's rate */
#define CHIME_RATE 32000
#define CHIME_LEN  (CHIME_RATE * 45 / 100)
static int16_t chime_sample(int i)
{
    /* a triangle wave (no sin in the engine's imports), a fifth up halfway */
    int period = i < CHIME_LEN / 2 ? CHIME_RATE / 784 : CHIME_RATE / 1175;   /* G5, D6 */
    int ph = i % period, half = period / 2;
    int tri = ph < half ? ph * 4 * 8000 / period - 8000 : 24000 - ph * 4 * 8000 / period;
    int left = CHIME_LEN - i, env = left < 3200 ? left * 256 / 3200 : 256;     /* fade out */
    int start = i % (CHIME_LEN / 2), atk = start < 160 ? start * 256 / 160 : 256;
    return (int16_t)(tri * env / 256 * atk / 256);
}

int hwsnd_self_test(char *out, size_t cap)
{
    if (!find_ax()) { snprintf(out, cap, "Sound chip: not available (see the log)"); return 0; }
    if (!p_AXIsInit()) { snprintf(out, cap, "Sound chip: not started"); return 0; }
    int16_t *pcm = malloc(CHIME_LEN * 2 + 64);
    if (!pcm) { snprintf(out, cap, "Sound chip: no memory"); return 0; }
    int16_t *buf = (int16_t *)(((uintptr_t)pcm + 63) & ~(uintptr_t)63);
    for (int i = 0; i < CHIME_LEN; i++) buf[i] = chime_sample(i);
    p_DCFlushRange(buf, CHIME_LEN * 2);

    AXVoice *v = p_AXAcquireVoice(31, NULL, NULL);
    if (!v) { free(pcm); snprintf(out, cap, "Sound chip: no free voice"); return 0; }
    static AXVoiceDeviceMixData mix[6];
    memset(mix, 0, sizeof mix);
    mix[0].bus[0].volume = 0x6000;              /* left */
    mix[1].bus[0].volume = 0x6000;              /* right */
    AXVoiceVeData ve = { 0x8000, 0 };
    AXVoiceOffsets off;
    memset(&off, 0, sizeof off);
    off.dataType = AX_VOICE_FORMAT_LPCM16;
    off.loopingEnabled = AX_VOICE_LOOP_DISABLED;
    off.endOffset = CHIME_LEN - 1;
    off.data = buf;
    p_AXVoiceBegin(v);
    p_AXSetVoiceType(v, 0);
    p_AXSetVoiceVe(v, &ve);
    p_AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_TV, 0, mix);
    p_AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_DRC, 0, mix);
    p_AXSetVoiceSrcType(v, AX_VOICE_SRC_TYPE_LINEAR);
    p_AXSetVoiceSrcRatio(v, (float)CHIME_RATE / (float)p_AXGetInputSamplesPerSec());
    p_AXSetVoiceOffsets(v, &off);
    p_AXSetVoiceState(v, AX_VOICE_STATE_PLAYING);
    p_AXVoiceEnd(v);
    SDL_Delay(150);
    int running = p_AXIsVoiceRunning(v);
    SDL_Delay(400);                              /* past its end */
    int ended = !p_AXIsVoiceRunning(v);
    p_AXVoiceBegin(v);
    p_AXSetVoiceState(v, AX_VOICE_STATE_STOPPED);
    p_AXVoiceEnd(v);
    p_AXFreeVoice(v);
    free(pcm);
    eb_log("sound chip: test voice %s, %s (AX at %u Hz)", running ? "played" : "did NOT play",
           ended ? "and stopped at its end" : "still running at its end", (unsigned)p_AXGetInputSamplesPerSec());
    if (running && ended) snprintf(out, cap, "Sound chip played a chime on its own voice. Did you hear it?");
    else snprintf(out, cap, "Sound chip test: the voice %s (details in the log).", running ? "did not stop" : "did not play");
    return running && ended;
}

/* ------------------------------------------------ the game's sound (dsp_hw) */
static AXVoice *gv[HWS_VOICES];
static int gv_ok, gv_failed;
static float ax_rate = 48000.0f;
static uint16_t gv_ve[HWS_VOICES];

static void *b_alloc(size_t n)
{
    /* 64-byte aligned, for the DSP: the real start kept just before it */
    uint8_t *raw = malloc(n + 64 + sizeof(void *));
    if (!raw) return NULL;
    uint8_t *p = (uint8_t *)(((uintptr_t)raw + sizeof(void *) + 63) & ~(uintptr_t)63);
    ((void **)p)[-1] = raw;
    return p;
}
static void b_free(void *p) { if (p) free(((void **)p)[-1]); }
static void b_flush(void *p, size_t n) { p_DCFlushRange(p, (uint32_t)n); }

static void set_mix(AXVoice *v, uint16_t l, uint16_t r)
{
    AXVoiceDeviceMixData tv[6], drc[4];
    memset(tv, 0, sizeof tv);
    memset(drc, 0, sizeof drc);
    tv[0].bus[0].volume = l; tv[1].bus[0].volume = r;
    drc[0].bus[0].volume = l; drc[1].bus[0].volume = r;
    p_AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_TV, 0, tv);
    p_AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_DRC, 0, drc);
}

/* the volume from now to the frame's end. The ramp is a little slower than
 * the frame (a late frame does not overshoot) and never ramps down to 0 (a
 * step instead: it cannot wrap round to loud) */
static void set_ve(int slot, uint16_t from, uint16_t to, uint32_t ramp)
{
    AXVoiceVeData ve = { from, 0 };
    if (ramp && to != from && to != 0) {
        int32_t span = (int32_t)ramp * 3 / 2;
        int32_t d = ((int32_t)to - (int32_t)from) / span;
        /* even four frames late it stays between 0 and 0xFFFF */
        int32_t lim = d < 0 ? (int32_t)from / (int32_t)(ramp * 4) : (0xFFFF - (int32_t)from) / (int32_t)(ramp * 4);
        if (d < -lim) d = -lim;
        if (d > lim) d = lim;
        ve.delta = (int16_t)d;
    } else if (to == 0) {
        ve.volume = 0;
    }
    p_AXSetVoiceVe(gv[slot], &ve);
    gv_ve[slot] = ve.volume;
}

static void b_voice(int slot, const hws_cmd *c)
{
    if (slot < 0 || slot >= HWS_VOICES || !gv[slot]) return;
    AXVoice *v = gv[slot];
    p_AXVoiceBegin(v);
    if (c->stop) {
        p_AXSetVoiceState(v, AX_VOICE_STATE_STOPPED);
        AXVoiceVeData ve = { 0, 0 };
        p_AXSetVoiceVe(v, &ve);
        p_AXVoiceEnd(v);
        return;
    }
    if (c->start) {
        p_AXSetVoiceState(v, AX_VOICE_STATE_STOPPED);
        AXVoiceOffsets off;
        memset(&off, 0, sizeof off);
        off.dataType = AX_VOICE_FORMAT_LPCM16;
        off.loopingEnabled = c->looped ? AX_VOICE_LOOP_ENABLED : AX_VOICE_LOOP_DISABLED;
        off.loopOffset = c->loop_at;
        off.endOffset = c->len - 1;
        off.currentOffset = c->at;
        off.data = c->pcm;
        p_AXSetVoiceOffsets(v, &off);
        p_AXSetVoiceSrcType(v, AX_VOICE_SRC_TYPE_LINEAR);
    }
    if (c->ratio >= 0) {
        float r = c->ratio * 32000.0f / ax_rate;
        if (r > 3.99f) r = 3.99f;
        p_AXSetVoiceSrcRatio(v, r);
    }
    set_ve(slot, c->ve, c->ve_end, c->ramp);
    set_mix(v, c->mix_l, c->mix_r);
    if (c->start) p_AXSetVoiceState(v, AX_VOICE_STATE_PLAYING);
    p_AXVoiceEnd(v);
}

static const hws_backend be = { b_alloc, b_free, b_flush, b_voice };

const void *hwsnd_backend(void)
{
    if (gv_ok) return &be;
    if (gv_failed) return NULL;
    if (!find_ax() || !p_AXIsInit()) { gv_failed = 1; eb_log("sound chip: AX not available, the CPU plays the sound"); return NULL; }
    ax_rate = (float)p_AXGetInputSamplesPerSec();
    if (ax_rate < 8000.0f) ax_rate = 48000.0f;
    for (int i = 0; i < HWS_VOICES; i++) {
        gv[i] = p_AXAcquireVoice(25, NULL, NULL);
        if (!gv[i]) {
            eb_log("sound chip: only %d voices free (needs %d), the CPU plays the sound", i, HWS_VOICES);
            for (int k = 0; k < i; k++) p_AXFreeVoice(gv[k]), gv[k] = NULL;
            gv_failed = 1;
            return NULL;
        }
        p_AXVoiceBegin(gv[i]);
        p_AXSetVoiceType(gv[i], 0);
        p_AXSetVoiceState(gv[i], AX_VOICE_STATE_STOPPED);
        AXVoiceVeData ve = { 0, 0 };
        p_AXSetVoiceVe(gv[i], &ve);
        set_mix(gv[i], 0, 0);
        p_AXVoiceEnd(gv[i]);
    }
    gv_ok = 1;
    eb_log("sound chip: %d voices for the game's sound (AX at %.0f Hz)", HWS_VOICES, ax_rate);
    return &be;
}

void hwsnd_release(void)
{
    if (!gv_ok) return;
    for (int i = 0; i < HWS_VOICES; i++) {
        if (!gv[i]) continue;
        p_AXVoiceBegin(gv[i]);
        p_AXSetVoiceState(gv[i], AX_VOICE_STATE_STOPPED);
        p_AXVoiceEnd(gv[i]);
        p_AXFreeVoice(gv[i]);
        gv[i] = NULL;
    }
    gv_ok = 0;
}
#endif
