/* The native hooks the translator puts into the game's code (hooks.h):
 * each runs just before the instruction it was put at, with the CPU as the
 * game left it. */
#include "cpu65.h"
#include "hooks.h"

/* Levels past 99 (New Game+; common/levels.h). The frontend sets the limit
 * for the save being played: 99 as in the original, 255 in New Game+. */
int g_eb_max_level = 99;

/* After the game's logos: the frontend's splash (none in the tests). It is
 * told whether the logos were skipped and returns 1 when a button skipped
 * the splash, which then counts as skipping the logos: on to the title. */
int (*g_eb_logos_done)(int skipped);

/* The second page of goods (common/eb_items.h, ei_bag_hook): the frontend's
 * (and the tests') answer; what 0..3 as there, the register it returns
 * replaces the one named below. None: the game as it was. */
int (*g_eb_goods)(int what, int a, int x);

enum { PARTY_CHARACTERS = 0x99CE, CHAR_SIZE = 0x5F, MAX_HP = 10, MAX_PP = 12, BASE_STATS = 28 };

static uint16_t dp16(unsigned o) { return rd16((uint16_t)(cpu.D + o)); }
static void dp16_set(unsigned o, uint16_t v) { wr16((uint16_t)(cpu.D + o), v); }

/* LEVEL_UP_CHAR keeps the character (0 Ness .. 3 Poo) in dp $1B */
static uint32_t char_field(unsigned field)
{
    return 0x7E0000u + PARTY_CHARACTERS + (uint32_t)(dp16(0x1B) & 0xFF) * CHAR_SIZE + field;
}

/* a gain, no bigger than what is left up to the top (past level 99 only) */
static uint16_t capped(uint16_t gain, unsigned have, unsigned top)
{
    if (g_eb_max_level <= 99 || (int16_t)gain <= 0) return gain;
    unsigned room = have >= top ? 0 : top - have;
    return gain > room ? (uint16_t)room : gain;
}

/* base stats: offense, defense, speed, guts, luck, vitality, IQ (char_struct) */
static void stat_gain_a(unsigned stat)            /* the gain in A and dp $2 */
{
    uint16_t g = capped(cpu.A, rd8(char_field(BASE_STATS + stat)), 255);
    cpu.A = g;
    dp16_set(0x02, g);
}
static void stat_gain_x(unsigned stat)            /* the gain in X and dp $14 */
{
    uint16_t g = capped(cpu.X, rd8(char_field(BASE_STATS + stat)), 255);
    cpu.X = g;
    dp16_set(0x14, g);
}

void eb_hook(uint32_t id)
{
    switch (id) {
    case EB_HOOK_OAM_XHIGH:
        eb_hook_oam_xhigh();
        break;
    case EB_HOOK_LEVEL_LIMIT:            /* GAIN_EXP: LDA #99 just loaded the limit (16-bit) */
        cpu.A = (uint16_t)g_eb_max_level;
        break;
    case EB_HOOK_LEVEL_TOP:              /* GET_REQUIRED_EXP: CMP #99 next, A = the level */
        /* at the limit the game says 0 more is needed; below it, it reads
         * the table (with the limit at 99 this changes nothing) */
        cpu.A = (uint16_t)((cpu.A & 0xFF) >= g_eb_max_level ? 99 : 0);
        break;
    case EB_HOOK_GAIN_OFFENSE:  stat_gain_a(0); break;
    case EB_HOOK_GAIN_DEFENSE:  stat_gain_a(1); break;
    case EB_HOOK_GAIN_SPEED:    stat_gain_x(2); break;
    case EB_HOOK_GAIN_GUTS:     stat_gain_a(3); break;
    case EB_HOOK_GAIN_LUCK:     stat_gain_x(4); break;
    case EB_HOOK_GAIN_VITALITY: stat_gain_a(5); break;
    case EB_HOOK_GAIN_IQ:       stat_gain_a(6); break;
    case EB_HOOK_GAIN_HP:                /* STX dp $2 next: the gain in X */
        cpu.X = capped(cpu.X, rd16(char_field(MAX_HP)), 999);
        break;
    case EB_HOOK_SHOW_HP:                /* BEQ next (on dp $1D): skip the message for a gain of 0 */
        if (g_eb_max_level > 99 && dp16(0x02) == 0) cpu.P |= FZ;
        break;
    case EB_HOOK_GAIN_PP: {              /* STA dp $14 next, then BEQ (on TXA's Z) past it all for 0 */
        uint16_t g = capped(cpu.A, rd16(char_field(MAX_PP)), 999);
        if (g != cpu.A) { cpu.A = g; cpu.P = (uint8_t)(g ? cpu.P & ~FZ : cpu.P | FZ); }
        break;
    }
    case EB_HOOK_LOGOS_DONE:             /* LOGO_SCREEN returns A: 0 the logos ran, 1 skipped */
        if (g_eb_logos_done && g_eb_logos_done(cpu.A != 0)) cpu.A = 1;
        break;
    case EB_HOOK_GOODS_ROOM_ASK:         /* A: whose goods (0xFF anyone) */
        if (g_eb_goods) g_eb_goods(0, cpu.A, 0);
        break;
    case EB_HOOK_GOODS_ROOM_ANSWER:      /* A: the character with room, 0 none */
        if (g_eb_goods) cpu.A = (uint16_t)g_eb_goods(1, cpu.A, 0);
        break;
    case EB_HOOK_GOODS_GIVE:             /* A: to whom (0xFF anyone), X: the good */
        if (g_eb_goods) g_eb_goods(2, cpu.A, cpu.X);
        break;
    case EB_HOOK_GOODS_USE:              /* A: the character, X: the slot (1-based) */
        if (g_eb_goods) cpu.X = (uint16_t)g_eb_goods(3, cpu.A, cpu.X);
        break;
    default:
        break;
    }
}
