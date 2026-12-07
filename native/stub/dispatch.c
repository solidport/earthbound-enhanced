/* Stub "game" used only by CI to compile-check the native runtime and
 * frontend without any game code. Never shipped. */
#include "cpu65.h"
#include <stddef.h>
#include "snes_hw.h"

static void f_stub(void) { hw_log("stub build: no game code"); hw_fatal(); }
const struct { uint32_t addr; fn_t fn; } g_functions[] = { { 0xC08000u, f_stub } };
const size_t g_function_count = 1;
const uint32_t g_vec_nmi = 0xC08000u, g_vec_irq = 0xC08000u, g_vec_reset = 0xC08000u;
const uint32_t g_vec_emu_nmi = 0, g_vec_emu_irq = 0;
