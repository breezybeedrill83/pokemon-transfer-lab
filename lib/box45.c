/* box45.c - the Gen 4 and Gen 5 Boxes (see box45.h) */
#include "box45.h"

static void cpy(uint8_t *d, const uint8_t *s, uint32_t n) { while (n--) *d++ = *s++; }
static void clr(uint8_t *d, uint32_t n) { while (n--) *d++ = 0; }
static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static const uint8_t MAGIC[8] = { 'P', 'T', 'L', 'B', 'O', 'X', 'N', 0 };

static uint32_t fnv(const uint8_t *bank)
{
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < BOX45_FILE_SIZE; i++) {
        uint8_t b = (i >= 28 && i < 32) ? 0 : bank[i];
        h = (h ^ b) * 16777619u;
    }
    return h;
}

static uint8_t *slot_at(const uint8_t *bank, int box, int slot)
{
    if (box < 0 || box >= BOX45_BOXES || slot < 0 || slot >= BOX45_SLOTS) return 0;
    return (uint8_t *)bank + BOX45_HEADER + (uint32_t)(box * BOX45_SLOTS + slot) * BOX45_SLOT_SIZE;
}

void box45_init(uint8_t *bank, int gen)
{
    clr(bank, BOX45_FILE_SIZE);
    cpy(bank, MAGIC, 8);
    bank[8] = 1; bank[9] = 0;
    bank[10] = (uint8_t)gen;
    box45_seal(bank);
}

void box45_seal(uint8_t *bank) { wr32(bank + 28, fnv(bank)); }

int box45_check(const uint8_t *bank, int gen)
{
    for (int i = 0; i < 8; i++) if (bank[i] != MAGIC[i]) return BOX45_ERR_FILE;
    if (bank[8] != 1 || bank[9] != 0) return BOX45_ERR_FILE;
    if (bank[10] != gen) return BOX45_ERR_GEN;
    if (rd32(bank + 28) != fnv(bank)) return BOX45_ERR_FILE;
    return BOX45_OK;
}

int box45_gen(const uint8_t *bank) { return bank[10]; }
uint32_t box45_deposits(const uint8_t *bank) { return rd32(bank + 12); }

uint8_t *box45_slot(uint8_t *bank, int box, int slot)
{
    uint8_t *p = slot_at(bank, box, slot);
    return p && p[0] == 1 ? p + 4 : 0;
}

int box45_put(uint8_t *bank, int box, int slot, const uint8_t *pk)
{
    uint8_t *p = slot_at(bank, box, slot);
    if (!p) return BOX45_ERR_RANGE;
    if (p[0] == 1) return BOX45_ERR_FULL;
    clr(p, BOX45_SLOT_SIZE);
    p[0] = 1;
    cpy(p + 4, pk, NDS_PK_SIZE);
    return BOX45_OK;
}

int box45_clear(uint8_t *bank, int box, int slot)
{
    uint8_t *p = slot_at(bank, box, slot);
    if (!p) return BOX45_ERR_RANGE;
    if (p[0] != 1) return BOX45_ERR_EMPTY;
    clr(p, BOX45_SLOT_SIZE);
    return BOX45_OK;
}

int box45_first_free(const uint8_t *bank, int box)
{
    for (int i = 0; i < BOX45_SLOTS; i++) { uint8_t *p = slot_at(bank, box, i); if (p && p[0] != 1) return i; }
    return -1;
}

int box45_count(const uint8_t *bank, int box)
{
    int n = 0;
    for (int i = 0; i < BOX45_SLOTS; i++) { uint8_t *p = slot_at(bank, box, i); if (p && p[0] == 1) n++; }
    return n;
}

void box45_info(const uint8_t *bank, int box, int slot, nds_mon_info *m)
{
    uint8_t *pk = box45_slot((uint8_t *)bank, box, slot);
    if (!pk) { clr((uint8_t *)m, sizeof *m); return; }
    nds_mon_decode(pk, m);
}

static void count_deposit(uint8_t *bank) { wr32(bank + 12, rd32(bank + 12) + 1); }

int box45_deposit(uint8_t *bank, int dbox, int dslot, nds_save *s, int sbox, int sslot)
{
    uint8_t *from = nds_box_slot(s, sbox, sslot);
    nds_mon_info m;
    if (!from || !slot_at(bank, dbox, dslot)) return BOX45_ERR_RANGE;
    if (s->gen != bank[10]) return BOX45_ERR_GEN;
    if (box45_slot(bank, dbox, dslot)) return BOX45_ERR_FULL;
    nds_mon_decode(from, &m);
    if (!m.present) return BOX45_ERR_EMPTY;
    if (!m.valid) return BOX45_ERR_BAD;
    box45_put(bank, dbox, dslot, from);
    nds_clear_slot(from);
    s->dirty = 1;
    count_deposit(bank);
    return BOX45_OK;
}

int box45_withdraw(uint8_t *bank, int sbox, int sslot, nds_save *s, int dbox, int dslot)
{
    uint8_t *from = box45_slot(bank, sbox, sslot), *to = nds_box_slot(s, dbox, dslot);
    nds_mon_info m;
    if (!to) return BOX45_ERR_RANGE;
    if (!from) return BOX45_ERR_EMPTY;
    if (s->gen != bank[10]) return BOX45_ERR_GEN;
    nds_mon_decode(to, &m);
    if (m.present) return BOX45_ERR_FULL;
    nds_mon_decode(from, &m);
    if (!m.valid) return BOX45_ERR_BAD;
    if (s->gen == 4 && m.species > 493) return BOX45_ERR_BAD;
    cpy(to, from, NDS_PK_SIZE);
    box45_clear(bank, sbox, sslot);
    s->dirty = 1;
    return BOX45_OK;
}

int box45_palpark(uint8_t *bank, int dbox, int dslot, uint8_t *pk3, int year, int month, int day)
{
    uint8_t pk4[NDS_PK_SIZE];
    if (bank[10] != 4) return NDS_X_GEN;
    if (!slot_at(bank, dbox, dslot)) return NDS_X_RANGE;
    if (box45_slot(bank, dbox, dslot)) return NDS_X_OCCUPIED;
    int r = nds_pk3_to_pk4(pk3, pk4, year, month, day);
    if (r != NDS_X_OK) return r;
    box45_put(bank, dbox, dslot, pk4);
    count_deposit(bank);
    return NDS_X_OK;                 /* the caller clears the Gen 3 slot */
}

int box45_poketransfer(uint8_t *bank, int sbox, int sslot, nds_save *s, int dbox, int dslot,
                       int year, int month, int day)
{
    uint8_t *from = box45_slot(bank, sbox, sslot), *to = nds_box_slot(s, dbox, dslot);
    nds_mon_info m;
    if (!to) return NDS_X_RANGE;
    if (!from) return NDS_X_EMPTY;
    if (bank[10] != 4 || s->gen != 5) return NDS_X_GEN;
    nds_mon_decode(to, &m);
    if (m.present) return NDS_X_OCCUPIED;
    int r = nds_pk4_to_pk5(from, to, year, month, day);
    if (r != NDS_X_OK) return r;
    box45_clear(bank, sbox, sslot);
    s->dirty = 1;
    return NDS_X_OK;
}
