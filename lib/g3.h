/* g3.h - Generation 3 (Ruby, Sapphire, Emerald, FireRed, LeafGreen) save access
 * for the Pokemon Lab trading tool.
 *
 * Written for a small soft CPU: no heap, no libc, no stdio. The caller owns all
 * buffers. A save is the 128 KiB flash image (0x20000 bytes).
 *
 * Layout reference: pret/pokeemerald include/save.h, src/save.c, src/pokemon.c.
 */
#ifndef G3_H
#define G3_H

#include <stdint.h>

#define G3_SAVE_SIZE      0x20000u
#define G3_SECTOR_SIZE    0x1000u
#define G3_SECTOR_DATA    0xF80u      /* 3968 bytes of data per sector */
#define G3_SECTORS_SLOT   14
#define G3_SIGNATURE      0x08012025u

#define G3_BOXES          14
#define G3_BOX_SLOTS      30
#define G3_PK3_SIZE       80          /* a boxed Pokemon */
#define G3_STORAGE_SIZE   0x83D0u     /* struct PokemonStorage */
#define G3_STORAGE_FIRST  5           /* sector ids 5..13 */

#define G3_SPECIES_EGG    412         /* internal species index of an Egg */

enum g3_game { G3_UNKNOWN = 0, G3_RS, G3_E, G3_FRLG };

enum g3_err {
    G3_OK = 0,
    G3_ERR_SIZE,        /* not a 128 KiB image */
    G3_ERR_NO_SLOT,     /* neither save slot is complete and valid */
    G3_ERR_RANGE,       /* box or slot out of range */
    G3_ERR_EMPTY,       /* source slot holds no Pokemon */
    G3_ERR_OCCUPIED,    /* destination slot is not empty */
    G3_ERR_BAD_MON      /* Pokemon data fails its checksum (a Bad Egg) */
};

typedef struct {
    uint8_t  *raw;                       /* the caller's 128 KiB image */
    int       game;                      /* enum g3_game */
    int       slot;                      /* active save slot, 0 or 1 */
    uint32_t  counter;                   /* save counter of the active slot */
    uint8_t   phys[G3_SECTORS_SLOT];     /* sector id -> physical index in slot */
    uint8_t   storage[G3_STORAGE_SIZE];  /* assembled PC storage */
    int       dirty;                     /* storage changed since open */
    uint32_t  touched;                   /* other sections changed (bit per id) */
} g3_save;

/* What the tool needs to know about one boxed Pokemon. */
typedef struct {
    int      present;        /* slot holds a Pokemon */
    int      valid;          /* data checksum matches */
    int      egg;
    uint16_t species;        /* internal index (1..411, 412 = Egg) */
    uint16_t item;
    uint16_t moves[4];
    uint32_t pid, otid;
    uint8_t  nickname[10];   /* game charset, 0xFF terminated */
    uint8_t  language;
} g3_mon_info;

/* Open an image. Reads the newer complete slot and assembles the PC storage. */
int  g3_open(g3_save *s, uint8_t *raw, uint32_t size);

/* Pointer to the 80 stored (encrypted) bytes of a box slot. box 0..13, slot 0..29. */
uint8_t *g3_box_slot(g3_save *s, int box, int slot);

/* Decode a stored 80-byte Pokemon without changing it. */
void g3_mon_decode(const uint8_t *pk3, g3_mon_info *out);

/* its six EVs, in the game's order (HP, Attack, Defense, Speed, Sp. Atk, Sp. Def) */
void g3_mon_evs(const uint8_t *pk3, uint8_t ev[6]);

/* True for a species a real Pokemon (or Egg) can have. Others are glitch data
 * and are never moved. */
int  g3_real_species(uint16_t species);

/* Decode by position. */
void g3_box_info(g3_save *s, int box, int slot, g3_mon_info *out);

/* Box name (game charset, 0xFF terminated, up to 9 bytes). */
const uint8_t *g3_box_name(g3_save *s, int box);

/* Move one Pokemon from (src,sbox,sslot) to an empty (dst,dbox,dslot).
 * src and dst may be the same save. Within Gen 3 the stored bytes are moved as
 * they are: the encryption key comes from the Pokemon's own PID and OT ID. */
int  g3_move(g3_save *src, int sbox, int sslot, g3_save *dst, int dbox, int dslot);
/* Release (delete) the Pokemon in a box slot. */
int  g3_release(g3_save *s, int box, int slot);

/* Move every Pokemon of box sbox in src into dst, starting with the free
 * slots of dbox and going on into the following boxes (wrapping round to box
 * 0, never past dbox again). Pokemon that cannot move (Bad Eggs, glitch data) or that find
 * no room stay where they are; their source slots are set in *left (bit n =
 * slot n). Returns the number moved. src and dst may be the same save, but not
 * with sbox == dbox. */
int  g3_move_box(g3_save *src, int sbox, g3_save *dst, int dbox, uint32_t *left);

/* Number of free slots in a box. */
int  g3_box_free(g3_save *s, int box);

/* The save's trainer: name (game charset, 7 bytes + 0xFF), gender (0 male,
 * 1 female) and 32-bit trainer ID (TID low 16 bits, SID high 16 bits). Read
 * from SaveBlock2 (sector id 0). */
void g3_trainer(g3_save *s, uint8_t name[8], int *gender, uint32_t *otid);

/* Game version number as the games store it in a Pokemon's origin (1 Sapphire,
 * 2 Ruby, 3 Emerald, 4 FireRed, 5 LeafGreen), from the save type alone. Ruby
 * and Sapphire, and FireRed and LeafGreen, can't be told apart from the save;
 * the core passes the ROM's game code instead where it has one. */
int  g3_version_guess(const g3_save *s);

/* Write the storage back as a new save in the other slot, with counter + 1,
 * the way the game saves. The older slot is left as it was, as a fallback.
 * Sectors other than the PC storage are copied unchanged. */
int  g3_commit(g3_save *s);

/* the data of section id (0..4: SaveBlock2, SaveBlock1 parts) in the active
 * slot; call g3_touch after changing it so its checksum is redone */
uint8_t *g3_section(g3_save *s, int id);
void     g3_touch(g3_save *s, int id);

/* Checks a whole image the way the game does at boot: returns the number of
 * complete valid slots (0, 1 or 2) and the active slot in *active. */
int  g3_verify(const uint8_t *raw, int *active, uint32_t *counter);

#endif
