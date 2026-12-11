/* Native hooks the translator puts into the game's code: a call to the
 * runtime (eb_hook, native/runtime/game_hooks.c) just before the
 * instruction at a given address. Shared by the translator and the runtime,
 * so both agree on the numbers. */
#ifndef EB_HOOKS_H
#define EB_HOOKS_H

enum {
    EB_HOOK_NONE = 0,
    EB_HOOK_OAM_XHIGH,      /* RENDER_SPRITE_TO_OAM: widescreen sprites; the 3D view's sprite owners */
    /* levels past 99 (New Game+, common/levels.h) */
    EB_HOOK_LEVEL_LIMIT,    /* GAIN_EXP, just after LDA #99: A = the level limit */
    EB_HOOK_LEVEL_TOP,      /* GET_REQUIRED_EXP, before CMP #99: A = 99 at the limit, else 0 */
    /* LEVEL_UP_CHAR, as each gain is worked out: no stat past 255, no max
     * HP or PP past 999. The gain itself is made smaller, before the game
     * checks it, so what it adds and what it announces agree, and a gain
     * of 0 is skipped as the game skips any other. */
    EB_HOOK_GAIN_OFFENSE,   /* gain in A and dp $2 */
    EB_HOOK_GAIN_DEFENSE,
    EB_HOOK_GAIN_SPEED,     /* gain in X and dp $14 */
    EB_HOOK_GAIN_GUTS,      /* gain in A and dp $2 */
    EB_HOOK_GAIN_LUCK,      /* gain in X and dp $14 */
    EB_HOOK_GAIN_VITALITY,  /* gain in A and dp $2 */
    EB_HOOK_GAIN_IQ,
    EB_HOOK_GAIN_HP,        /* gain in X, about to go to dp $2 */
    EB_HOOK_SHOW_HP,        /* the BEQ that skips max HP's message: skip it for a gain of 0 too */
    EB_HOOK_GAIN_PP,        /* gain in A (and the Z flag the next BEQ skips on), about to go to dp $14 */
    /* LOGO_SCREEN's end (PLD; RTL), after the HALKEN logo: A is 0 when the
     * logos ran their course, 1 when a button skipped them (to the title) */
    EB_HOOK_LOGOS_DONE,
    /* the second page of goods as a bag (common/eb_items.h, ei_bag_hook):
     * CC_1D_03 (is there room?) before its JSL FIND_INVENTORY_SPACE2 (A: the
     * character) and after it (A: the answer); CC_1D_00 and CC_1D_0E before
     * their JSL GIVE_ITEM_TO_CHARACTER (A: the character, X: the good);
     * OVERWORLD_USE_ITEM's start (A: the character, X: the slot) */
    EB_HOOK_GOODS_ROOM_ASK,
    EB_HOOK_GOODS_ROOM_ANSWER,
    EB_HOOK_GOODS_GIVE,
    EB_HOOK_GOODS_USE,
    /* page 2 in a script's choice of goods (a shop's Sell, Escargo Express,
     * giving something to someone): CC_1A_05's JSR INVENTORY_GET_ITEM_NAME
     * (A: the character, X: the window); SELECTION_MENU's check for A or L
     * (L or R turn the page: B is pressed instead and cancelling allowed, so
     * the menu returns 0); and the STA after CC_1A_TREE's JSR SELECTION_MENU
     * for 1A 04 and 1A 08 (cancel not allowed) and 1A 09 (allowed), and
     * after DISPLAY_TEXT's own for CC 11 (allowed), A: the choice. There the
     * list is drawn again and chosen from again as needed */
    EB_HOOK_SCRIPT_GOODS_SHOWN,
    EB_HOOK_SELECT_PAD,
    EB_HOOK_SCRIPT_SELECTED0,
    EB_HOOK_SCRIPT_SELECTED1,
    /* after the selection in a given window (text 18 09, and its twin that
     * can't be cancelled), A: the choice, dp $10: cancel allowed. The goods
     * pickers in scripts (selling, returning, Escargo Express) use it */
    EB_HOOK_SCRIPT_SELECTED_WIN,
    /* boss rematches (common/rematch.h): TALK_TO's end (the LDA of dp $0A,
     * where every way out meets), dp $0A/$0C the text found to show (0: no
     * one there); CC_1F_23 (a script's battle) at its JSL
     * INIT_BATTLE_SCRIPTED (A: the battle) and at the CMP after it (A: 0
     * won, else lost) */
    EB_HOOK_TALK_TEXT,
    EB_HOOK_SCRIPT_BATTLE,
    EB_HOOK_SCRIPT_BATTLE_DONE,
    EB_HOOK_COUNT
};

#endif
