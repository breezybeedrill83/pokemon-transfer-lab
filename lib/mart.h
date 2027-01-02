/* mart.h - the Lab's Mart: one pool of Watts shared by every generation, the
 * Gen 3 to 5 shops it pays for, and each game's money.
 *
 * Prices: Gen 4 is Pokemon Battle Revolution's shop at 12 Poke Coupons a Watt
 * (Leftovers = the MiracleBerry's 600 W on Pokemon Pikachu 2 GS). Gen 3 is
 * Pokemon XD's at 75 Coupons = 8 W (Salac Berry = its Gen 4 price), its TMs at
 * 4 Coupons a Watt, plus Colosseum's Leftovers and Double Team. Gen 5 is
 * Pokemon Dream Radar's items, which have no prices there: these are the Lab's.
 *
 * No heap, no libc.
 */
#ifndef MART_H
#define MART_H

#include <stdint.h>
#include "g3.h"
#include "gb.h"
#include "nds.h"
#include "items.h"

/* ---- the pool: a 64-byte file of two 32-byte records, written in turn, so a
 * write that is cut short leaves the other one good ---- */
#define WATTS_FILE_SIZE  64u
#define WATTS_REC_SIZE   32u
#define WATTS_MAX        999999u
void watts_init(uint8_t *f, uint32_t balance);
int  watts_read(const uint8_t *f, uint32_t *balance);     /* 0 if a record is good */
/* puts the new balance in the older record; returns that record's offset */
uint32_t watts_update(uint8_t *f, uint32_t balance);

/* ---- the shops ---- */
typedef struct { uint16_t item, watts, move; } mart_item;     /* move: a TM's, else 0 */
const mart_item *mart_list(int gen, int *n);              /* Gens 3 to 5; else 0 */

/* where a game keeps what it buys: its item store (items.h), except that
 * FireRed and LeafGreen's item PC takes no TMs or Berries, so those go into the
 * TM Case and Berry Pouch, once the game has given them. */
enum { MART_PC, MART_BAG, MART_CASE, MART_POUCH };
int mart_place(const item_store *st, uint16_t item);
int mart_has_place(const item_store *st, uint16_t item);  /* 0: no TM Case or Berry Pouch yet */
int mart_have(const item_store *st, uint16_t item);
int mart_room(const item_store *st, uint16_t item);
int mart_give(item_store *st, uint16_t item, int n);       /* an ITEM_ code */

/* ---- money (Pokedollars) ---- */
#define MART_MONEY_PER_WATT 10u
uint32_t money_gb(const gb_save *s);
void     money_set_gb(gb_save *s, uint32_t v);
uint32_t money_g3(g3_save *s);
void     money_set_g3(g3_save *s, uint32_t v);
uint32_t money_nds(const nds_save *s);
void     money_set_nds(nds_save *s, uint32_t v);

#endif
