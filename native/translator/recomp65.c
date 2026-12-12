/* 65816 -> C, the same translation as tools/native/recomp65.py (see there
 * for the model). Output must stay byte-identical to the Python version;
 * tests/test_translator.sh checks it on a developer's machine. */
#include "translator.h"
#include "hooks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SPACE (1u << 24)
enum { FC_ = 0x01, FZ_ = 0x02, FV_ = 0x40, FN_ = 0x80 };   /* 65816 flags */
enum { F_ENTRY = 1, F_SEEN = 2, F_LABEL = 4, F_BODY = 8 };

#define MAX_HOOKS 64
typedef struct {
    const uint8_t *rom;
    size_t rom_len;
    uint8_t *size;      /* instruction length at a canonical address, 0 = none */
    uint8_t *fl;
    struct { uint32_t at; int id; } hook[MAX_HOOKS];   /* native calls before these instructions (hooks.h) */
    int nhooks;
    uint8_t *changed;   /* the ROM with the game's code changed (levels past 99), or NULL */
    uint32_t vec[5];
} prog_t;

static int hook_at(const prog_t *p, uint32_t a)
{
    for (int i = 0; i < p->nhooks; i++) if (p->hook[i].at == a) return p->hook[i].id;
    return EB_HOOK_NONE;
}
static void add_hook(prog_t *p, uint32_t a, int id)
{
    if (p->nhooks < MAX_HOOKS) { p->hook[p->nhooks].at = a; p->hook[p->nhooks].id = id; p->nhooks++; }
}

static uint32_t canon(uint32_t a)
{
    uint32_t bank = a >> 16, off = a & 0xFFFF;
    if ((bank & 0x7F) < 0x40 && off >= 0x8000) return 0xC00000 | ((bank & 0x3F) << 16) | off;
    if (bank >= 0x40 && bank < 0x7E) return 0xC00000 | ((bank & 0x3F) << 16) | off;
    if (bank >= 0x80 && bank < 0xC0) return canon(a & 0x7FFFFF);
    return a & 0xFFFFFF;
}

static uint8_t rom8(const prog_t *p, uint32_t a)
{
    uint32_t o = canon(a) & 0x3FFFFF;
    return o < p->rom_len ? p->rom[o] : 0;
}

static uint32_t operand(const prog_t *p, uint32_t a, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; i++) v |= (uint32_t)rom8(p, a + 1 + i) << (8 * i);
    return v;
}

static const op65_t *opinfo(const prog_t *p, uint32_t a) { return &tr_ops65[rom8(p, a)]; }
static int is(const char *a, const char *b) { return strcmp(a, b) == 0; }

/* ------------------------------------------------------------ code map */
static uint32_t rd32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }

static int load_codemap(prog_t *p, const uint8_t *cm, size_t n, uint32_t *oam_sym, const tr_out_t *out)
{
    if (n < 12 || memcmp(cm, "EBCM", 4) || (cm[4] | cm[5] << 8) != 1) {
        if (out->log) out->log(out->user, "code map: not a version 1 code map");
        return -1;
    }
    size_t k = 8;
#define NEED(x) do { if (k + (x) > n) goto bad; } while (0)
    NEED(4);
    uint32_t runs = rd32(cm + k); k += 4;
    for (uint32_t r = 0; r < runs; r++) {
        NEED(8);
        uint32_t a = rd32(cm + k), count = rd32(cm + k + 4);
        k += 8;
        NEED((count + 3) / 4);
        for (uint32_t i = 0; i < count; i++) {
            int s = ((cm[k + i / 4] >> (2 * (i % 4))) & 3) + 1;
            if (a >= SPACE) goto bad;
            p->size[a] = (uint8_t)s;
            a = canon(a + s);
        }
        k += (count + 3) / 4;
    }
    NEED(4);
    uint32_t labels = rd32(cm + k); k += 4;
    NEED((size_t)labels * 4);
    for (uint32_t i = 0; i < labels; i++) {
        uint32_t a = rd32(cm + k + 4 * i);
        if (a < SPACE && p->size[a]) p->fl[a] |= F_ENTRY;
    }
    k += (size_t)labels * 4;
    NEED(4);
    uint32_t syms = rd32(cm + k); k += 4;
    for (uint32_t i = 0; i < syms; i++) {
        NEED(1);
        int l = cm[k++];
        NEED((size_t)l + 4);
        if (l == 20 && !memcmp(cm + k, "RENDER_SPRITE_TO_OAM", 20)) *oam_sym = rd32(cm + k + l);
        k += (size_t)l + 4;
    }
    return 0;
bad:
    if (out->log) out->log(out->user, "code map: file is damaged");
    return -1;
#undef NEED
}

/* The code map comes from ebsrc's disassembly, which assembles to the
 * game's exact bytes; where it reads an immediate with the wrong register
 * width (AND #$00 then CLC for the bytes of AND #$1800) the bytes still
 * match, so nothing shows until that code runs at the other width. Each
 * correction here is checked against the USA ROM's bytes first. */
static const struct { uint32_t at; uint8_t n; uint8_t b[3]; } CM_FIXES[] = {
    /* a party member's move callback (ENTITY_MOVE_CALLBACK C0A26B, called
     * from the entity loop with 16-bit A): "AND #$1800", the flags that
     * make a follower's place on the screen follow the camera (set while a
     * scene's camera moves away from the party). Read as AND #$00 + CLC,
     * the follower stayed where it was on the screen and floated with the
     * camera (Paula at the Runaway Five's show). */
    { 0xC0A275, 3, { 0x29, 0x00, 0x18 } },
};
static void fix_codemap(prog_t *p, const tr_out_t *out)
{
    char m[96];
    for (size_t i = 0; i < sizeof CM_FIXES / sizeof CM_FIXES[0]; i++) {
        uint32_t a = CM_FIXES[i].at;
        int ok = p->rom_len == 0x300000 && p->size[a];
        for (int k = 0; ok && k < CM_FIXES[i].n; k++) ok = rom8(p, a + (uint32_t)k) == CM_FIXES[i].b[k];
        if (!ok) { snprintf(m, sizeof m, "code map: %06X not as expected, left as it is", (unsigned)a); if (out->log) out->log(out->user, m); continue; }
        if (p->size[a] == CM_FIXES[i].n) continue;
        for (int k = 1; k < CM_FIXES[i].n; k++) { p->size[a + (uint32_t)k] = 0; p->fl[a + (uint32_t)k] = 0; }
        p->size[a] = CM_FIXES[i].n;
    }
}

static void find_entries(prog_t *p)
{
    static const uint32_t at[5] = { 0xFFEA, 0xFFEE, 0xFFFC, 0xFFFA, 0xFFFE };   /* nmi irq reset emu_nmi emu_irq */
    for (int i = 0; i < 5; i++) {
        uint32_t v = p->rom[at[i]] | p->rom[at[i] + 1] << 8;
        uint32_t a = canon(v);
        p->vec[i] = a;
        if (p->size[a]) p->fl[a] |= F_ENTRY;
    }
    for (uint32_t a = 0; a < SPACE; a++) {
        if (!p->size[a]) continue;
        const char *mn = opinfo(p, a)->mn, *mode = opinfo(p, a)->mode;
        uint32_t t;
        if (is(mn, "PEA")) {
            t = canon((a & 0xFF0000) | ((operand(p, a, 2) + 1) & 0xFFFF));
            if (p->size[t]) p->fl[t] |= F_ENTRY;
        }
        if (is(mn, "PER")) {
            int32_t o = (int32_t)operand(p, a, 2);
            int32_t rel = o >= 0x8000 ? o - 0x10000 : o;
            t = canon((a & 0xFF0000) | ((uint32_t)((int32_t)a + 3 + rel + 1) & 0xFFFF));
            if (p->size[t]) p->fl[t] |= F_ENTRY;
        }
        if (is(mn, "JSR") && is(mode, "abs")) t = canon((a & 0xFF0000) | operand(p, a, 2));
        else if (is(mn, "JSL")) t = canon(operand(p, a, 3));
        else continue;
        if (p->size[t]) p->fl[t] |= F_ENTRY;
    }
}

static void find_hooks(prog_t *p, uint32_t start, const tr_out_t *out)
{
    char m[96];
    if (!start) { if (out->log) out->log(out->user, "warning: RENDER_SPRITE_TO_OAM not found, widescreen sprite hook skipped"); return; }
    uint32_t seq[80];
    int n = 0;
    uint32_t a = start;
    for (int i = 0; i < 80; i++) {
        if (!p->size[a]) break;
        seq[n++] = a;
        a = canon(a + p->size[a]);
    }
    for (int i = 0; i + 2 < n; i++) {
        if (is(opinfo(p, seq[i])->mn, "XBA") && is(opinfo(p, seq[i + 1])->mn, "BEQ") &&
            is(opinfo(p, seq[i + 2])->mn, "CMP") && is(opinfo(p, seq[i + 2])->mode, "immM")) {
            /* at the BEQ: runs for every sprite tile (the 3D view notes
             * each one); the widescreen change only ever turns a non-zero
             * high byte into another non-zero one, so the branch is unchanged */
            add_hook(p, seq[i + 1], EB_HOOK_OAM_XHIGH);
            snprintf(m, sizeof m, "hook oam_xhigh at %06X", (unsigned)seq[i + 1]);
            if (out->log) out->log(out->user, m);
            return;
        }
    }
    if (out->log) out->log(out->user, "warning: widescreen sprite hook pattern not found");
}

/* Levels past 99 (New Game+; common/levels.h). The game's level limit is a
 * constant in its code and its experience table has 100 levels for each
 * character. Here the code is changed so that the limit comes from the
 * runtime (99, or 255 in New Game+) and the table read is the longer one the
 * runtime keeps at $F0:0000 (256 levels a character); a level-up past 99
 * cannot wrap a stat past 255 or take max HP and PP past 999. Each place is
 * checked against the bytes the USA ROM has there first: if any differs,
 * nothing is changed and levels stop at 99 as in the original. */
static const struct {
    uint32_t at;
    uint8_t n;                /* the instruction's length there */
    int32_t operand;          /* its new operand (an immediate), or -1: unchanged */
    int hook, after;          /* a hook before this instruction, or before the next one */
} LEVEL_CHANGES[] = {
    /* GET_REQUIRED_EXP */
    { 0xC459B9, 3, -1,     EB_HOOK_LEVEL_TOP, 0 },     /* CMP #99 */
    { 0xC459DA, 3, 0x0000, 0, 0 },                     /* LDA #.LOWORD(EXP_TABLE): the longer one's */
    { 0xC459DF, 3, 0x00F0, 0, 0 },                     /* LDA #.BANKBYTE(EXP_TABLE): $F0 */
    { 0xC459F5, 3, 0x0400, 0, 0 },                     /* LDY #4 * 100 (a character's table): 4 * 256 */
    /* GAIN_EXP (twice: the first level-up, then each further one) */
    { 0xC1DA49, 3, -1,     EB_HOOK_LEVEL_LIMIT, 1 },   /* LDA #99 */
    { 0xC1DA63, 3, 0x0000, 0, 0 },
    { 0xC1DA68, 3, 0x00F0, 0, 0 },
    { 0xC1DA7E, 3, 0x0400, 0, 0 },
    { 0xC1DAD0, 3, -1,     EB_HOOK_LEVEL_LIMIT, 1 },
    { 0xC1DADE, 3, 0x0000, 0, 0 },
    { 0xC1DAE3, 3, 0x00F0, 0, 0 },
    { 0xC1DAF9, 3, 0x0400, 0, 0 },
    /* RESET_CHAR_LEVEL_ONE */
    { 0xC1D9A1, 3, 0x0000, 0, 0 },
    { 0xC1D9A6, 3, 0x00F0, 0, 0 },
    { 0xC1D9B8, 3, 0x0400, 0, 0 },
    /* LEVEL_UP_CHAR: each stat's base (ADC #char_struct::base_...), then
     * where its gain is first kept (STA dp $2, or TAX / STX dp $14) */
    { 0xC1D199, 3, -1, 0, 0 },                         /* base offense */
    { 0xC1D1C3, 2, -1, EB_HOOK_GAIN_OFFENSE, 1 },
    { 0xC1D220, 3, -1, 0, 0 },                         /* base defense */
    { 0xC1D24B, 2, -1, EB_HOOK_GAIN_DEFENSE, 1 },
    { 0xC1D2A8, 3, -1, 0, 0 },                         /* base speed */
    { 0xC1D2D3, 1, -1, 0, 0 },
    { 0xC1D2D4, 2, -1, EB_HOOK_GAIN_SPEED, 1 },
    { 0xC1D337, 3, -1, 0, 0 },                         /* base guts */
    { 0xC1D364, 2, -1, EB_HOOK_GAIN_GUTS, 1 },
    { 0xC1D591, 3, -1, 0, 0 },                         /* base luck */
    { 0xC1D5BE, 1, -1, 0, 0 },
    { 0xC1D5BF, 2, -1, EB_HOOK_GAIN_LUCK, 1 },
    { 0xC1D458, 3, -1, 0, 0 },                         /* base vitality */
    { 0xC1D43F, 2, -1, EB_HOOK_GAIN_VITALITY, 1 },
    { 0xC1D540, 3, -1, 0, 0 },                         /* base IQ */
    { 0xC1D527, 2, -1, EB_HOOK_GAIN_IQ, 1 },
    /* max HP: the gain goes to dp $2 (STX), is added to max HP (ADC
     * #char_struct::max_hp ... STA), then announced unless dp $1D is 0 */
    { 0xC1D653, 2, -1, EB_HOOK_GAIN_HP, 0 },
    { 0xC1D662, 3, -1, 0, 0 },
    { 0xC1D67F, 2, -1, EB_HOOK_SHOW_HP, 1 },           /* before the BEQ after LDA dp $1D */
    { 0xC1D681, 2, -1, 0, 0 },
    /* max PP: TXA, then the gain to dp $14 and BEQ past it all for 0 */
    { 0xC1D71A, 1, -1, EB_HOOK_GAIN_PP, 1 },
    { 0xC1D71B, 2, -1, 0, 0 },
    { 0xC1D71D, 2, -1, 0, 0 },
    { 0xC1D730, 3, -1, 0, 0 },                         /* max PP */
};
/* FNV-1a of the bytes at all those places (each instruction, in this order)
 * in the USA ROM: the code there is as expected. Only the hash is kept here:
 * the bytes themselves are the game's. */
#define LEVEL_CODE_HASH 0xAB015EF6u

static void change_levels(prog_t *p, const tr_out_t *out)
{
    const int n = (int)(sizeof LEVEL_CHANGES / sizeof LEVEL_CHANGES[0]);
    if (p->rom_len != 0x300000) {
        if (out->log) out->log(out->user, "levels: not the 3 MiB USA ROM, levels stop at 99");
        return;
    }
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) {
        uint32_t a = LEVEL_CHANGES[i].at;
        int ok = p->size[a] == LEVEL_CHANGES[i].n;
        if (LEVEL_CHANGES[i].after) ok = ok && p->size[canon(a + LEVEL_CHANGES[i].n)];
        if (!ok) {
            char m[96];
            snprintf(m, sizeof m, "levels: no instruction at %06X as expected, levels stop at 99", (unsigned)a);
            if (out->log) out->log(out->user, m);
            return;
        }
        for (int k = 0; k < LEVEL_CHANGES[i].n; k++) h = (h ^ rom8(p, a + (uint32_t)k)) * 16777619u;
    }
    if (h != LEVEL_CODE_HASH) {
        if (out->log) out->log(out->user, "levels: the game's code is not as expected, levels stop at 99");
        return;
    }
    p->changed = (uint8_t *)malloc(p->rom_len);
    if (!p->changed) { if (out->log) out->log(out->user, "levels: out of memory, levels stop at 99"); return; }
    memcpy(p->changed, p->rom, p->rom_len);
    for (int i = 0; i < n; i++) {
        uint32_t a = LEVEL_CHANGES[i].at;
        if (LEVEL_CHANGES[i].operand >= 0) {                 /* the opcode stays; its 16-bit operand changes */
            uint32_t o = canon(a) & 0x3FFFFF;
            p->changed[o + 1] = (uint8_t)LEVEL_CHANGES[i].operand;
            p->changed[o + 2] = (uint8_t)(LEVEL_CHANGES[i].operand >> 8);
        }
        if (LEVEL_CHANGES[i].hook)
            add_hook(p, LEVEL_CHANGES[i].after ? canon(a + LEVEL_CHANGES[i].n) : a, LEVEL_CHANGES[i].hook);
    }
    p->rom = p->changed;
    if (out->log) out->log(out->user, "levels: past 99 possible (New Game+)");
}

/* A fix to the game itself: DO_ALL_PALETTES_FADE_STEP fades 16 palettes
 * from palette 2 (DO_PALETTE_FADE_STEP writes PALETTES + 0x40 + n * 32), so
 * its last two go past the 256 colours into the first 64 bytes after them:
 * the DMA queue's first eight entries (7E0400). On the console the live
 * entries are usually elsewhere in the queue by then; when they are not,
 * the frame's copies to the screen's memory become 64 KB of zeros from low
 * RAM and the screen fills with junk tiles (when Mum sends Ness to bed,
 * before "Later that night..."). The loop stops at the last palette there
 * is (14 of them: 2 to 15); what is faded is the same. */
#define FADE_LOOP_AT   0xC47489u                   /* CPY #16 in DO_ALL_PALETTES_FADE_STEP */
#define FADE_LOOP_HASH 0x258C20A6u                 /* FNV-1a of JSR DO_PALETTE_FADE_STEP ... CPY #16 (11 bytes from C47481) */

static void fix_fade_overflow(prog_t *p, const tr_out_t *out)
{
    uint32_t h = 2166136261u;
    if (p->rom_len != 0x300000 || p->size[FADE_LOOP_AT] != 3) {
        if (out->log) out->log(out->user, "fades: the palette fade is not where expected, left as it is");
        return;
    }
    for (uint32_t k = 0; k < 11; k++) h = (h ^ rom8(p, FADE_LOOP_AT - 8 + k)) * 16777619u;
    if (h != FADE_LOOP_HASH) {
        if (out->log) out->log(out->user, "fades: the palette fade's code is not as expected, left as it is");
        return;
    }
    if (!p->changed) {
        p->changed = (uint8_t *)malloc(p->rom_len);
        if (!p->changed) return;
        memcpy(p->changed, p->rom, p->rom_len);
        p->rom = p->changed;
    }
    uint32_t o = canon(FADE_LOOP_AT) & 0x3FFFFF;
    p->changed[o + 1] = 14;
    p->changed[o + 2] = 0;
    if (out->log) out->log(out->user, "fades: palette fades stay within the palettes");
}

/* The splash after the game's logos (Nintendo, APE, HALKEN): a hook where
 * LOGO_SCREEN returns (both ways out of it meet there; A says which). The
 * place is checked against the bytes the USA ROM has there (LDA #0 for the
 * logos run to the end, then PLD and RTL): if they differ, no splash. */
#define LOGOS_DONE_AT   0xC0F0D0u
#define LOGOS_DONE_HASH 0xBCB55EC2u        /* FNV-1a of the 5 bytes from LOGOS_DONE_AT - 3 */

static void find_logos_done(prog_t *p, const tr_out_t *out)
{
    uint32_t a = LOGOS_DONE_AT, h = 2166136261u;
    if (p->rom_len != 0x300000 || p->size[a - 3] != 3 || p->size[a] != 1 || !p->size[a + 1]) {
        if (out->log) out->log(out->user, "splash: the logo screen is not where expected, no splash");
        return;
    }
    for (uint32_t k = 0; k < 5; k++) h = (h ^ rom8(p, a - 3 + k)) * 16777619u;
    if (h != LOGOS_DONE_HASH) {
        if (out->log) out->log(out->user, "splash: the logo screen's code is not as expected, no splash");
        return;
    }
    add_hook(p, a, EB_HOOK_LOGOS_DONE);
}

/* The second page of goods (a bag the game itself never sees): hooks where
 * the game checks for room in someone's goods, gives a good, and uses one
 * from the pause menu (hooks.h). Each place is checked against the bytes
 * the USA ROM has there; if any differs, no hooks (goods then never spill
 * into the bag, and the frontend keeps page 2 closed). */
static const struct { uint32_t at; uint8_t n; int hook; } GOODS_HOOKS[] = {
    { 0xC14D05, 4, EB_HOOK_GOODS_ROOM_ASK },      /* CC_1D_03: JSL FIND_INVENTORY_SPACE2 */
    { 0xC14D09, 3, EB_HOOK_GOODS_ROOM_ANSWER },   /* the CMP after it */
    { 0xC14C6E, 4, EB_HOOK_GOODS_GIVE },          /* CC_1D_00: JSL GIVE_ITEM_TO_CHARACTER */
    { 0xC156A9, 4, EB_HOOK_GOODS_GIVE },          /* CC_1D_0E: the same */
    { 0xC1AF74, 2, EB_HOOK_GOODS_USE },           /* OVERWORLD_USE_ITEM: REP at its start */
};
#define GOODS_HOOKS_HASH 0x0CC5A4A5u               /* FNV-1a of those instructions' bytes, in order */

static void find_goods_hooks(prog_t *p, const tr_out_t *out)
{
    const int n = (int)(sizeof GOODS_HOOKS / sizeof GOODS_HOOKS[0]);
    uint32_t h = 2166136261u;
    if (p->rom_len != 0x300000) { if (out->log) out->log(out->user, "goods: not the 3 MiB USA ROM, no second page"); return; }
    for (int i = 0; i < n; i++) {
        if (p->size[GOODS_HOOKS[i].at] != GOODS_HOOKS[i].n) {
            if (out->log) out->log(out->user, "goods: the game's code is not where expected, no second page");
            return;
        }
        for (int k = 0; k < GOODS_HOOKS[i].n; k++) h = (h ^ rom8(p, GOODS_HOOKS[i].at + (uint32_t)k)) * 16777619u;
    }
    if (h != GOODS_HOOKS_HASH) { if (out->log) out->log(out->user, "goods: the game's code is not as expected, no second page"); return; }
    for (int i = 0; i < n; i++) add_hook(p, GOODS_HOOKS[i].at, GOODS_HOOKS[i].hook);
    if (out->log) out->log(out->user, "goods: second page hooks in place");
    /* page 2 when a script asks for one of someone's goods (hooks.h): checked
     * on their own, so without them page 2 still works in the pause menu */
    static const struct { uint32_t at; uint8_t n; int hook; } TRADE_HOOKS[] = {
        { 0xC15521, 3, EB_HOOK_SCRIPT_GOODS_SHOWN },  /* CC_1A_05: JSR INVENTORY_GET_ITEM_NAME */
        { 0xC11D48, 3, EB_HOOK_SELECT_PAD },          /* SELECTION_MENU: LDA PAD_PRESS (then AND #A|L) */
        { 0xC17BAB, 2, EB_HOOK_SCRIPT_SELECTED0 },    /* CC_1A_TREE 1A 04: STA after JSR SELECTION_MENU */
        { 0xC17BE3, 2, EB_HOOK_SCRIPT_SELECTED0 },    /* 1A 08 */
        { 0xC17BFA, 2, EB_HOOK_SCRIPT_SELECTED1 },    /* 1A 09 */
        { 0xC18A95, 2, EB_HOOK_SCRIPT_SELECTED1 },    /* DISPLAY_TEXT's CC 11 (a choice, cancel allowed): the STA after JSR SELECTION_MENU */
        { 0xC19A34, 1, EB_HOOK_SCRIPT_SELECTED_WIN }, /* UNKNOWN_C19A11 (text 18 09 / its twin): the TAX after JSR SELECTION_MENU */
    };
    const int nt = (int)(sizeof TRADE_HOOKS / sizeof TRADE_HOOKS[0]);
    h = 2166136261u;
    for (int i = 0; i < nt; i++) {
        if (p->size[TRADE_HOOKS[i].at] != TRADE_HOOKS[i].n) { if (out->log) out->log(out->user, "goods: no second page in shops and trades (code not where expected)"); return; }
        for (int k = 0; k < TRADE_HOOKS[i].n; k++) h = (h ^ rom8(p, TRADE_HOOKS[i].at + (uint32_t)k)) * 16777619u;
    }
    if (h != 0x1CDDEFF9u) { if (out->log) out->log(out->user, "goods: no second page in shops and trades (code not as expected)"); return; }
    for (int i = 0; i < nt; i++) add_hook(p, TRADE_HOOKS[i].at, TRADE_HOOKS[i].hook);
    if (out->log) out->log(out->user, "goods: second page in shops and trades");
}

/* Boss rematches (common/rematch.h): where the game looks for someone to
 * talk to, and a script's battle, before and after. Checked against the
 * USA ROM's bytes there; if any differs, no hooks (and no rematches). */
static void find_rematch_hooks(prog_t *p, const tr_out_t *out)
{
    static const struct { uint32_t at; uint8_t n; int hook; } RM_HOOKS[] = {
        { 0xC13231, 2, EB_HOOK_TALK_TEXT },           /* TALK_TO: LDA dp $0A (the text found), then return it */
        { 0xC17018, 4, EB_HOOK_SCRIPT_BATTLE },       /* CC_1F_23: JSL INIT_BATTLE_SCRIPTED */
        { 0xC1701C, 3, EB_HOOK_SCRIPT_BATTLE_DONE },  /* the CMP #0 after it */
    };
    const int n = (int)(sizeof RM_HOOKS / sizeof RM_HOOKS[0]);
    uint32_t h = 2166136261u;
    if (p->rom_len != 0x300000) { if (out->log) out->log(out->user, "rematches: not the 3 MiB USA ROM, no rematches"); return; }
    for (int i = 0; i < n; i++) {
        if (p->size[RM_HOOKS[i].at] != RM_HOOKS[i].n) { if (out->log) out->log(out->user, "rematches: the game's code is not where expected, no rematches"); return; }
        for (int k = 0; k < RM_HOOKS[i].n; k++) h = (h ^ rom8(p, RM_HOOKS[i].at + (uint32_t)k)) * 16777619u;
    }
    if (h != 0x3741A960u) { if (out->log) out->log(out->user, "rematches: the game's code is not as expected, no rematches"); return; }
    for (int i = 0; i < n; i++) add_hook(p, RM_HOOKS[i].at, RM_HOOKS[i].hook);
    if (out->log) out->log(out->user, "rematches: hooks in place");
}

/* ------------------------------------------------------------- emitting */
static const char *mode_ea(const char *mode, uint32_t o, char *b, size_t n)
{
    if (is(mode, "dp"))    snprintf(b, n, "(uint16_t)(cpu.D + 0x%02X)", o);
    else if (is(mode, "dpx"))   snprintf(b, n, "(uint16_t)(cpu.D + 0x%02X + cpu.X)", o);
    else if (is(mode, "dpy"))   snprintf(b, n, "(uint16_t)(cpu.D + 0x%02X + cpu.Y)", o);
    else if (is(mode, "idp"))   snprintf(b, n, "((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + 0x%02X)))", o);
    else if (is(mode, "idpx"))  snprintf(b, n, "((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + 0x%02X + cpu.X)))", o);
    else if (is(mode, "idpy"))  snprintf(b, n, "(((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + 0x%02X))) + cpu.Y)", o);
    else if (is(mode, "ildp"))  snprintf(b, n, "rd24b0((uint16_t)(cpu.D + 0x%02X))", o);
    else if (is(mode, "ildpy")) snprintf(b, n, "(rd24b0((uint16_t)(cpu.D + 0x%02X)) + cpu.Y)", o);
    else if (is(mode, "sr"))    snprintf(b, n, "(uint16_t)(cpu.S + 0x%02X)", o);
    else if (is(mode, "isry"))  snprintf(b, n, "(((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.S + 0x%02X))) + cpu.Y)", o);
    else if (is(mode, "abs"))   snprintf(b, n, "((uint32_t)cpu.DB << 16 | 0x%04X)", o);
    else if (is(mode, "absx"))  snprintf(b, n, "(((uint32_t)cpu.DB << 16 | 0x%04X) + cpu.X)", o);
    else if (is(mode, "absy"))  snprintf(b, n, "(((uint32_t)cpu.DB << 16 | 0x%04X) + cpu.Y)", o);
    else if (is(mode, "long"))  snprintf(b, n, "0x%06Xu", o);
    else if (is(mode, "longx")) snprintf(b, n, "(0x%06Xu + cpu.X)", o);
    else return NULL;
    return b;
}

static const struct { const char *mn, *cond; } BRANCH[] = {
    { "BPL", "!(cpu.P & FN)" }, { "BMI", "(cpu.P & FN)" }, { "BVC", "!(cpu.P & FV)" }, { "BVS", "(cpu.P & FV)" },
    { "BCC", "!(cpu.P & FC)" }, { "BCS", "(cpu.P & FC)" }, { "BNE", "!(cpu.P & FZ)" }, { "BEQ", "(cpu.P & FZ)" },
    { "BRA", "1" } };
static const struct { const char *mn, *c; } FLAG_OPS[] = {
    { "CLC", "cpu.P &= ~FC;" }, { "SEC", "cpu.P |= FC;" }, { "CLI", "cpu.P &= ~FI;" }, { "SEI", "cpu.P |= FI;" },
    { "CLV", "cpu.P &= ~FV;" }, { "CLD", "cpu.P &= ~FD;" }, { "SED", "cpu.P |= FD;" } };
static const struct { const char *mn, *c; } SIMPLE[] = {
    { "TAX", "op_tax();" }, { "TAY", "op_tay();" }, { "TXA", "op_txa();" }, { "TYA", "op_tya();" }, { "TXS", "op_txs();" },
    { "TSX", "op_tsx();" }, { "TXY", "op_txy();" }, { "TYX", "op_tyx();" }, { "TCD", "op_tcd();" }, { "TDC", "op_tdc();" },
    { "TCS", "op_tcs();" }, { "TSC", "op_tsc();" }, { "INX", "op_inx();" }, { "INY", "op_iny();" }, { "DEX", "op_dex();" },
    { "DEY", "op_dey();" }, { "XBA", "op_xba();" }, { "XCE", "op_xce();" }, { "NOP", "" }, { "PHA", "op_pha();" },
    { "PLA", "op_pla();" }, { "PHX", "op_phx();" }, { "PLX", "op_plx();" }, { "PHY", "op_phy();" }, { "PLY", "op_ply();" },
    { "PHP", "push8(cpu.P);" }, { "PLP", "op_plp();" }, { "PHB", "push8(cpu.DB);" }, { "PLB", "op_plb();" },
    { "PHD", "push16(cpu.D);" }, { "PLD", "op_pld();" }, { "PHK", "push8(cpu.PB);" }, { "WAI", "rt_wait_interrupt();" } };
static const char *const MEM[] = { "LDA", "LDX", "LDY", "STA", "STX", "STY", "STZ", "ORA", "AND", "EOR", "ADC", "SBC",
    "CMP", "CPX", "CPY", "BIT", "INC", "DEC", "ASL", "LSR", "ROL", "ROR", "TSB", "TRB" };
#define COUNT(x) (int)(sizeof x / sizeof x[0])

static void lower(const char *s, char *o) { while (*s) { *o++ = (char)(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s); s++; } *o = 0; }

typedef struct {
    prog_t *p;
    uint32_t entry;
    char code[512];
    uint32_t next;      /* jump target to follow, or ~0 */
    int falls;
} em_t;

static void target_call(prog_t *p, uint32_t t, char *b, size_t n)
{
    if (p->fl[t] & F_ENTRY) snprintf(b, n, "f_%06X();", t);
    else snprintf(b, n, "rt_dispatch(0x%06Xu);", t);
}

/* returns 0, or -1 for an instruction the translator doesn't know */
static int emit(em_t *e, uint32_t a, int size, const char *mn, const char *mode)
{
    prog_t *p = e->p;
    uint32_t nxt = canon(a + size);
    const char *tick = "TICK(3);";
    uint32_t o = size > 1 ? operand(p, a, size - 1) : 0;
    uint32_t bank = a & 0xFF0000;
    char *c = e->code;
    size_t cn = sizeof e->code;
    char t1[160], t2[160];
    e->next = ~0u;
    e->falls = 1;
    c[0] = 0;
    for (int i = 0; i < COUNT(BRANCH); i++)
        if (is(mn, BRANCH[i].mn)) {
            int32_t rel = o >= 0x80 ? (int32_t)o - 0x100 : (int32_t)o;
            uint32_t t = canon(bank | ((uint32_t)((int32_t)a + 2 + rel) & 0xFFFF));
            e->next = t;
            if (is(mn, "BRA")) { snprintf(c, cn, "%s goto L_%06X;", tick, t); e->falls = 0; }
            else snprintf(c, cn, "%s if (%s) goto L_%06X;", tick, BRANCH[i].cond, t);
            return 0;
        }
    if (is(mn, "BRL")) {
        int32_t rel = o >= 0x8000 ? (int32_t)o - 0x10000 : (int32_t)o;
        uint32_t t = canon(bank | ((uint32_t)((int32_t)a + 3 + rel) & 0xFFFF));
        snprintf(c, cn, "%s goto L_%06X;", tick, t);
        e->next = t; e->falls = 0;
        return 0;
    }
    if ((is(mn, "JMP") || is(mn, "JML")) && (is(mode, "abs") || is(mode, "long"))) {
        int ab = is(mode, "abs");
        uint32_t t = ab ? canon(bank | o) : canon(o);
        char setpb[32] = "";
        if (!ab) snprintf(setpb, sizeof setpb, "cpu.PB = 0x%02X; ", o >> 16);
        e->falls = 0;
        if ((p->fl[t] & F_ENTRY) && t != e->entry) {
            target_call(p, t, t1, sizeof t1);
            snprintf(c, cn, "%s %s%s return;", tick, setpb, t1);
        } else {
            snprintf(c, cn, "%s %sgoto L_%06X;", tick, setpb, t);
            e->next = t;
        }
        return 0;
    }
    if (is(mn, "JMP") && is(mode, "ind")) { snprintf(c, cn, "%s rt_dispatch((uint32_t)cpu.PB << 16 | rd16(0x%04X)); return;", tick, o); e->falls = 0; return 0; }
    if (is(mn, "JMP") && is(mode, "indx")) { snprintf(c, cn, "%s rt_dispatch((uint32_t)cpu.PB << 16 | rd16((uint32_t)cpu.PB << 16 | (uint16_t)(0x%04X + cpu.X))); return;", tick, o); e->falls = 0; return 0; }
    if (is(mn, "JML") && is(mode, "indl")) {
        snprintf(c, cn, "%s { uint32_t t = rd16(0x%04X) | (uint32_t)rd8(0x%04X) << 16; cpu.PB = (uint8_t)(t >> 16); rt_dispatch(t); } return;", tick, o, (o + 2) & 0xFFFF);
        e->falls = 0;
        return 0;
    }
    if (is(mn, "JSR")) {
        uint32_t ret = (a + 2) & 0xFFFF;
        if (is(mode, "abs")) target_call(p, canon(bank | o), t1, sizeof t1);
        else snprintf(t1, sizeof t1, "rt_dispatch((uint32_t)cpu.PB << 16 | rd16((uint32_t)cpu.PB << 16 | (uint16_t)(0x%04X + cpu.X)));", o);
        snprintf(c, cn, "%s push16(0x%04X); SHADOW_PUSH(0x%06Xu); %s SHADOW_POP(); if (g_ret != 0x%06Xu) return;", tick, ret, nxt, t1, nxt);
        return 0;
    }
    if (is(mn, "JSL")) {
        uint32_t ret = (a + 3) & 0xFFFF;
        target_call(p, canon(o), t1, sizeof t1);
        snprintf(c, cn, "%s push8(cpu.PB); push16(0x%04X); cpu.PB = 0x%02X; SHADOW_PUSH(0x%06Xu); %s SHADOW_POP(); if (g_ret != 0x%06Xu) return;",
                 tick, ret, o >> 16, nxt, t1, nxt);
        return 0;
    }
    e->falls = 0;
    if (is(mn, "RTS")) { snprintf(c, cn, "%s { uint16_t r = pull16(); rt_return(rt_canon((uint32_t)cpu.PB << 16 | (uint16_t)(r + 1))); } return;", tick); return 0; }
    if (is(mn, "RTL")) { snprintf(c, cn, "%s { uint16_t r = pull16(); cpu.PB = pull8(); rt_return(rt_canon((uint32_t)cpu.PB << 16 | (uint16_t)(r + 1))); } return;", tick); return 0; }
    if (is(mn, "RTI")) { snprintf(c, cn, "%s { cpu.P = pull8(); fix_p(); uint16_t r = pull16(); if (!cpu.E) cpu.PB = pull8(); g_ret = rt_canon((uint32_t)cpu.PB << 16 | r); } return;", tick); return 0; }
    if (is(mn, "STP") || is(mn, "BRK") || is(mn, "COP")) { snprintf(c, cn, "rt_stop(0x%06Xu); return;", a); return 0; }
    e->falls = 1;
    if (is(mn, "WDM")) return 0;
    for (int i = 0; i < COUNT(FLAG_OPS); i++) if (is(mn, FLAG_OPS[i].mn)) { snprintf(c, cn, "%s", FLAG_OPS[i].c); return 0; }
    for (int i = 0; i < COUNT(SIMPLE); i++) if (is(mn, SIMPLE[i].mn)) { snprintf(c, cn, "%s", SIMPLE[i].c); return 0; }
    if (is(mn, "REP")) { snprintf(c, cn, "op_rep(0x%02X);", o); return 0; }
    if (is(mn, "SEP")) { snprintf(c, cn, "op_sep(0x%02X);", o); return 0; }
    if (is(mn, "MVN") || is(mn, "MVP")) { lower(mn, t1); snprintf(c, cn, "op_%s(0x%02X, 0x%02X);", t1, o & 0xFF, o >> 8); return 0; }
    if (is(mn, "PEA")) { snprintf(c, cn, "push16(0x%04X);", o); return 0; }
    if (is(mn, "PEI")) { snprintf(c, cn, "push16(rd16b0((uint16_t)(cpu.D + 0x%02X)));", o); return 0; }
    if (is(mn, "PER")) {
        int32_t rel = o >= 0x8000 ? (int32_t)o - 0x10000 : (int32_t)o;
        snprintf(c, cn, "push16(0x%04X);", (uint32_t)((int32_t)a + 3 + rel) & 0xFFFF);
        return 0;
    }
    if (is(mode, "acc")) { lower(mn, t1); snprintf(c, cn, "acc_%s();", t1); return 0; }
    if (is(mode, "immM") || is(mode, "immX")) {
        const char *w = size == 3 ? "16" : "8";
        lower(mn, t1);
        if (is(mn, "ORA") || is(mn, "AND") || is(mn, "EOR") || is(mn, "ADC") || is(mn, "SBC")) snprintf(c, cn, "alu_%s%s(0x%X);", t1, w, o);
        else if (is(mn, "LDA") || is(mn, "LDX") || is(mn, "LDY")) snprintf(c, cn, "imm_%s%s(0x%X);", t1, w, o);
        else if (is(mn, "CMP")) snprintf(c, cn, "cmp%s((uint%s_t)cpu.A, 0x%X);", w, w, o);
        else if (is(mn, "CPX")) snprintf(c, cn, "cmp%s((uint%s_t)cpu.X, 0x%X);", w, w, o);
        else if (is(mn, "CPY")) snprintf(c, cn, "cmp%s((uint%s_t)cpu.Y, 0x%X);", w, w, o);
        else if (is(mn, "BIT")) snprintf(c, cn, "bit%s(0x%X, 1);", w, o);
        else return -1;
        return 0;
    }
    for (int i = 0; i < COUNT(MEM); i++)
        if (is(mn, MEM[i])) {
            lower(mn, t1);
            if (!mode_ea(mode, o, t2, sizeof t2)) return -1;
            snprintf(c, cn, "op_%s(%s);", t1, t2);
            return 0;
        }
    return -1;
}

/* ------------------------------------------------------------ functions */
typedef struct { uint32_t a; char *code; int hook; int unknown; } line_t;

static int cmp_line(const void *x, const void *y)
{
    uint32_t a = ((const line_t *)x)->a, b = ((const line_t *)y)->a;
    return a < b ? -1 : a > b;
}

static int ends_function(const char *last)
{
    size_t l = strlen(last);
    if (l >= 7 && !strcmp(last + l - 7, "return;")) return 1;
    return strstr(last, " goto L_") && !strstr(last, " if (");
}

static int emit_mc(prog_t *p, uint32_t entry, uint32_t a, int unknown, int hook, const mc_backend_t *be, tr_helper_fn helper,
                   const tr_out_t *out);

/* builds and renders one function into b (C) or through be (machine code);
 * returns the number of unknown references, or -1 */
static int gen_function(prog_t *p, uint32_t entry, sbuf_t *b, const tr_out_t *out, const mc_backend_t *be, tr_helper_fn helper)
{
    static uint32_t *touched, *work;
    static line_t *lines;
    static size_t cap;
    if (!cap) { cap = 1 << 16; touched = malloc(cap * 4); work = malloc(cap * 4); lines = malloc(cap * sizeof *lines); }
    size_t nt = 0, nw = 0, nl = 0;
    int unknown = 0, rc = 0;
#define TOUCH(x) do { if (!(p->fl[x] & (F_SEEN | F_LABEL | F_BODY))) { if (nt >= cap) { rc = -1; goto done; } touched[nt++] = (x); } } while (0)
    em_t e = { p, entry, "", 0, 0 };
    work[nw++] = entry;
    while (nw) {
        uint32_t a = work[--nw];
        while (!(p->fl[a] & F_SEEN)) {
            TOUCH(a);
            p->fl[a] |= F_SEEN | F_BODY;
            if (nl >= cap) { rc = -1; goto done; }
            line_t *L = &lines[nl++];
            L->a = a; L->hook = 0; L->unknown = 0;
            if (!p->size[a]) {
                char u[80];
                snprintf(u, sizeof u, "rt_unknown(0x%06Xu, 0x%06Xu); return;", a, entry);
                L->code = tr_strdup(u);
                L->unknown = 1;
                unknown++;
                break;
            }
            int size = p->size[a];
            const op65_t *op = opinfo(p, a);
            if (emit(&e, a, size, op->mn, op->mode) != 0) {
                char m[96];
                snprintf(m, sizeof m, "unhandled %s %s at %06X", op->mn, op->mode, a);
                if (out->log) out->log(out->user, m);
                rc = -1;
                goto done;
            }
            L->code = tr_strdup(e.code);
            L->hook = hook_at(p, a);
            if (e.next != ~0u) {
                TOUCH(e.next);
                p->fl[e.next] |= F_LABEL;
                if (!(p->fl[e.next] & F_SEEN)) { if (nw >= cap) { rc = -1; goto done; } work[nw++] = e.next; }
            }
            if (!e.falls) break;
            a = canon(a + size);
            if (p->fl[a] & F_SEEN) { TOUCH(a); p->fl[a] |= F_LABEL; }
        }
    }
    qsort(lines, nl, sizeof *lines, cmp_line);
    /* fall-through gotos where the next instruction isn't the next line */
    static uint32_t *fall;
    static size_t fcap;
    if (fcap < cap) { free(fall); fall = malloc(cap * 4); fcap = cap; }
    for (size_t i = 0; i < nl; i++) {
        fall[i] = ~0u;
        uint32_t a = lines[i].a;
        int size = lines[i].unknown ? 0 : p->size[a];
        if (size && !ends_function(lines[i].code)) {
            uint32_t nx = canon(a + size);
            if (i + 1 >= nl || lines[i + 1].a != nx) {
                fall[i] = nx;
                TOUCH(nx);
                p->fl[nx] |= F_LABEL;
            }
        }
    }
    TOUCH(entry);
    p->fl[entry] |= F_LABEL;
    if (be) {
        be->func_begin(be->ctx, entry);
        be->jump(be->ctx, entry);
        for (size_t i = 0; i < nl; i++) {
            be->insn(be->ctx, lines[i].a);
            if (emit_mc(p, entry, lines[i].a, lines[i].unknown, lines[i].hook, be, helper, out) != 0) { rc = -1; goto done; }
            if (fall[i] != ~0u) be->jump(be->ctx, fall[i]);
        }
        if (be->func_end(be->ctx) != 0) { rc = -1; goto done; }
        goto done;
    }
    sb_printf(b, "void f_%06X(void)\n{\n    RT_ENTER(0x%06Xu);\n    goto L_%06X;", entry, entry, entry);
    for (size_t i = 0; i < nl; i++) {
        uint32_t a = lines[i].a;
        sb_put(b, "\n    ");
        if (p->fl[a] & F_LABEL) sb_printf(b, "L_%06X: ", a);
        const char *c = lines[i].code;
        if (lines[i].hook == EB_HOOK_OAM_XHIGH) { sb_put(b, "eb_hook_oam_xhigh();"); if (*c) { sb_put(b, " "); sb_put(b, c); } }
        else if (lines[i].hook) { sb_printf(b, "eb_hook(%d);", lines[i].hook); if (*c) { sb_put(b, " "); sb_put(b, c); } }
        else sb_put(b, *c ? c : ";");
        if (fall[i] != ~0u) sb_printf(b, "\n    goto L_%06X;", fall[i]);
    }
    sb_put(b, "\n}");
done:
    for (size_t i = 0; i < nl; i++) free(lines[i].code);
    for (size_t i = 0; i < nt; i++) p->fl[touched[i]] &= (uint8_t)~(F_SEEN | F_LABEL | F_BODY);
    return rc < 0 ? rc : unknown;
#undef TOUCH
}

int tr_translate_65816(const uint8_t *rom, size_t rom_len, const uint8_t *codemap, size_t cm_len, const tr_out_t *out)
{
    prog_t p;
    memset(&p, 0, sizeof p);
    p.rom = rom; p.rom_len = rom_len; p.size = tr_zalloc(SPACE); p.fl = tr_zalloc(SPACE);
    int rc = -1;
    char m[160];
    sbuf_t hdr = { 0 }, bank = { 0 }, disp = { 0 };
    uint32_t oam = 0;
    if (!p.size || !p.fl) goto done;
    if (rom_len < 0x10000) { if (out->log) out->log(out->user, "ROM too small"); goto done; }
    if (load_codemap(&p, codemap, cm_len, &oam, out) != 0) goto done;
    fix_codemap(&p, out);
    find_entries(&p);
    find_hooks(&p, oam ? canon(oam) : 0, out);
    change_levels(&p, out);
    fix_fade_overflow(&p, out);
    find_logos_done(&p, out);
    find_goods_hooks(&p, out);
    find_rematch_hooks(&p, out);

    int nent = 0, unknown = 0;
    for (uint32_t a = 0; a < SPACE; a++) if (p.fl[a] & F_ENTRY) nent++;
    sb_put(&hdr, "#include \"cpu65.h\"\nuint32_t rt_canon(uint32_t a);\n");
    for (uint32_t a = 0; a < SPACE; a++) if (p.fl[a] & F_ENTRY) sb_printf(&hdr, "void f_%06X(void);\n", a);
    int nfiles = 0;
    for (uint32_t bk = 0; bk < 256; bk++) {
        int first = 1;
        bank.n = 0;
        for (uint32_t a = bk << 16; a < (bk + 1) << 16; a++) {
            if (!(p.fl[a] & F_ENTRY)) continue;
            if (first) { sb_put(&bank, "#include \"game.h\"\n\n"); first = 0; }
            else sb_put(&bank, "\n\n");
            int u = gen_function(&p, a, &bank, out, NULL, NULL);
            if (u < 0) goto done;
            unknown += u;
        }
        if (first) continue;
        sb_put(&bank, "\n");
        char name[32];
        snprintf(name, sizeof name, "bank_%02X.c", bk);
        if (out->write(out->user, name, bank.p, bank.n) != 0) goto done;
        nfiles++;
    }
    if (out->write(out->user, "game.h", hdr.p, hdr.n) != 0) goto done;
    sb_put(&disp, "#include \"game.h\"\n#include \"eb_game.h\"\n#include <stddef.h>\n\nvoid spc_exec(void);\nconst eb_func_entry_t g_functions[] = {\n");
    for (uint32_t a = 0; a < SPACE; a++) if (p.fl[a] & F_ENTRY) sb_printf(&disp, "    { 0x%06Xu, f_%06X },\n", a, a);
    sb_printf(&disp, "};\nconst eb_game_t eb_game = {\n    EB_GAME_MAGIC, EB_ABI_HASH, g_functions, %d,\n", nent);
    sb_printf(&disp, "    0x%06Xu, 0x%06Xu, 0x%06Xu,\n", p.vec[0], p.vec[1], p.vec[2]);
    sb_put(&disp, "    spc_exec, __DATE__ \" \" __TIME__\n};\n");
    if (out->write(out->user, "dispatch.c", disp.p, disp.n) != 0) goto done;
    snprintf(m, sizeof m, "generated %d functions in %d files; %d unresolved instruction references", nent, nfiles, unknown);
    if (out->log) out->log(out->user, m);
    rc = 0;
done:
    sb_free(&hdr); sb_free(&bank); sb_free(&disp);
    free(p.size); free(p.fl); free(p.changed);
    return rc;
}

/* ------------------------------------------------------- machine code */
static const void *need(tr_helper_fn helper, const char *name, const tr_out_t *out)
{
    const void *f = helper(name);
    if (!f && out->log) {
        char m[96];
        snprintf(m, sizeof m, "machine code: the engine has no helper %s", name);
        out->log(out->user, m);
    }
    return f;
}

#define CALL(name, x, y) do { const void *f_ = need(helper, name, out); if (!f_) return -1; be->call(be->ctx, f_, (x), (y), 0); } while (0)

/* the same decisions as emit(), as calls and branches */
static int emit_mc(prog_t *p, uint32_t entry, uint32_t a, int unknown, int hook, const mc_backend_t *be, tr_helper_fn helper,
                   const tr_out_t *out)
{
    if (unknown) { CALL("o_unknown", a, entry); be->ret(be->ctx); return 0; }
    int size = p->size[a];
    const char *mn = opinfo(p, a)->mn, *mode = opinfo(p, a)->mode;
    uint32_t nxt = canon(a + size);
    uint32_t o = size > 1 ? operand(p, a, size - 1) : 0;
    uint32_t bank = a & 0xFF0000;
    char name[32], lo[8];
    if (hook == EB_HOOK_OAM_XHIGH) CALL("s_hook_oam", 0, 0);
    else if (hook) CALL("s_hook", (uint32_t)hook, 0);
    static const struct { const char *mn; uint8_t mask; int if_set; } BR[] = {
        { "BPL", FN_, 0 }, { "BMI", FN_, 1 }, { "BVC", FV_, 0 }, { "BVS", FV_, 1 },
        { "BCC", FC_, 0 }, { "BCS", FC_, 1 }, { "BNE", FZ_, 0 }, { "BEQ", FZ_, 1 } };
    for (int i = 0; i < COUNT(BR); i++)
        if (is(mn, BR[i].mn)) {
            int32_t rel = o >= 0x80 ? (int32_t)o - 0x100 : (int32_t)o;
            CALL("s_tick", 0, 0);
            be->branch_p(be->ctx, BR[i].mask, BR[i].if_set, canon(bank | ((uint32_t)((int32_t)a + 2 + rel) & 0xFFFF)));
            return 0;
        }
    if (is(mn, "BRA") || is(mn, "BRL")) {
        int32_t rel = is(mn, "BRA") ? (o >= 0x80 ? (int32_t)o - 0x100 : (int32_t)o) : (o >= 0x8000 ? (int32_t)o - 0x10000 : (int32_t)o);
        CALL("s_tick", 0, 0);
        be->jump(be->ctx, canon(bank | ((uint32_t)((int32_t)a + (is(mn, "BRA") ? 2 : 3) + rel) & 0xFFFF)));
        return 0;
    }
    if ((is(mn, "JMP") || is(mn, "JML")) && (is(mode, "abs") || is(mode, "long"))) {
        int ab = is(mode, "abs");
        uint32_t t = ab ? canon(bank | o) : canon(o);
        CALL("s_tick", 0, 0);
        if (!ab) CALL("o_set_pb", o >> 16, 0);
        if ((p->fl[t] & F_ENTRY) && t != entry) { be->call_routine(be->ctx, t); be->ret(be->ctx); }
        else be->jump(be->ctx, t);
        return 0;
    }
    if (is(mn, "JMP") && is(mode, "ind")) { CALL("s_tick", 0, 0); CALL("o_jmp_ind", o, 0); be->ret(be->ctx); return 0; }
    if (is(mn, "JMP") && is(mode, "indx")) { CALL("s_tick", 0, 0); CALL("o_jmp_indx", o, 0); be->ret(be->ctx); return 0; }
    if (is(mn, "JML") && is(mode, "indl")) { CALL("s_tick", 0, 0); CALL("o_jml_indl", o, 0); be->ret(be->ctx); return 0; }
    if (is(mn, "JSR") || is(mn, "JSL")) {
        CALL("s_tick", 0, 0);
        uint32_t t;
        if (is(mn, "JSR")) { CALL("c_jsr_pre", (a + 2) & 0xFFFF, nxt); t = is(mode, "abs") ? canon(bank | o) : ~0u; }
        else { CALL("c_jsl_pre", ((a + 3) & 0xFFFF) | (o & 0xFF0000), nxt); t = canon(o); }
        if (t == ~0u) CALL("o_jsr_indx", o, 0);
        else if (p->fl[t] & F_ENTRY) be->call_routine(be->ctx, t);
        else CALL("o_dispatch", t, 0);
        CALL("c_post", nxt, 0);
        be->return_if(be->ctx);
        return 0;
    }
    if (is(mn, "RTS") || is(mn, "RTL") || is(mn, "RTI")) {
        lower(mn, lo);
        snprintf(name, sizeof name, "s_%s", lo);
        CALL("s_tick", 0, 0);
        CALL(name, 0, 0);
        be->ret(be->ctx);
        return 0;
    }
    if (is(mn, "STP") || is(mn, "BRK") || is(mn, "COP")) { CALL("o_stop", a, 0); be->ret(be->ctx); return 0; }
    if (is(mn, "WDM") || is(mn, "NOP")) return 0;
    if (is(mn, "REP") || is(mn, "SEP") || is(mn, "MVN") || is(mn, "MVP") || is(mn, "PEI")) {
        lower(mn, lo);
        snprintf(name, sizeof name, "o_%s", lo);
        CALL(name, o, 0);
        return 0;
    }
    if (is(mn, "PEA")) { CALL("o_push16", o, 0); return 0; }
    if (is(mn, "PER")) {
        int32_t rel = o >= 0x8000 ? (int32_t)o - 0x10000 : (int32_t)o;
        CALL("o_push16", (uint32_t)((int32_t)a + 3 + rel) & 0xFFFF, 0);
        return 0;
    }
    lower(mn, lo);
    if (is(mode, "acc")) snprintf(name, sizeof name, "s_acc_%s", lo);
    else if (is(mode, "immM") || is(mode, "immX")) snprintf(name, sizeof name, "i_%s%s", lo, size == 3 ? "16" : "8");
    else if (is(mode, "imp")) snprintf(name, sizeof name, "s_%s", lo);
    else snprintf(name, sizeof name, "m_%s_%s", lo, mode);
#ifdef JT_WIDTH
    if (name[0] == 'i') { CALL(name, o, a); return 0; }   /* (the width audit wants the address) */
#endif
    CALL(name, o, 0);
    return 0;
}

int tr_build_65816_mc(const uint8_t *rom, size_t rom_len, const uint8_t *codemap, size_t cm_len,
                      const mc_backend_t *be, tr_helper_fn helper, const tr_out_t *out, tr_mc_result_t *res)
{
    prog_t p;
    memset(&p, 0, sizeof p);
    p.rom = rom; p.rom_len = rom_len; p.size = tr_zalloc(SPACE); p.fl = tr_zalloc(SPACE);
    int rc = -1, n = 0;
    uint32_t oam = 0;
    if (!p.size || !p.fl) goto done;
    if (rom_len < 0x10000) goto done;
    if (load_codemap(&p, codemap, cm_len, &oam, out) != 0) goto done;
    fix_codemap(&p, out);
    find_entries(&p);
    find_hooks(&p, oam ? canon(oam) : 0, out);
    change_levels(&p, out);
    fix_fade_overflow(&p, out);
    find_logos_done(&p, out);
    find_goods_hooks(&p, out);
    find_rematch_hooks(&p, out);
    for (uint32_t a = 0; a < SPACE; a++) {
        if (!(p.fl[a] & F_ENTRY)) continue;
        if (gen_function(&p, a, NULL, out, be, helper) < 0) goto done;
        n++;
    }
    res->vec_nmi = p.vec[0]; res->vec_irq = p.vec[1]; res->vec_reset = p.vec[2];
    res->functions = n;
    rc = 0;
done:
    free(p.size); free(p.fl); free(p.changed);
    return rc;
}
