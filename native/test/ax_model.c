/* A software model of the hardware voices dsp_hw.c drives (what the Wii U's
 * AX does with them: play 16-bit samples at a speed, with a volume ramp and
 * left/right volumes, looping), so the sound chip path can be checked on a
 * PC against the CPU's own S-DSP mix (jittest: EB_WAV, EB_SNDHW). */
#include "dsp_hw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int playing;
    const int16_t *pcm;
    uint32_t len, loop_at;
    int looped;
    double pos, ratio;
    float ve, dve;
    uint32_t ramp;
    float ml, mr;
} mv_t;
static mv_t mv[HWS_VOICES];
static unsigned starts, cmds;

static void *m_alloc(size_t n) { return malloc(n); }
static void m_free(void *p) { free(p); }
static void m_flush(void *p, size_t n) { (void)p; (void)n; }
static void m_voice(int slot, const hws_cmd *c)
{
    mv_t *v = &mv[slot];
    cmds++;
    if (c->stop) { v->playing = 0; return; }
    if (c->start) {
        v->pcm = c->pcm; v->len = c->len; v->loop_at = c->loop_at; v->looped = c->looped;
        v->pos = c->at; v->playing = 1; starts++;
    }
    if (c->ratio >= 0) v->ratio = c->ratio;
    v->ve = c->ve / 32768.0f;
    v->ramp = c->ramp;
    v->dve = c->ramp ? (c->ve_end - c->ve) / 32768.0f / (float)c->ramp : 0;
    if (!c->ramp) v->ve = c->ve_end / 32768.0f;
    v->ml = c->mix_l / 32768.0f; v->mr = c->mix_r / 32768.0f;
}

const hws_backend ax_model = { m_alloc, m_free, m_flush, m_voice };

/* n stereo samples at 32 kHz */
void ax_model_render(int16_t *out, int n)
{
    for (int k = 0; k < n; k++) {
        float l = 0, r = 0;
        for (int i = 0; i < HWS_VOICES; i++) {
            mv_t *v = &mv[i];
            if (!v->playing) continue;
            uint32_t p = (uint32_t)v->pos;
            float f = (float)(v->pos - p);
            uint32_t q = p + 1;
            if (q >= v->len) q = v->looped ? v->loop_at : p;
            float s = v->pcm[p] + (v->pcm[q] - v->pcm[p]) * f;
            s *= v->ve;
            l += s * v->ml; r += s * v->mr;
            if (v->ramp) { v->ve += v->dve; v->ramp--; }
            v->pos += v->ratio;
            if (v->pos >= v->len) {
                if (v->looped) v->pos = v->loop_at + (v->pos - v->len);
                else v->playing = 0;
            }
        }
        out[k * 2] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        out[k * 2 + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
}

void ax_model_stats(void) { fprintf(stderr, "ax model: %u starts, %u commands\n", starts, cmds); }
