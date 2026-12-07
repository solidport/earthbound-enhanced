/* Stub "game" used only by CI to compile-check the native runtime and
 * frontend without any game code. Never shipped. */
#include "cpu65.h"
#include "eb_game.h"
#include <stddef.h>
#include "snes_hw.h"

void spc_exec(void);
static void f_stub(void) { hw_log("stub build: no game code"); hw_fatal(); }
static const eb_func_entry_t g_functions[] = { { 0xC08000u, f_stub } };
const eb_game_t eb_game = { EB_GAME_MAGIC, EB_ABI_HASH, g_functions, 1, 0xC08000u, 0xC08000u, 0xC08000u,
                            spc_exec, "stub" };
