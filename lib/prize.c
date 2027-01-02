/* prize.c - Stadium, Stadium 2 and Ranger prizes. See prize.h. */
#include "prize.h"
#include "common.h"
#include "evolve.h"

static const prize GEN1[] = {
    { 2000, 106, 20, 0, { 24, 96 }, "HITMONLEE" },           /* Hitmonlee: Double Kick, Meditate */
    { 2000, 107, 20, 0, { 4, 97 }, "HITMONCHAN" },            /* Hitmonchan: Comet Punch, Agility */
    { 2500,   1,  5, 0, { 33, 45 }, "BULBASAUR" },
    { 2500,   4,  5, 0, { 10, 45 }, "CHARMANDER" },
    { 2500,   7,  5, 0, { 33, 39 }, "SQUIRTLE" },
    { 2500, 133, 25, 0, { 33, 28 }, "EEVEE" },           /* Eevee: Tackle, Sand-Attack */
    { 3000, 138, 20, 0, { 55, 110 }, "OMANYTE" },
    { 3000, 140, 20, 0, { 10, 106 }, "KABUTO" },
    { 6000,  54, 15, 0, { 10, 133 }, "PSYDUCK" },          /* Psyduck: Scratch, Amnesia */
};
static const prize GEN2[] = {
    { 4000,  83, 5, 0xAE, { 226, 14, 97, 163 }, "FARFETCH'D" },   /* Farfetch'd, Gold Berry: Baton Pass, Swords Dance, Agility, Slash */
    { 6000, 207, 5, 0x96, { 89, 40, 68, 17 }, "GLIGAR" },     /* Gligar, MysteryBerry: Earthquake, Poison Sting, Counter, Wing Attack */
};
static const prize GEN4[] = { { 10000, 490, 1, 0, { 294, 145, 346 }, "MANAPHY EGG" } };    /* Tail Glow, Bubble, Water Sport */

const prize *prize_list(int gen, int *n)
{
    *n = gen == 1 ? 9 : gen == 2 ? 2 : gen == 4 ? 1 : 0;
    return gen == 1 ? GEN1 : gen == 2 ? GEN2 : gen == 4 ? GEN4 : 0;
}

uint32_t prize_exp(int gen, const prize *p)
{
    uint32_t lo = 0, hi = 1250000;
    if (p->level <= 1) return 0;
    while (lo < hi) { uint32_t m = (lo + hi) / 2; if (mon_level(gen, p->species, m) >= p->level) hi = m; else lo = m + 1; }
    return lo;
}

static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { wr16(p, v); wr16(p + 2, v >> 16); }
static uint32_t lcrng(uint32_t *s) { *s = *s * 0x41C64E6Du + 0x6073u; return *s >> 16; }
static uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x85EBCA6Bu; x ^= x >> 13; x *= 0xC2B2AE35u; x ^= x >> 16; return x; }

/* capitals, lower case and ' in the Game Boy games' letters, ended by 0x50 */
static void gb_name(uint8_t *d, const char *s)
{
    int i = 0;
    for (; *s; s++) d[i++] = *s == '\'' ? 0xE0 : *s >= 'a' ? (uint8_t)(0xA0 + *s - 'a') : (uint8_t)(0x80 + *s - 'A');
    while (i < GB_NAME) d[i++] = 0x50;
}

int prize_give_gb(gb_save *s, const prize *p, uint32_t rnd, int *box, int *slot)
{
    gb_mon m, out;
    gb_save two = { 0, 0, GB_GS, 2, 14, 0 };    /* only says the record is Gen 2's */
    uint32_t e = prize_exp(2, p);
    uint8_t *d = m.data;
    int i, b;
    for (b = 0; b < s->boxes && gb_box_count(s, b) >= GB_BOX_SLOTS; b++) ;
    if (b == s->boxes) return PRIZE_FULL;
    for (i = 0; i < (int)sizeof m; i++) ((uint8_t *)&m)[i] = 0;
    d[0] = m.list_species = (uint8_t)p->species;
    d[1] = p->item;
    d[6] = 2000 >> 8; d[7] = 2000 & 0xFF;
    d[8] = (uint8_t)(e >> 16); d[9] = (uint8_t)(e >> 8); d[10] = (uint8_t)e;
    for (i = 0; i < 4; i++) { d[2 + i] = (uint8_t)p->moves[i]; d[0x17 + i] = (uint8_t)(p->moves[i] ? move_pp(s->gen, p->moves[i]) : 0); }
    wr16(d + 0x15, mix(rnd));
    d[0x1B] = 70;
    d[0x1F] = p->level;
    gb_name(m.ot, s->gen == 1 ? "STADIUM" : "Stadium");
    gb_name(m.nick, p->name);
    if (s->gen == 1) {
        if (gb_convert_12(&two, &m, &out)) return PRIZE_GEN;
        out.data[7] = 0xA8;                     /* the Gorgeous Box */
        m = out;
    }
    *box = b; *slot = gb_box_count(s, b);
    if (gb_add(s, b, &m)) return PRIZE_FULL;
    gb_dex(s, p->species);
    return PRIZE_OK;
}

int prize_surf_ok(gb_save *s, int box, int slot)
{
    gb_mon_info i;
    int k;
    if (s->gen != 1) return 0;
    gb_box_info(s, box, slot, &i);
    if (!i.present || i.species != 25) return 0;
    for (k = 0; k < 4; k++) if (i.moves[k] == MOVE_SURF) return 0;
    return 1;
}

int prize_surf(gb_save *s, int box, int slot, int forget)
{
    gb_mon m;
    if (forget < 0 || forget > 3 || !prize_surf_ok(s, box, slot) || gb_get(s, box, slot, &m)) return PRIZE_GEN;
    m.data[8 + forget] = MOVE_SURF;
    m.data[0x1D + forget] = (uint8_t)move_pp(1, MOVE_SURF);
    return gb_put(s, box, slot, &m) ? PRIZE_GEN : PRIZE_OK;
}

/* "Egg" in each language (1 Japanese ... 7 Spanish) */
static const uint16_t EGG[7][7] = { { 0x70, 0x8F, 0x65, 0xFFFF },
    { 0x12F, 0x14B, 0x14B, 0xFFFF },
    { 0x139, 0x159, 0x159, 0x14A, 0xFFFF },
    { 0x13F, 0x153, 0x15A, 0x153, 0xFFFF }, { 0x12F, 0x14D, 0xFFFF }, { 0xFFFF }, { 0x132, 0x159, 0x149, 0x15A, 0x153, 0xFFFF } };

int prize_give_egg(nds_save *s, const prize *p, uint32_t rnd, int pearl, int year, int month, int day, int *box, int *slot)
{
    uint8_t q[NDS_PK_SIZE], *to = 0;
    const uint8_t *tr = s->raw + s->general + (s->game == NDS_PT ? 0x68 : 0x64);
    uint32_t id, pid, iv, a, b;
    int i, bx, k, lang = tr[0x19];
    if (s->gen != 4) return PRIZE_GEN;
    for (bx = 0; bx < s->boxes && !to; bx++)
        for (k = 0; k < NDS_BOX_SLOTS; k++) {
            nds_mon_info t;
            nds_box_info(s, bx, k, &t);
            if (!t.present) { to = nds_box_slot(s, bx, k); *box = bx; *slot = k; break; }
        }
    if (!to) return PRIZE_FULL;
    if (lang < 1 || lang > 7 || lang == 6) lang = 2;
    if (year < 2000 || month < 1 || day < 1) { year = 2010; month = day = 1; }
    for (i = 0; i < NDS_PK_SIZE; i++) q[i] = 0;
    id = nds_trainer_id(s);
    rnd = mix(rnd);
    do {
        a = lcrng(&rnd); b = lcrng(&rnd); pid = b << 16 | a;
        iv = lcrng(&rnd) & 0x7FFF; iv |= (lcrng(&rnd) & 0x7FFF) << 15;
    } while (((a ^ b ^ id ^ id >> 16) & 0xFFFF) < 8);
    wr32(q, pid);
    wr16(q + 0x08, p->species);
    wr32(q + 0x0C, id);
    q[0x14] = 10;                                   /* Egg cycles */
    q[0x15] = 93;                                   /* Hydration */
    q[0x17] = (uint8_t)lang;
    for (i = 0; i < 4; i++) { wr16(q + 0x28 + 2 * i, p->moves[i]); q[0x30 + i] = (uint8_t)(p->moves[i] ? move_pp(4, p->moves[i]) : 0); }
    wr32(q + 0x38, iv | 1u << 30);
    q[0x40] = 1 | 2 << 1;                           /* fateful; no gender */
    for (i = 0; i < 7; i++) { wr16(q + 0x48 + 2 * i, EGG[lang - 1][i]); if (EGG[lang - 1][i] == 0xFFFF) break; }
    q[0x5F] = s->game == NDS_DP ? (pearl ? 11 : 10) : tr[0x1C];
    for (i = 0; i < 16; i++) q[0x68 + i] = tr[i];
    q[0x78] = (uint8_t)(year - 2000); q[0x79] = (uint8_t)month; q[0x7A] = (uint8_t)day;   /* met when it hatches */
    if (s->game != NDS_DP) wr16(q + 0x44, 3001);    /* from Pokemon Ranger: where Platinum and HG/SS look... */
    wr16(q + 0x7E, 3001);                           /* ...and where every game does */
    q[0x83] = 4;                                    /* Poke Ball */
    if (s->game == NDS_HGSS) q[0x86] = 4;
    q[0x84] = (uint8_t)((tr[0x18] & 1) << 7);
    nds_encrypt(q, to);
    s->dirty = 1;
    return PRIZE_OK;
}
