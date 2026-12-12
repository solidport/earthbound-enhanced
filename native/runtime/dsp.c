/* Native implementation of the SNES sound chip (S-DSP).
 *
 * Eight voices play compressed (BRR) samples from sound RAM with pitch,
 * 4-point interpolation, ADSR/GAIN envelopes, noise and pitch modulation,
 * mixed into main and echo outputs; the echo unit is an 8-tap FIR filter
 * with feedback over a buffer in sound RAM. Output: 32 kHz stereo.
 *
 * Written from the publicly documented behaviour of the chip. The
 * interpolation kernel is computed here (a Gaussian-shaped curve) rather
 * than taken from the hardware.
 */
#include "dsp.h"
#include "spc_cpu.h"

#include <math.h>
#include <string.h>

enum { ENV_RELEASE, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN };

typedef struct {
    uint16_t brr_addr;     /* current block */
    int      brr_pos;      /* next sample within decoded block (0-15) */
    int16_t  block[16];
    int      block_end, block_loop;
    int16_t  hist[4];      /* last four decoded samples, [3] newest */
    uint32_t pos;          /* 12.12-ish pitch counter */
    int      env, env_mode;
    int      out;          /* last output, used for pitch modulation and OUTX */
    int      active;
    uint32_t kon_count, kon_at;   /* key-ons so far, and the sample of the last (for the sound chip path) */
    uint16_t kon_start, kon_loop; /* the sample's start and loop addresses at that key-on */
    int      env_peak;     /* the highest envelope since dsp_voice_info last looked (since the key-on, if later) */
    int      ended;        /* the sample (not looped) ran out since the key-on */
} voice_t;

int g_dsp_hw;              /* the Wii U's sound chip plays the voices (dsp_hw.c): no mixing here */

static uint8_t regs[128];
static voice_t vc[8];
static int16_t kernel[256][4];
static int kernel_ready;
static uint32_t sample_count;
static uint16_t noise = 0x4000;
static int16_t echo_hist[2][8];
static int echo_pos;
static uint8_t kon_pending;

#define VREG(v, r) regs[((v) << 4) | (r)]

static int16_t ring[DSP_RING * 2];
static unsigned ring_head, ring_tail;

static const uint16_t rate_period[32] = {
    0, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
    64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1 };

static int rate_fires(int rate)
{
    if (rate <= 0) return 0;
    return (sample_count % rate_period[rate & 31]) == 0;
}

static void build_kernel(void)
{
    /* weights for the 4 nearest samples at 256 fractional positions,
     * Gaussian-shaped, each set summing to 2048 (11-bit unity) */
    for (int p = 0; p < 256; p++) {
        double t = p / 256.0, w[4], sum = 0;
        for (int i = 0; i < 4; i++) {
            double d = (i - 2) + (1.0 - t);      /* distance from sample i */
            w[i] = exp(-(d * d) / (2.0 * 0.622 * 0.622));   /* width matched to the chip's response */
            sum += w[i];
        }
        int acc = 0;
        for (int i = 0; i < 3; i++) { kernel[p][i] = (int16_t)lround(w[i] / sum * 2048.0); acc += kernel[p][i]; }
        kernel[p][3] = (int16_t)(2048 - acc);
    }
    kernel_ready = 1;
}

static int clamp16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

static void decode_block(voice_t *v)
{
    uint8_t hdr = g_aram[v->brr_addr];
    int shift = hdr >> 4, filter = (hdr >> 2) & 3;
    v->block_end = hdr & 1;
    v->block_loop = hdr & 2;
    int p1 = v->block[15], p2 = v->block[14];        /* the previous block's last two */
    for (int i = 0; i < 16; i++) {
        uint8_t byte = g_aram[(uint16_t)(v->brr_addr + 1 + i / 2)];
        int n = (i & 1) ? (byte & 0x0F) : (byte >> 4);
        if (n >= 8) n -= 16;
        int s = (shift <= 12) ? ((n << shift) >> 1) : (n < 0 ? -2048 : 0);
        int a1 = p1 >> 1, a2 = p2 >> 1;
        switch (filter) {
        case 1: s += a1 + ((-a1) >> 4); break;
        case 2: s += (a1 << 1) + ((-((a1 << 1) + a1)) >> 5) - a2 + (a2 >> 4); break;
        case 3: s += (a1 << 1) + ((-(a1 + (a1 << 2) + (a1 << 3))) >> 6) - a2 + (((a2 << 1) + a2) >> 4); break;
        default: break;
        }
        s = clamp16(s);
        int16_t out = (int16_t)(s << 1);
        v->block[i] = out;
        p2 = p1; p1 = out;
    }
    v->brr_pos = 0;
}

static void key_on(int i)
{
    voice_t *v = &vc[i];
    uint16_t dir = (uint16_t)(regs[0x5D] << 8);
    uint16_t entry = (uint16_t)(dir + VREG(i, 4) * 4);
    v->brr_addr = (uint16_t)(g_aram[entry] | g_aram[(uint16_t)(entry + 1)] << 8);
    v->kon_start = v->brr_addr;
    v->kon_loop = (uint16_t)(g_aram[(uint16_t)(entry + 2)] | g_aram[(uint16_t)(entry + 3)] << 8);
    v->kon_count++;
    v->kon_at = sample_count;
    v->env_peak = 0;
    v->ended = 0;
    memset(v->hist, 0, sizeof v->hist);
    memset(v->block, 0, sizeof v->block);
    v->pos = 0;
    v->env = 0;
    v->env_mode = ENV_ATTACK;
    v->active = 1;
    regs[0x7C] &= (uint8_t)~(1 << i);              /* ENDX */
    decode_block(v);
}

static int16_t next_brr(int i)
{
    voice_t *v = &vc[i];
    if (v->brr_pos >= 16) {
        if (v->block_end) {
            regs[0x7C] |= (uint8_t)(1 << i);
            if (v->block_loop) {
                uint16_t dir = (uint16_t)(regs[0x5D] << 8);
                uint16_t entry = (uint16_t)(dir + VREG(i, 4) * 4 + 2);
                v->brr_addr = (uint16_t)(g_aram[entry] | g_aram[(uint16_t)(entry + 1)] << 8);
            } else {
                v->env_mode = ENV_RELEASE;
                v->env = 0;
                v->ended = 1;
                v->brr_addr = (uint16_t)(v->brr_addr + 9);
            }
        } else {
            v->brr_addr = (uint16_t)(v->brr_addr + 9);
        }
        decode_block(v);
    }
    return v->block[v->brr_pos++];
}

static void run_envelope(int i)
{
    voice_t *v = &vc[i];
    uint8_t adsr1 = VREG(i, 5), adsr2 = VREG(i, 6), gain = VREG(i, 7);
    if (v->env_mode == ENV_RELEASE) {
        v->env -= 8;
        if (v->env < 0) v->env = 0;
        return;
    }
    if (adsr1 & 0x80) {
        int sl = adsr2 >> 5;
        switch (v->env_mode) {
        case ENV_ATTACK: {
            int rate = ((adsr1 & 0x0F) << 1) | 1;
            if (rate_fires(rate)) v->env += (rate == 31) ? 1024 : 32;
            if (v->env >= 0x7E0) { if (v->env > 0x7FF) v->env = 0x7FF; v->env_mode = ENV_DECAY; }
            break;
        }
        case ENV_DECAY: {
            int rate = (((adsr1 >> 4) & 7) << 1) + 16;
            if (rate_fires(rate)) v->env -= ((v->env - 1) >> 8) + 1;
            if ((v->env >> 8) <= sl) v->env_mode = ENV_SUSTAIN;
            break;
        }
        default:
            if (rate_fires(adsr2 & 0x1F)) v->env -= ((v->env - 1) >> 8) + 1;
            break;
        }
    } else if (gain & 0x80) {
        int rate = gain & 0x1F;
        if (rate_fires(rate)) {
            switch ((gain >> 5) & 3) {
            case 0: v->env -= 32; break;
            case 1: v->env -= ((v->env - 1) >> 8) + 1; break;
            case 2: v->env += 32; break;
            default: v->env += (v->env < 0x600) ? 32 : 8; break;
            }
        }
    } else {
        v->env = (gain & 0x7F) << 4;
    }
    if (v->env < 0) v->env = 0;
    if (v->env > 0x7FF) v->env = 0x7FF;
}

static void dsp_sample(void)
{
    if (!kernel_ready) build_kernel();
    sample_count++;

    /* key on / key off */
    if (kon_pending) {
        for (int i = 0; i < 8; i++) if (kon_pending & (1 << i)) key_on(i);
        kon_pending = 0;
    }
    uint8_t koff = regs[0x5C], flg = regs[0x6C];
    for (int i = 0; i < 8; i++) if (koff & (1 << i)) vc[i].env_mode = ENV_RELEASE;
    if (flg & 0x80) for (int i = 0; i < 8; i++) { vc[i].env_mode = ENV_RELEASE; vc[i].env = 0; }

    /* noise generator */
    if (rate_fires(flg & 0x1F)) {
        int fb = (noise ^ (noise >> 1)) & 1;
        noise = (uint16_t)((noise >> 1) | (fb << 14));
    }

    int main_l = 0, main_r = 0, echo_l = 0, echo_r = 0;
    uint8_t pmon = regs[0x2D], non = regs[0x3D], eon = regs[0x4D];
    for (int i = 0; i < 8; i++) {
        voice_t *v = &vc[i];
        if (!v->active) { VREG(i, 8) = 0; VREG(i, 9) = 0; continue; }
        int pitch = (VREG(i, 2) | VREG(i, 3) << 8) & 0x3FFF;
        if (i > 0 && (pmon & (1 << i))) pitch += ((vc[i - 1].out >> 5) * pitch) >> 10;
        if (pitch < 0) pitch = 0;
        if (pitch > 0x3FFF) pitch = 0x3FFF;

        /* advance through the sample stream */
        while (v->pos >= 0x1000) {
            v->pos -= 0x1000;
            v->hist[0] = v->hist[1]; v->hist[1] = v->hist[2]; v->hist[2] = v->hist[3];
            v->hist[3] = next_brr(i);
        }
        int s;
        if (g_dsp_hw) {
            /* the sound chip makes the sound: only the state goes on here
             * (stream position, ENDX, envelope) */
            v->pos += (uint32_t)pitch;
            run_envelope(i);
            if (v->env > v->env_peak) v->env_peak = v->env;
            v->out = 0;
            VREG(i, 8) = (uint8_t)(v->env >> 4);
            VREG(i, 9) = 0;
            if (v->env_mode == ENV_RELEASE && v->env == 0) v->active = 0;
            continue;
        }
        if (non & (1 << i)) {
            s = (int16_t)(noise << 1);
        } else {
            const int16_t *k = kernel[(v->pos >> 4) & 0xFF];
            s = (k[0] * v->hist[0] + k[1] * v->hist[1] + k[2] * v->hist[2] + k[3] * v->hist[3]) >> 11;
            s = clamp16(s) & ~1;
        }
        v->pos += (uint32_t)pitch;

        run_envelope(i);
        v->out = (s * v->env) >> 11;
        VREG(i, 8) = (uint8_t)(v->env >> 4);
        VREG(i, 9) = (uint8_t)(v->out >> 8);
        if (v->env_mode == ENV_RELEASE && v->env == 0) v->active = 0;

        int l = (v->out * (int8_t)VREG(i, 0)) >> 7;
        int r = (v->out * (int8_t)VREG(i, 1)) >> 7;
        /* the chip saturates after adding each voice */
        main_l = clamp16(main_l + l); main_r = clamp16(main_r + r);
        if (eon & (1 << i)) { echo_l = clamp16(echo_l + l); echo_r = clamp16(echo_r + r); }
    }

    if (g_dsp_hw) return;

    /* echo: read buffer, FIR, feedback, write back */
    uint16_t esa = (uint16_t)(regs[0x6D] << 8);
    int edl = regs[0x7D] & 0x0F;
    int esize = edl ? edl * 0x800 : 4;
    uint16_t ea = (uint16_t)(esa + echo_pos);
    int16_t in_l = (int16_t)(g_aram[ea] | g_aram[(uint16_t)(ea + 1)] << 8);
    int16_t in_r = (int16_t)(g_aram[(uint16_t)(ea + 2)] | g_aram[(uint16_t)(ea + 3)] << 8);
    for (int t = 0; t < 7; t++) { echo_hist[0][t] = echo_hist[0][t + 1]; echo_hist[1][t] = echo_hist[1][t + 1]; }
    echo_hist[0][7] = (int16_t)(in_l >> 1);
    echo_hist[1][7] = (int16_t)(in_r >> 1);
    int fir_l = 0, fir_r = 0;
    for (int t = 0; t < 8; t++) {
        int8_t c = (int8_t)regs[(t << 4) | 0x0F];
        fir_l += (echo_hist[0][t] * c) >> 6;
        fir_r += (echo_hist[1][t] * c) >> 6;
    }
    fir_l = clamp16(fir_l); fir_r = clamp16(fir_r);
    if (!(regs[0x6C] & 0x20)) {
        int efb = (int8_t)regs[0x0D];
        int wl = clamp16(echo_l + ((fir_l * efb) >> 7)) & ~1;
        int wr = clamp16(echo_r + ((fir_r * efb) >> 7)) & ~1;
        g_aram[ea] = (uint8_t)wl; g_aram[(uint16_t)(ea + 1)] = (uint8_t)(wl >> 8);
        g_aram[(uint16_t)(ea + 2)] = (uint8_t)wr; g_aram[(uint16_t)(ea + 3)] = (uint8_t)(wr >> 8);
    }
    echo_pos += 4;
    if (echo_pos >= esize) echo_pos = 0;

    int out_l = clamp16(((main_l * (int8_t)regs[0x0C]) >> 7) + ((fir_l * (int8_t)regs[0x2C]) >> 7));
    int out_r = clamp16(((main_r * (int8_t)regs[0x1C]) >> 7) + ((fir_r * (int8_t)regs[0x3C]) >> 7));
    if (regs[0x6C] & 0x40) out_l = out_r = 0;          /* mute */

    unsigned next = (ring_head + 1) % DSP_RING;
    if (next == ring_tail) ring_tail = (ring_tail + 1) % DSP_RING;
    ring[ring_head * 2] = (int16_t)out_l;
    ring[ring_head * 2 + 1] = (int16_t)out_r;
    ring_head = next;
}

/* ----------------------------------------------------------------- API */
void dsp_voice_info(int i, dsp_vinfo *o)
{
    voice_t *v = &vc[i & 7];
    o->active = v->active;
    o->env_peak = v->env_peak > v->env ? v->env_peak : v->env;
    v->env_peak = v->env;                          /* (from here on: the next look's) */
    o->ended = v->ended;
    o->kon_count = v->kon_count; o->kon_at = v->kon_at;
    o->start = v->kon_start; o->loop = v->kon_loop;
    o->env = v->env;
    o->pitch = (VREG(i, 2) | VREG(i, 3) << 8) & 0x3FFF;
    o->vol_l = (int8_t)VREG(i, 0); o->vol_r = (int8_t)VREG(i, 1);
    o->noise = (regs[0x3D] >> i) & 1;
    o->echo = (regs[0x4D] >> i) & 1;
}
uint32_t dsp_sample_count(void) { return sample_count; }
int dsp_noise_period(void) { int r = regs[0x6C] & 0x1F; return r ? rate_period[r] : 0; }
static uint64_t dsp_cyc;

void dsp_reset(void)
{
    memset(regs, 0, sizeof regs);
    memset(vc, 0, sizeof vc);
    memset(echo_hist, 0, sizeof echo_hist);
    regs[0x6C] = 0xE0;
    echo_pos = 0; kon_pending = 0; noise = 0x4000;
    ring_head = ring_tail = 0;
    dsp_cyc = 0;
}

void dsp_run_to(uint64_t spc_cycles)
{
    while (dsp_cyc + 32 <= spc_cycles) {
        dsp_cyc += 32;
        dsp_sample();
    }
}

uint8_t dsp_read(uint8_t r)
{
    return regs[r & 0x7F];
}

void dsp_write(uint8_t r, uint8_t v)
{
    if (r >= 0x80) return;
    if (r == 0x4C) { kon_pending |= v; regs[r] = v; return; }
    if (r == 0x7C) { regs[r] = 0; return; }              /* writing ENDX clears it */
    regs[r] = v;
}

size_t dsp_audio_read(int16_t *out, size_t max_frames)
{
    size_t n = 0;
    while (n < max_frames && ring_tail != ring_head) {
        out[n * 2] = ring[ring_tail * 2];
        out[n * 2 + 1] = ring[ring_tail * 2 + 1];
        ring_tail = (ring_tail + 1) % DSP_RING;
        n++;
    }
    return n;
}
