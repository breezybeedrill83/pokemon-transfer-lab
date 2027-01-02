/* nds.c - Generation 4 and 5 save access. See nds.h. */
#include "nds.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void cpy(uint8_t *d, const uint8_t *s, uint32_t n) { while (n--) *d++ = *s++; }
static void clr(uint8_t *d, uint32_t n) { while (n--) *d++ = 0; }

/* ---- checksums --------------------------------------------------------- */

static uint16_t crc_table[256];

uint16_t nds_crc16(const uint8_t *d, uint32_t n)
{
    uint16_t crc = 0xFFFF;
    if (!crc_table[1]) {                 /* built once: CRC16-CCITT, poly 0x1021 */
        int i, b;
        for (i = 0; i < 256; i++) {
            uint16_t c = (uint16_t)(i << 8);
            for (b = 0; b < 8; b++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
            crc_table[i] = c;
        }
    }
    while (n--) crc = (uint16_t)((crc << 8) ^ crc_table[((crc >> 8) ^ *d++) & 0xFF]);
    return crc;
}

/* ---- layouts ----------------------------------------------------------- */

#define G4_PART   0x40000u
#define G4_MAGIC_INTL   0x20060623u
#define G4_MAGIC_KOREAN 0x20070903u

typedef struct {
    int game; uint32_t gsize, sstart, ssize; int footer; uint32_t trainer;
} g4_layout;

static const g4_layout G4[3] = {
    { NDS_DP,   0xC100, 0xC100, 0x121E0, 0x14, 0x64 },
    { NDS_PT,   0xCF2C, 0xCF2C, 0x121E4, 0x14, 0x68 },
    { NDS_HGSS, 0xF628, 0xF700, 0x12310, 0x10, 0x64 },
};

/* Gen 5: main area size, checksum table location and length */
#define G5_BOX0      0x400u
#define G5_BOXSTRIDE 0x1000u
#define G5_BOXLEN    0xFF0u
#define G5_TRAINER   0x19400u
typedef struct { int game; uint32_t main, table, tablelen; } g5_layout;
static const g5_layout G5[2] = {
    { NDS_BW,   0x24000, 0x23F00, 0x8C },
    { NDS_B2W2, 0x26000, 0x25F00, 0x94 },
};

static int g4_footer_ok(const uint8_t *blk, uint32_t len)
{
    uint32_t size = rd32(blk + len - 0xC), magic = rd32(blk + len - 0x8);
    return size == len && (magic == G4_MAGIC_INTL || magic == G4_MAGIC_KOREAN);
}

/* PKHeX SAV4BlockDetection.CompareCounters: 0 first, 1 second, 2 same */
static int cmp_counter(uint32_t a, uint32_t b)
{
    if (a == 0xFFFFFFFFu && b != 0xFFFFFFFEu) return 1;
    if (b == 0xFFFFFFFFu && a != 0xFFFFFFFEu) return 0;
    if (a > b) return 0;
    if (a < b) return 1;
    return 2;
}

static uint32_t g4_active(const uint8_t *raw, uint32_t begin, uint32_t len)
{
    uint32_t o1 = begin + len - 0x14, o2 = o1 + G4_PART;
    int r = cmp_counter(rd32(raw + o1), rd32(raw + o2));
    if (r == 2) r = cmp_counter(rd32(raw + o1 + 4), rd32(raw + o2 + 4)) == 1 ? 1 : 0;
    return r ? G4_PART : 0;
}

static int g5_table_ok(const uint8_t *raw, const g5_layout *L)
{
    return rd16(raw + L->table + L->tablelen + 0xE) == nds_crc16(raw + L->table, L->tablelen);
}

int nds_open(nds_save *s, uint8_t *raw, uint32_t size)
{
    int i;
    clr((uint8_t *)s, sizeof *s);
    s->raw = raw;
    if (size != NDS_SAVE_SIZE) return NDS_ERR_SIZE;

    for (i = 0; i < 3; i++) {
        const g4_layout *L = &G4[i];
        /* the first save goes to the second partition, so check that one,
         * then the first in case only it was written */
        if (!g4_footer_ok(raw + G4_PART, L->gsize) && !g4_footer_ok(raw, L->gsize)) continue;
        s->game = L->game; s->gen = 4; s->boxes = 18; s->footer = L->footer;
        s->general = g4_active(raw, 0, L->gsize);
        s->general_size = L->gsize;
        s->storage = g4_active(raw, L->sstart, L->ssize) + L->sstart;
        s->storage_size = L->ssize;
        return NDS_OK;
    }
    for (i = 1; i >= 0; i--) {   /* B2W2 first: its table sits past BW's area */
        const g5_layout *L = &G5[i];
        if (!g5_table_ok(raw, L)) continue;
        s->game = L->game; s->gen = 5; s->boxes = 24;
        return NDS_OK;
    }
    return NDS_ERR_NO_SAVE;
}

static uint32_t g4_trainer_off(const nds_save *s)
{
    int i;
    for (i = 0; i < 3; i++) if (G4[i].game == s->game) return G4[i].trainer;
    return 0x64;
}

uint8_t *nds_box_slot(nds_save *s, int box, int slot)
{
    uint32_t off;
    if (box < 0 || box >= s->boxes || slot < 0 || slot >= NDS_BOX_SLOTS) return 0;
    if (s->gen == 4) {
        if (s->game == NDS_HGSS) off = s->storage + (uint32_t)box * 0x1000u;
        else off = s->storage + 4 + (uint32_t)box * 0xFF0u;
    } else {
        off = G5_BOX0 + (uint32_t)box * G5_BOXSTRIDE;
    }
    return s->raw + off + (uint32_t)slot * NDS_PK_SIZE;
}

/* release: an empty slot, as the games leave one */
int nds_release(nds_save *s, int box, int slot)
{
    uint8_t *p = nds_box_slot(s, box, slot);
    nds_mon_info m;
    if (!p) return NDS_X_RANGE;
    nds_mon_decode(p, &m);
    if (!m.present) return NDS_X_EMPTY;
    nds_clear_slot(p);
    s->dirty = 1;
    return NDS_X_OK;
}

uint32_t nds_trainer_id(nds_save *s)
{
    if (s->gen == 4) return rd32(s->raw + s->general + g4_trainer_off(s) + 0x10);
    return rd32(s->raw + G5_TRAINER + 0x14);
}

/* ---- Pokemon data ------------------------------------------------------ */

static const uint8_t POS[24][4] = {
    {0,1,2,3},{0,1,3,2},{0,2,1,3},{0,3,1,2},{0,2,3,1},{0,3,2,1},
    {1,0,2,3},{1,0,3,2},{2,0,1,3},{3,0,1,2},{2,0,3,1},{3,0,2,1},
    {1,2,0,3},{1,3,0,2},{2,1,0,3},{3,1,0,2},{2,3,0,1},{3,2,0,1},
    {1,2,3,0},{1,3,2,0},{2,1,3,0},{3,1,2,0},{2,3,1,0},{3,2,1,0},
};

static void crypt(uint8_t *d, uint32_t n, uint32_t seed)
{
    uint32_t i;
    for (i = 0; i + 1 < n; i += 2) {
        seed = seed * 0x41C64E6Du + 0x6073u;
        d[i] ^= (uint8_t)(seed >> 16);
        d[i + 1] ^= (uint8_t)(seed >> 24);
    }
}

static uint16_t pk_sum(const uint8_t *plain)
{
    uint16_t sum = 0; int i;
    for (i = 8; i < NDS_PK_SIZE; i += 2) sum = (uint16_t)(sum + rd16(plain + i));
    return sum;
}

int nds_decrypt(const uint8_t *in, uint8_t *out)
{
    uint8_t tmp[128];
    uint32_t pid = rd32(in), sv = ((pid >> 13) & 31) % 24;
    int i;
    cpy(tmp, in + 8, 128);
    crypt(tmp, 128, rd16(in + 6));
    cpy(out, in, 8);
    for (i = 0; i < 4; i++) cpy(out + 8 + i * 32, tmp + POS[sv][i] * 32, 32);
    return pk_sum(out) == rd16(out + 6);
}

void nds_encrypt(uint8_t *plain, uint8_t *out)
{
    uint32_t pid = rd32(plain), sv = ((pid >> 13) & 31) % 24;
    uint16_t sum = pk_sum(plain);
    int i;
    wr16(plain + 6, sum);
    cpy(out, plain, 8);
    for (i = 0; i < 4; i++) cpy(out + 8 + POS[sv][i] * 32, plain + 8 + i * 32, 32);
    crypt(out + 8, 128, sum);
}

void nds_clear_slot(uint8_t *pk)
{
    clr(pk, NDS_PK_SIZE);
    crypt(pk + 8, 128, 0);     /* an encrypted blank, as PKHeX writes */
}

void nds_mon_decode(const uint8_t *pk, nds_mon_info *m)
{
    uint8_t p[NDS_PK_SIZE];
    uint32_t iv;
    clr((uint8_t *)m, sizeof *m);
    m->valid = nds_decrypt(pk, p);
    m->species = rd16(p + 0x08);
    m->present = m->species != 0;
    if (!m->present) return;
    m->pid = rd32(p);
    m->item = rd16(p + 0x0A);
    m->otid = rd32(p + 0x0C);
    m->moves[0] = rd16(p + 0x28); m->moves[1] = rd16(p + 0x2A);
    m->moves[2] = rd16(p + 0x2C); m->moves[3] = rd16(p + 0x2E);
    iv = rd32(p + 0x38);
    m->egg = (iv >> 30) & 1;
    m->fateful = p[0x40] & 1;
    m->form = p[0x40] >> 3;
    m->version = p[0x5F];
    if (p[0x04] & 4) m->valid = 0;   /* flagged as a Bad Egg */
}

void nds_box_info(nds_save *s, int box, int slot, nds_mon_info *m)
{
    uint8_t *pk = nds_box_slot(s, box, slot);
    if (!pk) { clr((uint8_t *)m, sizeof *m); return; }
    nds_mon_decode(pk, m);
}

int nds_box_free(nds_save *s, int box)
{
    int i, n = 0; nds_mon_info m;
    for (i = 0; i < NDS_BOX_SLOTS; i++) { nds_box_info(s, box, i, &m); if (!m.present) n++; }
    return n;
}

static int species_ok(const nds_save *s, uint16_t sp)
{
    return sp >= 1 && sp <= (s->gen == 4 ? 493 : 649);
}

int nds_move(nds_save *src, int sbox, int sslot, nds_save *dst, int dbox, int dslot)
{
    uint8_t *from = nds_box_slot(src, sbox, sslot), *to = nds_box_slot(dst, dbox, dslot);
    nds_mon_info m;
    if (!from || !to) return NDS_ERR_RANGE;
    if (src->gen != dst->gen) return NDS_ERR_GEN;
    if (from == to) return NDS_OK;
    nds_mon_decode(from, &m);
    if (!m.present) return NDS_ERR_EMPTY;
    if (!m.valid || !species_ok(dst, m.species)) return NDS_ERR_BAD_MON;
    nds_mon_decode(to, &m);
    if (m.present) return NDS_ERR_OCCUPIED;
    cpy(to, from, NDS_PK_SIZE);
    nds_clear_slot(from);
    src->dirty = dst->dirty = 1;
    return NDS_OK;
}

int nds_move_box(nds_save *src, int sbox, nds_save *dst, int dbox, uint32_t *left)
{
    int i, b = 0, k = 0, moved = 0;
    nds_mon_info m;
    *left = 0;
    if (src->gen != dst->gen) return 0;
    if (sbox < 0 || sbox >= src->boxes || dbox < 0 || dbox >= dst->boxes) return 0;
    if (src == dst && sbox == dbox) return 0;
    for (i = 0; i < NDS_BOX_SLOTS; i++) {
        nds_box_info(src, sbox, i, &m);
        if (!m.present) continue;
        if (!m.valid || !species_ok(dst, m.species)) { *left |= 1u << i; continue; }
        for (; b < dst->boxes; b++, k = 0) {
            int box = (dbox + b) % dst->boxes;
            if (src == dst && box == sbox) continue;
            for (; k < NDS_BOX_SLOTS; k++) {
                nds_mon_info t;
                nds_box_info(dst, box, k, &t);
                if (!t.present) break;
            }
            if (k < NDS_BOX_SLOTS) break;
        }
        if (b >= dst->boxes) { *left |= 1u << i; continue; }
        nds_move(src, sbox, i, dst, (dbox + b) % dst->boxes, k);
        moved++;
    }
    return moved;
}

/* ---- writing ----------------------------------------------------------- */

static void g4_seal(uint8_t *blk, uint32_t len, int footer)
{
    wr16(blk + len - 2, nds_crc16(blk, len - (uint32_t)footer));
}

/* one Gen 5 block: CRC over [off, off+len) to chk and to its mirror */
static void g5_seal(uint8_t *raw, uint32_t off, uint32_t len, uint32_t chk, uint32_t mirror)
{
    uint16_t c = nds_crc16(raw + off, len);
    wr16(raw + chk, c);
    wr16(raw + mirror, c);
}

int nds_commit(nds_save *s)
{
    if (s->gen == 4) {
        /* PKHeX edits the active copies in place and reseals them; the game
         * loads the newer copy by footer counters, which are unchanged */
        g4_seal(s->raw + s->general, s->general_size, s->footer);
        g4_seal(s->raw + s->storage, s->storage_size, s->footer);
    } else if (s->gen == 5) {
        const g5_layout *L = &G5[s->game == NDS_B2W2 ? 1 : 0];
        int b;
        /* boxes 1-24 are blocks 1-24; checksum at block end + 2, mirror in
         * the table at table + 2*block (SaveBlockAccessor5BW/B2W2) */
        for (b = 1; b <= 24; b++) {
            uint32_t off = G5_BOX0 + (uint32_t)(b - 1) * G5_BOXSTRIDE;
            g5_seal(s->raw, off, G5_BOXLEN, off + G5_BOXLEN + 2, L->table + 2u * (uint32_t)b);
        }
        /* the bag (block 25), for the item PC */
        if (s->game == NDS_B2W2) g5_seal(s->raw, 0x18400, 0x9EC, 0x18DEE, L->table + 0x32);
        else g5_seal(s->raw, 0x18400, 0x9C0, 0x18DC2, L->table + 0x32);
        /* the Pokedex (block 55 in BW, 54 in B2W2), for evolutions */
        if (s->game == NDS_B2W2) g5_seal(s->raw, 0x21400, 0x4DC, 0x218DE, L->table + 0x6C);
        else g5_seal(s->raw, 0x21600, 0x4D4, 0x21AD6, L->table + 0x6E);
        /* badges and money (block 52), for the Mart */
        if (s->game == NDS_B2W2) g5_seal(s->raw, 0x21100, 0xF0, 0x211F2, L->table + 0x68);
        else g5_seal(s->raw, 0x21200, 0xEC, 0x212EE, L->table + 0x68);
        /* the table itself: CRC over its length, stored after it */
        {
            uint32_t chk = L->table + L->tablelen + 0xE;
            g5_seal(s->raw, L->table, L->tablelen, chk, chk);
        }
    } else return NDS_ERR_NO_SAVE;
    s->dirty = 0;
    return NDS_OK;
}
