/* g3.c - Generation 3 save access. See g3.h. */
#include "g3.h"

/* ---- small helpers (no libc) ------------------------------------------ */

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void cpy(uint8_t *d, const uint8_t *s, uint32_t n) { while (n--) *d++ = *s++; }
static void clr(uint8_t *d, uint32_t n) { while (n--) *d++ = 0; }

/* Sector footer fields (struct SaveSector) */
#define F_ID       0xFF4
#define F_CHECKSUM 0xFF6
#define F_SIG      0xFF8
#define F_COUNTER  0xFFC

/* CalculateChecksum in src/save.c: 32-bit sum of words, folded to 16 bits. */
static uint16_t sector_sum(const uint8_t *d, uint32_t size)
{
    uint32_t sum = 0, i;
    for (i = 0; i + 4 <= size; i += 4) sum += rd32(d + i);
    return (uint16_t)((sum >> 16) + sum);
}

/* Bytes of PokemonStorage held by storage sector id (5..13). */
static uint32_t storage_chunk(int id)
{
    uint32_t off = (uint32_t)(id - G3_STORAGE_FIRST) * G3_SECTOR_DATA;
    uint32_t left = G3_STORAGE_SIZE - off;
    return left < G3_SECTOR_DATA ? left : G3_SECTOR_DATA;
}

/* A slot is complete when all 14 ids are present with good signature and
 * checksum. The game sums over the size of the block in the sector; the bytes
 * after it are zero, so summing all 0xF80 bytes gives the same result (this is
 * also what PKHeX does). */
static int slot_ok(const uint8_t *raw, int slot, uint8_t *phys, uint32_t *counter)
{
    uint32_t seen = 0;
    int i;
    for (i = 0; i < G3_SECTORS_SLOT; i++) {
        const uint8_t *sec = raw + ((uint32_t)(slot * G3_SECTORS_SLOT + i)) * G3_SECTOR_SIZE;
        uint16_t id = rd16(sec + F_ID);
        if (rd32(sec + F_SIG) != G3_SIGNATURE || id >= G3_SECTORS_SLOT) return 0;
        if (rd16(sec + F_CHECKSUM) != sector_sum(sec, G3_SECTOR_DATA)) return 0;
        if (seen & (1u << id)) return 0;
        seen |= 1u << id;
        if (phys) phys[id] = (uint8_t)i;
        if (counter) *counter = rd32(sec + F_COUNTER);
    }
    return seen == (1u << G3_SECTORS_SLOT) - 1;
}

/* Which slot the game would load (GetSaveValidStatus). */
static int pick_slot(const uint8_t *raw, uint32_t *counter_out)
{
    uint32_t c0 = 0, c1 = 0;
    int ok0 = slot_ok(raw, 0, 0, &c0);
    int ok1 = slot_ok(raw, 1, 0, &c1);
    if (ok0 && ok1) {
        int newer1;
        if ((c0 == 0xFFFFFFFFu && c1 == 0) || (c0 == 0 && c1 == 0xFFFFFFFFu))
            newer1 = (uint32_t)(c0 + 1) < (uint32_t)(c1 + 1);
        else
            newer1 = c0 < c1;
        *counter_out = newer1 ? c1 : c0;
        return newer1 ? 1 : 0;
    }
    if (ok0) { *counter_out = c0; return 0; }
    if (ok1) { *counter_out = c1; return 1; }
    return -1;
}

int g3_verify(const uint8_t *raw, int *active, uint32_t *counter)
{
    uint32_t c = 0;
    int n = slot_ok(raw, 0, 0, 0) + slot_ok(raw, 1, 0, 0);
    int a = pick_slot(raw, &c);
    if (active) *active = a;
    if (counter) *counter = c;
    return n;
}

/* Game from sector 0 (SaveBlock2). Its block is 0x890 (RS), 0xF24 (FRLG) or
 * 0xF2C (E) bytes; the smallest size whose checksum matches is the game's. */
static int detect_game(const uint8_t *sec0)
{
    /* SaveBlock2 offset 0xAC: FireRed/LeafGreen keep a fixed 1 there, Emerald
     * its encryption key, Ruby/Sapphire Battle Tower data (often 0). Ruby and
     * Sapphire's block ends at 0x890; Emerald's has data after it. (Same test
     * as PKHeX's SaveUtil.GetVersionG3SAV.) */
    uint32_t v = rd32(sec0 + 0xAC), i;
    if (v == 1) return G3_FRLG;
    if (v == 0) return G3_RS;
    for (i = 0x890; i < 0xF2C; i++) if (sec0[i]) return G3_E;
    return G3_RS;
}

static uint8_t *sector_ptr(g3_save *s, int slot, int id)
{
    return s->raw + ((uint32_t)(slot * G3_SECTORS_SLOT + s->phys[id])) * G3_SECTOR_SIZE;
}

uint8_t *g3_section(g3_save *s, int id) { return sector_ptr(s, s->slot, id); }
void g3_touch(g3_save *s, int id) { s->touched |= 1u << id; s->dirty = 1; }

int g3_open(g3_save *s, uint8_t *raw, uint32_t size)
{
    int id;
    if (size < G3_SAVE_SIZE) return G3_ERR_SIZE;
    s->raw = raw;
    s->dirty = 0;
    s->touched = 0;
    s->slot = pick_slot(raw, &s->counter);
    if (s->slot < 0) return G3_ERR_NO_SLOT;
    slot_ok(raw, s->slot, s->phys, 0);
    s->game = detect_game(sector_ptr(s, s->slot, 0));
    for (id = G3_STORAGE_FIRST; id < G3_SECTORS_SLOT; id++)
        cpy(s->storage + (uint32_t)(id - G3_STORAGE_FIRST) * G3_SECTOR_DATA,
            sector_ptr(s, s->slot, id), storage_chunk(id));
    return G3_OK;
}

/* ---- Pokemon data ------------------------------------------------------ */

/* GetSubstruct in src/pokemon.c: for pid % 24, the position of substructs
 * 0 (growth), 1 (attacks), 2 (EVs), 3 (misc) in the 48 secure bytes. */
static const uint8_t sub_pos[24][4] = {
    {0,1,2,3},{0,1,3,2},{0,2,1,3},{0,3,1,2},{0,2,3,1},{0,3,2,1},
    {1,0,2,3},{1,0,3,2},{2,0,1,3},{3,0,1,2},{2,0,3,1},{3,0,2,1},
    {1,2,0,3},{1,3,0,2},{2,1,0,3},{3,1,0,2},{2,3,0,1},{3,2,0,1},
    {1,2,3,0},{1,3,2,0},{2,1,3,0},{3,1,2,0},{2,3,1,0},{3,2,1,0},
};

#define PK_PID      0x00
#define PK_OTID     0x04
#define PK_NICK     0x08
#define PK_LANG     0x12
#define PK_FLAGS    0x13   /* bit0 isBadEgg, bit1 hasSpecies, bit2 isEgg */
#define PK_CHECKSUM 0x1C
#define PK_SECURE   0x20

static void decrypt48(const uint8_t *pk3, uint8_t *out)
{
    uint32_t key = rd32(pk3 + PK_PID) ^ rd32(pk3 + PK_OTID);
    int i;
    for (i = 0; i < 48; i += 4) wr32(out + i, rd32(pk3 + PK_SECURE + i) ^ key);
}

void g3_mon_decode(const uint8_t *pk3, g3_mon_info *m)
{
    uint8_t d[48];
    const uint8_t *g, *a, *misc;
    uint32_t pid = rd32(pk3 + PK_PID);
    uint16_t sum = 0;
    int i;

    clr((uint8_t *)m, sizeof *m);
    decrypt48(pk3, d);
    for (i = 0; i < 48; i += 2) sum = (uint16_t)(sum + rd16(d + i));
    g    = d + 12 * sub_pos[pid % 24][0];
    a    = d + 12 * sub_pos[pid % 24][1];
    misc = d + 12 * sub_pos[pid % 24][3];

    m->pid = pid;
    m->otid = rd32(pk3 + PK_OTID);
    m->valid = sum == rd16(pk3 + PK_CHECKSUM);
    m->species = rd16(g + 0);
    m->item = rd16(g + 2);
    for (i = 0; i < 4; i++) m->moves[i] = rd16(a + 2 * i);
    cpy(m->nickname, pk3 + PK_NICK, 10);
    m->language = pk3[PK_LANG];
    /* isEgg lives in the IV word of substruct 3, bit 30 */
    m->egg = (rd32(misc + 4) >> 30) & 1;

    if (!m->valid) {
        /* The game treats a failed checksum as a Bad Egg, unless the slot is
         * blank (all zero), which it reads as species 0. */
        int blank = 1;
        for (i = 0; i < G3_PK3_SIZE; i++) if (pk3[i]) { blank = 0; break; }
        m->present = !blank;
        if (!blank) { m->species = G3_SPECIES_EGG; m->egg = 1; }
        return;
    }
    if (pk3[PK_FLAGS] & 1) m->egg = 1, m->species = G3_SPECIES_EGG;  /* bad egg flag */
    m->present = m->species != 0;
}

void g3_mon_evs(const uint8_t *pk3, uint8_t ev[6])
{
    uint8_t d[48];
    decrypt48(pk3, d);
    cpy(ev, d + 12 * sub_pos[rd32(pk3 + PK_PID) % 24][2], 6);
}

int g3_real_species(uint16_t sp)
{
    /* 1..251, the Hoenn block 277..411, and Egg. 252..276 are unused
     * placeholders (the old Unown letters); anything else is glitch data. */
    return (sp >= 1 && sp <= 251) || (sp >= 277 && sp <= G3_SPECIES_EGG);
}

uint8_t *g3_box_slot(g3_save *s, int box, int slot)
{
    if (box < 0 || box >= G3_BOXES || slot < 0 || slot >= G3_BOX_SLOTS) return 0;
    return s->storage + 4 + ((uint32_t)(box * G3_BOX_SLOTS + slot)) * G3_PK3_SIZE;
}

void g3_box_info(g3_save *s, int box, int slot, g3_mon_info *out)
{
    uint8_t *p = g3_box_slot(s, box, slot);
    if (!p) { clr((uint8_t *)out, sizeof *out); return; }
    g3_mon_decode(p, out);
}

const uint8_t *g3_box_name(g3_save *s, int box)
{
    if (box < 0 || box >= G3_BOXES) return 0;
    return s->storage + 0x8344 + (uint32_t)box * 9;
}

int g3_box_free(g3_save *s, int box)
{
    int i, n = 0;
    g3_mon_info m;
    for (i = 0; i < G3_BOX_SLOTS; i++) {
        g3_box_info(s, box, i, &m);
        if (!m.present) n++;
    }
    return n;
}

int g3_move(g3_save *src, int sbox, int sslot, g3_save *dst, int dbox, int dslot)
{
    uint8_t *from = g3_box_slot(src, sbox, sslot);
    uint8_t *to = g3_box_slot(dst, dbox, dslot);
    g3_mon_info m;
    if (!from || !to) return G3_ERR_RANGE;
    if (from == to) return G3_OK;
    g3_mon_decode(from, &m);
    if (!m.present) return G3_ERR_EMPTY;
    if (!m.valid || !g3_real_species(m.species)) return G3_ERR_BAD_MON;
    g3_mon_decode(to, &m);
    if (m.present) return G3_ERR_OCCUPIED;
    cpy(to, from, G3_PK3_SIZE);
    clr(from, G3_PK3_SIZE);           /* ZeroBoxMonData */
    src->dirty = dst->dirty = 1;
    return G3_OK;
}

/* release: the slot emptied as the game does (ZeroBoxMonData) */
int g3_release(g3_save *s, int box, int slot)
{
    uint8_t *p = g3_box_slot(s, box, slot);
    g3_mon_info m;
    if (!p) return G3_ERR_RANGE;
    g3_mon_decode(p, &m);
    if (!m.present) return G3_ERR_EMPTY;
    clr(p, G3_PK3_SIZE);
    s->dirty = 1;
    return G3_OK;
}

/* ---- writing ----------------------------------------------------------- */

int g3_commit(g3_save *s)
{
    int newslot = s->slot ^ 1, i;
    uint32_t counter = s->counter + 1;

    /* Copy the active slot into the other one, sector by sector, keeping the
     * physical order (the game finds sectors by id, so any order loads). */
    for (i = 0; i < G3_SECTORS_SLOT; i++) {
        uint8_t *from = s->raw + ((uint32_t)(s->slot * G3_SECTORS_SLOT + i)) * G3_SECTOR_SIZE;
        uint8_t *to = s->raw + ((uint32_t)(newslot * G3_SECTORS_SLOT + i)) * G3_SECTOR_SIZE;
        uint16_t id = rd16(from + F_ID);
        cpy(to, from, G3_SECTOR_SIZE);
        if (id >= G3_STORAGE_FIRST) {
            uint32_t n = storage_chunk(id);
            cpy(to, s->storage + (uint32_t)(id - G3_STORAGE_FIRST) * G3_SECTOR_DATA, n);
            clr(to + n, G3_SECTOR_DATA - n);
            wr16(to + F_CHECKSUM, sector_sum(to, G3_SECTOR_DATA));
        } else if (s->touched & (1u << id)) {
            wr16(to + F_CHECKSUM, sector_sum(to, G3_SECTOR_DATA));
        }
        wr32(to + F_COUNTER, counter);
    }
    s->slot = newslot;
    s->counter = counter;
    s->dirty = 0;
    s->touched = 0;
    return G3_OK;
}

int g3_move_box(g3_save *src, int sbox, g3_save *dst, int dbox, uint32_t *left)
{
    int i, b = 0, k = 0, moved = 0;
    g3_mon_info m;
    *left = 0;
    if (sbox < 0 || sbox >= G3_BOXES || dbox < 0 || dbox >= G3_BOXES) return 0;
    if (src == dst && sbox == dbox) return 0;
    for (i = 0; i < G3_BOX_SLOTS; i++) {
        g3_box_info(src, sbox, i, &m);
        if (!m.present) continue;
        if (!m.valid || !g3_real_species(m.species)) { *left |= 1u << i; continue; }
        /* find the next free destination slot */
        for (; b < G3_BOXES; b++, k = 0) {
            int box = (dbox + b) % G3_BOXES;
            if (src == dst && box == sbox) continue;
            for (; k < G3_BOX_SLOTS; k++) {
                g3_mon_info t;
                g3_box_info(dst, box, k, &t);
                if (!t.present) break;
            }
            if (k < G3_BOX_SLOTS) break;
        }
        if (b >= G3_BOXES) { *left |= 1u << i; continue; }
        g3_move(src, sbox, i, dst, (dbox + b) % G3_BOXES, k);
        moved++;
    }
    return moved;
}

void g3_trainer(g3_save *s, uint8_t name[8], int *gender, uint32_t *otid)
{
    const uint8_t *sb2 = sector_ptr(s, s->slot, 0);
    cpy(name, sb2 + 0x00, 7);
    name[7] = 0xFF;
    *gender = sb2[0x08] & 1;
    *otid = rd32(sb2 + 0x0A);
}

int g3_version_guess(const g3_save *s)
{
    switch (s->game) {
    case G3_RS: return 2;      /* Ruby */
    case G3_E: return 3;
    case G3_FRLG: return 4;    /* FireRed */
    default: return 3;
    }
}
