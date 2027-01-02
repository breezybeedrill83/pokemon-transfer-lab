/* common.h - what several libraries need to know: levels and move PP.
 * (One copy of each table, in common.c.) */
#ifndef COMMON_H
#define COMMON_H
#include <stdint.h>

/* the level of a Pokemon with this much EXP (National Dex number; 1 for a
 * species the generation lacks). Gens 1 and 2 use Gen 2's growth rates. */
int mon_level(int gen, uint16_t species, uint32_t exp);
int move_pp(int gen, uint16_t move);

#endif
