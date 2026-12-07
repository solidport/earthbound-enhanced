/* M0 diagnostics app for Wii U (Aroma).
 *
 * Proves the pipeline end to end before any game code runs:
 *   - builds and launches as a WUHB from the Wii U Menu
 *   - finds and verifies the ROM the patcher put on the SD card
 *   - reads every supported controller and shows it live on TV + GamePad
 *   - writes a debug log to the SD card and over UDP
 * Exit with the HOME button.
 */
#include "log.h"
#include "rominfo.h"
#include "version.h"

#include <coreinit/cache.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/screen.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <vpad/input.h>
#include <whb/proc.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_PATH EB_SD_ROOT "/rom/earthbound.sfc"

static void *tv_buf, *drc_buf;
static size_t tv_size, drc_size;

static void screen_init(void)
{
    OSScreenInit();
    tv_size = OSScreenGetBufferSizeEx(SCREEN_TV);
    drc_size = OSScreenGetBufferSizeEx(SCREEN_DRC);
    tv_buf = MEMAllocFromDefaultHeapEx(tv_size, 0x100);
    drc_buf = MEMAllocFromDefaultHeapEx(drc_size, 0x100);
    OSScreenSetBufferEx(SCREEN_TV, tv_buf);
    OSScreenSetBufferEx(SCREEN_DRC, drc_buf);
    OSScreenEnableEx(SCREEN_TV, TRUE);
    OSScreenEnableEx(SCREEN_DRC, TRUE);
}

static void screen_shutdown(void)
{
    if (tv_buf) MEMFreeToDefaultHeap(tv_buf);
    if (drc_buf) MEMFreeToDefaultHeap(drc_buf);
    tv_buf = drc_buf = NULL;
}

static int row;
static void put(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void put(const char *fmt, ...)
{
    char line[100];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    OSScreenPutFontEx(SCREEN_TV, 0, row, line);
    OSScreenPutFontEx(SCREEN_DRC, 0, row, line);
    row++;
}

/* ---------------------------------------------------------------- ROM ---- */

static char rom_status[96] = "not checked";
static char rom_detail[96] = "";

static void check_rom(void)
{
    FILE *f = fopen(ROM_PATH, "rb");
    if (!f) {
        snprintf(rom_status, sizeof rom_status, "MISSING - run ebpatch on your PC");
        eb_log("ROM: not found at %s", ROM_PATH);
        return;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    uint8_t *buf = (n > 0 && n < 8 * 1024 * 1024) ? malloc((size_t)n) : NULL;
    size_t got = buf ? fread(buf, 1, (size_t)n, f) : 0;
    fclose(f);
    if (!buf || got != (size_t)n) {
        snprintf(rom_status, sizeof rom_status, "READ ERROR");
        eb_log("ROM: read failed (size %ld, got %u)", n, (unsigned)got);
        free(buf);
        return;
    }

    eb_rom_info info;
    OSTime t0 = OSGetTime();
    int ok = eb_rom_identify(buf, got, &info);
    unsigned ms = (unsigned)OSTicksToMilliseconds(OSGetTime() - t0);
    free(buf);

    snprintf(rom_status, sizeof rom_status, "%s", ok ? "OK - EarthBound (USA) verified" : eb_rom_kind_name(info.kind));
    snprintf(rom_detail, sizeof rom_detail, "sha1 %.16s...  \"%s\"  (%u ms)", info.sha1, info.title, ms);
    eb_log("ROM: %s | sha1 %s | title '%s' | %u bytes | hashed in %u ms",
           ok ? "verified" : "REJECTED", info.sha1, info.title, (unsigned)info.size, ms);
}

/* ------------------------------------------------------------ input ---- */

static const char *ext_name(int t)
{
    switch (t) {
    case 0:  return "Wii Remote";
    case 1:  return "Wii Remote + Nunchuk";
    case 2:  return "Wii Remote + Classic";
    case 5:  return "Wii Remote + MotionPlus";
    case 6:  return "Wii Remote + M+ + Nunchuk";
    case 7:  return "Wii Remote + M+ + Classic";
    case 31: return "Wii U Pro Controller";
    case 255: return "connecting...";
    default: return "Unknown extension";
    }
}

static uint32_t last_vpad_hold;
static uint32_t last_kpad_hold[4];
static int last_kpad_type[4] = { -1, -1, -1, -1 };

static void draw_vpad(void)
{
    VPADStatus v;
    VPADReadError err;
    VPADRead(VPAD_CHAN_0, &v, 1, &err);
    if (err != VPAD_READ_SUCCESS) {
        put("GamePad      : no data (err %d)", (int)err);
        return;
    }
    put("GamePad      : buttons %08X  L(%+.2f,%+.2f) R(%+.2f,%+.2f)",
        (unsigned)v.hold, v.leftStick.x, v.leftStick.y, v.rightStick.x, v.rightStick.y);
    if (v.tpNormal.touched)
        put("  touch      : %u,%u", (unsigned)v.tpNormal.x, (unsigned)v.tpNormal.y);
    else
        put("  touch      : -");

    if (v.hold != last_vpad_hold) {
        eb_log("input: GamePad buttons %08X", (unsigned)v.hold);
        last_vpad_hold = v.hold;
    }
}

static void draw_kpad(int chan)
{
    KPADStatus k;
    KPADError err = KPAD_ERROR_OK;
    memset(&k, 0, sizeof k);
    int n = KPADReadEx((KPADChan)chan, &k, 1, &err);

    if (n <= 0 && err != KPAD_ERROR_OK && err != KPAD_ERROR_NO_SAMPLES) {
        put("Pad %d        : not connected", chan + 1);
        if (last_kpad_type[chan] != -1) {
            eb_log("input: wireless pad %d disconnected", chan + 1);
            last_kpad_type[chan] = -1;
        }
        return;
    }
    if (n <= 0) {   /* connected but no new sample this frame */
        put("Pad %d        : %s (idle)", chan + 1,
            last_kpad_type[chan] >= 0 ? ext_name(last_kpad_type[chan]) : "waiting");
        return;
    }

    int type = k.extensionType;
    uint32_t hold;
    switch (type) {
    case 2: case 7:
        hold = k.classic.hold;
        put("Pad %d        : %s  buttons %08X  L(%+.2f,%+.2f)", chan + 1, ext_name(type),
            (unsigned)hold, k.classic.leftStick.x, k.classic.leftStick.y);
        break;
    case 31:
        hold = k.pro.hold;
        put("Pad %d        : %s  buttons %08X  L(%+.2f,%+.2f)", chan + 1, ext_name(type),
            (unsigned)hold, k.pro.leftStick.x, k.pro.leftStick.y);
        break;
    case 1: case 6:
        hold = k.hold;
        put("Pad %d        : %s  buttons %08X  stick(%+.2f,%+.2f)", chan + 1, ext_name(type),
            (unsigned)hold, k.nunchuk.stick.x, k.nunchuk.stick.y);
        break;
    default:
        hold = k.hold;
        put("Pad %d        : %s  buttons %08X  ptr(%+.2f,%+.2f)", chan + 1, ext_name(type),
            (unsigned)hold, k.pos.x, k.pos.y);
        break;
    }

    if (type != last_kpad_type[chan]) {
        eb_log("input: wireless pad %d is %s (ext %d)", chan + 1, ext_name(type), type);
        last_kpad_type[chan] = type;
    }
    if (hold != last_kpad_hold[chan]) {
        eb_log("input: pad %d buttons %08X", chan + 1, (unsigned)hold);
        last_kpad_hold[chan] = hold;
    }
}

/* ------------------------------------------------------------- main ---- */

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    WHBProcInit();
    eb_log_init();

    KPADInit();
    WPADEnableURCC(1);   /* Wii U Pro Controller support */

    screen_init();
    check_rom();
    eb_log("diagnostics running; press HOME to exit");

    unsigned frame = 0;
    while (WHBProcIsRunning()) {
        OSScreenClearBufferEx(SCREEN_TV, 0x1B1B3A00);
        OSScreenClearBufferEx(SCREEN_DRC, 0x1B1B3A00);
        row = 0;

        put("EarthBound Wii U - M0 diagnostics  v%s", EB_VERSION_STRING);
        put("------------------------------------------------------------");
        put("ROM          : %s", rom_status);
        if (rom_detail[0]) put("               %s", rom_detail);
        put("Log          : %s/logs/latest.log", "SD:/wiiu/apps/earthbound-wiiu");
        put(" ");
        draw_vpad();
        for (int c = 0; c < 4; c++) draw_kpad(c);
        put(" ");
        put("Press buttons on every controller you own. HOME exits.");
        put("USB/Bluetooth pads appear as GamePad/Pro if Aroma's");
        put("HID-to-VPAD plugin is installed.");
        put(" ");
        put("frame %u", frame++);

        DCFlushRange(tv_buf, tv_size);
        DCFlushRange(drc_buf, drc_size);
        OSScreenFlipBuffersEx(SCREEN_TV);
        OSScreenFlipBuffersEx(SCREEN_DRC);
    }

    eb_log("exit requested after %u frames", frame);
    screen_shutdown();
    KPADShutdown();
    eb_log_shutdown();
    WHBProcShutdown();
    return 0;
}
