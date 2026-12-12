/* The SNES sound chip's eight voices played by a hardware sound chip.
 *
 * With g_dsp_hw set, dsp.c keeps only the S-DSP's state (key-ons, envelopes,
 * how far each sample has got) and mixes nothing. Once a frame this file
 * hands each voice to a voice of the hardware chip (the Wii U's AX, through
 * the backend g_hws):
 *  - a sample is decoded from BRR to 16-bit PCM once, when first keyed on,
 *    and kept (a looped sample: its start, then its loop twice, so the loop
 *    the chip repeats was decoded the way the S-DSP decodes it then);
 *  - each PCM starts with HWS_LEAD silent samples, so a key-on that came
 *    part-way through the frame starts that many samples into the next one
 *    (the chip plays one frame later than the game, like the CPU path's
 *    buffer). The chip goes through that silence at the note's own speed,
 *    so it starts off x speed samples before the sound (lead_at): a low
 *    bass note, played slowly, otherwise started up to a quarter of a
 *    second late, and a short one not at all;
 *  - the pitch is the playback speed, the envelope a volume ramp from where
 *    it was at the frame's start to where it is at its end (a key-on's frame:
 *    from the attack's peak, so a struck note keeps its strike), VOL and
 *    MVOL the left and right volumes;
 *  - the chip is a frame behind, so a voice that stops in a frame (a sample
 *    run out, a note let go) is not stopped with it: a sample that ran out
 *    plays to its own end, a note let go gets that last frame, fading a
 *    little, and stops at the next (short notes, a bass line's, kept whole);
 *  - the echo (a delay with feedback through an 8-tap filter in the S-DSP)
 *    is HWS_TAPS more voices per voice, each replaying the voice EDL x 16 ms
 *    later per tap, quieter by the feedback and the filter's gain.
 * Not carried over: pitch modulation (EarthBound does not use it), the
 * filter's tone (only its gain) and the S-DSP's own interpolation (the chip
 * resamples). The same backend drives a software model in the tests.
 */
#include "dsp_hw.h"
#include "dsp.h"
#include "spc_cpu.h"

#include <stdio.h>
#include <string.h>

const hws_backend *g_hws;

/* ------------------------------------------------------------ the samples */
#define MAX_PCM    160
#define PCM_BUDGET (12u << 20)        /* bytes of decoded samples kept */
#define MAX_BLOCKS 4096

typedef struct {
    uint16_t start, loop;
    uint32_t hash;
    int nblk_a, nblk_b;               /* blocks from start to the end; from loop to the end (0: not looped) */
    int16_t *pcm;
    uint32_t len, loop_at;
    uint32_t used;                    /* the frame it was last played in */
} pcm_t;

static pcm_t pcms[MAX_PCM];
static size_t pcm_bytes;
static uint32_t frame_no;
static unsigned decoded, reused;

static int clamp16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

/* where a voice starts in its PCM so its sound begins `off` samples (32 kHz)
 * from now, played at `ratio`: the silent lead goes by at that speed */
static uint32_t lead_at(uint32_t off, float ratio)
{
    float lead = (float)off * ratio;
    return lead < (float)HWS_LEAD ? HWS_LEAD - (uint32_t)lead : 0;
}

/* blocks from addr to its end block; the bytes' hash */
static int walk(uint16_t addr, uint32_t *h, int *loops)
{
    int n = 0;
    for (;;) {
        for (int i = 0; i < 9; i++) { *h ^= g_aram[(uint16_t)(addr + i)]; *h *= 16777619u; }
        uint8_t hdr = g_aram[addr];
        n++;
        if (hdr & 1) { *loops = (hdr & 2) != 0; return n; }
        if (n >= MAX_BLOCKS) { *loops = 0; return n; }
        addr = (uint16_t)(addr + 9);
    }
}

/* as dsp.c decodes a block (p1, p2: the last two samples so far) */
static void decode(uint16_t addr, int nblk, int16_t *out, int *p1, int *p2)
{
    for (int b = 0; b < nblk; b++, addr = (uint16_t)(addr + 9)) {
        uint8_t hdr = g_aram[addr];
        int shift = hdr >> 4, filter = (hdr >> 2) & 3;
        for (int i = 0; i < 16; i++) {
            uint8_t byte = g_aram[(uint16_t)(addr + 1 + i / 2)];
            int n = (i & 1) ? (byte & 0x0F) : (byte >> 4);
            if (n >= 8) n -= 16;
            int s = (shift <= 12) ? ((n << shift) >> 1) : (n < 0 ? -2048 : 0);
            int a1 = *p1 >> 1, a2 = *p2 >> 1;
            switch (filter) {
            case 1: s += a1 + ((-a1) >> 4); break;
            case 2: s += (a1 << 1) + ((-((a1 << 1) + a1)) >> 5) - a2 + (a2 >> 4); break;
            case 3: s += (a1 << 1) + ((-(a1 + (a1 << 2) + (a1 << 3))) >> 6) - a2 + (((a2 << 1) + a2) >> 4); break;
            default: break;
            }
            int16_t o = (int16_t)(clamp16(s) << 1);
            *out++ = o;
            *p2 = *p1; *p1 = o;
        }
    }
}

static void pcm_free(pcm_t *p)
{
    if (p->pcm) { g_hws->free(p->pcm); pcm_bytes -= (size_t)p->len * 2; }
    memset(p, 0, sizeof *p);
}

static pcm_t *pcm_for(uint16_t start, uint16_t loop)
{
    uint32_t h = 2166136261u;
    int la = 0, lb = 0;
    int na = walk(start, &h, &la), nb = 0;
    if (la) nb = walk(loop, &h, &lb);
    pcm_t *free_slot = NULL, *oldest = NULL;
    for (int i = 0; i < MAX_PCM; i++) {
        pcm_t *p = &pcms[i];
        if (!p->pcm) { if (!free_slot) free_slot = p; continue; }
        if (p->start == start && p->loop == loop && p->hash == h && p->nblk_a == na && p->nblk_b == nb) {
            p->used = frame_no; reused++;
            return p;
        }
        if (frame_no - p->used > 120 && (!oldest || p->used < oldest->used)) oldest = p;   /* not heard for 2 s */
    }
    uint32_t len = HWS_LEAD + (uint32_t)na * 16 + (uint32_t)nb * 32;
    while ((pcm_bytes + len * 2 > PCM_BUDGET || !free_slot) && oldest) {
        pcm_free(oldest);
        if (!free_slot) free_slot = oldest;
        oldest = NULL;
        for (int i = 0; i < MAX_PCM; i++)
            if (pcms[i].pcm && frame_no - pcms[i].used > 120 && (!oldest || pcms[i].used < oldest->used)) oldest = &pcms[i];
    }
    if (!free_slot) return NULL;
    int16_t *buf = g_hws->alloc((size_t)len * 2);
    if (!buf) return NULL;
    memset(buf, 0, HWS_LEAD * 2);
    int p1 = 0, p2 = 0;
    decode(start, na, buf + HWS_LEAD, &p1, &p2);
    uint32_t loop_at = HWS_LEAD + (uint32_t)na * 16;
    if (nb) {
        /* the loop twice: the chip goes back to the second, which was
         * decoded after the loop, as it is every time round after the first */
        decode(loop, nb, buf + loop_at, &p1, &p2);
        loop_at += (uint32_t)nb * 16;
        decode(loop, nb, buf + loop_at, &p1, &p2);
    }
    g_hws->flush(buf, (size_t)len * 2);
    *free_slot = (pcm_t){ start, loop, h, na, nb, buf, len, loop_at, frame_no };
    pcm_bytes += (size_t)len * 2;
    decoded++;
    return free_slot;
}

/* white noise as the S-DSP makes it, one step a sample: played slower for
 * its slower rates */
#define NOISE_LEN 32768
static int16_t *noise_pcm;
static pcm_t noise_entry;
static pcm_t *noise_for(void)
{
    if (!noise_pcm) {
        noise_pcm = g_hws->alloc((HWS_LEAD + NOISE_LEN) * 2);
        if (!noise_pcm) return NULL;
        memset(noise_pcm, 0, HWS_LEAD * 2);
        uint16_t n = 0x4000;
        for (int i = 0; i < NOISE_LEN; i++) {
            int fb = (n ^ (n >> 1)) & 1;
            n = (uint16_t)((n >> 1) | (fb << 14));
            noise_pcm[HWS_LEAD + i] = (int16_t)(n << 1);
        }
        g_hws->flush(noise_pcm, (HWS_LEAD + NOISE_LEN) * 2);
        noise_entry = (pcm_t){ 0, 0, 0, 0, 1, noise_pcm, HWS_LEAD + NOISE_LEN, HWS_LEAD, 0 };
    }
    return &noise_entry;
}

/* ------------------------------------------------------------- the voices */
/* what one S-DSP voice did in one frame: the echo copies replay it */
typedef struct {
    uint32_t s0, s1;                  /* DSP samples it covers */
    int kon;                          /* keyed on in it, at kon_at */
    uint32_t kon_at;
    pcm_t *pcm;
    float ratio;
    uint16_t ve0, ve1;
    float gl, gr;                     /* left, right gain before MVOL */
    int echo, active;
} rec_t;
#define NREC 64

static struct {
    uint32_t kon_count;
    pcm_t *pcm;
    uint16_t ve;
    int playing;
    int fading;                       /* its S-DSP voice stopped last frame: the chip's last frame of it */
    rec_t rec[NREC];
    int nrec;                         /* records written so far (ring) */
} vs[8];
static int tap_playing[8][HWS_TAPS];
static pcm_t *tap_pcm[8][HWS_TAPS];
static uint32_t s_prev;
static int started;

static uint16_t to_vol(float g)
{
    if (g < 0) g = -g;                /* the S-DSP's negative volumes (phase): as positive */
    float v = g * 32768.0f;
    return v > 65535.0f ? 65535 : (uint16_t)v;
}

/* a voice's volume (0x8000 = 1) at DSP sample t, from its records */
static int ve_at(const rec_t *r, uint32_t t)
{
    if (!r->active && !r->kon) return 0;
    uint32_t n = r->s1 - r->s0;
    if (!n) return r->ve1;
    return r->ve0 + (int)((int64_t)(r->ve1 - r->ve0) * (int64_t)(t - r->s0) / (int64_t)n);
}
static const rec_t *rec_at(int i, uint32_t t)
{
    for (int k = 1; k <= NREC && k <= vs[i].nrec; k++) {
        const rec_t *r = &vs[i].rec[(vs[i].nrec - k) % NREC];
        if (t >= r->s0 && t < r->s1) return r;
        if (t >= r->s1) return NULL;        /* in a gap (paused) */
    }
    return NULL;
}

static void stop_slot(int slot)
{
    hws_cmd c;
    memset(&c, 0, sizeof c);
    c.stop = 1;
    g_hws->voice(slot, &c);
}

void dsp_hw_stop(void)
{
    if (!g_hws) return;
    for (int s = 0; s < HWS_VOICES; s++) stop_slot(s);
    for (int i = 0; i < 8; i++) { vs[i].playing = 0; vs[i].pcm = NULL; vs[i].nrec = 0; }
    memset(tap_playing, 0, sizeof tap_playing);
    started = 0;
}

void dsp_hw_pause(void)
{
    if (!g_hws || !started) return;
    /* silent, but each keeps its place: the notes go on when the game does */
    for (int s = 0; s < HWS_VOICES; s++) {
        hws_cmd c;
        memset(&c, 0, sizeof c);
        c.ratio = -1;                    /* keep */
        c.mix_l = c.mix_r = 0;
        c.ve = c.ve_end = 0;
        g_hws->voice(s, &c);
    }
    for (int i = 0; i < 8; i++) vs[i].ve = 0;
}

void dsp_hw_frame(int volume)
{
    if (!g_hws) return;
    uint32_t s1 = dsp_sample_count();
    if (!started) { s_prev = s1; started = 1; for (int i = 0; i < 8; i++) { dsp_vinfo d; dsp_voice_info(i, &d); vs[i].kon_count = d.kon_count; } }
    uint32_t s0 = s_prev, n = s1 - s0;
    s_prev = s1;
    if (n == 0) { dsp_hw_pause(); return; }
    if (n > HWS_LEAD) s0 = s1 - HWS_LEAD, n = HWS_LEAD;   /* a long stall: no later than the lead allows */
    frame_no++;

    float mvl = (int8_t)dsp_read(0x0C) / 128.0f, mvr = (int8_t)dsp_read(0x1C) / 128.0f;
    float user = volume / 256.0f;
    if (dsp_read(0x6C) & 0x40) user = 0;                  /* muted */
    int period = dsp_noise_period();

    for (int i = 0; i < 8; i++) {
        dsp_vinfo d;
        dsp_voice_info(i, &d);
        hws_cmd c;
        memset(&c, 0, sizeof c);
        c.ratio = d.noise ? (period ? 1.0f / (float)period : 0.0f) : (float)d.pitch / 4096.0f;
        uint16_t ve_end = (uint16_t)(d.env * 16);
        int kon = d.kon_count != vs[i].kon_count;
        vs[i].kon_count = d.kon_count;
        if (kon && d.kon_at >= s0 && d.kon_at < s1 + 1) {
            pcm_t *p = d.noise ? noise_for() : pcm_for(d.start, d.loop);
            vs[i].pcm = p;
            if (p) {
                uint32_t off = d.kon_at - s0;
                c.start = 1;
                c.pcm = p->pcm; c.len = p->len; c.loop_at = p->loop_at; c.looped = p->nblk_b != 0;
                c.at = lead_at(off, c.ratio);
                /* from the attack's peak (most are instant: a drum, a plucked
                 * bass), not from nothing, which lost the strike */
                vs[i].ve = (uint16_t)(d.env_peak * 16);
                vs[i].playing = 1;
                vs[i].fading = 0;
            }
        } else if (kon) {
            vs[i].pcm = NULL;                               /* keyed on outside the frame: missed */
        }
        if (vs[i].pcm) vs[i].pcm->used = frame_no;
        rec_t *r = &vs[i].rec[vs[i].nrec % NREC];
        *r = (rec_t){ s0, s1, c.start, d.kon_at, vs[i].pcm, c.ratio, vs[i].ve, ve_end,
                      d.vol_l / 128.0f, d.vol_r / 128.0f, d.echo, d.active && vs[i].playing };
        vs[i].nrec++;
        if (!vs[i].playing) continue;
        if (!d.active && vs[i].pcm && !vs[i].fading && !(d.ended && !d.noise && !vs[i].pcm->nblk_b)) {
            /* let go (or cut) in this frame: the chip's copy, a frame behind,
             * still has this frame of it to play. It goes on, fading a
             * little, and stops at the next frame */
            c.ve = vs[i].ve; c.ve_end = (uint16_t)(vs[i].ve / 2); c.ramp = n;
            c.mix_l = to_vol(r->gl * mvl * user);
            c.mix_r = to_vol(r->gr * mvr * user);
            g_hws->voice(i, &c);
            r->ve1 = c.ve_end; r->active = 1;               /* (its echo too) */
            vs[i].ve = c.ve_end;
            vs[i].fading = 1;
            continue;
        }
        if (!d.active && vs[i].pcm && d.ended && !d.noise && !vs[i].pcm->nblk_b) {
            /* the sample ran out in this frame: the chip's copy, a frame
             * behind, plays to its own end at the volume it has (the S-DSP
             * keeps the envelope up to the last sample) and stops there */
            c.ve = c.ve_end = vs[i].ve; c.ramp = 0;
            c.mix_l = to_vol(r->gl * mvl * user);
            c.mix_r = to_vol(r->gr * mvr * user);
            g_hws->voice(i, &c);
            r->ve1 = r->ve0; r->active = 1;                 /* (its echo too) */
            vs[i].playing = 0;
            continue;
        }
        if (!d.active || !vs[i].pcm) {
            stop_slot(i);
            vs[i].playing = 0;
            vs[i].fading = 0;
            vs[i].ve = 0;
            continue;
        }
        c.ve = vs[i].ve; c.ve_end = ve_end; c.ramp = n;
        c.mix_l = to_vol(r->gl * mvl * user);
        c.mix_r = to_vol(r->gr * mvr * user);
        g_hws->voice(i, &c);
        vs[i].ve = ve_end;
    }

    /* ---- the echo: each tap replays its voice EDL x 16 ms x tap later */
    int edl = dsp_read(0x7D) & 0x0F;
    int echo_on = edl && !(dsp_read(0x6C) & 0x20);
    float fir = 0;
    for (int t = 0; t < 8; t++) fir += (int8_t)dsp_read((uint8_t)((t << 4) | 0x0F));
    fir /= 128.0f;                                            /* the filter's gain for steady sound */
    float efb = (int8_t)dsp_read(0x0D) / 128.0f * fir;
    float evl = (int8_t)dsp_read(0x2C) / 128.0f * fir, evr = (int8_t)dsp_read(0x3C) / 128.0f * fir;
    if (efb < 0) efb = -efb;
    if (evl < 0) evl = -evl;
    if (evr < 0) evr = -evr;
    for (int i = 0; i < 8; i++) {
        float fb = 1.0f;
        for (int k = 0; k < HWS_TAPS; k++, fb *= efb) {
            int slot = 8 + i * HWS_TAPS + k;
            uint32_t D = (uint32_t)(k + 1) * (uint32_t)edl * 512u;
            const rec_t *now = echo_on && s0 >= D ? rec_at(i, s0 - D) : NULL;
            const rec_t *end = echo_on && s1 > D ? rec_at(i, s1 - 1 - D) : NULL;
            /* a key-on in the window [s0 - D, s1 - D): start the copy */
            hws_cmd c;
            memset(&c, 0, sizeof c);
            const rec_t *kr = NULL;
            if (echo_on)
                for (int j = 1; j <= NREC && j <= vs[i].nrec; j++) {
                    const rec_t *r = &vs[i].rec[(vs[i].nrec - j) % NREC];
                    if (r->s1 + D <= s0) break;
                    if (r->kon && r->pcm && r->kon_at + D >= s0 && r->kon_at + D < s1) { kr = r; break; }
                }
            if (kr) {
                pcm_t *p = kr->pcm;
                uint32_t off = kr->kon_at + D - s0;
                c.start = 1;
                c.pcm = p->pcm; c.len = p->len; c.loop_at = p->loop_at; c.looped = p->nblk_b != 0;
                c.at = lead_at(off, kr->ratio);
                tap_playing[i][k] = 1;
                tap_pcm[i][k] = p;
                now = kr;
                if (!end) end = kr;
            }
            if (!tap_playing[i][k]) continue;
            if (tap_pcm[i][k]) tap_pcm[i][k]->used = frame_no;
            const rec_t *g = end ? end : now;
            if (!g || !g->echo || (!now && !end) || (g->pcm != tap_pcm[i][k])) {
                stop_slot(slot);
                tap_playing[i][k] = 0;
                continue;
            }
            c.ratio = g->ratio;
            c.ve = (uint16_t)(now ? ve_at(now, s0 - D > now->s0 ? s0 - D : now->s0) : 0);
            c.ve_end = (uint16_t)(end ? ve_at(end, s1 - D) : 0);
            c.ramp = n;
            c.mix_l = to_vol(g->gl * evl * fb * user);
            c.mix_r = to_vol(g->gr * evr * fb * user);
            g_hws->voice(slot, &c);
        }
    }
}

void dsp_hw_stats(char *out, size_t cap)
{
    int n = 0;
    for (int i = 0; i < MAX_PCM; i++) n += pcms[i].pcm != NULL;
    snprintf(out, cap, "%d samples kept (%u KB), %u decoded, %u reused", n, (unsigned)(pcm_bytes >> 10), decoded, reused);
}
