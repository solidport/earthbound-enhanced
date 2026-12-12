#include "eb_items.h"
#include <string.h>
#include <stdio.h>

#define ITEM_TABLE  0x155000    /* D55000: 254 items of 39 bytes */
#define ITEM_SIZE   39
#define ITEM_COUNT  254
#define STORE_TABLE 0x1576B2    /* D576B2: 66 shops x 7 items */
#define STORE_END   0x157880
#define TIMED_TABLE 0x15F4BB    /* D5F4BB: items that turn into others (egg, chick, chicken) */

enum { T_KEY = 59, T_KEYLIKE = 58, T_MISC = 56, T_SPECIAL = 53 };
#define F_CANNOT_GIVE 0x20

static const uint8_t *item(const uint8_t *rom, int id)
{
    return id > 0 && id < ITEM_COUNT ? rom + ITEM_TABLE + id * ITEM_SIZE : NULL;
}

void ei_name(const uint8_t *rom, int id, char *out, int cap)
{
    const uint8_t *it = item(rom, id);
    int n = 0;
    for (int i = 0; it && i < 25 && n < cap - 1; i++) {
        uint8_t c = it[i];
        if (!c) break;
        out[n++] = c >= 0x50 && c < 0xB0 ? (char)(c - 0x30) : '?';
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
    if (!n && cap > 1) snprintf(out, (size_t)cap, "?");
}

int ei_key(const uint8_t *rom, int id)
{
    const uint8_t *it = item(rom, id);
    if (!it) return 1;
    int type = it[25], cost = it[26] | it[27] << 8, flags = it[28];
    if (flags & F_CANNOT_GIVE) return 1;
    if (type == T_KEY || type == T_KEYLIKE || type == 0) return 1;       /* letters, keys, tickets, the bicycle, badges */
    if (cost == 0 && (type == T_MISC || type == T_SPECIAL)) return 1;     /* story goods: bubble gum, King banana, Sound Stone... */
    return 0;
}

static int timed(const uint8_t *rom, int id)
{
    for (const uint8_t *t = rom + TIMED_TABLE; t[0]; t += 5)
        if (t[0] == id || t[3] == id) return 1;
    return 0;
}

int ei_tradeable(const uint8_t *rom, int id)
{
    return item(rom, id) && !ei_key(rom, id) && !timed(rom, id);
}

int ei_sold(const uint8_t *rom, int id)
{
    for (const uint8_t *s = rom + STORE_TABLE; s < rom + STORE_END; s++) if (*s == id) return 1;
    return 0;
}

int ei_cost(const uint8_t *rom, int id)
{
    const uint8_t *it = item(rom, id);
    return it ? it[26] | it[27] << 8 : 0;
}

int ei_rare(const uint8_t *rom, int id)
{
    static const uint8_t everyday[] = { 95, 97, 152, 155, 188, 189 };   /* pizza deliveries, junk, the odd snack */
    if (!ei_tradeable(rom, id)) return 0;
    for (unsigned i = 0; i < sizeof everyday; i++) if (everyday[i] == id) return 0;
    /* sold nowhere, or worth $1000 and more (a Big League Bat, a coin, a
     * pendant: shops far on, or a lucky drop) */
    return !ei_sold(rom, id) || ei_cost(rom, id) >= EI_RARE_COST;
}

static const uint8_t *ch_c(const uint8_t *w, int ch) { return w + EI_PARTY_CHARS + (ch - 1) * EI_CHAR_SIZE; }
static uint8_t *ch_p(uint8_t *w, int ch) { return w + EI_PARTY_CHARS + (ch - 1) * EI_CHAR_SIZE; }

int ei_party(const uint8_t *w, int chars[4])
{
    int n = 0;
    for (int i = 0; i < 6 && n < 4; i++) {
        int c = w[EI_PARTY + i];
        if (c < 1 || c > 4) continue;
        int dup = 0;
        for (int k = 0; k < n; k++) dup |= chars[k] == c;
        if (!dup) chars[n++] = c;
    }
    return n;
}

int ei_char_name(const uint8_t *w, int ch, char *out, int cap)
{
    int n = 0;
    for (int i = 0; i < 5 && n < cap - 1; i++) {
        uint8_t c = ch_c(w, ch)[i];
        if (!c) break;
        out[n++] = c >= 0x50 && c < 0xB0 ? (char)(c - 0x30) : '?';
    }
    out[n] = 0;
    return n;
}

#define ENEMY_TABLE 0x159589    /* D59589: 231 enemies of 94 bytes (the_flag, name[25], ...) */
#define ENEMY_SIZE  94
#define PSI_TABLE   0x158A50    /* D58A50: PSI abilities of 15 bytes (name, level, ..., battle_action at 4) */
#define PSI_COUNT   54
#define PSI_NAMES   0x158D7A    /* D58D7A: PSI names of 25 bytes */

static int rom_text(const uint8_t *p, int len, char *out, int cap)
{
    int n = 0;
    for (int i = 0; i < len && n < cap - 1; i++) {
        uint8_t c = p[i];
        if (!c) break;
        out[n++] = c >= 0x50 && c < 0xB0 ? (char)(c - 0x30) : '?';
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
    return n;
}

int ei_enemy_name(const uint8_t *rom, int id, char *out, int cap)
{
    if (cap < 1) return 0;
    out[0] = 0;
    if (id <= 0 || id >= EI_ENEMY_COUNT) return 0;
    const uint8_t *e = rom + ENEMY_TABLE + (size_t)id * ENEMY_SIZE;
    char name[32];
    if (!rom_text(e + 1, 25, name, sizeof name)) return 0;
    snprintf(out, (size_t)cap, "%s%s", e[0] ? "the " : "", name);
    return 1;
}

int ei_move_name(const uint8_t *rom, int action, char *out, int cap)
{
    if (cap < 1) return 0;
    out[0] = 0;
    if (action <= 0) return 0;
    for (int i = 1; i < PSI_COUNT; i++) {
        const uint8_t *a = rom + PSI_TABLE + (size_t)i * 15;
        if ((a[4] | a[5] << 8) != action || !a[0] || a[0] > 20) continue;
        return rom_text(rom + PSI_NAMES + (size_t)a[0] * 25, 25, out, cap) > 0;
    }
    return 0;
}

void ei_party_name(char *out, int cap, const char *who, const char *owner)
{
    if (cap < 1) return;
    if (owner && owner[0]) snprintf(out, (size_t)cap, "%s from %s's party", who, owner);
    else snprintf(out, (size_t)cap, "%s", who ? who : "");
}

int ei_ko_line(char *out, int cap, const char *who, const char *owner, const char *enemy, const char *move, unsigned pick)
{
    char name[48];
    ei_party_name(name, sizeof name, who, owner);
    static const char *const by_move[] = {
        "Bonk! %s got knocked out by %s's %s!",
        "Ouch! %s fell to %s's %s. Hang in there!",
    };
    static const char *const by_enemy[] = {
        "Bonk! %s got knocked out by %s! Ouch!",
        "Oh no! %s took a tumble against %s!",
        "Yikes! %s was no match for %s this time!",
    };
    static const char *const nobody[] = {
        "Bonk! %s got knocked out! Hang in there!",
        "Oh no! %s took a nap in battle. Not the good kind!",
    };
    if (enemy && enemy[0] && move && move[0]) {
        snprintf(out, (size_t)cap, by_move[pick % 2], name, enemy, move);
        if ((int)strlen(out) <= 80) return 1;
    }
    if (enemy && enemy[0]) {
        snprintf(out, (size_t)cap, by_enemy[pick % 3], name, enemy);
        if ((int)strlen(out) <= 80) return 1;
    }
    snprintf(out, (size_t)cap, nobody[pick % 2], name);
    if ((int)strlen(out) > 80) snprintf(out, (size_t)cap, "Bonk! %s got knocked out!", name);
    return 1;
}

int ei_smash_line(char *out, int cap, int mine, const char *who, const char *owner, const char *enemy, unsigned pick)
{
    char name[48], foe[48];
    ei_party_name(name, sizeof name, who, owner);
    snprintf(foe, sizeof foe, "%s", enemy ? enemy : "");
    static const char *const ours[] = {            /* name, then the enemy */
        "SMAAAAASH!! %s landed a mortal blow on %s!",
        "SMAAAAASH!! %s walloped %s! Whoa!",
        "SMAAAAASH!! %s gave %s a whack to remember!",
        "SMAAAAASH!! What a hit! %s clobbered %s!",
        "SMAAAAASH!! %s sent %s seeing stars!",
    };
    static const char *const theirs[] = {          /* the enemy, then the name */
        "SMAAAAASH!! %s walloped %s! Ouch!",
        "SMAAAAASH!! %s landed a mortal blow on %s! Yikes!",
        "SMAAAAASH!! %s gave %s a nasty whack!",
        "Oof! SMAAAAASH!! %s clobbered %s!",
    };
    if (foe[0]) {
        if (!mine && foe[0] >= 'a' && foe[0] <= 'z') foe[0] = (char)(foe[0] - 'a' + 'A');   /* (it starts the sentence) */
        if (mine) snprintf(out, (size_t)cap, ours[pick % 5], name, foe);
        else snprintf(out, (size_t)cap, theirs[pick % 4], foe, name);
        if ((int)strlen(out) <= 80) return 1;
    }
    if (mine) snprintf(out, (size_t)cap, "SMAAAAASH!! %s landed a mighty hit!", name);
    else snprintf(out, (size_t)cap, "SMAAAAASH!! %s took a mighty hit! Ouch!", name);
    if ((int)strlen(out) > 80) snprintf(out, (size_t)cap, mine ? "SMAAAAASH!! %s landed a mighty hit!" : "SMAAAAASH!! %s took a mighty hit!", who);
    return 1;
}

int ei_beaten_line(char *out, int cap, const char *hero, const char *enemy, unsigned pick)
{
    static const char *const by_enemy[] = {
        "Oh no! %s's party got beaten by %s... Game over! Dad says take a break!",
        "Uh-oh! %s ran into %s and saw the Game Over screen. Fuzzy pickles...",
        "Game over for %s! %s won this round. Call Dad and try again!",
    };
    static const char *const plain[] = {
        "Oh no! %s's party got beaten... Game over! Dad says take a break!",
        "Uh-oh! %s saw the Game Over screen. Fuzzy pickles...",
        "Game over for %s! Time to call Dad and try again!",
        "%s's adventure hit a snag... Game over! Don't give up!",
    };
    if (enemy && enemy[0]) {
        snprintf(out, (size_t)cap, by_enemy[pick % 3], hero, enemy);
        if ((int)strlen(out) <= 80) return 1;
    }
    snprintf(out, (size_t)cap, plain[pick % 4], hero);
    return 1;
}

int ei_enemy_boss(const uint8_t *rom, int id)
{
    if (id <= 0 || id >= EI_ENEMY_COUNT) return 0;
    return rom[ENEMY_TABLE + (size_t)id * ENEMY_SIZE + 86] != 0;    /* enemy_data::boss */
}

int ei_boss_line(char *out, int cap, const char *hero, const char *boss, unsigned pick)
{
    static const char *const lines[] = {
        "SMAAAAASH!! %s's party beat %s!",
        "%s took down %s! The crowd goes wild!",
        "Boss down! %s beat %s. Fuzzy pickles!",
        "%s defeated %s! Mr. Saturn says: Boing!",
    };
    if (boss && boss[0]) {
        snprintf(out, (size_t)cap, lines[pick % 4], hero, boss);
        if ((int)strlen(out) <= 80) return 1;
    }
    snprintf(out, (size_t)cap, "Boss down! %s's party won a big battle!", hero);
    return 1;
}

int ei_enemy_notable(int id)
{
    /* (USA ROM: each has two entries in the enemy table) */
    static const short ids[] = { 49, 50, 67, 68, 69, 74, 75, 137, 182, 183, 184, 185, 186, 187, 188, 203, 214 };
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++) if (ids[i] == id) return 1;
    return 0;
}

int ei_foe_line(char *out, int cap, const char *hero, const char *foe, int won, unsigned pick)
{
    static const char *const meet[] = {
        "Look out! %s ran into %s!",
        "Uh-oh! %s is up against %s! Stay sharp!",
        "Eek! %s bumped into %s! Go get 'em!",
        "%s faces %s! This could get spacey...",
    };
    static const char *const beat[] = {
        "%s beat %s! Out of this world!",
        "Nice one! %s took down %s!",
        "%s sent %s packing! Fuzzy pickles!",
        "Whew! %s got the better of %s!",
    };
    if (foe && foe[0]) {
        snprintf(out, (size_t)cap, won ? beat[pick % 4] : meet[pick % 4], hero, foe);
        if ((int)strlen(out) <= 80) return 1;
    }
    snprintf(out, (size_t)cap, won ? "%s won a tough battle! Way to go!" : "%s is in a tough battle! Go get 'em!", hero);
    return 1;
}

int ei_boss_start_line(char *out, int cap, const char *hero, const char *boss, unsigned pick)
{
    static const char *const lines[] = {
        "Uh-oh! %s is squaring off against %s! Go get 'em!",
        "Boss fight! %s's party takes on %s. Good luck!",
        "Here we go! %s faces %s! Everybody cheer!",
        "Yikes! %s ran into %s! Hang in there!",
        "%s vs. %s! Grab some cookies and cheer them on!",
    };
    if (boss && boss[0]) {
        snprintf(out, (size_t)cap, lines[pick % 5], hero, boss);
        if ((int)strlen(out) <= 80) return 1;
    }
    snprintf(out, (size_t)cap, "Boss fight! %s's party is in a big battle! Go get 'em!", hero);
    return 1;
}

#define TELE_TABLE 0x157880     /* D57880: PSI teleport places of 31 bytes (name[25], event flag, x, y) */
#define TELE_COUNT 16
int ei_teleport_place(const uint8_t *rom, int dest, char *out, int cap)
{
    if (cap < 1) return 0;
    out[0] = 0;
    if (dest <= 0 || dest >= TELE_COUNT) return 0;
    return rom_text(rom + TELE_TABLE + (size_t)dest * 31, 25, out, cap) > 0;
}

int ei_teleport_line(char *out, int cap, const char *hero, const char *place, int ok, unsigned pick)
{
    static const char *const there[] = {
        "Whoosh! %s teleported to %s!",
        "%s zipped off to %s with PSI Teleport!",
        "Teleport, ho! %s is in %s now.",
    };
    static const char *const crashed[] = {
        "%s tried to teleport and crashed! Smoke everywhere!",
        "Oops! %s's teleport went up in smoke. Try a longer run-up!",
    };
    if (!ok) { snprintf(out, (size_t)cap, crashed[pick % 2], hero); return 1; }
    if (place && place[0]) {
        snprintf(out, (size_t)cap, there[pick % 3], hero, place);
        if ((int)strlen(out) <= 80) return 1;
    }
    snprintf(out, (size_t)cap, "Whoosh! %s teleported away!", hero);
    return 1;
}

void ei_members(const uint8_t *w, uint8_t in[EI_MEMBERS])
{
    for (int m = 0; m < EI_MEMBERS; m++) in[m] = 0;
    for (int i = 0; i < 6; i++) {
        int m = w[EI_PARTY + i];
        if (m >= 1 && m <= 17) in[m] = 1;
    }
    in[EI_BUZZ_BUZZ] = (w[0x9C08 + (18 - 1) / 8] >> ((18 - 1) % 8)) & 1;   /* (EVENT_FLAGS: set as he joins, cleared as he leaves) */
}

int ei_leader_name(const uint8_t *w, char *out, int cap)
{
    for (int i = 0; i < 6; i++) {
        int m = w[EI_PARTY + i];
        if (m >= 1 && m <= 4 && ei_char_name(w, m, out, cap) > 0) return 1;
    }
    return ei_char_name(w, 1, out, cap);
}

/* the dog's name (the player picks it; King unless changed) */
static void pet_name(const uint8_t *w, char *out, int cap)
{
    int n = 0;
    for (int i = 0; i < 6 && n < cap - 1; i++) {
        uint8_t c = w[EI_GS + 36 + i];
        if (!c) break;
        out[n++] = c >= 0x50 && c < 0xB0 ? (char)(c - 0x30) : '?';
    }
    out[n] = 0;
    if (!n) snprintf(out, (size_t)cap, "King");
}

int ei_join_line(const uint8_t *w, int m, unsigned pick, char *out, int cap)
{
    /* the four and the dog (their names are the player's own): who joined,
     * then the leader; everyone else: the leader only */
    static const char *const lines[EI_MEMBERS][2] = {
        [2]  = { "%s joined %s's party! PSI power, team up!",
                 "Ding dong! %s teamed up with %s! Look out, bad guys!" },
        [3]  = { "%s joined %s's party! Bring on the gadgets! Beep boop!",
                 "%s tagged along with %s! Glasses on, wrench ready!" },
        [4]  = { "%s, prince of Dalaam, joined %s's party! How regal!",
                 "%s joined %s's party! Mu training: complete!" },
        [5]  = { "Pokey tagged along with %s! ...Is that a good idea?",
                 "Pokey joined %s's party! He'll hide behind everyone. Probably." },
        [6]  = { "Picky joined %s's party! Little guy, big heart!",
                 "Picky's tagging along with %s! Stay close, Picky!" },
        [7]  = { "%s the dog joined %s's party! Woof woof!",
                 "Arf! %s trots along with %s! Good doggy!" },
        [8]  = { "Tony joined %s's party! Best pals forever!",
                 "Tony's here to help %s! What a true friend!" },
        [9]  = { "Bubble Monkey joined %s's party! Pop! Chew chew!",
                 "A Bubble Monkey swung into %s's party! Ooh ooh!" },
        [10] = { "Dungeon Man joined %s's party! He IS the dungeon!",
                 "Dungeon Man stomped into %s's party! Rumble rumble!" },
        [11] = { "A Flying Man joined %s's party! Courage takes flight!",
                 "Swoosh! A Flying Man swooped in to help %s!" },
        [16] = { "A Teddy bear joined %s's party! Fluffy AND brave!",
                 "%s got a Teddy bear buddy! It'll take hits for the team!" },
        [17] = { "A Super plush bear joined %s's party! Extra fluffy!",
                 "Squeak! A Super plush bear is guarding %s!" },
        [EI_BUZZ_BUZZ] = { "Buzz Buzz joined %s's party! A warrior from the future! Bzzz!",
                 "Bzzz! Buzz Buzz flew in to help %s! The future's counting on you!" },
    };
    if (m < 2 || m >= EI_MEMBERS) return 0;
    int k = m >= 11 && m <= 15 ? 11 : m;              /* the five Flying Men */
    if (!lines[k][0]) return 0;
    char who[16], lead[16];
    if (m <= 4) ei_char_name(w, m, who, sizeof who);
    else if (m == 7) pet_name(w, who, sizeof who);
    else who[0] = 0;
    if (m <= 4 && !who[0]) return 0;
    ei_leader_name(w, lead, sizeof lead);
    if (!lead[0]) snprintf(lead, sizeof lead, "Ness");
    if (m <= 4 || m == 7) snprintf(out, (size_t)cap, lines[k][pick & 1], who, lead);
    else snprintf(out, (size_t)cap, lines[k][pick & 1], lead);
    return 1;
}

int ei_equipped(const uint8_t *w, int ch, int slot)
{
    const uint8_t *e = ch_c(w, ch) + EI_EQUIP;
    for (int k = 0; k < 4; k++) if (e[k] == slot + 1) return 1;
    return 0;
}

int ei_find(const uint8_t *w, int id, int *ch, int *slot)
{
    int chars[4], n = ei_party(w, chars);
    for (int i = 0; i < n; i++)
        for (int s = 13; s >= 0; s--)                       /* the last one: the newest */
            if (ch_c(w, chars[i])[EI_ITEMS + s] == id && !ei_equipped(w, chars[i], s)) { *ch = chars[i]; *slot = s; return 1; }
    return 0;
}

void ei_remove(uint8_t *w, int ch, int slot)
{
    uint8_t *c = ch_p(w, ch), *items = c + EI_ITEMS, *e = c + EI_EQUIP;
    for (int k = 0; k < 4; k++) {
        if (e[k] == slot + 1) e[k] = 0;                     /* (never for trades: only unequipped goods go) */
        else if (e[k] > slot + 1) e[k]--;
    }
    memmove(items + slot, items + slot + 1, (size_t)(13 - slot));
    items[13] = 0;
}

int ei_add(uint8_t *w, int id)
{
    int chars[4], n = ei_party(w, chars);
    for (int i = 0; i < n; i++) {
        uint8_t *items = ch_p(w, chars[i]) + EI_ITEMS;
        for (int s = 0; s < 14; s++) if (!items[s]) { items[s] = (uint8_t)id; return chars[i]; }
    }
    return 0;
}

int ei_free_slots(const uint8_t *w)
{
    int chars[4], n = ei_party(w, chars), f = 0;
    for (int i = 0; i < n; i++) for (int s = 0; s < 14; s++) f += !ch_c(w, chars[i])[EI_ITEMS + s];
    return f;
}

void ei_counts(const uint8_t *w, uint16_t counts[256])
{
    memset(counts, 0, 256 * sizeof counts[0]);
    for (int ch = 1; ch <= 4; ch++) for (int s = 0; s < 14; s++) counts[ch_c(w, ch)[EI_ITEMS + s]]++;
    for (int i = 0; i < 36; i++) counts[w[EI_ESCARGO + i]]++;
    for (int i = 0; i < 3; i++) counts[w[EI_DELIVERY + i]]++;
    counts[0] = 0;
}

uint32_t ei_money(const uint8_t *w)
{
    return (uint32_t)w[EI_MONEY] | (uint32_t)w[EI_MONEY + 1] << 8 | (uint32_t)w[EI_MONEY + 2] << 16 | (uint32_t)w[EI_MONEY + 3] << 24;
}

void ei_set_money(uint8_t *w, uint32_t m)
{
    for (int i = 0; i < 4; i++) w[EI_MONEY + i] = (uint8_t)(m >> (8 * i));
}

int ei_goods(const uint8_t *rom, const uint8_t *w, uint8_t *ids, int max)
{
    int chars[4], n = ei_party(w, chars), k = 0;
    for (int i = 0; i < n; i++)
        for (int s = 0; s < 14 && k < max; s++) {
            int id = ch_c(w, chars[i])[EI_ITEMS + s];
            if (id && !ei_equipped(w, chars[i], s) && ei_tradeable(rom, id)) ids[k++] = (uint8_t)id;
        }
    return k;
}

int ei_pinned(const uint8_t *rom, const uint8_t *w, int ch, int slot)
{
    int id = ch_c(w, ch)[EI_ITEMS + slot];
    if (!id) return 0;
    if (ei_equipped(w, ch, slot)) return 1;
    const uint8_t *it = item(rom, id);
    if (!it || it[25] == 4) return 1;               /* teddy bears: they fight beside the party */
    return !ei_tradeable(rom, id);                   /* key and story items, eggs and chicks */
}

int ei_flip(const uint8_t *rom, uint8_t *w, ei_pages_t *pg)
{
    /* first: does everything fit? */
    for (int ch = 1; ch <= 4; ch++) {
        int pinned = 0, other = 0;
        for (int s = 0; s < EI_PAGE_SLOTS; s++) {
            if (ch_c(w, ch)[EI_ITEMS + s] && ei_pinned(rom, w, ch, s)) pinned++;
            if (pg->other[ch - 1][s]) other++;
        }
        if (pinned + other > EI_PAGE_SLOTS) return ch;
    }
    for (int ch = 1; ch <= 4; ch++) {
        uint8_t *c = ch_p(w, ch), *items = c + EI_ITEMS, *e = c + EI_EQUIP;
        uint8_t shown[EI_PAGE_SLOTS], away[EI_PAGE_SLOTS], where[EI_PAGE_SLOTS];   /* where: old slot -> new slot + 1 */
        int ns = 0, na = 0;
        memset(shown, 0, sizeof shown); memset(away, 0, sizeof away); memset(where, 0, sizeof where);
        for (int s = 0; s < EI_PAGE_SLOTS; s++)         /* the pinned stay, first, in their order */
            if (items[s] && ei_pinned(rom, w, ch, s)) { where[s] = (uint8_t)(ns + 1); shown[ns++] = items[s]; }
        for (int s = 0; s < EI_PAGE_SLOTS; s++)
            if (items[s] && !ei_pinned(rom, w, ch, s)) away[na++] = items[s];
        for (int s = 0; s < EI_PAGE_SLOTS && pg->other[ch - 1][s]; s++) shown[ns++] = pg->other[ch - 1][s];
        for (int k = 0; k < 4; k++) if (e[k] >= 1 && e[k] <= EI_PAGE_SLOTS) e[k] = where[e[k] - 1];   /* (equipped: always pinned) */
        memcpy(items, shown, EI_PAGE_SLOTS);
        memcpy(pg->other[ch - 1], away, EI_PAGE_SLOTS);
    }
    pg->shown ^= 1;
    return 0;
}

int ei_other_count(const ei_pages_t *pg)
{
    int n = 0;
    for (int ch = 0; ch < 4; ch++) for (int s = 0; s < EI_PAGE_SLOTS; s++) n += pg->other[ch][s] != 0;
    return n;
}

void ei_counts_all(const uint8_t *w, const ei_pages_t *pg, uint16_t counts[256])
{
    ei_counts(w, counts);
    if (pg) for (int ch = 0; ch < 4; ch++) for (int s = 0; s < EI_PAGE_SLOTS; s++) counts[pg->other[ch][s]]++;
    counts[0] = 0;
}

/* ---- page 2 as a bag -------------------------------------------------- */
void ei_bag_show(uint8_t *w, ei_pages_t *pg)
{
    if (pg->shown) return;
    for (int ch = 1; ch <= 4; ch++) {
        uint8_t *c = ch_p(w, ch), *items = c + EI_ITEMS, *e = c + EI_EQUIP;
        uint8_t hand[EI_PAGE_SLOTS], bag[EI_PAGE_SLOTS];
        int n = 0;
        memcpy(hand, items, EI_PAGE_SLOTS);
        memset(bag, 0, sizeof bag);
        for (int s = 0; s < EI_PAGE_SLOTS; s++) if (pg->other[ch - 1][s]) bag[n++] = pg->other[ch - 1][s];
        memcpy(items, bag, EI_PAGE_SLOTS);
        memcpy(pg->other[ch - 1], hand, EI_PAGE_SLOTS);
        memcpy(pg->eq[ch - 1], e, 4);
        memset(e, 0, 4);
    }
    pg->shown = 1;
}

void ei_bag_hide(uint8_t *w, ei_pages_t *pg)
{
    if (!pg->shown) return;
    for (int ch = 1; ch <= 4; ch++) {
        uint8_t *c = ch_p(w, ch), *items = c + EI_ITEMS, *e = c + EI_EQUIP;
        uint8_t bag[EI_PAGE_SLOTS];
        int n = 0;
        memset(bag, 0, sizeof bag);
        for (int s = 0; s < EI_PAGE_SLOTS; s++) if (items[s]) bag[n++] = items[s];
        memcpy(items, pg->other[ch - 1], EI_PAGE_SLOTS);
        memcpy(e, pg->eq[ch - 1], 4);
        memcpy(pg->other[ch - 1], bag, EI_PAGE_SLOTS);
        memset(pg->eq[ch - 1], 0, 4);
    }
    pg->shown = 0;
}

int ei_bag_load(const uint8_t *rom, uint8_t *w, ei_pages_t *pg)
{
    memset(pg->eq, 0, sizeof pg->eq);
    if (!pg->shown) return 0;
    if (ei_flip(rom, w, pg) == 0) return 1;           /* (the old flip: the pinned stay, the rest swap) */
    pg->shown = 0;                                     /* (can't be: it fitted when it was saved) */
    return 0;
}

/* page 1: the last good that can go in the bag, -1 none */
static int last_movable(const uint8_t *rom, const uint8_t *w, int ch)
{
    for (int s = EI_PAGE_SLOTS - 1; s >= 0; s--)
        if (ch_c(w, ch)[EI_ITEMS + s] && !ei_pinned(rom, w, ch, s)) return s;
    return -1;
}
static int first_free(const uint8_t *row)
{
    for (int s = 0; s < EI_PAGE_SLOTS; s++) if (!row[s]) return s;
    return -1;
}

int ei_bag_take(const uint8_t *rom, uint8_t *w, ei_pages_t *pg, int ch, int slot)
{
    if (!pg->shown || ch < 1 || ch > 4 || slot < 0 || slot >= EI_PAGE_SLOTS) return -1;
    const uint8_t *view = ch_c(w, ch) + EI_ITEMS;
    int id = view[slot];
    if (!id) return -1;
    int p = 0;                                          /* its place in the bag, once put away (compact) */
    for (int s = 0; s < slot; s++) p += view[s] != 0;
    ei_bag_hide(w, pg);
    uint8_t *hand = ch_p(w, ch) + EI_ITEMS, *bag = pg->other[ch - 1];
    int f = first_free(hand);
    if (f >= 0) {
        hand[f] = (uint8_t)id;
        memmove(bag + p, bag + p + 1, (size_t)(EI_PAGE_SLOTS - 1 - p));
        bag[EI_PAGE_SLOTS - 1] = 0;
        return f;
    }
    int k = last_movable(rom, w, ch);
    if (k < 0) {                                        /* all of page 1 must stay: put back as it was */
        ei_bag_show(w, pg);
        return -1;
    }
    bag[p] = hand[k];                                   /* (k is not equipped: no equipment moves) */
    hand[k] = (uint8_t)id;
    return k;
}

static int bag_free(const ei_pages_t *pg, int ch)
{
    return first_free(pg->other[ch - 1]) >= 0;
}

/* anyone (0xFF): who gets a good, in party order: someone with room on
 * page 1, or a full page 1 with room in the bag (their last good that can
 * go moves there). So everyone's two pages fill before the next one's. 0:
 * nobody (or a guest first: the game's own way) */
static int any_receiver(const uint8_t *rom, const uint8_t *w, const ei_pages_t *pg)
{
    int n = w[EI_GS + 175];
    for (int i = 0; i < n && i < 6; i++) {
        int c = w[EI_PARTY + i];
        if (c < 1 || c > 4) return 0;
        if (first_free(ch_c(w, c) + EI_ITEMS) >= 0) return c;
        if (bag_free(pg, c) && last_movable(rom, w, c) >= 0) return c;
    }
    return 0;
}

int ei_bag_room(const uint8_t *rom, const uint8_t *w, const ei_pages_t *pg, int ch)
{
    if (pg->shown) return 0;
    if (ch == 0xFF) return any_receiver(rom, w, pg);
    return ch >= 1 && ch <= 4 && bag_free(pg, ch) && last_movable(rom, w, ch) >= 0 ? ch : 0;
}

int ei_bag_make_room(const uint8_t *rom, uint8_t *w, ei_pages_t *pg, int ch, int *moved)
{
    *moved = 0;
    if (pg->shown) return 0;
    int c;
    if (ch == 0xFF) {                                   /* anyone: the first whose two pages have room */
        c = any_receiver(rom, w, pg);
        if (!c || first_free(ch_c(w, c) + EI_ITEMS) >= 0) return 0;   /* (page 1 has room: the game picks them) */
    } else {
        if (ch < 1 || ch > 4 || first_free(ch_c(w, ch) + EI_ITEMS) >= 0) return 0;
        c = ei_bag_room(rom, w, pg, ch);
        if (!c) return 0;
    }
    int k = last_movable(rom, w, c), id = ch_c(w, c)[EI_ITEMS + k];
    ei_remove(w, c, k);                                 /* (the ones after it move up, equipment with them) */
    pg->other[c - 1][first_free(pg->other[c - 1])] = (uint8_t)id;
    *moved = c;
    return id;
}

static int row_count(const uint8_t *row)
{
    int n = 0;
    for (int s = 0; s < EI_PAGE_SLOTS; s++) n += row[s] != 0;
    return n;
}
/* row is was with its good at slot k taken out (the rest moved up), and,
 * if add, that good put after the last one */
static int row_minus(const uint8_t *was, const uint8_t *row, int k, int add)
{
    uint8_t t[EI_PAGE_SLOTS];
    int n = 0;
    for (int s = 0; s < EI_PAGE_SLOTS; s++) if (s != k && was[s]) t[n++] = was[s];
    if (add && n < EI_PAGE_SLOTS) t[n++] = was[k];
    while (n < EI_PAGE_SLOTS) t[n++] = 0;
    return !memcmp(t, row, EI_PAGE_SLOTS);
}

int ei_bag_given(uint8_t *w, ei_pages_t *pg, const uint8_t before[4][EI_PAGE_SLOTS], int *to, int *from)
{
    *to = *from = 0;
    if (!pg->shown) return 0;
    int n0[4], n1[4], t = 0, g = 0;
    for (int c = 1; c <= 4; c++) { n0[c - 1] = row_count(before[c - 1]); n1[c - 1] = row_count(ch_c(w, c) + EI_ITEMS); }
    for (int c = 1; c <= 4; c++) {
        if (n1[c - 1] == n0[c - 1] + 1) { if (t) return 0; t = c; }
        else if (n1[c - 1] == n0[c - 1] - 1) { if (g) return 0; g = c; }
        else if (n1[c - 1] != n0[c - 1]) return 0;
    }
    int id = 0;
    if (t && g) {                                       /* from one to another: the giver lost it, it came last */
        const uint8_t *row = ch_c(w, t) + EI_ITEMS;
        id = row[n0[t - 1]];
        if (!id || memcmp(before[t - 1], row, (size_t)n0[t - 1])) return 0;
        const uint8_t *grow = ch_c(w, g) + EI_ITEMS;
        int k = -1;
        for (int s = 0; s < n0[g - 1] && k < 0; s++) if (before[g - 1][s] == id && row_minus(before[g - 1], grow, s, 0)) k = s;
        if (k < 0) return 0;
    } else if (!t && !g) {                              /* to oneself: it went after the last one */
        for (int c = 1; c <= 4 && !t; c++) {
            const uint8_t *row = ch_c(w, c) + EI_ITEMS;
            if (!memcmp(before[c - 1], row, EI_PAGE_SLOTS)) continue;
            for (int s = 0; s < n0[c - 1] - 1; s++)
                if (row_minus(before[c - 1], row, s, 1)) { t = g = c; id = before[c - 1][s]; break; }
            if (!t) return 0;
        }
        if (!t) return 0;
    } else return 0;
    for (int c = 1; c <= 4; c++)                        /* (no one else's goods changed) */
        if (c != t && c != g && memcmp(before[c - 1], ch_c(w, c) + EI_ITEMS, EI_PAGE_SLOTS)) return 0;
    int f = first_free(pg->other[t - 1]);
    if (f < 0) return 0;                                /* page 1 full: page 2 keeps it */
    uint8_t *row = ch_p(w, t) + EI_ITEMS;
    int last = row_count(row) - 1;
    if (last < 0 || row[last] != id) return 0;
    row[last] = 0;                                      /* (the last: nothing to close up) */
    pg->other[t - 1][f] = (uint8_t)id;                  /* (after page 1's last good: its equipment stays where it is) */
    *to = t; *from = g;
    return id;
}

int ei_bag_backfill(uint8_t *w, ei_pages_t *pg, int *first, int *first_ch)
{
    int n = 0;
    *first = *first_ch = 0;
    if (pg->shown) return 0;
    int chars[4], nc = ei_party(w, chars);
    for (int i = 0; i < nc; i++) {
        int ch = chars[i];
        uint8_t *hand = ch_p(w, ch) + EI_ITEMS, *bag = pg->other[ch - 1];
        int f;
        while (bag[0] && (f = first_free(hand)) >= 0) {
            hand[f] = bag[0];                              /* (after the last good: no gaps, equipment stays) */
            if (!n) { *first = bag[0]; *first_ch = ch; }
            memmove(bag, bag + 1, EI_PAGE_SLOTS - 1);
            bag[EI_PAGE_SLOTS - 1] = 0;
            n++;
        }
    }
    return n;
}

int ei_bag_hook(const uint8_t *rom, uint8_t *w, ei_pages_t *pg, int what, int a, int x, int *moved, int *moved_ch)
{
    static int asked;                                   /* the character the room check asked about */
    *moved = *moved_ch = 0;
    switch (what) {
    case 0: asked = a & 0xFF; return a;
    case 1:
        if (pg->shown) return a;
        if (asked == 0xFF) {                            /* anyone: page 1 and page 2 of each, in turn */
            int c = any_receiver(rom, w, pg);
            return c ? c : a;
        }
        if (a) return a;
        return ei_bag_room(rom, w, pg, asked);
    case 2:
        *moved = ei_bag_make_room(rom, w, pg, a & 0xFF, moved_ch);
        return a;
    case 3: {
        if (!pg->shown) return x;
        int s = ei_bag_take(rom, w, pg, a & 0xFF, (x & 0xFF) - 1);
        if (s < 0) return x;
        *moved = ch_c(w, a & 0xFF)[EI_ITEMS + s];
        *moved_ch = -(a & 0xFF);                        /* (negative: taken out of the bag) */
        return s + 1;
    }
    case 5: return 0;                                   /* (a script's choice: the frontend turns pages) */
    case 7: return 0;
    }
    return a;
}

int ei_key_news(const uint8_t *rom, int id)
{
    char name[32];
    if (id <= 0 || id >= 254 || !ei_key(rom, id) || timed(rom, id)) return 0;
    ei_name(rom, id, name, sizeof name);
    if (!name[0] || !strcmp(name, "Temporary goods")) return 0;     /* (the game's stand-in while it swaps goods) */
    return 1;
}

int ei_key_line(const uint8_t *rom, int id, const char *who, unsigned pick, char *out, int cap)
{
    /* a few with lines of their own, by name (the same in every USA ROM) */
    static const struct { const char *item, *line; } own[] = {
        { "Franklin badge",     "%s got the Franklin badge! Lightning, you're grounded!" },
        { "Sound Stone",        "%s got the Sound Stone! Your Sanctuary, here we come! Ding!" },
        { "Pencil eraser",      "%s got the Pencil eraser! Pencil statues, tremble!" },
        { "Eraser eraser",      "%s got the Eraser eraser! An eraser statue's worst nightmare!" },
        { "Bicycle",            "%s got the Bicycle! Ring ring, coming through!" },
        { "Town map",           "%s got the Town map! No more getting lost. Probably." },
        { "Insignificant item", "%s got the Insignificant item. ...It seems insignificant." },
        { "Shyness book",       "%s got the Shyness book! Be brave, little book!" },
        { "Hawk eye",           "%s got the Hawk eye! Nothing escapes those eyes!" },
        { "Diamond",            "%s got the Diamond! Shiny shiny! Don't drop it!" },
    };
    static const char *const any[] = {
        "Ooh! %s got the %s! That looks important!",
        "%s now has the %s. Better not lose it!",
        "Ta-da! %s got the %s! The adventure rolls on!",
        "%s got the %s! Something big is coming...",
    };
    char name[32];
    if (cap < 1) return 0;
    out[0] = 0;
    if (!ei_key_news(rom, id) || !who || !who[0]) return 0;
    ei_name(rom, id, name, sizeof name);
    for (unsigned i = 0; i < sizeof own / sizeof own[0]; i++)
        if (!strcmp(name, own[i].item)) { snprintf(out, (size_t)cap, own[i].line, who); return 1; }
    snprintf(out, (size_t)cap, any[pick % (sizeof any / sizeof any[0])], who, name);
    return 1;
}

