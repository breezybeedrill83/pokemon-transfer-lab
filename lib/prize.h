/* prize.h - Pokemon from games the Lab stands in for, sold in the Mart for Watts:
 * Pokemon Stadium's prizes (Gen 1), Pokemon Stadium 2's (Gen 2) and Pokemon
 * Ranger's Manaphy Egg (Gen 4). As many as you like of each.
 *
 * Species, levels, moves, trainer (STADIUM / Stadium, ID 02000) and held items
 * are the real ones; Gen 1 prizes carry the Gorgeous Box Gen 2 finds on them
 * (kept in Gen 1's catch rate byte). DVs are random, as in the games.
 * The Egg takes the save's trainer, PID and IVs from one run of the game's random
 * numbers, and is never shiny for that trainer, as in the game: one traded to
 * another save and hatched there can be.
 *
 * Checked with PKHeX (pkc legal). No heap, no libc.
 */
#ifndef PRIZE_H
#define PRIZE_H

#include <stdint.h>
#include "gb.h"
#include "nds.h"

typedef struct {
    uint16_t watts, species;
    uint8_t level, item;
    uint16_t moves[4];
    const char *name;
} prize;

const prize *prize_list(int gen, int *n);       /* Gens 1, 2 and 4; else 0 and n = 0 */
uint32_t prize_exp(int gen, const prize *p);    /* the least for its level */

/* PRIZE_OK, or the boxes are full. Goes to the first box with room, and into the
 * Pokedex (an Egg doesn't). */
enum { PRIZE_OK, PRIZE_FULL, PRIZE_GEN };
int prize_give_gb(gb_save *s, const prize *p, uint32_t rnd, int *box, int *slot);
/* pearl: for a Diamond/Pearl save, which doesn't say which of the two it is */
int prize_give_egg(nds_save *s, const prize *p, uint32_t rnd, int pearl, int year, int month, int day, int *box, int *slot);

/* Stadium's other prize: Surf for a boxed Pikachu (Gen 1) */
#define PRIZE_SURF_WATTS 4000u
#define MOVE_SURF 57
int prize_surf_ok(gb_save *s, int box, int slot);               /* a Pikachu without Surf */
int prize_surf(gb_save *s, int box, int slot, int forget);      /* in place of move 0-3 */

#endif
