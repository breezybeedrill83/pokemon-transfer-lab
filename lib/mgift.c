/* mgift.c - Mystery Gift for Gold, Silver and Crystal (see mgift.h) */
#include "mgift.h"

/* data/items/mystery_gift_items.asm: item numbers by gift index */
static const uint8_t ITEMS[37] = {
    0xAD, 0x4E, 0x54, 0x50, 0x4F, 0x4A, 0x29, 0x33, 0x31, 0x53, 0x2C, 0x35, 0x21, 0xB9, 0xBA, 0xBC,  /* common */
    0x6D, 0xAE, 0x27, 0x04, 0x2A, 0x2B, 0x41, 0x3F,                                                  /* uncommon */
    0x18, 0x16, 0x22, 0x17, 0x40, 0x15, 0x28, 0x8C,                                                  /* rare */
    0x1A, 0x3E,                                                                                      /* very rare: HP Up, PP Up */
    0x20, 0xBB, 0xBD                                                                                 /* never sent */
};
/* data/decorations/mystery_gift_decos.asm: decoration flags by gift index */
static const uint8_t DECOS[37] = {
    22, 26, 27, 28, 29, 30, 31, 32, 33, 34, 13, 14, 16, 35, 37, 38,
    8, 9, 15, 17, 23, 25, 1, 2,
    4, 5, 6, 7, 10, 18, 41, 12,
    42, 20, 3, 36, 39
};

static const char *const DECO_NAMES[43] = {
    "FEATHERY BED", "PINK BED", "POLKADOT BED", "PIKACHU BED", "RED CARPET", "BLUE CARPET",
    "YELLOW CARPET", "GREEN CARPET", "MAGNAPLANT", "TROPICPLANT", "JUMBOPLANT", "TOWN MAP",
    "PIKACHU POSTER", "CLEFAIRY POSTER", "JIGGLYPUFF POSTER", "NES", "SUPER NES", "NINTENDO 64",
    "VIRTUAL BOY", "PIKACHU DOLL", "SURF PIKACHU DOLL", "CLEFAIRY DOLL", "JIGGLYPUFF DOLL",
    "BULBASAUR DOLL", "CHARMANDER DOLL", "SQUIRTLE DOLL", "POLIWAG DOLL", "DIGLETT DOLL",
    "STARYU DOLL", "MAGIKARP DOLL", "ODDISH DOLL", "GENGAR DOLL", "SHELLDER DOLL", "GRIMER DOLL",
    "VOLTORB DOLL", "WEEDLE DOLL", "UNOWN DOLL", "GEODUDE DOLL", "MACHOP DOLL", "TENTACOOL DOLL",
    "BIG SNORLAX DOLL", "BIG ONIX DOLL", "BIG LAPRAS DOLL"
};

const char *mg_deco_name(uint8_t f) { return f < 43 ? DECO_NAMES[f] : "?"; }

/* the game's random numbers are its own; the Lab's are an xorshift */
static uint32_t rs;
static uint8_t rnd8(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (uint8_t)(rs >> 24); }
#define PCT(n) ((n) * 0xFF / 100)

static uint8_t *mg(const gb_save *s) { return s->raw + MG_BASE; }
static int crystal(const gb_save *s) { return s->game == GB_C; }

void mg_state_of(const gb_save *s, mg_state *st)
{
    const uint8_t *m = mg(s);
    st->unlocked = m[3] != 0xFF;
    st->today = st->unlocked ? m[3] : 0;
    st->waiting = m[2];
    st->decos = 0;
    for (int i = 0; i < 43; i++) st->decos += (m[14 + i / 8] >> (i % 8)) & 1;
}

/* StageDataForMysteryGift .RandomSample: a gift index from the sender's ID
   bytes b and c (b the first, c the second; swapped for decorations) */
static uint8_t sample(uint8_t b, uint8_t c)
{
    if (rnd8() >= PCT(10)) {                         /* common: 0-15 */
        uint8_t a = rnd8() & 7, bit = (uint8_t)(a ? a - 1 : 7);
        return (uint8_t)(a * 2 + ((c >> bit) & 1));
    }
    if (rnd8() >= PCT(20) - 1) {                     /* uncommon: 16-23 */
        uint8_t a = rnd8() & 3, bit = (uint8_t)(a ? a - 1 : 7);
        return (uint8_t)(0x10 + a * 2 + ((b >> bit) & 1));
    }
    if (rnd8() >= PCT(20) - 1) return (uint8_t)(0x18 + ((b >> 4) & 7));   /* rare: 24-31 */
    return (b & 0x80) ? 0x21 : 0x20;                 /* very rare: 32-33 */
}

/* CheckAndSetMysteryGiftDecorationAlreadyReceived: 1 if it was there already */
static int take_deco(gb_save *s, uint8_t f)
{
    uint8_t *m = mg(s) + 14 + f / 8, bit = (uint8_t)(1 << (f % 8));
    if (*m & bit) return 1;
    *m |= bit;
    return 0;
}

static void give(gb_save *s, int deco, uint8_t which_item, uint8_t which_deco, mg_result *r)
{
    r->code = MG_OK; r->owned_already = 0;
    if (deco) {
        uint8_t f = which_deco < 37 ? DECOS[which_deco] : 4;      /* MysteryGiftFallbackItem */
        if (!take_deco(s, f)) { r->deco = 1; r->id = f; s->dirty = 1; return; }
        r->owned_already = 1;
    }
    r->deco = 0;
    r->id = which_item < 37 ? ITEMS[which_item] : 4;             /* (a Great Ball) */
    mg(s)[2] = r->id;
    s->dirty = 1;
}

/* the partner's party as the Trainer House keeps it: level, species, 4 moves
   for each one that isn't an Egg, then 0xFF (StagePartyDataForMysteryGift) */
static void stage_party(const gb_save *p, uint8_t out[38])
{
    const uint8_t *party = p->raw + (crystal(p) ? 0x2865 : 0x288A);
    int n = party[0] > 6 ? 6 : party[0], k = 0;
    for (int i = 0; i < 38; i++) out[i] = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *mon = party + 8 + 48 * i;
        if (party[1 + i] == 0xFD) continue;                       /* EGG */
        out[k++] = mon[0x1F]; out[k++] = mon[0];
        for (int j = 0; j < 4; j++) out[k++] = mon[2 + j];
    }
    out[k] = 0xFF;
}

typedef struct { uint8_t id[2], name[11], sent_deco, which_item, which_deco, waiting, trainer[38]; } staged;

static void stage(const gb_save *s, staged *o)
{
    const uint8_t *id = s->raw + 0x2009;
    o->id[0] = id[0]; o->id[1] = id[1];
    for (int i = 0; i < 11; i++) o->name[i] = s->raw[0x200B + i];
    o->sent_deco = rnd8() & 1;
    o->which_item = sample(id[0], id[1]);
    o->which_deco = sample(id[1], id[0]);
    o->waiting = mg(s)[2];
    stage_party(s, o->trainer);
}

/* DoMysteryGift on the receiving side, after the exchange */
static void receive(gb_save *s, const staged *p, mg_result *r)
{
    uint8_t *m = mg(s);
    r->deco = 0; r->id = 0; r->owned_already = 0;
    if (m[3] >= MG_MAX_PARTNERS) { r->code = MG_FIVE; return; }
    for (int i = 0; i < m[3]; i++)
        if (m[4 + 2 * i] == p->id[0] && m[5 + 2 * i] == p->id[1]) { r->code = MG_ONCE; return; }
    if (m[2]) { r->code = MG_WAITING; return; }
    if (p->waiting) { r->code = MG_FRIEND; return; }
    m[4 + 2 * m[3]] = p->id[0]; m[5 + 2 * m[3]] = p->id[1]; m[3]++;
    m[27] = 1;                                                   /* .SaveMysteryGiftTrainerName */
    for (int i = 0; i < 11; i++) m[28 + i] = p->name[i];
    m[39] = 1;
    for (int i = 0; i < 38; i++) m[40 + i] = p->trainer[i];
    give(s, p->sent_deco, p->which_item, p->which_deco, r);
}

int mg_exchange(gb_save *a, gb_save *b, uint32_t seed, mg_result *ra, mg_result *rb)
{
    staged sa, sb;
    if (a->gen != 2 || b->gen != 2) return MG_NOT_GEN2;
    if (mg(a)[3] == 0xFF || mg(b)[3] == 0xFF) return MG_LOCKED;
    rs = seed ? seed : 0x9E3779B9u;
    stage(a, &sa);
    stage(b, &sb);
    receive(a, &sb, ra);
    receive(b, &sa, rb);
    return 0;
}

/* Pokemon Stadium 2 (Carrie): a decoration first (rolls of 0-255: common if the
   first is 36 or more, uncommon if the second is 72 or more, rare if the third
   is 72 or more, else very rare: 154+ Big Lapras / Surf Pikachu Doll, 77-153
   Tentacool Doll, 0-76 Pikachu Bed), an item if that decoration is owned.
   Within a set every gift is open (no Trainer ID bits). The decoration sets'
   later rolls can't come up in Stadium 2 itself (its random numbers cycle);
   here they can. */
int mg_carrie(gb_save *s, uint32_t seed, mg_result *r)
{
    uint8_t d, it;
    if (s->gen != 2) return MG_NOT_GEN2;
    rs = seed ? seed : 0x9E3779B9u;
    if (rnd8() >= 36) d = rnd8() & 15;
    else if (rnd8() >= 72) d = 0x10 + (rnd8() & 7);
    else if (rnd8() >= 72) d = 0x18 + (rnd8() & 7);
    else { uint8_t x = rnd8(); d = x >= 154 ? 0x20 + (rnd8() & 1) : x >= 77 ? 0x24 : 0x22; }
    if (rnd8() >= PCT(10)) it = rnd8() & 15;                      /* as the infrared table's odds */
    else if (rnd8() >= PCT(20) - 1) it = 0x10 + (rnd8() & 7);
    else if (rnd8() >= PCT(20) - 1) it = 0x18 + (rnd8() & 7);
    else it = 0x20 + (rnd8() & 1);
    uint8_t f = DECOS[d];
    if (mg(s)[14 + f / 8] & (1 << (f % 8))) {                     /* owned: the item */
        if (mg(s)[2]) { r->code = MG_WAITING; r->deco = 0; r->id = ITEMS[it]; r->owned_already = 1; return 0; }
    }
    give(s, 1, it, d, r);
    return 0;
}

/* Pokemon Pikachu 2 GS: Watts -> item (Bulbapedia's table) */
static const struct { int16_t watts; uint8_t item; } P2[11] = {
    { 1, 0xB9 }, { 100, 0xAD }, { 200, 0x53 }, { 300, 0x04 }, { 400, 0x2B }, { 500, 0x3F },
    { 600, 0x6D }, { 700, 0xAE }, { 800, 0x41 }, { 900, 0x27 }, { 999, 0x20 }
};   /* Eon Mail, Berry, Bitter Berry, Great Ball, Max Repel, Ether, MiracleBerry,
        Gold Berry, Elixer, Revive, Rare Candy */

uint8_t mg_pikachu2_item(int w)
{
    uint8_t it = 0;
    for (int i = 0; i < 11; i++) if (w >= P2[i].watts) it = P2[i].item;
    return it;
}

int mg_pikachu2_cost(int w)
{
    int c = 0;
    for (int i = 0; i < 11; i++) if (w >= P2[i].watts) c = P2[i].watts;
    return c;
}

int mg_pikachu2(gb_save *s, int watts, mg_result *r)
{
    uint8_t *m = mg(s);
    r->deco = 0; r->owned_already = 0; r->id = mg_pikachu2_item(watts);
    if (s->gen != 2) return MG_NOT_GEN2;
    if (m[3] == 0xFF) { r->code = MG_LOCKED; return MG_LOCKED; }
    if (!r->id) { r->code = MG_NOT_GEN2; return MG_NOT_GEN2; }
    if (m[2]) { r->code = MG_WAITING; return 0; }
    m[2] = r->id;
    s->dirty = 1;
    r->code = MG_OK;
    return 0;
}

int mg_new_day(gb_save *s, int year, int month, int day)
{
    uint8_t *m = mg(s);
    if (m[3] == 0xFF) return 0;                                  /* locked */
    if (m[20] == 'P' && m[21] == (uint8_t)(year - 2000) && m[22] == month && m[23] == day) return 0;
    if (m[3] == 0) return 0;
    m[3] = 0;                                                    /* ResetDailyMysteryGiftLimitIfUnlocked */
    s->dirty = 1;
    return 1;
}

void mg_stamp(gb_save *s, int year, int month, int day)
{
    uint8_t *m = mg(s);
    m[20] = 'P'; m[21] = (uint8_t)(year - 2000); m[22] = (uint8_t)month; m[23] = (uint8_t)day;
}
