/* evolve.h - trade evolutions for the Pokemon Transfer Lab, Gens 1-5.
 *
 * Call after a Pokemon has arrived in a game by trade (or Time Capsule). If
 * the receiving game would evolve it, the Pokemon evolves there, as the
 * games do it:
 *  - Pokemon that need an item evolve only while holding it; the item is used
 *    up (FireRed/LeafGreen keep it for Steelix, Scizor, Kingdra, Porygon2 and
 *    the Clamperl forms before the National Dex, as those games do).
 *  - An Everstone stops it (Gen 2 on). Over the Time Capsule, item evolutions
 *    don't happen (Gold/Silver/Crystal). Karrablast and Shelmet evolve only
 *    when traded for each other.
 *  - The name changes if it is the old species' default name; Gen 1 types
 *    and Gen 4-5 abilities follow the new species.
 *  - The receiving game's Pokedex records the new species as caught.
 *  - Moves the new species learns at its level: learned at once while a move
 *    slot is free; the rest are returned for the player to decide on, as the
 *    games ask (evo_learn). HMs can't be forgotten.
 */
#ifndef EVOLVE_H
#define EVOLVE_H

#include <stdint.h>
#include "gb.h"
#include "g3.h"
#include "nds.h"
#include "common.h"

#define EVO_MAX_LEARN 8

typedef struct {
    int evolved;
    int gen;
    uint16_t from, to;              /* National Dex */
    uint16_t moves[4];              /* the moves it knows now */
    uint16_t learned[EVO_MAX_LEARN];/* learned at once (a slot was free) */
    int nlearned;
    uint16_t ask[EVO_MAX_LEARN];    /* still to offer, in order */
    int nask;
    /* where it is, for evo_learn */
    gb_save *gb; g3_save *g3; nds_save *nds;
    int box, slot;
} evo_result;

/* each returns 1 if the Pokemon evolved (r filled), 0 if not */
int evo_gb(gb_save *s, int box, int slot, int time_capsule, evo_result *r);
int evo_g3(g3_save *s, int box, int slot, evo_result *r);
/* partner: species of the Pokemon traded the other way in the same trade (for
 * Karrablast and Shelmet), or 0 */
int evo_nds(nds_save *s, int box, int slot, uint16_t partner, evo_result *r);

/* species that would evolve if traded with partner (no change made); for the
 * Karrablast/Shelmet pairing and for tests */
uint16_t evo_target(int gen, uint16_t species, uint16_t item, uint16_t partner, int time_capsule);

/* learn move in place of the move in slot forget (0-3); updates r->moves.
 * Returns 0, or -1 if that move is an HM (can't be forgotten). */
int evo_learn(evo_result *r, uint16_t move, int forget);
int evo_is_hm(int gen, int game_hgss, uint16_t move);

/* caught, in a Gen 4 Pokedex */
void nds_dex4(nds_save *s, uint16_t species, int gender, int lang);
void gb_dex(gb_save *s, uint16_t sp);          /* Gens 1-2: seen and caught */
const char *move_name(uint16_t move);

#endif
