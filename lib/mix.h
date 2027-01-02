/* mix.h - record mixing between two Ruby, Sapphire or Emerald saves, as the Record
 * Corner does it for two players (a is the first to sit down).
 *
 * Every mix: Secret Bases, TV shows and swarms, Pokemon News, Dewford's trends (and so
 * Feebas's spots), the Mauville old man, mail on Day Care Pokemon, the Battle Tower
 * record, and an Eon Ticket a save has to pass on.
 * Two Emeralds: also the Lilycove lady, Apprentices and the Ranking Hall.
 * With a Ruby or Sapphire, Emerald's records are changed to what those games know, as
 * Emerald does. English and other Western saves (the Lab opens no Japanese ones).
 *
 * Follows pret's pokeruby and pokeemerald (record_mixing.c and what it calls), and is
 * checked against that code run on the same saves: test/mix_test.c. No heap, no libc.
 */
#ifndef MIX_H
#define MIX_H

#include <stdint.h>
#include "g3.h"

#define MIX_ROOM 0xD600u            /* bytes of scratch mix_records needs */

enum { MIX_OK, MIX_GAME };          /* MIX_GAME: not two Ruby, Sapphire or Emerald saves */

typedef struct {
    uint8_t bases, bases_new;       /* friends' Secret Bases now, and how many weren't there */
    uint8_t shows_new, news_new;
    uint8_t trend, man, mail, tower, lady, apprentices, hall;      /* 1 if it changed */
    uint8_t no_power;               /* no Secret Power yet: no bases are kept */
} mix_side;
typedef struct { mix_side side[2]; uint8_t eon; /* 1: a gave b an Eon Ticket, 2: b gave a */ } mix_report;

int mix_records(g3_save *a, g3_save *b, uint8_t *room, uint32_t rnd, mix_report *out);

#endif
