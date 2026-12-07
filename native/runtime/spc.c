/* Sound processor side: memory-mapped registers, timers, CPU<->SPC ports,
 * and the boot-loader handoff. Runs the translated driver (spc_exec) in
 * time slices so it stays in step with the main CPU. */
#include "spc_cpu.h"
#include "eb_game.h"
#include "dsp.h"
#include "snes_hw.h"

#include <string.h>

spc_t spc;
uint8_t g_aram[0x10000];

static uint8_t control, dspaddr;
uint8_t g_spc_in[4];       /* written by the main CPU, read by the driver at $F4-$F7 */
uint8_t g_spc_out[4];      /* written by the driver, read by the main CPU */
static uint8_t t_target[3], t_count[3], t_out[3];
static uint64_t t_last[3];
static const unsigned t_period[3] = { 128, 128, 16 };   /* 8 kHz, 8 kHz, 64 kHz */
static unsigned unknown_reports;

static void timers_catch_up(void)
{
    for (int t = 0; t < 3; t++) {
        uint64_t ticks = (spc.cyc - t_last[t]) / t_period[t];
        t_last[t] += ticks * t_period[t];
        if (!(control & (1 << t))) continue;
        unsigned target = t_target[t] ? t_target[t] : 256;
        while (ticks--) {
            if (++t_count[t] >= target) { t_count[t] = 0; t_out[t] = (t_out[t] + 1) & 0x0F; }
        }
    }
}

uint8_t spc_io_read(uint16_t a)
{
    switch (a) {
    case 0xF2: return dspaddr;
    case 0xF3: dsp_run_to(spc.cyc); return dsp_read(dspaddr & 0x7F);
    case 0xF4: case 0xF5: case 0xF6: case 0xF7: return g_spc_in[a - 0xF4];
    case 0xFD: case 0xFE: case 0xFF: {
        timers_catch_up();
        uint8_t v = t_out[a - 0xFD];
        t_out[a - 0xFD] = 0;
        return v;
    }
    default: return g_aram[a];
    }
}

void spc_io_write(uint16_t a, uint8_t v)
{
    g_aram[a] = v;
    switch (a) {
    case 0xF1:
        timers_catch_up();
        for (int t = 0; t < 3; t++)
            if ((v & (1 << t)) && !(control & (1 << t))) { t_count[t] = 0; t_out[t] = 0; }
        if (v & 0x10) { g_spc_in[0] = 0; g_spc_in[1] = 0; }
        if (v & 0x20) { g_spc_in[2] = 0; g_spc_in[3] = 0; }
        control = v;
        break;
    case 0xF2: dspaddr = v; break;
    case 0xF3: dsp_run_to(spc.cyc); dsp_write(dspaddr, v); break;
    case 0xF4: case 0xF5: case 0xF6: case 0xF7: g_spc_out[a - 0xF4] = v; break;
    case 0xFA: case 0xFB: case 0xFC: timers_catch_up(); t_target[a - 0xFA] = v; break;
    default: break;
    }
}

void spc_unknown(uint16_t pc)
{
    if (unknown_reports++ < 8) hw_log("sound: no translated driver code at %04X", pc);
    spc.halted = 1;
}

void spc_reset(void)
{
    memset(&spc, 0, sizeof spc);
    memset(g_aram, 0, sizeof g_aram);
    memset(g_spc_in, 0, sizeof g_spc_in);
    memset(g_spc_out, 0, sizeof g_spc_out);
    memset(t_count, 0, sizeof t_count);
    memset(t_out, 0, sizeof t_out);
    memset(t_last, 0, sizeof t_last);
    control = 0x80; dspaddr = 0;
    unknown_reports = 0;
    dsp_reset();
}

/* the boot loader handed control to the uploaded driver */
void spc_start(uint16_t pc)
{
    spc.pc = pc;
    spc.sp = 0xEF;
    spc.psw = 0x02;
    spc.a = spc.x = spc.y = 0;
    spc.halted = 0;
    spc.running = 1;
}

/* the driver jumped back to the boot loader ($FFC0) */
void spc_enter_ipl(void)
{
    spc.running = 0;
    hw_apu_enter_ipl();
}

void spc_run_until(uint64_t target)
{
    if (target <= spc.cyc) return;
    if (spc.running && !spc.halted) {
        spc.target = target;
        while (spc.cyc < target && spc.running && !spc.halted) g_game->spc_exec();
    }
    if (spc.cyc < target) spc.cyc = target;     /* idle (loader / halted) */
    timers_catch_up();
    dsp_run_to(spc.cyc);
}
