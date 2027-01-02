/* items.h - the item PC: moving items between two games of one generation.
 *
 * Gen 2 and 3 use each game's PC item storage; Gen 4 and 5 have no item PC,
 * so their bags are used (every pocket but Key Items). An item only goes
 * where the receiving game can keep it, up to that place's limits. Key items
 * and HMs never move. Layouts come from PKHeX (lib/item_tables.h).
 */
#ifndef ITEMS_H
#define ITEMS_H

#include <stdint.h>
#include "g3.h"
#include "gb.h"
#include "nds.h"

#define ITEMS_MAX_POUCHES 8

typedef struct {
    int game;                    /* IG_* from item_tables.h */
    int gen;
    int npouch;
    int pouch[ITEMS_MAX_POUCHES];        /* indexes into ITEM_POUCHES */
    uint8_t *base[ITEMS_MAX_POUCHES];
    gb_save *gb; g3_save *g3; nds_save *nds;
} item_store;

enum { ITEM_OK = 0, ITEM_ERR_GAME = 80, ITEM_ERR_GEN, ITEM_ERR_NONE, ITEM_ERR_NOT_HERE, ITEM_ERR_FULL };

int item_open_gb(item_store *st, gb_save *s);
int item_open_g3(item_store *st, g3_save *s);
int item_open_nds(item_store *st, nds_save *s);

/* entries in display order (pouch by pouch) */
int  item_entries(const item_store *st);
int  item_entry(const item_store *st, int i, uint16_t *item, uint16_t *count);
int  item_count(const item_store *st, uint16_t item);
/* how many of item the store could take now (0 if it can't hold it) */
int  item_room(const item_store *st, uint16_t item);
/* moves up to n; returns how many moved, or -ITEM_ERR_* */
int  item_move(item_store *src, uint16_t item, int n, item_store *dst);
/* puts n of an item in the store (the Mart); ITEM_OK, or why not (then nothing changes) */
int  item_add(item_store *dst, uint16_t item, int n);
const char *item_name(const item_store *st, uint16_t item);
const char *item_name_gen(int gen, uint16_t item);

#endif
