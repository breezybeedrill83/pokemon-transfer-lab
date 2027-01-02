/* walker.h - the Pokewalker's routes for HeartGold and SoulSilver, paid in Watts.
 *
 * All 27 routes, event ones too, with the game's own Pokemon (species, level,
 * gender, moves) and items. A Pokemon is made as the game makes one that comes
 * back from the Pokewalker: PID from the trainer's ID, nature and gender (never
 * Quirky), IVs from two random numbers, met at the Pokewalker in a
 * Poke Ball. Rules: PKHeX PokewalkerRNG, EncounterStatic4Pokewalker.
 *
 * One difference, by choice: the real Pokewalker's Pokemon are never shiny; here
 * one in 8192 is, as in the wild. Legality checkers will call those illegal.
 *
 * No heap, no libc.
 */
#ifndef WALKER_H
#define WALKER_H

#include <stdint.h>
#include "nds.h"

#define WALKER_ROUTES 27
#define WALKER_MONS   6
#define WALKER_ITEMS  10

typedef struct { uint16_t species, watts; uint8_t level, gender; uint16_t moves[4]; uint8_t pp[4]; uint16_t exp; } walker_mon;
typedef struct { uint16_t item, watts, move; } walker_item;             /* move: a TM's, else 0 */
typedef struct {
    const char *name;
    int national;                       /* the game opens it only with the National Dex */
    walker_mon mons[WALKER_MONS];       /* both lists cheapest first */
    walker_item items[WALKER_ITEMS];
} walker_route;

const walker_route *walker_get(int route);
int walker_has_national(const nds_save *s);
/* whether this random number makes a shiny one: 1 in 8192 */
int walker_shiny(uint32_t rnd);
/* what every one of a species has: its abilities (the second 0 if it has one)
 * and friendship. 0 if the species isn't on a route. */
int walker_about(uint16_t species, int *ability1, int *ability2, int *friendship);
/* makes the Pokemon and puts it in the first free place of the boxes, and in the
 * Pokedex. NDS_X_OK, NDS_X_GEN (not HeartGold/SoulSilver) or NDS_X_FULL. */
int walker_give(nds_save *s, const walker_mon *m, uint32_t rnd, int year, int month, int day, int *box, int *slot);

#endif
