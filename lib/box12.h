/* box12.h - the Gen 1 Box and the Gen 2 Box: banks of Generation 1 or 2
 * Pokemon for the Pokemon Transfer Lab, laid out like the Gen 3 Box.
 *
 * One file per generation (BOX12_FILE_SIZE bytes): 50 boxes of 30 slots.
 * Each Pokemon is kept as its game keeps a boxed one (Gen 1: 33 bytes, Gen 2:
 * 32), with its trainer name, nickname and species-list byte (Gen 2 Eggs are
 * 0xFD there), so it leaves the bank byte for byte as it came. Slots stay where
 * they are (no closing up, unlike a game's box list).
 *
 * No rewards yet (the Gen 1-2 event Pokemon are still to come).
 * No heap, no libc.
 */
#ifndef BOX12_H
#define BOX12_H

#include <stdint.h>
#include "gb.h"

#define BOX12_BOXES      50
#define BOX12_SLOTS      30
#define BOX12_SLOT_SIZE  64
#define BOX12_HEADER     32
#define BOX12_FILE_SIZE  (BOX12_HEADER + BOX12_BOXES * BOX12_SLOTS * BOX12_SLOT_SIZE)

/* Header: "PTLBOXG\0", u16 version 1, u8 generation, u8 0, u32 Pokemon ever
   deposited, then 0s, and at 28 an FNV-1a checksum of the rest of the file.
   Slot: [0] 1 if a Pokemon is there, [1] species-list byte, [2..34] data,
   [35..45] trainer name, [46..56] nickname. */

enum { BOX12_OK = 0, BOX12_ERR_RANGE = 90, BOX12_ERR_EMPTY, BOX12_ERR_FULL, BOX12_ERR_FILE, BOX12_ERR_GEN };

void     box12_init(uint8_t *bank, int gen);
int      box12_check(const uint8_t *bank, int gen);      /* BOX12_OK if it's a sound bank of that generation */
void     box12_seal(uint8_t *bank);                        /* the checksum, before writing the file */
int      box12_gen(const uint8_t *bank);
uint32_t box12_deposits(const uint8_t *bank);

int      box12_get(const uint8_t *bank, int box, int slot, gb_mon *m);    /* 1 if a Pokemon is there */
int      box12_put(uint8_t *bank, int box, int slot, const gb_mon *m);    /* into an empty slot */
int      box12_clear(uint8_t *bank, int box, int slot);
int      box12_first_free(const uint8_t *bank, int box);  /* -1 if full */
int      box12_count(const uint8_t *bank, int box);

/* between a Gen 1-2 game and the bank of its generation */
int      box12_deposit(uint8_t *bank, int dbox, gb_save *s, int sbox, int sslot);
int      box12_withdraw(uint8_t *bank, int sbox, int sslot, gb_save *s, int dbox);

#endif
