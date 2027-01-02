/* ticket.c - event tickets. See ticket.h. */
#include "ticket.h"

enum ticket_game { T_C = 1, T_RS, T_E, T_FRLG, T_DP, T_PT, T_HGSS, T_BW };

static const ticket TICKETS[] = {
    { T_C,    0,   0, 0,         "GS BALL",       "GOLDENROD POKEMON CENTER: CELEBI" },
    { T_RS,   275, 0x853, 0,     "EON TICKET",    "LILYCOVE HARBOR: LATIOS/LATIAS" },
    { T_E,    275, 0x8B3, 0,     "EON TICKET",    "LILYCOVE HARBOR: LATIOS/LATIAS" },
    { T_E,    370, 0x8E0, 0x13B, "MYSTIC TICKET", "LILYCOVE HARBOR: LUGIA AND HO-OH" },
    { T_E,    371, 0x8D5, 0x13A, "AURORA TICKET", "LILYCOVE HARBOR: DEOXYS" },
    { T_E,    376, 0x8D6, 0x13C, "OLD SEA MAP",   "LILYCOVE HARBOR: MEW" },
    { T_FRLG, 370, 0x84A, 0x2A8, "MYSTIC TICKET", "VERMILION HARBOR: LUGIA AND HO-OH" },
    { T_FRLG, 371, 0x84B, 0x2A7, "AURORA TICKET", "VERMILION HARBOR: DEOXYS" },
    { T_DP,   454, 0x1209, 0,    "MEMBER CARD",   "CANALAVE CITY INN: DARKRAI" },
    { T_DP,   452, 0x1112, 1,    "OAK'S LETTER",  "ROUTE 224: SHAYMIN" },
    { T_DP,   455, 0x1123, 2,    "AZURE FLUTE",   "SPEAR PILLAR: ARCEUS" },
    { T_PT,   454, 0x1209, 0,    "MEMBER CARD",   "CANALAVE CITY INN: DARKRAI" },
    { T_PT,   452, 0x1112, 1,    "OAK'S LETTER",  "ROUTE 224: SHAYMIN" },
    { T_PT,   455, 0x1123, 2,    "AZURE FLUTE",   "SPEAR PILLAR: ARCEUS" },
    { T_PT,   467, 0x1103, 3,    "SECRET KEY",    "ETERNA GALACTIC BUILDING: ROTOM" },
    { T_HGSS, 536, 0x06F2, 0,    "ENIGMA STONE",  "PEWTER MUSEUM: LATIOS/LATIAS" },
    { T_BW,   574, 0, 0,         "LIBERTY PASS",  "CASTELIA CITY PIER: VICTINI" },
};
#define COUNT ((int)(sizeof TICKETS / sizeof *TICKETS))

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | (rd16(p + 2) << 16); }

static int game_of(const ticket_save *s)
{
    if (s->gb) return s->gb->game == GB_C ? T_C : 0;
    if (s->g3) return s->g3->game == G3_E ? T_E : s->g3->game == G3_FRLG ? T_FRLG : T_RS;
    if (s->nds) switch (s->nds->game) {
        case NDS_DP: return T_DP; case NDS_PT: return T_PT; case NDS_HGSS: return T_HGSS; case NDS_BW: return T_BW;
    }
    return 0;
}
const ticket *ticket_get(const ticket_save *s, int n)
{
    int i, g = game_of(s);
    for (i = 0; i < COUNT; i++) if (TICKETS[i].game == g && n-- == 0) return &TICKETS[i];
    return 0;
}
int ticket_count(const ticket_save *s) { int n = 0; while (ticket_get(s, n)) n++; return n; }

/* ---- the key items pocket: item and count, 4 bytes a place ---- */
static uint8_t *pocket(const ticket_save *s, int *n, uint32_t *key)
{
    *key = 0;
    if (s->g3) {
        uint8_t *sb1 = g3_section(s->g3, 1), *sb2 = g3_section(s->g3, 0);
        switch (s->g3->game) {
        case G3_E:    *n = 30; *key = rd16(sb2 + 0xAC);  return sb1 + 0x5D8;
        case G3_FRLG: *n = 30; *key = rd16(sb2 + 0xF20); return sb1 + 0x3B8;
        }
        *n = 20; return sb1 + 0x5B0;
    }
    if (s->nds->game == NDS_BW) { *n = 83; return s->nds->raw + 0x18400 + 0x4D8; }
    *n = 50;
    return s->nds->raw + s->nds->general + (s->nds->game == NDS_DP ? 0x624 : s->nds->game == NDS_PT ? 0x630 : 0x644) + 0x294;
}
/* the item's place, or else the first empty one (0 if none) */
static uint8_t *find(const ticket_save *s, uint16_t item, uint32_t *key, int *there)
{
    int n, i;
    uint8_t *p = pocket(s, &n, key), *free = 0;
    for (i = 0; i < n; i++, p += 4) {
        if (rd16(p) == item) { *there = 1; return p; }
        if (!free && !rd16(p)) free = p;
    }
    *there = 0;
    return free;
}

/* ---- the switches ---- */
#define GS_BALL       0x3E3Cu           /* Crystal's SRAM bank 1, and its backup */
#define GS_BALL_COPY  0x3E44u
#define GS_BALL_ON    0x0B
#define LIBERTY       (0x21200u + 0xBC)
#define LIBERTY_MAGIC 20100406u

static uint8_t *g3_flag(g3_save *s, int flag, int touch)
{
    uint32_t off = (s->game == G3_E ? 0x1270u : s->game == G3_FRLG ? 0xEE0u : 0x1220u) + (uint32_t)flag / 8;
    int id = 1 + (int)(off / 0xF80);
    if (touch) g3_touch(s, id);
    return g3_section(s, id) + off % 0xF80;
}
static uint8_t *var4(const nds_save *s, int v)          /* variable 0x4000 + v */
{
    return s->raw + s->general + (s->game == NDS_DP ? 0xD9C : s->game == NDS_PT ? 0xDAC : 0xDE4) + 2 * v;
}
static int is_on(const ticket_save *s, const ticket *t)
{
    if (s->gb) return s->gb->raw[GS_BALL] == GS_BALL_ON;
    if (s->g3) return (*g3_flag(s->g3, t->sw, 0) >> (t->sw & 7)) & 1;
    if (s->nds->gen == 4) return rd16(var4(s->nds, 0x43 + t->sw2)) == t->sw;
    return rd32(s->nds->raw + LIBERTY) == (LIBERTY_MAGIC ^ nds_trainer_id(s->nds));
}

int ticket_state(const ticket_save *s, const ticket *t)
{
    uint32_t key; int there = 1;
    if (t->item) find(s, t->item, &key, &there);
    return !there ? TICKET_NO : is_on(s, t) ? TICKET_YES : t->item ? TICKET_ITEM_ONLY : TICKET_NO;
}

int ticket_add(const ticket_save *s, const ticket *t)
{
    if (t->item) {
        uint32_t key; int there;
        uint8_t *p = find(s, t->item, &key, &there);
        if (!p) return 1;
        if (!there) { wr16(p, t->item); wr16(p + 2, 1 ^ key); }
        if (s->g3) g3_touch(s->g3, 1);
    }
    if (s->gb) { s->gb->raw[GS_BALL] = s->gb->raw[GS_BALL_COPY] = GS_BALL_ON; s->gb->dirty = 1; }
    else if (s->g3) {
        *g3_flag(s->g3, t->sw, 1) |= (uint8_t)(1 << (t->sw & 7));
        if (t->sw2) *g3_flag(s->g3, t->sw2, 1) |= (uint8_t)(1 << (t->sw2 & 7));
    } else if (s->nds->gen == 4) {
        wr16(var4(s->nds, 0x43 + t->sw2), t->sw);
        /* Platinum's delivery starts Shaymin's story too */
        if (s->nds->game == NDS_PT && t->item == 452 && !rd16(var4(s->nds, 0x57))) wr16(var4(s->nds, 0x57), 1);
        s->nds->dirty = 1;
    } else {
        uint32_t v = LIBERTY_MAGIC ^ nds_trainer_id(s->nds);
        wr16(s->nds->raw + LIBERTY, v); wr16(s->nds->raw + LIBERTY + 2, v >> 16);
        s->nds->dirty = 1;
    }
    return 0;
}
