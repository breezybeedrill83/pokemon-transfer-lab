/* mart.c - the Mart. See mart.h. */
#include "mart.h"

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* ---- the pool: "PTLWATT1", sequence, balance, 12 spare, FNV-1a of the 28 ---- */
static const char MAGIC[8] = { 'P', 'T', 'L', 'W', 'A', 'T', 'T', '1' };

static uint32_t fnv(const uint8_t *d, int n)
{
    uint32_t h = 2166136261u;
    while (n--) { h ^= *d++; h *= 16777619u; }
    return h;
}
static int rec_ok(const uint8_t *r)
{
    int i;
    for (i = 0; i < 8; i++) if (r[i] != (uint8_t)MAGIC[i]) return 0;
    return rd32(r + 28) == fnv(r, 28) && rd32(r + 12) <= WATTS_MAX;
}
static void rec_put(uint8_t *r, uint32_t seq, uint32_t balance)
{
    int i;
    for (i = 0; i < (int)WATTS_REC_SIZE; i++) r[i] = i < 8 ? (uint8_t)MAGIC[i] : 0;
    wr32(r + 8, seq); wr32(r + 12, balance);
    wr32(r + 28, fnv(r, 28));
}
static int newest(const uint8_t *f)          /* 0 or 1, -1 if neither is good */
{
    int a = rec_ok(f), b = rec_ok(f + WATTS_REC_SIZE);
    if (a && b) return (int32_t)(rd32(f + WATTS_REC_SIZE + 8) - rd32(f + 8)) > 0;
    return a ? 0 : b ? 1 : -1;
}

void watts_init(uint8_t *f, uint32_t balance) { rec_put(f, 1, balance); rec_put(f + WATTS_REC_SIZE, 2, balance); }

int watts_read(const uint8_t *f, uint32_t *balance)
{
    int k = newest(f);
    if (k < 0) return 1;
    *balance = rd32(f + (uint32_t)k * WATTS_REC_SIZE + 12);
    return 0;
}

uint32_t watts_update(uint8_t *f, uint32_t balance)
{
    int k = newest(f);
    uint32_t seq = k < 0 ? 0 : rd32(f + (uint32_t)k * WATTS_REC_SIZE + 8), at = k == 0 ? WATTS_REC_SIZE : 0;
    rec_put(f + at, seq + 1, balance > WATTS_MAX ? WATTS_MAX : balance);
    return at;
}

/* ---- the shops ---- */
#define TM3(n) (288 + (n))
#define TM4(n) (327 + (n))
static const mart_item GEN3[] = {
    { 185, 640, 0 }, { 180, 640, 0 },                                     /* Mental Herb, White Herb */
    { 187, 850, 0 }, { 183, 850, 0 }, { 196, 850, 0 }, { 179, 850, 0 },         /* King's Rock, Quick Claw, Focus Band, BrightPowder */
    { 186, 850, 0 }, { 198, 850, 0 }, { 219, 850, 0 }, { 200, 850, 0 },         /* Choice Band, Scope Lens, Shell Bell, Leftovers */
    { TM3(32), 375, 104 }, { TM3(29), 875, 94 }, { TM3(13), 1000, 58 },          /* Double Team, Psychic, Ice Beam */
    { TM3(24), 1000, 85 }, { TM3(35), 1000, 53 }, { TM3(30), 1125, 247 },        /* Thunderbolt, Flamethrower, Shadow Ball */
    { 169, 1600, 0 }, { 170, 1600, 0 }, { 171, 1600, 0 }, { 172, 1600, 0 },     /* Ganlon, Salac, Petaya, Apicot */
};
static const mart_item GEN4[] = {
    { 234, 600, 0 }, { 221, 600, 0 }, { 217, 600, 0 }, { 268, 600, 0 },         /* Leftovers, King's Rock, Quick Claw, Expert Belt */
    { 297, 600, 0 }, { 267, 600, 0 }, { 269, 600, 0 },                       /* Choice Specs, Wise Glasses, Light Clay */
    { 107, 600, 0 }, { 108, 600, 0 }, { 109, 600, 0 },                       /* Shiny, Dusk and Dawn Stones */
    { 252, 800, 0 }, { 278, 800, 0 },                                     /* Up-Grade, Iron Ball */
    { 321, 1000, 0 }, { 324, 1000, 0 }, { 325, 1000, 0 },                    /* Protector, Dubious Disc, Reaper Cloth */
    { 227, 1200, 0 }, { 226, 1200, 0 }, { 225, 1200, 0 },                    /* DeepSeaScale, DeepSeaTooth, Soul Dew */
    { TM4(5), 800, 46 }, { TM4(12), 800, 269 }, { TM4(31), 800, 280 }, { TM4(42), 800, 263 }, { TM4(48), 800, 285 }, { TM4(56), 800, 374 },
    { TM4(59), 800, 406 }, { TM4(71), 800, 444 }, { TM4(78), 800, 445 }, { TM4(79), 800, 399 }, { TM4(81), 800, 404 }, { TM4(84), 800, 398 },
    { TM4(87), 800, 207 }, { TM4(88), 800, 365 },
    { TM4(2), 1000, 337 }, { TM4(13), 1000, 58 }, { TM4(24), 1000, 85 }, { TM4(26), 1000, 89 }, { TM4(29), 1000, 94 }, { TM4(30), 1000, 247 },
    { TM4(35), 1000, 53 }, { TM4(50), 1000, 315 }, { TM4(92), 1000, 433 },
    { 202, 1600, 0 }, { 203, 1600, 0 }, { 204, 1600, 0 }, { 205, 1600, 0 },     /* Ganlon, Salac, Petaya, Apicot */
    { 201, 3200, 0 }, { 206, 3200, 0 }, { 207, 3200, 0 }, { 208, 3200, 0 },     /* Liechi, Lansat, Starf, Enigma */
};

/* Dream Radar. No price is below what the item sells for at $10 a Watt, even to Unova's
   collectors (Star Piece 9800, Rare Candy 10000), so money can't be made by buying Watts, then items, and selling those. */
static const mart_item GEN5[] = {
    { 154, 100, 0 }, { 93, 100, 0 },                                /* Leppa Berry, Heart Scale */
    { 72, 100, 0 }, { 73, 100, 0 }, { 74, 100, 0 }, { 75, 100, 0 }, /* Red, Blue, Yellow, Green Shards */
    { 28, 150, 0 }, { 29, 300, 0 },                                 /* Revive, Max Revive */
    { 82, 400, 0 }, { 84, 400, 0 }, { 83, 400, 0 }, { 85, 400, 0 }, /* Fire, Water, Thunder, Leaf Stones */
    { 80, 400, 0 }, { 81, 400, 0 },                                 /* Sun, Moon Stones */
    { 51, 600, 0 },                                                 /* PP Up */
    { 109, 600, 0 }, { 221, 600, 0 }, { 275, 600, 0 },              /* Dawn Stone, King's Rock, Focus Sash */
    { 270, 800, 0 },                                                /* Life Orb */
    { 538, 1000, 0 }, { 91, 1000, 0 },                              /* Eviolite, Star Piece */
    { 50, 1000, 0 }, { 44, 1000, 0 },                               /* Rare Candy, Sacred Ash */
};

const mart_item *mart_list(int gen, int *n)
{
    if (gen == 3) { *n = (int)(sizeof GEN3 / sizeof *GEN3); return GEN3; }
    if (gen == 4) { *n = (int)(sizeof GEN4 / sizeof *GEN4); return GEN4; }
    if (gen == 5) { *n = (int)(sizeof GEN5 / sizeof *GEN5); return GEN5; }
    *n = 0;
    return 0;
}

/* ---- FireRed/LeafGreen's TM Case and Berry Pouch ----
 * SaveBlock1 + 0x464 (58 places) and + 0x54C (43), the cases themselves among
 * the key items at + 0x3B8 (30); counts are XORed with the key's low half, 999
 * at most (pokefirered include/global.h, src/item.c AddBagItem). */
static uint32_t g3_key(g3_save *s);
static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

int mart_place(const item_store *st, uint16_t item)
{
    if (st->gen != 3) return MART_BAG;
    if (st->g3->game != G3_FRLG) return MART_PC;
    return item >= 289 && item <= 338 ? MART_CASE : item >= 133 && item <= 175 ? MART_POUCH : MART_PC;
}
static uint8_t *frlg_slots(const item_store *st, int place, int *n)
{
    *n = place == MART_CASE ? 58 : 43;
    return g3_section(st->g3, 1) + (place == MART_CASE ? 0x464 : 0x54C);
}
int mart_has_place(const item_store *st, uint16_t item)
{
    int place = mart_place(st, item), i;
    const uint8_t *k;
    if (place < MART_CASE) return 1;
    k = g3_section(st->g3, 1) + 0x3B8;
    for (i = 0; i < 30; i++) if (rd16(k + 4 * i) == (place == MART_CASE ? 364u : 365u)) return 1;
    return 0;
}
/* the item's place in the case or pouch, or the first free one; 0 if full */
static uint8_t *frlg_find(const item_store *st, uint16_t item, int *count)
{
    int n, i;
    uint8_t *b = frlg_slots(st, mart_place(st, item), &n), *free = 0;
    *count = 0;
    for (i = 0; i < n; i++, b += 4) {
        if (rd16(b) == item) { *count = (int)((rd16(b + 2) ^ g3_key(st->g3)) & 0xFFFF); return b; }
        if (!free && !rd16(b)) free = b;
    }
    return free;
}
int mart_have(const item_store *st, uint16_t item)
{
    int c;
    if (mart_place(st, item) < MART_CASE) return item_count(st, item);
    frlg_find(st, item, &c);
    return c;
}
int mart_room(const item_store *st, uint16_t item)
{
    int c;
    if (mart_place(st, item) < MART_CASE) return item_room(st, item);
    if (!mart_has_place(st, item) || !frlg_find(st, item, &c)) return 0;
    return c >= 999 ? 0 : 999 - c;
}
int mart_give(item_store *st, uint16_t item, int n)
{
    uint8_t *b; int c;
    if (mart_place(st, item) < MART_CASE) return item_add(st, item, n);
    if (!mart_has_place(st, item)) return ITEM_ERR_NOT_HERE;
    if (n < 1 || mart_room(st, item) < n) return ITEM_ERR_FULL;
    b = frlg_find(st, item, &c);
    wr16(b, item); wr16(b + 2, (uint32_t)(c + n) ^ g3_key(st->g3));
    g3_touch(st->g3, 1);
    return ITEM_OK;
}

/* ---- money ----
 * Gen 1: wPlayerMoney, 3 bytes of BCD. Gen 2: wMoney, 3 bytes, high first
 * (PKHeX SAV1Offsets, SAV2Offsets). Gen 3: SaveBlock1, XORed with SaveBlock2's
 * key in Emerald and FireRed/LeafGreen (include/global.h in pret's
 * disassemblies). Gen 4: the trainer block + 0x14; Gen 5: the start of block 52
 * (PKHeX SAV4, Misc5). */
static uint32_t gb_off(const gb_save *s) { return s->gen == 1 ? 0x25F3u : s->game == GB_C ? 0x23DCu : 0x23DBu; }

uint32_t money_gb(const gb_save *s)
{
    const uint8_t *p = s->raw + gb_off(s);
    uint32_t v = 0; int i;
    if (s->gen != 1) return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
    for (i = 0; i < 3; i++) v = v * 100 + (uint32_t)(p[i] >> 4) * 10 + (p[i] & 15);
    return v;
}
void money_set_gb(gb_save *s, uint32_t v)
{
    uint8_t *p = s->raw + gb_off(s);
    int i;
    if (s->gen != 1) { p[0] = (uint8_t)(v >> 16); p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)v; }
    else for (i = 2; i >= 0; i--, v /= 100) p[i] = (uint8_t)((v / 10 % 10) << 4 | v % 10);
    s->dirty = 1;
}

static uint8_t *g3_money(g3_save *s) { return g3_section(s, 1) + (s->game == G3_FRLG ? 0x290 : 0x490); }
static uint32_t g3_key(g3_save *s)
{
    if (s->game == G3_E) return rd32(g3_section(s, 0) + 0xAC);
    if (s->game == G3_FRLG) return rd32(g3_section(s, 0) + 0xF20);
    return 0;
}
uint32_t money_g3(g3_save *s) { return rd32(g3_money(s)) ^ g3_key(s); }
void money_set_g3(g3_save *s, uint32_t v) { wr32(g3_money(s), v ^ g3_key(s)); g3_touch(s, 1); }

static uint32_t nds_off(const nds_save *s)
{
    switch (s->game) {
    case NDS_PT:   return s->general + 0x68 + 0x14;
    case NDS_BW:   return 0x21200;
    case NDS_B2W2: return 0x21100;
    }
    return s->general + 0x64 + 0x14;            /* Diamond/Pearl, HeartGold/SoulSilver */
}
uint32_t money_nds(const nds_save *s) { return rd32(s->raw + nds_off(s)); }
void money_set_nds(nds_save *s, uint32_t v) { wr32(s->raw + nds_off(s), v); s->dirty = 1; }
