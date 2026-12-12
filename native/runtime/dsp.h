/* Native S-DSP (SNES sound chip): 32 kHz stereo output. */
#ifndef EB_DSP_H
#define EB_DSP_H
#include <stddef.h>
#include <stdint.h>

#define DSP_RING 16384     /* ~0.5 s of stereo frames */
#define DSP_RATE 32000

void    dsp_reset(void);
void    dsp_run_to(uint64_t spc_cycles);        /* one sample per 32 SPC cycles */
uint8_t dsp_read(uint8_t r);
void    dsp_write(uint8_t r, uint8_t v);
size_t  dsp_audio_read(int16_t *out, size_t max_frames);

/* For the sound chip path (dsp_hw.c): with g_dsp_hw set, the S-DSP here
 * keeps only its state (key-ons, envelopes, where each sample has got to)
 * and makes no sound; the Wii U's sound chip plays the voices. */
extern int g_dsp_hw;
typedef struct {
    int active;
    uint32_t kon_count, kon_at;   /* key-ons so far; the DSP sample of the last */
    uint16_t start, loop;         /* its sample's BRR start and loop addresses */
    int env;                      /* envelope 0..0x7FF */
    int env_peak;                 /* the highest it was since the last look (since the key-on, if later) */
    int ended;                    /* the voice's sample (not looped) ran out since its key-on */
    int pitch;                    /* 0..0x3FFF, 0x1000 = 32 kHz */
    int vol_l, vol_r;             /* -128..127 */
    int noise, echo;              /* NON, EON bits */
} dsp_vinfo;
void     dsp_voice_info(int i, dsp_vinfo *o);
uint32_t dsp_sample_count(void);
int      dsp_noise_period(void);  /* DSP samples per noise step, 0: none */

#endif
