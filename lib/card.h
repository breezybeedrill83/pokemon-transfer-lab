/* card.h - Battle-e cards for Ruby and Sapphire, without an e-Reader.
 *
 * The 48 trainers and 6 Berries of Series 1 (the only set sold outside Japan) and the
 * two trainers packed with North American Ruby and Sapphire. A trainer waits in
 * Mossdeep's Game Corner, one at a time, until another replaces them or the game is
 * done with them. A Berry is given by Norman in Petalburg Gym; a game has one kind at
 * a time, and every e-Reader Berry in it becomes the newest kind.
 *
 * What is written is what the game itself writes when it's sent a card (pret's
 * pokeruby, mystery_event_script.c). No heap, no libc.
 */
#ifndef CARD_H
#define CARD_H

#include <stdint.h>
#include "g3.h"

#define CARD_TRAINERS 50
#define CARD_BERRIES  6
#define CARD_ROOM     17368u        /* bytes card_unpack needs */

#define CARD_TRAINER_SIZE 188u
#define CARD_BERRY_SIZE   1328u

void card_unpack(uint8_t *room);
const uint8_t *card_trainer(const uint8_t *room, int i);
const uint8_t *card_berry(const uint8_t *room, int i);

typedef struct {
    char name[9];
    uint8_t cls;                    /* Ruby and Sapphire's trainer class */
    uint16_t species[3];            /* National Dex */
    uint8_t level[3];
} card_info;
void card_about(const uint8_t *trainer, card_info *out);

/* the trainer or Berry now in the save, -1 for none, -2 for one that isn't here */
int card_trainer_in(g3_save *s, const uint8_t *room);
int card_berry_in(g3_save *s, const uint8_t *room);
/* 1 if Norman has the Berry to give */
int card_berry_waits(g3_save *s);

/* 0, or 1 if the save isn't Ruby or Sapphire */
int card_send_trainer(g3_save *s, const uint8_t *trainer);
int card_send_berry(g3_save *s, const uint8_t *berry);

#endif
