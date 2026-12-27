/* box12.c - the Gen 1 and Gen 2 Boxes (see box12.h) */
#include "box12.h"

static void cpy(uint8_t *d, const uint8_t *s, uint32_t n) { while (n--) *d++ = *s++; }
static void clr(uint8_t *d, uint32_t n) { while (n--) *d++ = 0; }
static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static const uint8_t MAGIC[8] = { 'P', 'T', 'L', 'B', 'O', 'X', 'G', 0 };

static uint32_t fnv(const uint8_t *bank)
{
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < BOX12_FILE_SIZE; i++) {
        uint8_t b = (i >= 28 && i < 32) ? 0 : bank[i];
        h = (h ^ b) * 16777619u;
    }
    return h;
}

static uint8_t *slot_at(uint8_t *bank, int box, int slot)
{
    if (box < 0 || box >= BOX12_BOXES || slot < 0 || slot >= BOX12_SLOTS) return 0;
    return bank + BOX12_HEADER + (uint32_t)(box * BOX12_SLOTS + slot) * BOX12_SLOT_SIZE;
}

void box12_init(uint8_t *bank, int gen)
{
    clr(bank, BOX12_FILE_SIZE);
    cpy(bank, MAGIC, 8);
    bank[8] = 1; bank[9] = 0;
    bank[10] = (uint8_t)gen;
    box12_seal(bank);
}

void box12_seal(uint8_t *bank) { wr32(bank + 28, fnv(bank)); }

int box12_check(const uint8_t *bank, int gen)
{
    for (int i = 0; i < 8; i++) if (bank[i] != MAGIC[i]) return BOX12_ERR_FILE;
    if (bank[8] != 1 || bank[9] != 0) return BOX12_ERR_FILE;
    if (bank[10] != gen) return BOX12_ERR_GEN;
    if (rd32(bank + 28) != fnv(bank)) return BOX12_ERR_FILE;
    return BOX12_OK;
}

int box12_gen(const uint8_t *bank) { return bank[10]; }
uint32_t box12_deposits(const uint8_t *bank) { return rd32(bank + 12); }

int box12_get(const uint8_t *bank, int box, int slot, gb_mon *m)
{
    const uint8_t *p = slot_at((uint8_t *)bank, box, slot);
    if (!p || p[0] != 1) return 0;
    m->list_species = p[1];
    cpy(m->data, p + 2, 33);
    cpy(m->ot, p + 35, GB_NAME);
    cpy(m->nick, p + 46, GB_NAME);
    return 1;
}

int box12_put(uint8_t *bank, int box, int slot, const gb_mon *m)
{
    uint8_t *p = slot_at(bank, box, slot);
    if (!p) return BOX12_ERR_RANGE;
    if (p[0] == 1) return BOX12_ERR_FULL;
    clr(p, BOX12_SLOT_SIZE);
    p[0] = 1;
    p[1] = m->list_species;
    cpy(p + 2, m->data, 33);
    cpy(p + 35, m->ot, GB_NAME);
    cpy(p + 46, m->nick, GB_NAME);
    return BOX12_OK;
}

int box12_clear(uint8_t *bank, int box, int slot)
{
    uint8_t *p = slot_at(bank, box, slot);
    if (!p) return BOX12_ERR_RANGE;
    if (p[0] != 1) return BOX12_ERR_EMPTY;
    clr(p, BOX12_SLOT_SIZE);
    return BOX12_OK;
}

int box12_first_free(const uint8_t *bank, int box)
{
    for (int i = 0; i < BOX12_SLOTS; i++) {
        const uint8_t *p = slot_at((uint8_t *)bank, box, i);
        if (!p) return -1;
        if (p[0] != 1) return i;
    }
    return -1;
}

int box12_count(const uint8_t *bank, int box)
{
    int n = 0;
    for (int i = 0; i < BOX12_SLOTS; i++) { const uint8_t *p = slot_at((uint8_t *)bank, box, i); if (p && p[0] == 1) n++; }
    return n;
}

int box12_deposit(uint8_t *bank, int dbox, gb_save *s, int sbox, int sslot)
{
    gb_mon m;
    int r, at;
    if (s->gen != box12_gen(bank)) return BOX12_ERR_GEN;
    if ((r = gb_get(s, sbox, sslot, &m)) != GB_OK) return r;
    if ((at = box12_first_free(bank, dbox)) < 0) return BOX12_ERR_FULL;
    if ((r = box12_put(bank, dbox, at, &m)) != BOX12_OK) return r;
    if ((r = gb_release(s, sbox, sslot)) != GB_OK) { box12_clear(bank, dbox, at); return r; }
    wr32(bank + 12, rd32(bank + 12) + 1);
    return BOX12_OK;
}

int box12_withdraw(uint8_t *bank, int sbox, int sslot, gb_save *s, int dbox)
{
    gb_mon m;
    int r;
    if (s->gen != box12_gen(bank)) return BOX12_ERR_GEN;
    if (!box12_get(bank, sbox, sslot, &m)) return BOX12_ERR_EMPTY;
    if ((r = gb_add(s, dbox, &m)) != GB_OK) return r;
    box12_clear(bank, sbox, sslot);
    return BOX12_OK;
}
