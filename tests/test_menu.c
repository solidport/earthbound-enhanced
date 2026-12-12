/* Every option's explanation fits its frame in the Enhanced Options menu,
 * the Wii U's own options included (EB_MENU_ALL). The menu's font comes
 * from the ROM: without one (CI) that part is skipped. The chat box's
 * keys are checked either way.
 *   test_menu [rom] */
#include "enhanced.h"
#include "emoji.h"
#include "updater.h"
#include "rematch.h"
#include "record.h"
#include "../common/rematch.h"      /* (eb_rm_group_boss) */
#include "eb_items.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* what the menu asks of the updater: nothing happens here */
static upd_status_t st;
const upd_status_t *upd_status(void) { return &st; }
const char *upd_status_text(void) { return ""; }
void upd_check(void) {}
void upd_install(void) {}
int upd_latest_launcher(void) { return 0; }
int upd_launcher_version(void) { return 0; }
int upd_newer_launcher(void) { return 0; }
int lu_available(void) { return 0; }

static void report(const char *page, const char *label, const char *text)
{
    printf("does not fit: %s / %s: \"%s\"\n", page, label, text);
}

/* ---- the chat box: on-screen keyboard, phrases, a real keyboard */
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int press(uint16_t b) { int r = eb_chat_update(b); int r2 = eb_chat_update(0); return r ? r : r2; }
static int presses(uint16_t b, int n) { int r = 0; while (n-- > 0 && !r) r = press(b); return r; }

static void test_chat(void)
{
    /* typing "Ai" with the D-pad and A, B deleting a letter, START sending */
    eb_chat_open();
    CHECK(eb_chat_active(), "open");
    CHECK(press(EBM_A) == 0, "a button still held from opening does nothing");   /* (guard: released first) */
    press(EBM_A);                                   /* A */
    presses(EBM_RIGHT, 7);
    press(EBM_A);                                   /* H */
    press(EBM_B);                                   /* deleted */
    presses(EBM_DOWN, 2);
    press(EBM_RIGHT);
    press(EBM_A);                                   /* i */
    CHECK(press(EBM_START) == 1 && !strcmp(eb_chat_line(), "Ai"), "typed line: %s", eb_chat_line());
    CHECK(!eb_chat_active(), "closed after sending");

    /* a phrase */
    eb_chat_open();
    eb_chat_update(0);
    presses(EBM_DOWN, 6);                           /* the bottom row: Space Delete Phrases Send */
    presses(EBM_RIGHT, 2);
    press(EBM_A);
    press(EBM_DOWN);
    CHECK(press(EBM_A) == 1 && !strcmp(eb_chat_line(), "Wait for me!"), "phrase: %s", eb_chat_line());
    /* more pages of phrases: R turns a page, Down from the last row goes on */
    eb_chat_open();
    eb_chat_update(0);
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 2);
    press(EBM_A);
    press(EBM_R);
    CHECK(press(EBM_A) == 1 && !strcmp(eb_chat_line(), "Where are you?"), "next page: %s", eb_chat_line());
    eb_chat_open();
    eb_chat_update(0);
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 2);
    press(EBM_A);
    presses(EBM_DOWN, 10);                          /* five rows down: the third page */
    CHECK(press(EBM_A) == 1 && !strcmp(eb_chat_line(), "Want to trade?"), "down into the pages: %s", eb_chat_line());
    eb_chat_open();
    eb_chat_update(0);
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 2);
    press(EBM_A);
    press(EBM_UP);                                  /* up from the top: the last page's last row */
    CHECK(press(EBM_A) == 1 && !strcmp(eb_chat_line(), "Ha ha!"), "up into the last page: %s", eb_chat_line());
    /* emoji: X opens them, A puts one in the line (not sent), typing goes on */
    eb_chat_open();
    eb_chat_update(0);
    press(EBM_A);                                   /* A */
    press(EBM_X);
    press(EBM_RIGHT);
    press(EBM_RIGHT);
    CHECK(press(EBM_A) == 0 && eb_chat_active(), "an emoji isn't sent");
    press(EBM_A);                                   /* (the letters again: A) */
    CHECK(press(EBM_START) == 1 && !strcmp(eb_chat_line(), "A\x82" "A"), "with an emoji: %s", eb_chat_line());
    /* and the Emoji button, beside Phrases */
    eb_chat_open();
    eb_chat_update(0);
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 3);
    press(EBM_A);
    press(EBM_DOWN);                                /* the second row (the last one picked, the third, kept): the 13th */
    press(EBM_A);
    CHECK(press(EBM_START) == 1 && (unsigned char)eb_chat_line()[0] == 0x80 + 12, "the Emoji button: %d", (unsigned char)eb_chat_line()[0]);
    /* none in an address (or a game's name, or a relay code): X and the button do nothing */
    eb_chat_open_as("Address:", "");
    eb_chat_allow_emoji(0);
    eb_chat_update(0);
    press(EBM_X);
    press(EBM_A);                                   /* (still the letters: A) */
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 3);
    press(EBM_A);                                   /* Emoji: nothing */
    press(EBM_UP);
    press(EBM_A);                                   /* (the letters again: a letter on the bottom row) */
    CHECK(press(EBM_START) == 1 && strlen(eb_chat_line()) == 2 && eb_chat_line()[0] == 'A' && (unsigned char)eb_chat_line()[1] < 0x80,
          "no emoji in an address: %s", eb_chat_line());

    /* a real keyboard: other characters dropped, Backspace, Return */
    eb_chat_open();
    eb_chat_type("hello");
    eb_chat_key(EB_KEY_BACKSPACE);
    eb_chat_type("o w\xc3\xa9!");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "hello w!"), "keyboard line: %s", eb_chat_line());
    eb_chat_open();
    for (int i = 0; i < 30; i++) eb_chat_type("abcd");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && strlen(eb_chat_line()) == 80, "long line kept to 80: %zu", strlen(eb_chat_line()));

    /* ways out without sending */
    eb_chat_open(); eb_chat_update(0);
    CHECK(press(EBM_B) == -1 && !eb_chat_active(), "B on an empty line closes");
    eb_chat_open();
    CHECK(eb_chat_key(EB_KEY_ESCAPE) == -1 && !eb_chat_active(), "Escape closes");
    eb_chat_open(); eb_chat_update(0);
    CHECK(press(EBM_START) == -1 && !eb_chat_active(), "START on an empty line closes");
    eb_chat_open(); eb_chat_type("   ");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "spaces only are not sent, and the box stays");
    eb_chat_key(EB_KEY_ESCAPE);
    CHECK(eb_chat_update(EBM_A) == 0 && eb_chat_key(EB_KEY_RETURN) == 0, "closed: keys do nothing");

    /* a keyboard's Enter: only Esc closes the box. Moved onto Phrases (the
     * arrows), Enter opens them and picks one; typed letters, it sends */
    eb_chat_open(); eb_chat_update(0);
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter on an empty line: the box stays");
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 2);
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter on Phrases opens them");
    press(EBM_DOWN);
    CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "Wait for me!"), "Enter picks the phrase: %s", eb_chat_line());
    eb_chat_open(); eb_chat_update(0);
    presses(EBM_DOWN, 6);                           /* (on Space) */
    eb_chat_type("hi");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "typed, the cursor on Space: Enter is Space");
    eb_chat_type("yo");
    CHECK(eb_chat_key(EB_KEY_BACKSPACE) == 0 && eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "and still Space after Backspace");
    presses(EBM_RIGHT, 4);                          /* (on Send) */
    CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "hi y "), "on Send: Enter sends: %s", eb_chat_line());
    eb_chat_open(); eb_chat_update(0);
    presses(EBM_DOWN, 6);
    press(EBM_RIGHT);                               /* (on Delete) */
    eb_chat_type("abc");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_key(EB_KEY_RETURN) == 0 && !strcmp(eb_chat_text(), "a"), "on Delete: Enter deletes, every time: %s", eb_chat_text());
    press(EBM_UP);                                  /* (on a letter) */
    CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "a"), "on a letter: Enter sends: %s", eb_chat_line());
    eb_chat_open(); eb_chat_update(0);
    press(EBM_RIGHT);                               /* on a letter */
    eb_chat_type("yo");
    press(EBM_LEFT);
    CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "yo"), "on the letters, Enter sends: %s", eb_chat_line());
    eb_chat_open(); eb_chat_update(0);
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 2);
    eb_chat_key(EB_KEY_RETURN);                     /* the phrases */
    CHECK(eb_chat_key(EB_KEY_ESCAPE) == 0 && eb_chat_active(), "Esc in the phrases: back to the letters");
    eb_chat_type("ok");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "typed, still on Phrases: Enter opens them again");
    eb_chat_key(EB_KEY_ESCAPE);
    press(EBM_UP);                                  /* (onto the letters) */
    CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "ok"), "then on the letters: Enter sends: %s", eb_chat_line());
    /* the emoji: Enter puts the one picked in the line (not sent), Esc goes back */
    eb_chat_open(); eb_chat_update(0);
    eb_chat_type("A");
    press(EBM_X);
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter in the emoji: not sent");
    eb_chat_type("B");
    {
        int sent = eb_chat_key(EB_KEY_RETURN);
        const char *l = eb_chat_line();
        CHECK(sent == 1 && strlen(l) == 3 && l[0] == 'A' && eb_emoji_index((unsigned char)l[1]) >= 0 && l[2] == 'B',
              "the emoji went in, then letters: %s", l);
    }
    /* typed faces and :names: turn into emoji, as words of their own */
    {
        static const struct { const char *typed; const char *want; } T[] = {
            { "hi :)", "hi \x80" }, { ":D", "\x81" }, { "ok ;-)", "ok \x82" }, { ">:(", "\x84" },
            { "a <3 b", "a \x87 b" }, { "XD", "\x94" }, { ":P", "\x96" }, { "x:)", "x:)" },
            { "http://x", "http://x" }, { ":pizza: now", "\x9F now" }, { ":thumbsup:", "\x89" },
            { ":thumbs:", ":thumbs:" }, { "T_T", "\x99" }, { ":'(", "\x99" }, { "8)", "8)" },
            { "in <30 min", "in <30 min" }, { ":phone: :o", "\xA4 \x85" },
        };
        for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
            eb_chat_open(); eb_chat_update(0);
            eb_chat_type(T[i].typed);
            CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), T[i].want), "typed %s: %s", T[i].typed, eb_chat_line());
        }
        eb_chat_open_as("Address:", "");                /* (none in an address) */
        eb_chat_allow_emoji(0);
        eb_chat_update(0);
        eb_chat_type("a :)");
        CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "a :)"), "no face turned in an address: %s", eb_chat_line());
        char code[24];
        eb_emoji_code(0, code, sizeof code);  CHECK(!strcmp(code, ":)"), "smile's shortcut: %s", code);
        eb_emoji_code(31, code, sizeof code); CHECK(!strcmp(code, ":pizza:"), "pizza's shortcut: %s", code);
        eb_emoji_code(28, code, sizeof code); CHECK(!strcmp(code, ":thumbsdown:"), "thumbs down's: %s", code);
        for (int i = 0; i < EB_EMOJI_COUNT; i++) {       /* every name and shortcut a picker page can show beside it */
            eb_emoji_code(i, code, sizeof code);
            CHECK(eb_emoji_name(i)[0] && eb_text_width(eb_emoji_name(i)) + 8 + eb_text_width(code) + 8 + eb_text_width("L/R: 2 of 2") <= EB_CHAT_TEXT_W,
                  "emoji %d's name and shortcut fit: %s %s", i, eb_emoji_name(i), code);
            int start, back = eb_emoji_shortcut(code, (int)strlen(code), 1, &start);
            CHECK(back == i && start == 0, "emoji %d's shortcut turns into it: %s (%d)", i, code, back);
        }
    }
    /* the emoji's pages: R turns to the next (the same place on it) */
    {
        eb_chat_open(); eb_chat_update(0);
        press(EBM_X); press(EBM_A);
        int a = eb_emoji_index((unsigned char)eb_chat_text()[0]);
        press(EBM_X); press(EBM_R); press(EBM_A);
        int b = eb_emoji_index((unsigned char)eb_chat_text()[1]);
        CHECK(a >= 0 && b == (a + 20) % EB_EMOJI_COUNT, "R: the next page of emoji (%d, %d)", a, b);
        press(EBM_X); press(EBM_L); press(EBM_L); press(EBM_A);
        int c = eb_emoji_index((unsigned char)eb_chat_text()[2]);
        CHECK(c == b, "L twice: back to the same page (%d, %d)", b, c);
        eb_chat_key(EB_KEY_ESCAPE);
    }
    /* moved onto Emoji: Enter opens them, Enter puts one in, and with the
     * cursor still on Emoji, Enter opens them again (not sent) */
    eb_chat_open(); eb_chat_update(0);
    presses(EBM_DOWN, 6);
    presses(EBM_RIGHT, 3);
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter on Emoji opens them");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter puts the emoji in");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter on Emoji again: the emoji again, not sent");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter puts a second one in");
    for (int k = 0; k < 10; k++) {                  /* (and so on, every time: never sent while on Emoji) */
        CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter on Emoji, time %d: the emoji, not sent", k + 3);
        CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "Enter puts emoji %d in", k + 3);
    }
    CHECK(strlen(eb_chat_text()) == 12, "twelve emoji in the line: %zu", strlen(eb_chat_text()));
    press(EBM_X); press(EBM_A);                      /* (one picked with the buttons too) */
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "after A in the emoji: Enter on Emoji still opens them");
    eb_chat_key(EB_KEY_ESCAPE);                     /* (back to the letters, the cursor still on Emoji) */
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "after Esc: Enter on Emoji still opens them");
    eb_chat_key(EB_KEY_RETURN);                     /* (one more in) */
    eb_chat_type("!");
    CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && eb_chat_active(), "typed, still on Emoji: Enter opens them");
    eb_chat_key(EB_KEY_ESCAPE);
    press(EBM_RIGHT);                               /* (on Send) */
    {
        int sent = eb_chat_key(EB_KEY_RETURN);
        const char *l = eb_chat_line();
        CHECK(sent == 1 && strlen(l) == 15 && eb_emoji_index((unsigned char)l[0]) >= 0 && eb_emoji_index((unsigned char)l[13]) >= 0 && l[14] == '!',
              "fourteen emoji, then typed, on Send: Enter sends: %s", l);
    }
    eb_chat_open(); eb_chat_update(0);
    press(EBM_X);
    CHECK(eb_chat_key(EB_KEY_ESCAPE) == 0 && eb_chat_active(), "Esc in the emoji: back to the letters");
    CHECK(eb_chat_key(EB_KEY_ESCAPE) == -1 && !eb_chat_active(), "Esc again closes the box");
    /* "@" and a name's first letters: the players whose names start so
     * (Tab or Y: one in, again: the next; Enter: the one picked; Esc: away) */
    {
        static const char *const names[] = { "Paula", "Poo", "Jeff", "Big Al" };
        const char *sug[EB_CHAT_NAMES_MAX];
        int pick = -1;
        eb_chat_set_names(names, 4);
        eb_chat_open(); eb_chat_update(0);
        CHECK(eb_chat_suggest(sug, 8, &pick) == 0, "no @: no names");
        eb_chat_type("@");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 4 && pick == 0 && !strcmp(sug[0], "Paula"), "@: everyone");
        CHECK(eb_chat_suggest(sug, 3, &pick) == 3, "@: as many as asked for");
        eb_chat_type("p");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 2 && !strcmp(sug[0], "Paula") && !strcmp(sug[1], "Poo"), "@p: Paula, Poo");
        eb_chat_key(EB_KEY_TAB);
        CHECK(!strcmp(eb_chat_text(), "@Paula "), "Tab: %s", eb_chat_text());
        CHECK(eb_chat_suggest(sug, 8, &pick) == 2 && pick == 0, "still the list, Paula picked (%d)", pick);
        eb_chat_key(EB_KEY_TAB);
        CHECK(!strcmp(eb_chat_text(), "@Poo ") && eb_chat_suggest(sug, 8, &pick) == 2 && pick == 1, "Tab again: %s (%d)", eb_chat_text(), pick);
        press(EBM_Y);
        CHECK(!strcmp(eb_chat_text(), "@Paula "), "Y: round again: %s", eb_chat_text());
        eb_chat_type("hi");
        CHECK(!strcmp(eb_chat_text(), "@Paula hi") && eb_chat_suggest(sug, 8, &pick) == 0, "typed on: no list (%s)", eb_chat_text());
        eb_chat_key(EB_KEY_TAB);
        CHECK(!strcmp(eb_chat_text(), "@Paula hi"), "Tab with no list: nothing (%s)", eb_chat_text());
        CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "@Paula hi"), "sent: %s", eb_chat_line());

        eb_chat_open(); eb_chat_update(0);
        eb_chat_type("hey @J");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 1, "after a space: Jeff");
        CHECK(eb_chat_key(EB_KEY_RETURN) == 0 && !strcmp(eb_chat_text(), "hey @Jeff "), "Enter with the list: the name (%s)", eb_chat_text());
        eb_chat_type("look");
        CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "hey @Jeff look"), "then Enter sends: %s", eb_chat_line());

        eb_chat_open(); eb_chat_update(0);
        eb_chat_type("a@p");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 0, "in a word: no list");
        eb_chat_key(EB_KEY_ESCAPE);
        eb_chat_open(); eb_chat_update(0);
        eb_chat_type("@x");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 0, "no one: no list");
        CHECK(eb_chat_key(EB_KEY_RETURN) == 1 && !strcmp(eb_chat_line(), "@x"), "no list: Enter sends (%s)", eb_chat_line());

        eb_chat_open(); eb_chat_update(0);
        eb_chat_type("@big ");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 1 && !strcmp(sug[0], "Big Al"), "a name with a space");
        eb_chat_key(EB_KEY_TAB);
        CHECK(!strcmp(eb_chat_text(), "@Big Al "), "Tab: %s", eb_chat_text());
        eb_chat_key(EB_KEY_ESCAPE);

        eb_chat_open(); eb_chat_update(0);
        eb_chat_type("@");
        CHECK(eb_chat_key(EB_KEY_ESCAPE) == 0 && eb_chat_active() && eb_chat_suggest(sug, 8, &pick) == 0, "Esc: the list away, the box stays");
        eb_chat_type("p");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 2, "a letter: the list again");
        eb_chat_key(EB_KEY_ESCAPE);
        CHECK(eb_chat_key(EB_KEY_ESCAPE) == -1 && !eb_chat_active(), "Esc with no list: closed");

        eb_chat_open(); eb_chat_update(0);                /* the "@" on the on-screen keyboard; a tap on a name */
        presses(EBM_DOWN, 5);
        presses(EBM_LEFT, 1);
        press(EBM_A);
        CHECK(!strcmp(eb_chat_text(), "@"), "the keyboard's @: %s", eb_chat_text());
        eb_chat_pick_name(2);
        CHECK(!strcmp(eb_chat_text(), "@Jeff "), "picked: %s", eb_chat_text());
        eb_chat_key(EB_KEY_ESCAPE);

        eb_chat_open_as("Game name:", "");                /* not in a game's name, an address or a code */
        eb_chat_allow_emoji(0);
        eb_chat_type("@");
        CHECK(eb_chat_suggest(sug, 8, &pick) == 0, "a game's name: no list");
        eb_chat_close();
        eb_chat_set_names(NULL, 0);
    }
}

/* with the font: the chat box, log and name tags drawn without stepping
 * outside the picture */
static void test_chat_draw(void)
{
    static uint16_t buf[340 * 224 + 64];
    for (int w = 256; w <= 340; w += 84) {
        memset(buf, 0, sizeof buf);
        buf[340 * 224 + 5] = 0x1234;                 /* past the end: must stay */
        eb_chat_open();
        eb_chat_type("a long line that is longer than the box can show, to see the end of it");
        eb_chat_draw(buf, w);
        const char *lines[3] = { "Ness: hi", "Paula: a very long message that wraps onto a second line because it does not fit at all", "Jeff joined the game." };
        int fade[3] = { 256, 128, 0 };
        eb_draw_chat_log(buf, w, lines, fade, 3, 214);
        eb_draw_name_tag(buf, w, -20, 5, "Ness", 0);
        eb_draw_name_tag(buf, w, w + 10, 230, "Poo", 3);
        eb_draw_name_tag(buf, w, w / 2, 100, "Paula", 9);
        CHECK(buf[340 * 224 + 5] == 0x1234, "drawing stayed inside (width %d)", w);
        eb_chat_close();
    }
}

static void report_note(const char *line) { printf("release notes: line too wide: %s\n", line); }

/* the buttons: the port's own (Enhanced Options, Online, the camera)
 * always have exactly one, never shared with a game button */
static void test_binds(void)
{
    eb_settings s;
    eb_settings_defaults(&s);
    CHECK(s.bind[EB_BIND_MENU] == EB_PBIT(EB_PB_LSTICK), "buttons");
    CHECK(s.bind[EB_BIND_ONLINE] == EB_PBIT(EB_PB_Y), "buttons");
    CHECK(s.bind[EB_BIND_CAMERA] == EB_PBIT(EB_PB_RSTICK), "buttons");
    CHECK(s.bind[EB_BIND_Y] == 0, "buttons");
    eb_binds_fix(&s);                                        /* (the defaults need nothing) */
    CHECK(s.bind[EB_BIND_ONLINE] == EB_PBIT(EB_PB_Y) && s.bind[EB_BIND_Y] == 0 && s.bind[EB_BIND_L] == (EB_PBIT(EB_PB_L) | EB_PBIT(EB_PB_ZL)), "buttons");
    /* a settings file from before: Y was the game's, a stick button too */
    s.bind[EB_BIND_Y] = EB_PBIT(EB_PB_Y);
    s.bind[EB_BIND_X] = EB_PBIT(EB_PB_X) | EB_PBIT(EB_PB_LSTICK);
    eb_binds_fix(&s);
    CHECK(s.bind[EB_BIND_ONLINE] == EB_PBIT(EB_PB_Y) && s.bind[EB_BIND_Y] == 0, "buttons");
    CHECK(s.bind[EB_BIND_X] == EB_PBIT(EB_PB_X) && s.bind[EB_BIND_MENU] == EB_PBIT(EB_PB_LSTICK), "buttons");
    /* none, two, or one taken by another: put right */
    s.bind[EB_BIND_ONLINE] = 0;
    s.bind[EB_BIND_CAMERA] = EB_PBIT(EB_PB_R) | EB_PBIT(EB_PB_ZR);
    eb_binds_fix(&s);
    CHECK(s.bind[EB_BIND_ONLINE] == EB_PBIT(EB_PB_Y), "buttons");
    CHECK(s.bind[EB_BIND_CAMERA] == EB_PBIT(EB_PB_R) && s.bind[EB_BIND_R] == EB_PBIT(EB_PB_ZR), "buttons");
    s.bind[EB_BIND_ONLINE] = s.bind[EB_BIND_MENU];
    eb_binds_fix(&s);
    CHECK(s.bind[EB_BIND_ONLINE] && s.bind[EB_BIND_ONLINE] != s.bind[EB_BIND_MENU], "buttons");
    for (int a = EB_BIND_GAME; a < EB_BIND_COUNT; a++) {
        CHECK(s.bind[a] && !(s.bind[a] & (s.bind[a] - 1)), "buttons");    /* one button each */
        for (int g = 0; g < EB_BIND_GAME; g++) CHECK(!(s.bind[g] & s.bind[a]), "buttons");
    }
}

/* ---- the Online page while joining: only Leave until the host answers
 * (and the host's address and code, as in Game Session); then Chat and the
 * chat's settings */
static int hook_leave, hook_chat;
static void h_leave(void) { hook_leave++; }
static void h_chat(void) { hook_chat++; }
static void mpress(uint16_t b) { eb_menu_update(b, 0); eb_menu_update(0, 0); }
static void test_online_joining(void)
{
    static eb_online_hooks h;
    h.leave = h_leave;
    h.chat = h_chat;
    eb_menu_set_online(&h);
    eb_menu_show_game_info(1);
    eb_menu_set_online_session("Ness's game", "Host's address: 203.0.113.7", "Game join code: K7Q2PX");
    eb_menu_online_info(EB_ONLINE_JOINING, "Ness's game: Connecting...", NULL, 0, 16, NULL, 0);
    eb_menu_open_online();
    eb_menu_update(0, 0);
    mpress(EBM_DOWN);                                /* (Leave the only option: Down comes back to it) */
    mpress(EBM_A);
    CHECK(hook_leave == 1 && !hook_chat, "joining: Leave only (%d %d)", hook_leave, hook_chat);
    eb_menu_close();
    eb_menu_open_online();
    eb_menu_update(0, 0);
    mpress(EBM_UP);
    mpress(EBM_A);
    CHECK(hook_leave == 2 && !hook_chat, "joining: no Chat, no settings, no Back (%d %d)", hook_leave, hook_chat);
    eb_menu_close();
    const char *me[1] = { "Ness (you)" };
    eb_menu_online_info(EB_ONLINE_IN_GAME, "Ness's game: Connected.", me, 1, 16, NULL, 0);   /* in: Chat first */
    eb_menu_open_online();
    eb_menu_update(0, 0);
    mpress(EBM_A);
    CHECK(hook_chat == 1 && hook_leave == 2, "joined: Chat (%d %d)", hook_leave, hook_chat);
    eb_menu_close();
    eb_menu_online_info(EB_ONLINE_OFF, "", NULL, 0, 16, NULL, 0);
    eb_menu_set_online_session("", "", "");
    eb_menu_show_game_info(0);
}

/* ---- Online players (Online page): a line each, you first; yourself:
 * Whisper and View profile; another: Whisper, View profile, Trade (greyed
 * unless they're on the screen with you); their profile comes later */
static int hook_whispered = -1, hook_profiled = -1, hook_traded = -1, trade_near;
static int h_player(int line, char *name, int cap)
{
    static const char *const names[] = { "Ness", "Paula" };
    if (line < 0 || line > 1) return -1;
    snprintf(name, (size_t)cap, "%s", names[line]);
    return line == 0 ? 1 : 0;
}
static void h_whisper(int line) { hook_whispered = line; }
static void h_profile(int line)
{
    hook_profiled = line;
    eb_menu_profile_wait(line ? "Paula's profile" : "Your profile", line ? "Asking Paula..." : "");
}
static int h_trade_ok(int line) { return line == 1 && trade_near; }
static int hook_trade_action = -1;
static void h_trade(int action, int with, int item, int money) { (void)with; (void)item; (void)money; hook_trade_action = action; }
static void h_trade_with(int line) { hook_traded = line; }
static const char *find_item(const char *want, int presses)
{
    const char *item = "", *first;
    eb_menu_where(&item, &first);
    for (int i = 0; i < presses && strcmp(item, want); i++) { mpress(EBM_DOWN); eb_menu_where(&item, &first); }
    return item;
}
static void esc(void) { eb_menu_escape(); eb_menu_update(0, 0); eb_menu_update(0, 0); }
static void test_online_players(void)
{
    static eb_online_hooks h;
    h.leave = h_leave; h.chat = h_chat; h.whisper = h_whisper; h.player = h_player; h.profile = h_profile;
    h.trade_ok = h_trade_ok; h.trade_with = h_trade_with; h.trade = h_trade;
    eb_menu_set_online(&h);
    const char *pl[2] = { "Ness (you)", "Paula  40 ms" };
    eb_menu_show_game_info(1);                     /* (in a game) */
    eb_menu_online_info(EB_ONLINE_IN_GAME, "Ness's game: Connected.", pl, 2, 16, NULL, 0);
    const char *item = "", *title, *first = "";
    /* the Online page: Online players 2/16; no player lines, no Trade */
    eb_menu_open_online();
    eb_menu_update(0, 0);
    item = find_item("Paula  40 ms", 14);
    CHECK(strcmp(item, "Paula  40 ms"), "Online page: no player lines");
    eb_menu_close(); eb_menu_open_online(); eb_menu_update(0, 0);
    item = find_item("Trade", 14);
    CHECK(strcmp(item, "Trade"), "Online page: no Trade");
    eb_menu_close(); eb_menu_open_online(); eb_menu_update(0, 0);
    item = find_item("Online players 2/16", 14);
    CHECK(!strcmp(item, "Online players 2/16"), "Online page: Online players 2/16 (%s)", item);
    mpress(EBM_A);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Online players 2/16") && !strcmp(item, "Ness (you)"), "Online players: you first (%s / %s)", title, item);
    {   /* each line: a dot, green ("Online") or yellow ("Away"), as on the GamePad */
        static uint16_t pic[256 * 224], game[256 * 224];
        static const char *const det[2] = { "you, host", "40 ms" };
        static const int aw[2] = { 0, 1 }, me[2] = { 1, 0 };
        eb_menu_online_rows(det, aw, me, 2);
        for (int f = 0; f < 30; f++) eb_menu_draw(pic, game);     /* (past its opening) */
        int green = 0, yellow = 0;
        for (int i = 0; i < 256 * 224; i++) {
            green += pic[i] == (uint16_t)(((88 >> 3) << 11) | ((216 >> 2) << 5) | (104 >> 3));
            yellow += pic[i] == (uint16_t)(((240 >> 3) << 11) | ((200 >> 2) << 5) | (64 >> 3));
        }
        CHECK(green > 20 && yellow > 20, "Online players: green and yellow dots and labels (%d %d)", green, yellow);
        static const int all_on[2] = { 0, 0 };
        eb_menu_online_rows(det, all_on, me, 2);
        eb_menu_draw(pic, game);
        yellow = 0;
        for (int i = 0; i < 256 * 224; i++) yellow += pic[i] == (uint16_t)(((240 >> 3) << 11) | ((200 >> 2) << 5) | (64 >> 3));
        CHECK(yellow == 0, "Online players: back from away, green again (%d yellow)", yellow);
    }
    /* yourself: Whisper (a note only you see) and View profile; no Trade */
    mpress(EBM_A);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Ness (you)") && !strcmp(item, "Whisper"), "you: %s / %s", title, item);
    item = find_item("Trade", 4);
    CHECK(strcmp(item, "Trade"), "you: no Trade");
    eb_menu_close(); eb_menu_open_online(); eb_menu_update(0, 0);
    item = find_item("Online players 2/16", 14);
    mpress(EBM_A);
    mpress(EBM_A);                                 /* (on yourself) */
    mpress(EBM_A);                                 /* Whisper */
    CHECK(hook_whispered == 0, "whisper to yourself (%d)", hook_whispered);
    hook_whispered = -1;
    eb_menu_open_online(); eb_menu_update(0, 0);
    item = find_item("Online players 2/16", 14);
    mpress(EBM_A);
    mpress(EBM_A);
    mpress(EBM_DOWN);
    mpress(EBM_A);                                 /* View profile */
    title = eb_menu_where(&item, &first);
    CHECK(hook_profiled == 0 && !strcmp(title, "Your profile"), "your profile: %s", title);
    esc();
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Ness (you)"), "back from your profile: %s", title);
    esc();
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Online players 2/16") && !strcmp(item, "Ness (you)"), "back on your line: %s / %s", title, item);
    /* Paula: Whisper, View profile, Trade */
    mpress(EBM_DOWN);
    mpress(EBM_A);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Paula") && !strcmp(item, "Whisper"), "Paula: %s / %s", title, item);
    item = find_item("Trade", 4);
    CHECK(!strcmp(item, "Trade"), "her page: Trade (%s)", item);
    trade_near = 0;
    mpress(EBM_A);
    CHECK(hook_traded == -1, "Trade greyed (not near): nothing (%d)", hook_traded);
    trade_near = 1;
    eb_menu_update(0, 0);
    mpress(EBM_A);
    CHECK(hook_traded == 1, "Trade (near): asked (%d)", hook_traded);
    mpress(EBM_UP);
    mpress(EBM_A);
    title = eb_menu_where(&item, &first);
    CHECK(hook_profiled == 1 && !strcmp(title, "Paula's profile") && !strcmp(first, "Asking Paula..."), "asking: %s / %s", title, first);
    static const char *const lines[] = { "Paula Lv 30", "Device: Wii U", "Play time: 12h 05m", "Battles won: 345" };
    static const char *const bosses[] = { "Frank: 1", "Titanic Ant: 1" };
    eb_menu_show_profile_of("Someone's profile", lines, 4, "Bosses beaten: 2 (2 wins)", bosses, 2);   /* (not the one asked for) */
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(first, "Asking Paula..."), "another's lines: not shown (%s)", first);
    eb_menu_show_profile_of("Paula's profile", lines, 4, "Bosses beaten: 2 (2 wins)", bosses, 2);
    eb_menu_update(0, 0);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Paula's profile") && !strcmp(first, "Paula Lv 30"), "hers: %s / %s", title, first);
    item = find_item("Bosses beaten: 2 (2 wins)", 8);
    mpress(EBM_A);
    title = eb_menu_where(&item, &first);
    CHECK(!strncmp(title, "Bosses", 6) && !strcmp(first, "Frank: 1"), "her bosses: %s / %s", title, first);
    esc();
    esc();
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Paula"), "back to her: %s", title);
    item = find_item("Whisper", 4);
    if (strcmp(item, "Whisper")) { mpress(EBM_DOWN); eb_menu_where(&item, &first); }
    CHECK(!strcmp(item, "Whisper"), "on Whisper: %s", item);
    mpress(EBM_A);
    CHECK(hook_whispered == 1, "whisper to her (%d)", hook_whispered);
    eb_menu_close();
    /* the main menu's Player Profile: yours, not hers */
    static const char *const mine[] = { "Ness Lv 12" };
    eb_menu_set_profile(mine, 1, "Bosses beaten: 0 (0 wins)", NULL, 0);
    eb_menu_open();
    eb_menu_update(0, 0);
    item = find_item("Player Profile", 30);
    mpress(EBM_A);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Player Profile") && !strcmp(first, "Ness Lv 12"), "yours again: %s / %s", title, first);
    eb_menu_close();
    /* picked on the map: their page; back: Online players, on their line;
     * back again: the Online page */
    eb_menu_open_online();
    eb_menu_update(0, 0);
    CHECK(eb_menu_online_pick_player(1), "picked");
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Paula"), "picked: %s", title);
    esc();
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Online players 2/16") && !strcmp(item, "Paula  40 ms"), "back on her line: %s / %s", title, item);
    esc();
    title = eb_menu_where(&item, &first);
    CHECK(!strncmp(title, "Online", 6) && strcmp(title, "Online players 2/16"), "back to Online: %s", title);
    eb_menu_close();
    /* a full game: sixteen lines, the last one reached */
    static char many[16][24];
    const char *mp[16];
    for (int i = 0; i < 16; i++) { snprintf(many[i], sizeof many[i], i ? "Player%d  20 ms" : "Ness (you)", i); mp[i] = many[i]; }
    eb_menu_online_info(EB_ONLINE_IN_GAME, "Ness's game: Hosting.", mp, 16, 16, NULL, 0);
    eb_menu_open_online();
    eb_menu_update(0, 0);
    item = find_item("Online players 16/16", 14);
    CHECK(!strcmp(item, "Online players 16/16"), "full: %s", item);
    mpress(EBM_A);
    item = find_item("Player15  20 ms", 20);
    CHECK(!strcmp(item, "Player15  20 ms"), "full: the last line (%s)", item);
    eb_menu_close();
    /* a trade request: the one asking waits (Cancel, or B: called off);
     * the one asked: Accept or Reject (B: Reject) */
    eb_menu_trade_wait("Paula", 60);
    eb_menu_open_trade_wait();
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Trade request") && !strcmp(first, "Waiting for Paula to answer...") && !strcmp(item, "Cancel"), "waiting: %s / %s / %s", title, first, item);
    eb_menu_trade_wait("Paula", 1);
    eb_menu_update(0, 0);
    hook_trade_action = -1;
    esc();
    CHECK(hook_trade_action == EB_TRADE_CANCEL && !eb_menu_active(), "waiting, B: called off (%d)", hook_trade_action);
    eb_menu_trade_wait("Paula", 42);
    eb_menu_open_trade_wait();
    eb_menu_update(0, 0);
    hook_trade_action = -1;
    mpress(EBM_A);
    CHECK(hook_trade_action == EB_TRADE_CANCEL && !eb_menu_active(), "waiting, Cancel (%d)", hook_trade_action);
    eb_menu_trade_ask("Ness");
    eb_menu_open_trade_ask();
    eb_menu_update(0, 0);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(first, "Ness would like to trade with you.") && !strcmp(item, "Accept"), "asked: %s / %s", first, item);
    mpress(EBM_DOWN);
    eb_menu_where(&item, &first);
    CHECK(!strcmp(item, "Reject"), "asked: Reject (%s)", item);
    hook_trade_action = -1;
    mpress(EBM_A);
    CHECK(hook_trade_action == EB_TRADE_DECLINE && !eb_menu_active(), "rejected (%d)", hook_trade_action);
    eb_menu_trade_ask("Ness");
    eb_menu_open_trade_ask();
    eb_menu_update(0, 0);
    hook_trade_action = -1;
    mpress(EBM_A);
    CHECK(hook_trade_action == EB_TRADE_ACCEPT, "accepted (%d)", hook_trade_action);
    eb_menu_close();
    /* the Trade page: B, or closing the menu, calls the trade off for both;
     * not while the swap is going through */
    static const char *const tw[1] = { "Paula" }, *const ti[1] = { "Nothing" }, *const tm[1] = { "None" };
    eb_trade_info ti_ = { "Trading with Paula", "", tw, 1, ti, 1, tm, 1, 0, 0, 0, 1, 0, 0, 1, "Cash: $10" };
    eb_menu_online_info(EB_ONLINE_IN_GAME, "Ness's game: Connected.", pl, 2, 16, NULL, 0);
    eb_menu_trade(&ti_);
    eb_menu_open_trade();
    eb_menu_update(0, 0);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "Trade"), "the Trade page (%s)", title);
    hook_trade_action = -1;
    esc();
    title = eb_menu_where(&item, &first);
    CHECK(hook_trade_action == EB_TRADE_CANCEL && strcmp(title, "Trade"), "Trade, B: called off (%d, %s)", hook_trade_action, title);
    eb_menu_open_trade();
    eb_menu_update(0, 0);
    hook_trade_action = -1;
    eb_menu_update(0, 1);
    CHECK(hook_trade_action == EB_TRADE_CANCEL && !eb_menu_active(), "Trade, closed: called off (%d)", hook_trade_action);
    ti_.locked = 1;
    eb_menu_trade(&ti_);
    eb_menu_open_trade();
    eb_menu_update(0, 0);
    hook_trade_action = -1;
    esc();
    title = eb_menu_where(&item, &first);
    CHECK(hook_trade_action == -1 && !strcmp(title, "Trade"), "Trade, swapping: B does nothing (%d, %s)", hook_trade_action, title);
    eb_menu_close();
    ti_.locked = 0;
    eb_menu_trade(&ti_);
    /* a trade done: "It's a deal!", what went each way; A or B closes it */
    eb_menu_trade_done("Paula", "Cookie", "$120");
    eb_menu_open_trade_done();
    eb_menu_update(0, 0);
    title = eb_menu_where(&item, &first);
    CHECK(!strcmp(title, "It's a deal!") && !strcmp(first, "With: Paula") && !strcmp(item, "OK"), "done: %s / %s / %s", title, first, item);
    mpress(EBM_A);
    CHECK(!eb_menu_active(), "done: A closes it");
    eb_menu_open_trade_done();
    eb_menu_update(0, 0);
    esc();
    CHECK(!eb_menu_active(), "done: B closes it");
    eb_menu_online_info(EB_ONLINE_OFF, "", NULL, 0, 16, NULL, 0);
    eb_menu_show_game_info(0);
}

/* Player Profile: its longest lines fit the window, and so does every
 * boss's line with the longest variant and a big count */
int eb_text_width(const char *s);
static void test_profile(const uint8_t *rom, size_t len)
{
    static const char *const lines[] = {
        "MMMMM Lv 99, MMMMM Lv 99", "Play time: 999h 59m", "Battles won: 999,999", "Enemies beaten: 9,999,999",
        "Game overs: 99,999", "Ran away: 99,999", "Walked: 99,999 km", "Online: 9,999 hosted, 9,999 joined", "Trades: 99,999",
    };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++)
        CHECK(eb_text_width(lines[i]) <= EB_MENU_TEXT_W, lines[i]);
    CHECK(eb_text_width("Bosses beaten: 99 (99,999 wins)") <= EB_MENU_TEXT_W - 10, "the bosses line (a page: its arrow too)");
    CHECK(eb_text_width("Cash: $9,999,999") <= EB_MENU_TEXT_W, "the Trade page's money line");
    CHECK(eb_text_width("Game mode: New Game+ 999") <= EB_MENU_TEXT_W, "the profile's game mode line");
    CHECK(eb_text_width("You gave: Franklin badge + $9,999,999") <= EB_MENU_TEXT_W, "a trade done: the longest line");
    CHECK(eb_text_width(EB_CHAT_HINT_EMOJI) <= EB_CHAT_TEXT_W, "the emoji's buttons line");
    CHECK(eb_text_width(EB_CHAT_HINT_PHRASES) + 8 + eb_text_width("L/R: 9 of 9") <= EB_CHAT_TEXT_W, "the phrases' buttons line (and the page)");
    const uint8_t *r = rom + (len & 0x200);                /* (a copier header) */
    int seen[0x10000 / 8 + 1] = { 0 }, n = 0;
    for (int g = 0; g < 484; g++) {
        int e = eb_rm_group_boss(r, 0x300000, g);
        if (e <= 0 || (seen[e / 32] >> (e % 32) & 1)) continue;
        seen[e / 32] |= 1 << (e % 32);
        char raw[40], name[48], line[96], var[24];
        if (!ei_enemy_name(r, e, raw, sizeof raw)) continue;
        const char *q = !strncmp(raw, "the ", 4) ? raw + 4 : raw;   /* (as the profile shows it) */
        int k = 0;
        for (; *q && k < 40; q++) {
            if (*q == '|') { memcpy(name + k, "WWWWW", 5); k += 5; }   /* (Ness's name: five of the widest letter) */
            else name[k++] = *q;
        }
        name[k] = 0;
        if (name[0] >= 'a' && name[0] <= 'z') name[0] = (char)(name[0] - 'a' + 'A');
        eb_record_boss b = { (uint16_t)e, 9, e != 21, 999 };   /* (no rematch of the nightmare) */
        eb_record_variant(&b, var, sizeof var);
        snprintf(line, sizeof line, "%s%s: 999", name, var);
        n++;
        if (eb_text_width(line) > EB_MENU_TEXT_W) { printf("does not fit: %s (%d)\n", line, eb_text_width(line)); fails++; }
    }
    CHECK(n > 20, "the bosses found in the ROM");
    printf("player profile: %d bosses' lines checked\n", n);
}

int main(int argc, char **argv)
{
    test_binds();
    if (fails) { printf("buttons: %d failed\n", fails); return 1; }
    printf("buttons: all passed\n");
    test_chat();
    if (fails) { printf("chat box: %d failed\n", fails); return 1; }
    printf("chat box: all passed\n");
    const char *path = argc > 1 ? argv[1] : getenv("EB_ROM");
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) { printf("menu test: no ROM, skipped\n"); return 0; }
    static uint8_t rom[0x400000];
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (!eb_menu_init(rom, n)) { printf("menu test: not a ROM the menu can use\n"); return 1; }
    test_chat_draw();
    if (fails) return 1;
    test_profile(rom, n);
    if (fails) { printf("player profile: %d failed\n", fails); return 1; }
    test_online_joining();
    test_online_players();
    if (fails) { printf("online page: %d failed\n", fails); return 1; }
    printf("online page: all passed\n");
    /* Esc: back a page; on the first page, closed */
    eb_menu_open();
    eb_menu_update(0, 0);
    mpress(EBM_DOWN); mpress(EBM_DOWN);
    mpress(EBM_A);                                   /* Graphics */
    eb_menu_escape(); eb_menu_update(0, 0);
    CHECK(eb_menu_active(), "Esc in Graphics: back to the first page, still open");
    eb_menu_escape(); eb_menu_update(0, 0);
    CHECK(!eb_menu_active(), "Esc on the first page: closed");
    if (fails) return 1;
    printf("esc: all passed\n");
    /* Picture width: Left smaller, Right bigger, 1% at a time; no wrap at
     * 100% or 80% */
    {
        const char *item = "", *first = "";
        g_settings.pic_width = 0;
        eb_menu_open();
        eb_menu_update(0, 0);
        item = find_item("Display", 10);
        mpress(EBM_A);
        item = find_item("Picture width", 20);
        CHECK(!strcmp(item, "Picture width"), "Picture width found (%s)", item);
        mpress(EBM_A);
        mpress(EBM_LEFT);
        CHECK(g_settings.pic_width == 1, "Left: 99%% (%d)", g_settings.pic_width);
        mpress(EBM_LEFT); mpress(EBM_LEFT);
        CHECK(g_settings.pic_width == 3, "Left twice more: 97%% (%d)", g_settings.pic_width);
        mpress(EBM_RIGHT);
        CHECK(g_settings.pic_width == 2, "Right: 98%% (%d)", g_settings.pic_width);
        mpress(EBM_UP); mpress(EBM_DOWN); mpress(EBM_DOWN);
        CHECK(g_settings.pic_width == 2, "Up and Down: nothing (%d)", g_settings.pic_width);
        for (int i = 0; i < 4; i++) mpress(EBM_RIGHT);
        CHECK(g_settings.pic_width == 0, "Right at 100%%: stays (%d)", g_settings.pic_width);
        for (int i = 0; i < 30; i++) mpress(EBM_LEFT);
        CHECK(g_settings.pic_width == 20, "Left at 80%%: stays (%d)", g_settings.pic_width);
        mpress(EBM_B);
        CHECK(g_settings.pic_width == 0, "B: back to what it was (%d)", g_settings.pic_width);
        eb_menu_close();
        (void)first;
        if (fails) return 1;
        printf("picture size: all passed\n");
    }
    /* a button held when the menu opens (a keyboard key reported held that
     * nobody presses): it does nothing until let go, and the rest works */
    {
        const char *item = "", *first = "";
        eb_menu_open();
        eb_menu_update(EBM_A, 0);                       /* (held from the start) */
        eb_menu_update(EBM_A, 0);
        CHECK(eb_menu_active(), "held A on Back to the game: still open");
        eb_menu_update(EBM_A | EBM_DOWN, 0);
        eb_menu_update(EBM_A, 0);
        eb_menu_where(&item, &first);
        CHECK(eb_menu_active() && strcmp(item, "Back to the game"), "Down works with A held: on %s", item);
        for (int i = 0; i < 40; i++) eb_menu_update(EBM_A, 0);
        CHECK(eb_menu_active() && !strcmp(eb_menu_where(&item, &first), "Enhanced Options"), "A held all along: nothing chosen");
        eb_menu_update(EBM_A | EBM_B, 0);               /* B: pressed now, so it counts */
        CHECK(!eb_menu_active(), "B with A held: closed");
        eb_menu_open();                                  /* let go, then pressed: it counts */
        eb_menu_update(EBM_A, 0);
        eb_menu_update(0, 0);
        eb_menu_update(EBM_A, 0);
        CHECK(!eb_menu_active(), "A let go and pressed again: Back to the game");
        eb_chat_open();                                  /* the chat box the same */
        eb_chat_update(EBM_A);
        eb_chat_update(EBM_A | EBM_RIGHT);
        eb_chat_update(EBM_A);
        CHECK(!strcmp(eb_chat_text(), ""), "chat: A held: nothing typed (%s)", eb_chat_text());
        CHECK(eb_chat_update(EBM_A | EBM_START) == -1 && !eb_chat_active(), "chat: + with A held and nothing to send: closed");
        eb_chat_open();
        eb_chat_update(EBM_A);
        eb_chat_update(EBM_A | EBM_RIGHT);
        eb_chat_update(0);
        eb_chat_update(EBM_A);
        CHECK(!strcmp(eb_chat_text(), "B"), "chat: Right worked with A held; A let go and pressed types B (%s)", eb_chat_text());
        eb_chat_close();
        if (fails) return 1;
        printf("held buttons: all passed\n");
    }
    /* GamePad screens: Players (a dot, Online or Away, the rest; more than
     * fit: a line says how many) and Chat (the box closed: its keyboard) */
    {
        static uint16_t pic[256 * 224];
        eb_gp_player pl[12];
        static const char *const names[12] = { "Ness", "Paula", "WWWWW", "Poo", "Jeff", "A", "B", "C", "D", "E", "F", "G" };
        for (int i = 0; i < 12; i++) { pl[i].name = names[i]; pl[i].detail = i == 2 ? "in a battle" : i == 0 ? "you, host" : "999 ms"; pl[i].away = i == 1; pl[i].you = i == 0; }
        eb_draw_players_screen(pic, 256, "Ness's game: hosting", pl, 3, 16);
        int green = 0, yellow = 0;
        for (int i = 0; i < 256 * 224; i++) { green += pic[i] == (uint16_t)(((88 >> 3) << 11) | ((216 >> 2) << 5) | (104 >> 3)); yellow += pic[i] == (uint16_t)(((240 >> 3) << 11) | ((200 >> 2) << 5) | (64 >> 3)); }
        CHECK(green > 20 && yellow > 10, "players: green and yellow dots and labels (%d %d)", green, yellow);
        CHECK(eb_players_screen_hit(60, 52) == 0 && eb_players_screen_hit(60, 52 + 15) == 1 && eb_players_screen_hit(60, 52 + 30) == 2, "players: rows tapped");
        CHECK(eb_players_screen_hit(2, 60) == -1 && eb_players_screen_hit(60, 20) == -1, "players: outside the rows");
        eb_draw_players_screen(pic, 256, "A game with a very long name indeed, longer than fits", pl, 12, 16);   /* (no crash; "...and 3 more") */
        CHECK(eb_text_width(EB_PLAYERS_HINT) > 0 && (int)strlen(EB_PLAYERS_HINT) * 6 <= 216, "players: the hint fits");
        eb_draw_chat_screen(pic, 256, 0);
        CHECK(eb_chat_box_hit(128, 200, 256) && !eb_chat_box_hit(128, 40, 256), "chat screen: the box at the bottom");
        CHECK(!eb_chat_active(), "chat screen: drawing it doesn't open the box");
        if (fails) return 1;
        printf("gamepad screens: all passed\n");
    }
    int bad = eb_menu_check_help(report);
    printf("menu test: %s\n", bad ? "some explanations do not fit" : "every explanation fits");
    /* the release notes: a heading for every version in CHANGELOG.md, and
     * every line inside the window */
    int versions = 0, lines = 0;
    static uint16_t shot[EB_SCR_W * EB_SCR_H];
    const char *shots = getenv("EB_NOTES_SHOT");       /* "top,top,...": pictures of the page (PPM) */
    int nbad = eb_menu_check_notes(&versions, &lines, 0, NULL, report_note);
    int want = 0;
    FILE *cl = fopen(EB_CHANGELOG, "r");
    if (cl) {
        char l[1024];
        while (fgets(l, sizeof l, cl)) if (!strncmp(l, "## [", 4)) want++;
        fclose(cl);
    }
    printf("release notes: %d versions, %d lines (changelog has %d versions)\n", versions, lines, want);
    if (nbad || versions != want || versions < 1) { printf("release notes: FAIL\n"); bad++; }
    for (const char *s = shots; s && *s; ) {
        int top = atoi(s);
        eb_menu_check_notes(NULL, NULL, top, shot, NULL);
        char name[64];
        snprintf(name, sizeof name, "notes_%d.ppm", top);
        FILE *o = fopen(name, "wb");
        if (o) {
            fprintf(o, "P6 %d %d 255\n", EB_SCR_W, EB_SCR_H);
            for (int i = 0; i < EB_SCR_W * EB_SCR_H; i++) {
                uint16_t c = shot[i];
                fputc((c >> 11) << 3, o); fputc(((c >> 5) & 63) << 2, o); fputc((c & 31) << 3, o);
            }
            fclose(o);
        }
        s = strchr(s, ',');
        if (s) s++;
    }
    return bad ? 1 : 0;
}
