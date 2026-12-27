/* summary.h - what the summary screen shows about one boxed Pokemon, for
 * every generation (and the Box bank, which keeps Gen 3 data).
 *
 * Boxed Pokemon in Gens 3-5 don't store their stats, and Gen 1-2 boxes keep
 * only some, so stats are worked out the way the games do from base stats,
 * IVs/DVs, EVs/stat experience, level and nature.
 */
#ifndef SUMMARY_H
#define SUMMARY_H

#include <stdint.h>
#include "gb.h"

enum { ST_HP, ST_ATK, ST_DEF, ST_SPE, ST_SPA, ST_SPD };

typedef struct {
    int gen, present, egg, shiny, bad;
    uint32_t pid;                /* Gen 3-5 personality value (0 for Gen 1-2) */
    int gender;                 /* 0 male, 1 female, 2 none, -1 not in this game */
    uint16_t species;           /* National Dex */
    char nick[24], ot[24];
    int ot_gender;              /* -1 if not kept */
    uint16_t tid, sid;          /* sid only Gen 3-5 */
    int level;
    uint32_t exp;
    uint16_t item;
    uint16_t moves[4];
    int pp[4], ppups[4], ppmax[4];
    int stats[6], ivs[6], evs[6];   /* Gen 1: SPA holds Special, SPD unused (-1) */
    int nature, ability, friendship, ball, language, version;   /* -1 if not kept */
    int met_level, met_year, met_month, met_day, met_location;  /* -1 if not kept */
    int pokerus;                /* 0 never, 1 infected, 2 cured */
    int fateful;
    int form;
} summary;

int summary_gb(gb_save *s, int box, int slot, summary *out);
int summary_gb_mon(int gen, const gb_mon *m, summary *out);   /* a record outside a save (the Gen 1-2 Box) */
/* pk3: 80 bytes as stored (a Gen 3 save or the Box bank). Deoxys shows the
 * form its game gives it: 0 Ruby/Sapphire (and the Box), 1 FireRed,
 * 2 LeafGreen, 3 Emerald */
int summary_g3(const uint8_t *pk3, int deoxys_form, summary *out);
/* pk: 136 bytes as stored, gen 4 or 5 */
int summary_nds(const uint8_t *pk, int gen, summary *out);

const char *ability_name(int a);
const char *nature_name(int n);
const char *game_name_of(int version);
const char *language_name(int lang);
const char *ball_name(int ball);

#endif
