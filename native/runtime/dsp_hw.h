/* The SNES sound chip's voices played by a hardware sound chip (the Wii U's
 * AX voices), instead of mixed by the CPU: see dsp_hw.c. */
#ifndef EB_DSP_HW_H
#define EB_DSP_HW_H
#include <stddef.h>
#include <stdint.h>

#define HWS_LEAD   2048     /* silent samples before each sample's sound (key-ons start mid-frame) */
#define HWS_TAPS   3        /* echo copies of each voice */
#define HWS_VOICES (8 * (1 + HWS_TAPS))

/* what one hardware voice does from now until the next frame */
typedef struct {
    int start;                  /* start playing pcm (from offset `at`) */
    int stop;                   /* stop and stay silent */
    const int16_t *pcm;         /* 16-bit samples at 32 kHz (with HWS_LEAD silent ones first) */
    uint32_t len;               /* samples in pcm */
    uint32_t loop_at;           /* where a looped sample goes back to */
    int looped;
    uint32_t at;                /* start: the first sample to play */
    float ratio;                /* playback speed (1: 32 kHz) */
    uint16_t ve, ve_end;        /* volume now and at the end of the frame (0x8000 = 1), ramped */
    uint32_t ramp;              /* over this many samples */
    uint16_t mix_l, mix_r;      /* left and right (0x8000 = 1) */
} hws_cmd;

typedef struct {
    void *(*alloc)(size_t bytes);                  /* memory the sound chip can read */
    void  (*free)(void *p);
    void  (*flush)(void *p, size_t bytes);         /* written by the CPU: make it visible */
    void  (*voice)(int slot, const hws_cmd *c);    /* slot: 0..HWS_VOICES-1 */
} hws_backend;

extern const hws_backend *g_hws;                   /* set by the frontend; NULL: the CPU mixes */

void dsp_hw_frame(int volume);     /* after the game's frame: the voices to the chip (volume 0..256) */
void dsp_hw_pause(void);           /* the game is paused (menu): silence, voices kept */
void dsp_hw_stop(void);            /* leaving the sound chip path: stop every voice */
void dsp_hw_stats(char *out, size_t cap);

#endif
