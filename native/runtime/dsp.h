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

#endif
