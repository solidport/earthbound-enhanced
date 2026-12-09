/* Wii U hardware engine: the audio DSP through AX (sndcore2), found at
 * run time like GX2 (docs/HARDWARE.md). For now: a test that plays a short
 * chime on one AX voice of its own, next to the game's sound. */
#include "hwsnd.h"
#include "platform.h"
#include <stdio.h>

#ifndef __WIIU__
int hwsnd_self_test(char *out, size_t cap) { if (cap) snprintf(out, cap, "Sound chip test: Wii U only"); return 0; }
#else

#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include <sndcore2/core.h>
#include <sndcore2/device.h>
#include <sndcore2/voice.h>

extern int OSDynLoad_Acquire(const char *name, void **module) __attribute__((weak));
extern int OSDynLoad_FindExport(void *module, int is_data, const char *name, void **addr) __attribute__((weak));

#define AX_FUNCS(X) \
    X(AXIsInit) X(AXGetInputSamplesPerSec) X(AXAcquireVoice) X(AXFreeVoice) X(AXVoiceBegin) X(AXVoiceEnd) \
    X(AXSetVoiceType) X(AXSetVoiceVe) X(AXSetVoiceDeviceMix) X(AXSetVoiceOffsets) X(AXSetVoiceSrcType) \
    X(AXSetVoiceSrcRatio) X(AXSetVoiceState) X(AXIsVoiceRunning)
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
#endif
