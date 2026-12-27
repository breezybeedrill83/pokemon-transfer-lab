/* box3.h - the Gen 3 Box: a bank of Generation 3 Pokemon, in the style of
 * Pokemon Box Ruby & Sapphire, for the Pokemon Transfer Lab.
 *
 * The bank is a file of the Lab's own (BOX3_FILE_SIZE bytes). It holds 50
 * boxes of 30 Pokemon, as Pokemon Box did, and one gift box of 30 where
 * rewards appear. Pokemon are kept exactly as the games store them (80-byte
 * encrypted boxed Pokemon), so they leave the bank byte for byte as they came.
 * That keeps Eggs' PIDs: a Gen 3 Egg is judged shiny against the ID of the
 * player who hatches it, so moving an Egg to another game gives it a new
 * chance, as with Pokemon Box.
 *
 * Rewards (first build): Pokemon Box's four bonus Eggs, given once per bank
 * when the number of Pokemon ever deposited reaches 1 (Swablu), 100
 * (Zigzagoon), 500 (Skitty) and 1,499 (Pichu). An Egg waits in the gift box
 * without a trainer; the first game it is withdrawn into becomes its
 * recipient (trainer ID), and its PID and IVs are made then, once.
 *
 * No heap, no libc, as g3.c.
 */
#ifndef BOX3_H
#define BOX3_H

#include <stdint.h>
#include "g3.h"

#define BOX3_BOXES        50
#define BOX3_GIFT_BOX     50          /* index of the gift box */
#define BOX3_ALL_BOXES    51
#define BOX3_SLOTS        30
#define BOX3_REWARDS      4

/* File layout */
#define BOX3_MAGIC_OFF    0x0000      /* "PTLBOX3\0" */
#define BOX3_VERSION_OFF  0x0008      /* u16, 1 */
#define BOX3_GEN_OFF      0x000A      /* u8, 3 */
#define BOX3_DEPOSITS_OFF 0x000C      /* u32, Pokemon ever deposited */
#define BOX3_GIVEN_OFF    0x0010      /* u32, bit n = reward n created */
#define BOX3_GIFTTAG_OFF  0x0020      /* 30 bytes: gift slot n holds 0 = a Pokemon or nothing,
                                         1..4 = reward Egg n-1 not yet withdrawn */
#define BOX3_DATA_OFF     0x0040      /* 51 boxes x 30 x 80 bytes */
#define BOX3_SUM_OFF      (BOX3_DATA_OFF + BOX3_ALL_BOXES * BOX3_SLOTS * G3_PK3_SIZE)
#define BOX3_FILE_SIZE    (BOX3_SUM_OFF + 4)   /* 122,500 bytes */

enum box3_err {
    BOX3_OK = 0,
    BOX3_ERR_FORMAT = 20,   /* not a Gen 3 Box file, or its checksum is wrong */
    BOX3_ERR_RANGE,
    BOX3_ERR_EMPTY,
    BOX3_ERR_OCCUPIED,
    BOX3_ERR_BAD_MON,
    BOX3_ERR_GIFT_BOX       /* nothing can be deposited into the gift box */
};

typedef struct {
    uint16_t species;       /* internal Gen 3 index */
    uint32_t threshold;     /* Pokemon deposited */
} box3_reward;

extern const box3_reward box3_rewards[BOX3_REWARDS];

void box3_init(uint8_t *bank);                 /* a new, empty bank */
int  box3_check(const uint8_t *bank);          /* BOX3_OK if magic and checksum are right */
void box3_seal(uint8_t *bank);                 /* recompute the checksum before saving */

uint32_t box3_deposits(const uint8_t *bank);

/* 80 stored bytes of a slot. box 0..49, or BOX3_GIFT_BOX. */
uint8_t *box3_slot(uint8_t *bank, int box, int slot);

/* What a slot holds, for showing. A reward Egg not yet withdrawn reads as an
 * Egg of its species with present = 1 and pid = 0. */
void box3_info(uint8_t *bank, int box, int slot, g3_mon_info *out);
int  box3_free(uint8_t *bank, int box);
/* Release a Pokemon from the bank (not a gift Egg waiting there). */
int  box3_release(uint8_t *bank, int box, int slot);

/* Game -> bank. Counts as a deposit, then grants any reward now due. */
int  box3_deposit(uint8_t *bank, g3_save *s, int sbox, int sslot, int bbox, int bslot);

/* Bank -> game. A reward Egg gets the game's trainer ID and its PID/IVs here.
 * seed: any changing number (a frame counter on the Pocket). version: the
 * game's version number (see g3_version_guess) for a reward Egg's origin. */
int  box3_withdraw(uint8_t *bank, int bbox, int bslot, g3_save *s, int dbox, int dslot,
                   uint32_t seed, int version);

/* A whole box, as g3_move_box: fill the chosen box, then the following ones,
 * wrapping round; whatever can't move or doesn't fit stays and is set in *left.
 * Deposit never fills the gift box. Returns the number moved. */
int  box3_deposit_box(uint8_t *bank, g3_save *s, int sbox, int bbox, uint32_t *left);
int  box3_withdraw_box(uint8_t *bank, int bbox, g3_save *s, int dbox, uint32_t *left,
                       uint32_t seed, int version);

/* Create any reward now due in free gift slots. Returns how many were made.
 * Called by the deposit functions; a reward with no free gift slot waits. */
int  box3_grant_rewards(uint8_t *bank);

/* Build reward Egg n for a trainer (used by withdraw; exposed for tests). */
void box3_make_egg(int n, uint32_t otid, int version, uint32_t seed, uint8_t out[G3_PK3_SIZE]);

#endif
