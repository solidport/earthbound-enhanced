/* The boundary between the engine and the game code.
 *
 * The game code (EarthBound's own code, translated from the player's ROM) is
 * built on the player's PC and never published. The engine (everything else)
 * ships in Releases. They meet here: the game module exports one descriptor,
 * eb_game, and everything else the game code needs it takes from the engine
 * by name when the module is loaded.
 *
 * EB_ABI_HASH is computed by the build from the headers both sides compile
 * against (cpu65.h, spc_cpu.h, snes_hw.h, this file). If they differ, the
 * engine refuses the game module and asks for a rebuild instead of crashing.
 */
#ifndef EB_GAME_H
#define EB_GAME_H

#include <stddef.h>
#include <stdint.h>

#ifndef EB_ABI_HASH
#define EB_ABI_HASH 0u
#endif

typedef void (*eb_fn_t)(void);
typedef struct { uint32_t addr; eb_fn_t fn; } eb_func_entry_t;

typedef struct {
    uint32_t magic;                    /* EB_GAME_MAGIC */
    uint32_t abi;                      /* EB_ABI_HASH the game code was built with */
    const eb_func_entry_t *functions;  /* sorted by address */
    size_t function_count;
    uint32_t vec_nmi, vec_irq, vec_reset;
    void (*spc_exec)(void);            /* translated sound driver */
    const char *built;                 /* build date of the game code */
} eb_game_t;

#define EB_GAME_MAGIC 0x45424741u      /* "EBGA" */

/* The game code in use. Static builds point it at the linked-in eb_game;
 * the Wii U launcher points it at the loaded module's descriptor. */
extern const eb_game_t *g_game;

#endif
