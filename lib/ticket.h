/* ticket.h - event tickets, put straight into a save.
 *
 * A ticket is a key item and a switch the event's delivery turned on; the games
 * check both, so the Lab sets both, as the games' own delivery scripts do.
 *   Gen 2  Crystal: the GS Ball (a switch only; the game gives the Ball itself)
 *   Gen 3  Eon Ticket (RSE), Mystic and Aurora Tickets (FRLG, E), Old Sea Map (E)
 *   Gen 4  Member Card, Oak's Letter, Azure Flute (DPPt; the Flute was never given out), Secret Key (Pt), Enigma Stone (HGSS)
 *   Gen 5  Liberty Pass (BW)
 * Sources: pret's pokeruby, pokeemerald, pokefirered, pokediamond, pokeplatinum
 * and pokeheartgold; PKHeX (SAV2, Misc5); saves that got theirs from events.
 *
 * No heap, no libc.
 */
#ifndef TICKET_H
#define TICKET_H

#include <stdint.h>
#include "gb.h"
#include "g3.h"
#include "nds.h"

typedef struct {
    uint8_t game;            /* enum ticket_game */
    uint16_t item;           /* the key item, 0 for none */
    uint16_t sw, sw2;        /* Gen 3: flags; Gen 4: the value of variable 0x4043 + sw2 */
    const char *name, *where;
} ticket;

/* the save: one of the three is set */
typedef struct { gb_save *gb; g3_save *g3; nds_save *nds; } ticket_save;

enum { TICKET_NO, TICKET_ITEM_ONLY, TICKET_YES };
int ticket_count(const ticket_save *s);
const ticket *ticket_get(const ticket_save *s, int i);
/* TICKET_ITEM_ONLY: it's in the bag, but its event was never turned on */
int ticket_state(const ticket_save *s, const ticket *t);
/* 0 if it's in now, 1 if the key items pocket is full (then nothing changes) */
int ticket_add(const ticket_save *s, const ticket *t);

#endif
