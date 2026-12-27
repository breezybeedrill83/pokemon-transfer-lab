/* nds.h - Generation 4 and 5 save access (Diamond, Pearl, Platinum, HeartGold,
 * SoulSilver, Black, White, Black 2, White 2) for the Pokemon Transfer Lab.
 *
 * A save is the 512 KiB flash image. Layouts follow PKHeX (SAV4*.cs, SAV5*.cs,
 * SaveBlockAccessor5*.cs): Gen 4 keeps two copies (partitions at 0 and
 * 0x40000) and picks each block's newer copy by the counters in its footer;
 * blocks carry a CRC16-CCITT. Gen 5 keeps one copy whose blocks each carry a
 * CRC16, mirrored in a checksum table block that has its own CRC16.
 *
 * Boxed Pokemon are 136 bytes, encrypted with a key from their own checksum,
 * so within a generation they move byte for byte (that keeps Eggs' PIDs too).
 *
 * No heap, no libc.
 */
#ifndef NDS_H
#define NDS_H

#include <stdint.h>

#define NDS_SAVE_SIZE     0x80000u
#define NDS_PK_SIZE       136
#define NDS_BOX_SLOTS     30
#define NDS_MAX_BOXES     24

enum nds_game { NDS_UNKNOWN = 0, NDS_DP, NDS_PT, NDS_HGSS, NDS_BW, NDS_B2W2 };

enum nds_err {
    NDS_OK = 0,
    NDS_ERR_SIZE = 40,
    NDS_ERR_NO_SAVE,      /* no valid layout found */
    NDS_ERR_RANGE,
    NDS_ERR_EMPTY,
    NDS_ERR_OCCUPIED,
    NDS_ERR_BAD_MON,
    NDS_ERR_GEN           /* the two saves are not the same generation */
};

typedef struct {
    uint8_t  *raw;
    int       game;        /* enum nds_game */
    int       gen;         /* 4 or 5 */
    int       boxes;       /* 18 or 24 */
    uint32_t  storage;     /* Gen 4: offset of the active storage block */
    uint32_t  storage_size;
    uint32_t  general;     /* Gen 4: offset of the active general block */
    uint32_t  general_size;
    int       footer;      /* Gen 4 footer size */
    int       dirty;
} nds_save;

typedef struct {
    int      present, valid, egg;
    uint16_t species;      /* national dex number */
    uint16_t item;
    uint16_t moves[4];
    uint32_t pid, otid;
    uint8_t  fateful;
    uint8_t  version;      /* origin game */
    uint8_t  form;
} nds_mon_info;

int      nds_open(nds_save *s, uint8_t *raw, uint32_t size);
uint8_t *nds_box_slot(nds_save *s, int box, int slot);

/* decode (in) to plain (out): 136 bytes, blocks in order A B C D. Returns 1
 * if the checksum matches. */
int      nds_decrypt(const uint8_t *in, uint8_t *out);
/* the reverse: recomputes the checksum of plain, then shuffles and encrypts */
void     nds_encrypt(uint8_t *plain, uint8_t *out);
void     nds_mon_decode(const uint8_t *pk, nds_mon_info *m);
void     nds_box_info(nds_save *s, int box, int slot, nds_mon_info *m);
int      nds_box_free(nds_save *s, int box);

/* within one generation */
int      nds_move(nds_save *src, int sbox, int sslot, nds_save *dst, int dbox, int dslot);
int      nds_move_box(nds_save *src, int sbox, nds_save *dst, int dbox, uint32_t *left);

/* write an empty slot the way PKHeX does (an encrypted blank) */
void     nds_clear_slot(uint8_t *pk);
/* Release the Pokemon in a box slot (an NDS_X_ code). */
int      nds_release(nds_save *s, int box, int slot);

/* trainer ID (TID low 16, SID high 16) */
uint32_t nds_trainer_id(nds_save *s);

/* recompute the checksums of the blocks the Lab changes */
int      nds_commit(nds_save *s);

uint16_t nds_crc16(const uint8_t *d, uint32_t n);

/* ---- Gen 4 -> Gen 5 (xfer45.c) ---- */
enum nds_x {
    NDS_X_OK = 0, NDS_X_EMPTY, NDS_X_BAD, NDS_X_EGG, NDS_X_HM, NDS_X_ITEM,
    NDS_X_FULL, NDS_X_RANGE, NDS_X_GEN, NDS_X_OCCUPIED,
    NDS_X_SPECIES,      /* not in the older generation */
    NDS_X_MOVE          /* knows a move the older generation lacks */
};
int nds_bw_holdable(uint16_t item);
int nds_level(uint16_t species, uint32_t exp);
/* why a Gen 4 Pokemon can or can't go (NDS_X_OK if it can) */
int nds_pk4_check(const uint8_t *pk4);
int nds_pk4_to_pk5(const uint8_t *pk4, uint8_t *pk5, int year, int month, int day);
int nds_transfer45(nds_save *src, int sbox, int sslot, nds_save *dst, int dbox, int dslot,
                   int year, int month, int day);
/* fills free slots from dbox on; why[i] gets each slot's reason */
int nds_transfer45_box(nds_save *src, int sbox, nds_save *dst, int dbox,
                       int year, int month, int day, uint32_t *left, uint8_t why[30]);

/* ---- Gen 3 -> Gen 4, Pal Park (xfer34.c); pk3 is the 80-byte boxed form ---- */
int nds_pk3_check(const uint8_t *pk3);
int nds_pk3_to_pk4(const uint8_t *pk3, uint8_t *pk4, int year, int month, int day);
/* the National Dex number of a Gen 3 internal species number */
uint16_t nds_national3(uint16_t raw);
/* Gen 3 ability of a species (National Dex) for the ability bit; gender from PID (0 M, 1 F, 2 none) */
int nds_ability3(uint16_t species, int bit);
int nds_gender3(uint16_t species, uint32_t pid);
/* Pal Park from a bare 80-byte Pokemon (the Box bank's); clears it if it goes */
int nds_transfer34_raw(uint8_t *pk3, nds_save *dst, int dbox, int dslot, int year, int month, int day);

/* ---- names for the screen (xfer34.c): to plain capitals, '?' for what the
 * font lacks; out needs room for the characters plus 1 ---- */
char nds_ascii(uint16_t unicode);
int nds_text3(const uint8_t *gen3, int n, int lang, char *out);
int nds_text4(const uint8_t *gen4, int bytes, char *out);
int nds_text5(const uint8_t *utf16, int bytes, char *out);

#endif
