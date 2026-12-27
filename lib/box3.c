/* box3.c - the Gen 3 Box. See box3.h. */
#include "box3.h"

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

static const uint8_t MAGIC[8] = { 'P', 'T', 'L', 'B', 'O', 'X', '3', 0 };

/* ---- rewards ------------------------------------------------------------ */

/* Pokemon Box Ruby & Sapphire's bonus Eggs. Data as PKHeX's EncountersWC3.cs
 * ("Pokemon Box -- Recipient") and the Eggs in Project Pokemon's
 * EventsGallery: level 5, OT AZUSA (female), Poke Ball, met location 255. */
const box3_reward box3_rewards[BOX3_REWARDS] = {
    { 358,    1 },   /* Swablu    (internal 358, national 333) */
    { 288,  100 },   /* Zigzagoon (internal 288, national 263) */
    { 315,  500 },   /* Skitty    (internal 315, national 300) */
    { 172, 1499 },   /* Pichu */
};

static const struct {
    uint16_t moves[4];
    uint8_t  pp[4];
    uint32_t exp;          /* experience at level 5 for its growth rate */
    uint8_t  egg_cycles;   /* kept in the friendship byte while an Egg */
} EGG[BOX3_REWARDS] = {
    { {  64,  45, 206,   0 }, { 35, 40, 40,  0 }, 237, 20 },  /* Peck, Growl, False Swipe */
    { {  33,  45,  39, 245 }, { 35, 40, 30,  5 }, 125, 15 },  /* Tackle, Growl, Tail Whip, ExtremeSpeed */
    { {  45,  33,  39,   6 }, { 40, 35, 30, 20 }, 100, 15 },  /* Growl, Tackle, Tail Whip, Pay Day */
    { {  84, 204,  57,   0 }, { 30, 20, 15,  0 }, 125, 10 },  /* ThunderShock, Charm, Surf */
};

/* Japanese charset: AZUSA (full width), and the Egg name タマゴ */
static const uint8_t OT_AZUSA[7] = { 0xBB, 0xD4, 0xCF, 0xCD, 0xBB, 0xFF, 0xFF };
static const uint8_t EGG_NAME[10] = { 0x60, 0x6F, 0x8B, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

/* Same order table as g3.c (GetSubstruct): position of growth, attacks, EVs,
 * misc for pid % 24 */
static const uint8_t sub_pos[24][4] = {
    {0,1,2,3},{0,1,3,2},{0,2,1,3},{0,3,1,2},{0,2,3,1},{0,3,2,1},
    {1,0,2,3},{1,0,3,2},{2,0,1,3},{3,0,1,2},{2,0,3,1},{3,0,2,1},
    {1,2,0,3},{1,3,0,2},{2,1,0,3},{3,1,0,2},{2,3,0,1},{3,2,0,1},
    {1,2,3,0},{1,3,2,0},{2,1,3,0},{3,1,2,0},{2,3,1,0},{3,2,1,0},
};

static uint32_t lcrng(uint32_t *seed)
{
    *seed = *seed * 0x41C64E6Du + 0x6073u;
    return *seed;
}

void box3_make_egg(int n, uint32_t otid, int version, uint32_t seed, uint8_t out[G3_PK3_SIZE])
{
    uint8_t sub[4][12], plain[48];
    uint32_t pid, ivs, key;
    uint16_t sum = 0;
    int i;

    /* BACD_U: PID from two 16-bit calls (upper first), then IVs from two 15-bit calls */
    pid  = (lcrng(&seed) >> 16) << 16;
    pid |= lcrng(&seed) >> 16;
    ivs  = (lcrng(&seed) >> 16) & 0x7FFF;
    ivs |= ((lcrng(&seed) >> 16) & 0x7FFF) << 15;

    clr(out, G3_PK3_SIZE);
    clr((uint8_t *)sub, sizeof sub);
    wr32(out + 0x00, pid);
    wr32(out + 0x04, otid);
    cpy(out + 0x08, EGG_NAME, 10);
    out[0x12] = 1;                       /* language: Japanese, as every Gen 3 Egg */
    out[0x13] = 0x06;                    /* has species, uses the Egg name */
    cpy(out + 0x14, OT_AZUSA, 7);

    /* growth */
    wr16(sub[0] + 0, box3_rewards[n].species);
    wr32(sub[0] + 4, EGG[n].exp);
    sub[0][9] = EGG[n].egg_cycles;
    /* attacks */
    for (i = 0; i < 4; i++) { wr16(sub[1] + 2 * i, EGG[n].moves[i]); sub[1][8 + i] = EGG[n].pp[i]; }
    /* misc: met location 255; origins = met level 0, game, Poke Ball (4), OT female */
    sub[3][1] = 255;
    wr16(sub[3] + 2, (uint16_t)(((version & 15) << 7) | (4 << 11) | (1u << 15)));
    wr32(sub[3] + 4, ivs | (1u << 30) | ((pid & 1) << 31));   /* IVs, is Egg, ability = PID bit 0 */

    for (i = 0; i < 4; i++) cpy(plain + 12 * sub_pos[pid % 24][i], sub[i], 12);
    for (i = 0; i < 48; i += 2) sum = (uint16_t)(sum + rd16(plain + i));
    wr16(out + 0x1C, sum);
    key = pid ^ otid;
    for (i = 0; i < 48; i += 4) wr32(out + 0x20 + i, rd32(plain + i) ^ key);
}

/* ---- the bank file ------------------------------------------------------ */

static uint32_t bank_sum(const uint8_t *bank)
{
    /* FNV-1a over everything before the checksum */
    uint32_t h = 2166136261u, i;
    for (i = 0; i < BOX3_SUM_OFF; i++) { h ^= bank[i]; h *= 16777619u; }
    return h;
}

void box3_init(uint8_t *bank)
{
    clr(bank, BOX3_FILE_SIZE);
    cpy(bank + BOX3_MAGIC_OFF, MAGIC, 8);
    wr16(bank + BOX3_VERSION_OFF, 1);
    bank[BOX3_GEN_OFF] = 3;
    box3_seal(bank);
}

int box3_check(const uint8_t *bank)
{
    int i;
    for (i = 0; i < 8; i++) if (bank[i] != MAGIC[i]) return BOX3_ERR_FORMAT;
    if (bank[BOX3_GEN_OFF] != 3) return BOX3_ERR_FORMAT;
    return rd32(bank + BOX3_SUM_OFF) == bank_sum(bank) ? BOX3_OK : BOX3_ERR_FORMAT;
}

void box3_seal(uint8_t *bank) { wr32(bank + BOX3_SUM_OFF, bank_sum(bank)); }

uint32_t box3_deposits(const uint8_t *bank) { return rd32(bank + BOX3_DEPOSITS_OFF); }

uint8_t *box3_slot(uint8_t *bank, int box, int slot)
{
    if (box < 0 || box >= BOX3_ALL_BOXES || slot < 0 || slot >= BOX3_SLOTS) return 0;
    return bank + BOX3_DATA_OFF + ((uint32_t)(box * BOX3_SLOTS + slot)) * G3_PK3_SIZE;
}

static int gift_tag(const uint8_t *bank, int box, int slot)
{
    return box == BOX3_GIFT_BOX ? bank[BOX3_GIFTTAG_OFF + slot] : 0;
}

void box3_info(uint8_t *bank, int box, int slot, g3_mon_info *out)
{
    uint8_t *p = box3_slot(bank, box, slot);
    int tag;
    if (!p) { clr((uint8_t *)out, sizeof *out); return; }
    tag = gift_tag(bank, box, slot);
    if (tag) {
        clr((uint8_t *)out, sizeof *out);
        out->present = out->valid = out->egg = 1;
        out->species = box3_rewards[tag - 1].species;
        cpy(out->nickname, EGG_NAME, 10);
        out->language = 1;
        return;
    }
    g3_mon_decode(p, out);
}

/* release a Pokemon from the bank (a gift not yet taken can't be) */
int box3_release(uint8_t *bank, int box, int slot)
{
    uint8_t *p = box3_slot(bank, box, slot);
    g3_mon_info m;
    if (!p) return BOX3_ERR_RANGE;
    if (gift_tag(bank, box, slot)) return BOX3_ERR_BAD_MON;
    g3_mon_decode(p, &m);
    if (!m.present) return BOX3_ERR_EMPTY;
    clr(p, G3_PK3_SIZE);
    return BOX3_OK;
}

int box3_free(uint8_t *bank, int box)
{
    int i, n = 0;
    g3_mon_info m;
    for (i = 0; i < BOX3_SLOTS; i++) { box3_info(bank, box, i, &m); if (!m.present) n++; }
    return n;
}

int box3_grant_rewards(uint8_t *bank)
{
    uint32_t given = rd32(bank + BOX3_GIVEN_OFF), dep = box3_deposits(bank);
    int n, k, made = 0;
    for (n = 0; n < BOX3_REWARDS; n++) {
        g3_mon_info m;
        if ((given & (1u << n)) || dep < box3_rewards[n].threshold) continue;
        for (k = 0; k < BOX3_SLOTS; k++) { box3_info(bank, BOX3_GIFT_BOX, k, &m); if (!m.present) break; }
        if (k == BOX3_SLOTS) break;               /* gift box full: wait */
        clr(box3_slot(bank, BOX3_GIFT_BOX, k), G3_PK3_SIZE);
        bank[BOX3_GIFTTAG_OFF + k] = (uint8_t)(n + 1);
        given |= 1u << n;
        made++;
    }
    wr32(bank + BOX3_GIVEN_OFF, given);
    return made;
}

int box3_deposit(uint8_t *bank, g3_save *s, int sbox, int sslot, int bbox, int bslot)
{
    uint8_t *from = g3_box_slot(s, sbox, sslot), *to = box3_slot(bank, bbox, bslot);
    g3_mon_info m;
    if (!from || !to) return BOX3_ERR_RANGE;
    if (bbox == BOX3_GIFT_BOX) return BOX3_ERR_GIFT_BOX;
    g3_mon_decode(from, &m);
    if (!m.present) return BOX3_ERR_EMPTY;
    if (!m.valid || !g3_real_species(m.species)) return BOX3_ERR_BAD_MON;
    box3_info(bank, bbox, bslot, &m);
    if (m.present) return BOX3_ERR_OCCUPIED;
    cpy(to, from, G3_PK3_SIZE);
    clr(from, G3_PK3_SIZE);
    s->dirty = 1;
    wr32(bank + BOX3_DEPOSITS_OFF, box3_deposits(bank) + 1);
    box3_grant_rewards(bank);
    return BOX3_OK;
}

int box3_withdraw(uint8_t *bank, int bbox, int bslot, g3_save *s, int dbox, int dslot,
                  uint32_t seed, int version)
{
    uint8_t *from = box3_slot(bank, bbox, bslot), *to = g3_box_slot(s, dbox, dslot);
    g3_mon_info m;
    int tag;
    if (!from || !to) return BOX3_ERR_RANGE;
    box3_info(bank, bbox, bslot, &m);
    if (!m.present) return BOX3_ERR_EMPTY;
    if (!m.valid || !g3_real_species(m.species)) return BOX3_ERR_BAD_MON;
    g3_mon_decode(to, &m);
    if (m.present) return BOX3_ERR_OCCUPIED;
    tag = gift_tag(bank, bbox, bslot);
    if (tag) {
        uint8_t name[8];
        int gender;
        uint32_t otid;
        g3_trainer(s, name, &gender, &otid);
        box3_make_egg(tag - 1, otid, version, seed, to);
        bank[BOX3_GIFTTAG_OFF + bslot] = 0;
    } else {
        cpy(to, from, G3_PK3_SIZE);
    }
    clr(from, G3_PK3_SIZE);
    s->dirty = 1;
    return BOX3_OK;
}

int box3_deposit_box(uint8_t *bank, g3_save *s, int sbox, int bbox, uint32_t *left)
{
    int i, b = 0, k = 0, moved = 0;
    g3_mon_info m;
    *left = 0;
    if (sbox < 0 || sbox >= G3_BOXES || bbox < 0 || bbox >= BOX3_BOXES) return 0;
    for (i = 0; i < G3_BOX_SLOTS; i++) {
        g3_box_info(s, sbox, i, &m);
        if (!m.present) continue;
        if (!m.valid || !g3_real_species(m.species)) { *left |= 1u << i; continue; }
        for (; b < BOX3_BOXES; b++, k = 0) {
            int box = (bbox + b) % BOX3_BOXES;
            for (; k < BOX3_SLOTS; k++) { g3_mon_info t; box3_info(bank, box, k, &t); if (!t.present) break; }
            if (k < BOX3_SLOTS) break;
        }
        if (b >= BOX3_BOXES) { *left |= 1u << i; continue; }
        if (box3_deposit(bank, s, sbox, i, (bbox + b) % BOX3_BOXES, k) == BOX3_OK) moved++;
        else *left |= 1u << i;
    }
    return moved;
}

int box3_withdraw_box(uint8_t *bank, int bbox, g3_save *s, int dbox, uint32_t *left,
                      uint32_t seed, int version)
{
    int i, b = 0, k = 0, moved = 0;
    g3_mon_info m;
    *left = 0;
    if (bbox < 0 || bbox >= BOX3_ALL_BOXES || dbox < 0 || dbox >= G3_BOXES) return 0;
    for (i = 0; i < BOX3_SLOTS; i++) {
        box3_info(bank, bbox, i, &m);
        if (!m.present) continue;
        if (!m.valid || !g3_real_species(m.species)) { *left |= 1u << i; continue; }
        for (; b < G3_BOXES; b++, k = 0) {
            int box = (dbox + b) % G3_BOXES;
            for (; k < G3_BOX_SLOTS; k++) { g3_mon_info t; g3_box_info(s, box, k, &t); if (!t.present) break; }
            if (k < G3_BOX_SLOTS) break;
        }
        if (b >= G3_BOXES) { *left |= 1u << i; continue; }
        /* a different seed per Egg so several reward Eggs differ */
        if (box3_withdraw(bank, bbox, i, s, (dbox + b) % G3_BOXES, k, seed + 0x9E3779B9u * (uint32_t)(i + 1), version) == BOX3_OK)
            moved++;
        else *left |= 1u << i;
    }
    return moved;
}
