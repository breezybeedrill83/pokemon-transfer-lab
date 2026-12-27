/* gb.h - Generation 1 and 2 save access (Red, Blue, Yellow, Gold, Silver,
 * Crystal; English and other international versions) for the Pokemon
 * Transfer Lab, plus the Time Capsule between them.
 *
 * Layouts follow pret/pokered and pret/pokecrystal (and PKHeX SAV1/SAV2):
 *  - Gen 1: 12 boxes of 20. Boxes 1-6 at 0x4000, 7-12 at 0x6000, each with a
 *    checksum; the current box's live copy is at 0x30C0 inside the main data,
 *    which has a one-byte checksum at 0x3523.
 *  - Gen 2: 14 boxes of 20. Boxes 1-7 at 0x4000, 8-14 at 0x6000 (0x450
 *    apart). The game saves the current box to its bank on every save and
 *    loads it from there, so the banks are the truth; the copy in the main
 *    data is refreshed too. Box banks carry no checksum.
 * A box is a list: count, species list ended by 0xFF, entries, OT names,
 * nicknames. Lists have no gaps, so taking one out moves the rest up.
 *
 * No heap, no libc.
 */
#ifndef GB_H
#define GB_H

#include <stdint.h>

#define GB_SAVE_SIZE   0x8000u
#define GB_BOX_SLOTS   20
#define GB_NAME        11

enum gb_game { GB_UNKNOWN = 0, GB_RBY, GB_GS, GB_C };
enum gb_err { GB_OK = 0, GB_ERR_SIZE = 60, GB_ERR_NO_SAVE, GB_ERR_RANGE, GB_ERR_EMPTY, GB_ERR_FULL, GB_ERR_BAD_MON, GB_ERR_GEN };

typedef struct {
    uint8_t *raw;
    uint32_t size;      /* 32 KiB, or more with a clock block after it (kept) */
    int game, gen, boxes;
    int dirty;
} gb_save;

/* one boxed Pokemon with its names, in its own generation's format */
typedef struct {
    uint8_t data[33];   /* Gen 1: 33 bytes, Gen 2: 32 bytes */
    uint8_t ot[GB_NAME];
    uint8_t nick[GB_NAME];
    uint8_t list_species;   /* the species-list byte (Gen 2: 0xFD for an Egg) */
} gb_mon;

typedef struct {
    int present, egg;
    uint16_t species;   /* National Dex */
    uint8_t item;       /* Gen 2 held item; Gen 1: catch rate */
    uint8_t moves[4];
    uint8_t level;
    uint16_t tid;
} gb_mon_info;

int  gb_open(gb_save *s, uint8_t *raw, uint32_t size);
int  gb_box_count(gb_save *s, int box);
int  gb_get(gb_save *s, int box, int slot, gb_mon *m);
void gb_info(const gb_save *s, const gb_mon *m, gb_mon_info *i);
/* write a changed entry back in place (an evolution) */
int  gb_put(gb_save *s, int box, int slot, const gb_mon *m);
void gb_box_info(gb_save *s, int box, int slot, gb_mon_info *i);
uint16_t gb_trainer_id(gb_save *s);

/* within one save or between two of the same generation */
int  gb_move(gb_save *src, int sbox, int sslot, gb_save *dst, int dbox);
/* add a record at the end of a box */
int  gb_add(gb_save *s, int box, const gb_mon *m);
/* Release a Pokemon: the box's later Pokemon move up one slot. */
int  gb_release(gb_save *s, int box, int slot);
/* moves a whole box into dbox and the boxes after it; returns how many */
int  gb_move_box(gb_save *src, int sbox, gb_save *dst, int dbox, uint32_t *left);

/* Time Capsule (Gen 1 <-> Gen 2); reasons as in nds.h's NDS_X_* */
int  gb_check_12(const gb_save *src, const gb_mon *m);      /* to the other generation */
int  gb_convert_12(const gb_save *src, const gb_mon *in, gb_mon *out);
int  gb_transfer(gb_save *src, int sbox, int sslot, gb_save *dst, int dbox);
int  gb_transfer_box(gb_save *src, int sbox, gb_save *dst, int dbox, uint32_t *left, uint8_t why[20]);

int  gb_commit(gb_save *s);

/* a Gen 1/2 name as plain capitals for the screen (out: n+1 bytes) */
int  gb_text(const uint8_t *name, int n, char *out);

#endif
