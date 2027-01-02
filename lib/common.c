/* common.c - see common.h. */
#include "common.h"
#include "evolve.h"
#include "nds_tables.h"
#include "gb_tables.h"
#include "evo_tables.h"

int mon_level(int gen, uint16_t sp, uint32_t exp)
{
    const uint32_t *t;
    int lv = 1;
    if (sp == 0 || sp > (gen <= 2 ? 251 : 649)) return 1;
    t = EXP_TABLE[(gen <= 2 ? GROWTH2[sp] : GROWTH5[sp]) % 6];
    if (exp >= t[99]) return 100;
    while (exp >= t[lv]) lv++;
    return lv;
}

int move_pp(int gen, uint16_t move)
{
    switch (gen) {
    case 1: return move < sizeof MOVE_PP1 ? MOVE_PP1[move] : 0;
    case 2: return move < sizeof MOVE_PP2 ? MOVE_PP2[move] : 0;
    case 3: return move < sizeof MOVE_PP3 ? MOVE_PP3[move] : 0;
    case 4: return move < sizeof MOVE_PP4 ? MOVE_PP4[move] : 0;
    default: return move < sizeof MOVE_PP5 ? MOVE_PP5[move] : 0;
    }
}
