/* box45.h - the Gen 4 Box and the Gen 5 Box: banks of Generation 4 or 5
 * Pokemon for the Pokemon Transfer Lab, laid out like the Gen 1-2 Boxes.
 *
 * One file per generation (BOX45_FILE_SIZE bytes): 50 boxes of 30 slots.
 * Each Pokemon is kept as its game keeps a boxed one: 136 bytes, encrypted, so
 * it leaves the bank byte for byte as it came (an Egg keeps its PID, so a
 * shiny Egg stays shiny). Slots stay where they are.
 *
 * Header: "PTLBOXN\0", u16 version 1, u8 generation, u8 0, u32 Pokemon ever
 * deposited, then 0s, and at 28 an FNV-1a checksum of the rest of the file.
 * Slot: [0] 1 if a Pokemon is there, [1..3] 0, [4..139] the 136 bytes.
 *
 * No rewards yet. No heap, no libc.
 */
#ifndef BOX45_H
#define BOX45_H

#include <stdint.h>
#include "nds.h"

#define BOX45_BOXES      50
#define BOX45_SLOTS      30
#define BOX45_SLOT_SIZE  140
#define BOX45_HEADER     32
#define BOX45_FILE_SIZE  (BOX45_HEADER + BOX45_BOXES * BOX45_SLOTS * BOX45_SLOT_SIZE)

enum { BOX45_OK = 0, BOX45_ERR_RANGE = 100, BOX45_ERR_EMPTY, BOX45_ERR_FULL, BOX45_ERR_FILE, BOX45_ERR_GEN, BOX45_ERR_BAD };

void     box45_init(uint8_t *bank, int gen);
int      box45_check(const uint8_t *bank, int gen);      /* BOX45_OK if it's a sound bank of that generation */
void     box45_seal(uint8_t *bank);
int      box45_gen(const uint8_t *bank);
uint32_t box45_deposits(const uint8_t *bank);

/* the 136 bytes in a slot, or 0 if it's empty */
uint8_t *box45_slot(uint8_t *bank, int box, int slot);
int      box45_put(uint8_t *bank, int box, int slot, const uint8_t *pk);   /* into an empty slot */
int      box45_clear(uint8_t *bank, int box, int slot);
int      box45_first_free(const uint8_t *bank, int box);  /* -1 if full */
int      box45_count(const uint8_t *bank, int box);
void     box45_info(const uint8_t *bank, int box, int slot, nds_mon_info *m);

/* between a game of the bank's generation and the bank, byte for byte */
int      box45_deposit(uint8_t *bank, int dbox, int dslot, nds_save *s, int sbox, int sslot);
int      box45_withdraw(uint8_t *bank, int sbox, int sslot, nds_save *s, int dbox, int dslot);

/* across generations, the games' own rules (NDS_X_ codes):
   Pal Park, a Gen 3 game into the Gen 4 Box; Poke Transfer, the Gen 4 Box to a Gen 5 game */
int      box45_palpark(uint8_t *bank, int dbox, int dslot, uint8_t *pk3, int year, int month, int day);
int      box45_poketransfer(uint8_t *bank, int sbox, int sslot, nds_save *s, int dbox, int dslot,
                            int year, int month, int day);

#endif
