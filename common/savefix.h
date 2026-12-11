/* Saves made by "Save when closing" before 0.9.15 put the story's event
 * flags 6 bytes early: the party's six blocks were counted as 94 bytes
 * each, not the game's 95. The game then read every flag shifted by 48
 * (a party member who had left could come back). Such a save is easy to
 * tell: where the sixth party block's last bytes belong (always
 * 00 00 00 FF FF 00, or all zero in a new game) it has the first flag
 * bytes instead. eb_save_fix_shifted moves the flags back and makes the
 * checksums again. */
#ifndef EB_SAVEFIX_H
#define EB_SAVEFIX_H

#include <stddef.h>
#include <stdint.h>

#define EB_SAVE_BLOCK      0x500
#define EB_SAVE_GS_SIZE    473      /* game_state (USA), up to text_flavour */
#define EB_SAVE_CHARS_SIZE 570      /* char_struct (95 bytes) x 6 */
#define EB_SAVE_FLAGS_SIZE 128

/* the save's checksums (sum and xor of the 16-bit words after the header):
 * make them (block written), or 1 if they match */
void eb_save_checksum(uint8_t *block);
int  eb_save_checksum_ok(const uint8_t *block);
/* every save block in sram[len] that has its flags 6 bytes early: put
 * right. Returns how many. */
int  eb_save_fix_shifted(uint8_t *sram, size_t len);

#endif
