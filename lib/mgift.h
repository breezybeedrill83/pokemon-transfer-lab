/* mgift.h - Mystery Gift for Gold, Silver and Crystal (the Pokemon Transfer Lab)
 *
 * Two saves swap gifts the way the games do over infrared, or one save gets a
 * gift from Carrie (Pokemon Stadium 2's Mystery Gift), all by editing the
 * saves. Rules and tables follow pokecrystal / pokegold
 * (engine/link/mystery_gift.asm, mystery_gift_2.asm, data/items/
 * mystery_gift_items.asm, data/decorations/mystery_gift_decos.asm).
 *
 * The save's Mystery Gift block is in SRAM bank 0 at 0x0BE2 in G/S/C
 * (international; same layout in all three):
 *   +0 sMysteryGiftItem, +1 sMysteryGiftUnlocked (live copies, from +2/+3 on load)
 *   +2 sBackupMysteryGiftItem (the item waiting at a Pokemon Center, 2F)
 *   +3 sNumDailyMysteryGiftPartnerIDs (0xFF: Mystery Gift not unlocked)
 *   +4 five partner IDs, +14 decorations received (43 flags, 6 bytes; copied
 *   to the PC on Continue), +27 Trainer House flag, +28 partner name (11),
 *   +39 a flag, +40 partner's party for the Trainer House (38 bytes).
 * Bank 0 is outside the save checksum.
 *
 * No heap, no libc.
 */
#ifndef MGIFT_H
#define MGIFT_H

#include <stdint.h>
#include "gb.h"

#define MG_BASE          0x0BE2u
#define MG_MAX_PARTNERS  5

enum mg_code {
    MG_OK = 0,
    MG_LOCKED,          /* talk to Carrie on Goldenrod Dept. Store 5F and save first */
    MG_FIVE,            /* only five gifts a day */
    MG_ONCE,            /* one gift a day from each person */
    MG_WAITING,         /* a gift is waiting at the Pokemon Center: pick it up first */
    MG_FRIEND,          /* the other game has a gift waiting */
    MG_NOT_GEN2
};

typedef struct {
    int code;           /* enum mg_code */
    int deco;           /* 1: a decoration, sent home; 0: an item, at the Pokemon Center */
    uint8_t id;         /* item number, or decoration flag (DECOFLAG_) */
    int owned_already;  /* a decoration it already had, so the item came instead */
} mg_result;

typedef struct {
    int unlocked;
    int today;          /* gifts received today */
    uint8_t waiting;    /* the item waiting at the Pokemon Center, 0 if none */
    int decos;          /* decorations received through Mystery Gift */
} mg_state;

void mg_state_of(const gb_save *s, mg_state *st);

/* the infrared exchange: each save gets the gift the other one picks; a side
   that can't receive (enum mg_code) gets nothing. rnd: a seed. Returns 0, or
   MG_LOCKED / MG_NOT_GEN2 if no exchange can start (then nothing changes). */
int mg_exchange(gb_save *a, gb_save *b, uint32_t rnd, mg_result *ra, mg_result *rb);
void mg_stamp(gb_save *s, int year, int month, int day);   /* the date of this exchange */

/* a gift from the Lab's Carrie: Pokemon Stadium 2's gift table and odds, with
   no Trainer ID limits and no daily limit. The only refusal is an item when
   one is already waiting (MG_WAITING). */
int mg_carrie(gb_save *s, uint32_t rnd, mg_result *r);

/* a gift from Pokemon Pikachu 2 GS: the item the Watts buy (1-999; the most
   expensive one they reach). As in the games' code there is no daily limit and
   no partner record; Mystery Gift must be unlocked, and an item can't come while
   one is waiting. */
int mg_pikachu2(gb_save *s, int watts, mg_result *r);
int mg_pikachu2_gift(int i, uint8_t *item);   /* its i-th gift, cheapest first: the Watts, 0 past the last */
uint8_t mg_pikachu2_item(int watts);          /* the item for that many Watts */

/* The games clear "gifts today" themselves only while being played, once their
   own clock says a day has passed, so a ROM save whose game hasn't run since
   keeps yesterday's count. The Lab clears it too when the Pocket's date isn't
   the date of the Lab's last exchange for this save (kept in 4 unused bytes of
   the block, +20: 'P', year - 2000, month, day; none counts as another day).
   1 if it cleared a count. */
int mg_new_day(gb_save *s, int year, int month, int day);

const char *mg_deco_name(uint8_t decoflag);

#endif
