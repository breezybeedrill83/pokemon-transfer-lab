/* summary.c - the summary screen's data. See summary.h. */
#include "summary.h"
#include "nds.h"
#include "evolve.h"
#include "items.h"
#include "summary_tables.h"
#include "gb_tables.h"
#include "nds_tables.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void zero(void *d, int n) { uint8_t *p = d; while (n-- > 0) *p++ = 0; }

const char *ability_name(int a) { return a > 0 && a < 165 ? ABILITY_POOL + ABILITY_INDEX[a] : "-"; }
const char *nature_name(int n) { return n >= 0 && n < 25 ? NATURE_POOL + NATURE_INDEX[n] : "-"; }
const char *game_name_of(int v)
{
    if (v == 15) return "COLOSSEUM/XD";
    return v > 0 && v < 24 && GAME_POOL[GAME_INDEX[v]] ? GAME_POOL + GAME_INDEX[v] : "?";
}
const char *language_name(int l)
{
    static const char *const L[] = { "-", "JAPANESE", "ENGLISH", "FRENCH", "ITALIAN", "GERMAN", "-", "SPANISH", "KOREAN" };
    return l >= 0 && l <= 8 ? L[l] : "?";
}
const char *ball_name(int b)
{
    if (b >= 1 && b <= 16) return item_name_gen(4, (uint16_t)b);
    if (b >= 17 && b <= 24) return item_name_gen(4, (uint16_t)(492 + b - 17));
    if (b == 25) return item_name_gen(4, 576);
    return "-";
}

static void defaults(summary *o, int gen)
{
    zero(o, sizeof *o);
    o->gen = gen;
    o->gender = o->ot_gender = -1;
    o->nature = o->ability = o->friendship = o->ball = o->language = o->version = -1;
    o->met_level = o->met_year = o->met_month = o->met_day = o->met_location = -1;
}

static void bad_egg(summary *o)
{
    static const char t[] = "BAD EGG";
    int i;
    o->bad = o->egg = 1;
    for (i = 0; t[i]; i++) o->nick[i] = t[i];
    o->nick[i] = 0;
}

static int isqrt_ceil(uint32_t v) { uint32_t r = 0; while (r * r < v) r++; return (int)r; }

static int level_from(uint16_t sp, uint32_t exp, int gen)
{
    const uint32_t *t;
    int g, lv = 1;
    if (sp >= 650) return 1;
    g = gen <= 2 ? GROWTH2[sp < 252 ? sp : 0] : sp < 494 ? GROWTH[sp] : evo_growth5(sp);
    t = EXP_TABLE[g % 6];
    if (exp >= t[99]) return 100;
    while (exp >= t[lv]) lv++;
    return lv;
}

/* Gen 3-5 stats */
static void stats345(summary *o)
{
    /* a nature raises stat n/5 and lowers n%5, in the order ATK DEF SPE SPA SPD (indexes 1-5) */
    int up = o->nature >= 0 ? o->nature / 5 + 1 : 0, dn = o->nature >= 0 ? o->nature % 5 + 1 : 0;
    if (up == dn) up = dn = 0;
    const uint8_t *b5 = BASE5[o->species < 650 ? o->species : 0];
    int L = o->level, i, b[6];
    for (i = 0; i < 6; i++) b[i] = b5[i];
    for (i = 0; i < FORM_STATS_COUNT; i++)
        if (FORM_STATS[i][0] == o->species && FORM_STATS[i][1] == o->form) {
            int k; for (k = 0; k < 6; k++) b[k] = FORM_STATS[i][2 + k];
        }
    for (i = 0; i < 6; i++) {
        int v = (2 * b[i] + o->ivs[i] + o->evs[i] / 4) * L / 100;
        if (i == ST_HP) v = o->species == 292 ? 1 : v + L + 10;
        else {
            v += 5;
            if (up == i) v = v * 110 / 100;
            if (dn == i) v = v * 90 / 100;
        }
        o->stats[i] = v;
    }
}


/* ---- Gen 1 and 2 ------------------------------------------------------- */
static int sum_gb(const gb_save *s, const gb_mon *mp, summary *o)
{
    gb_mon m = *mp;
    const uint8_t *d;
    int i, dv[5], se[5], L;
    defaults(o, s->gen);
    d = m.data;
    o->present = 1;
    gb_text(m.nick, 11, o->nick);
    gb_text(m.ot, 11, o->ot);
    if (s->gen == 1) {
        uint32_t exp = ((uint32_t)d[0x0E] << 16) | ((uint32_t)d[0x0F] << 8) | d[0x10];
        o->species = NAT1[d[0]];
        o->level = d[3];
        o->exp = exp;
        o->tid = be16(d + 0x0C);
        for (i = 0; i < 4; i++) { o->moves[i] = d[8 + i]; o->pp[i] = d[0x1D + i] & 0x3F; o->ppups[i] = d[0x1D + i] >> 6; }
        for (i = 0; i < 5; i++) se[i] = be16(d + 0x11 + 2 * i);
        dv[1] = d[0x1B] >> 4; dv[2] = d[0x1B] & 15; dv[3] = d[0x1C] >> 4; dv[4] = d[0x1C] & 15;
    } else {
        uint32_t exp = ((uint32_t)d[0x08] << 16) | ((uint32_t)d[0x09] << 8) | d[0x0A];
        o->species = d[0];
        o->egg = m.list_species == 0xFD;
        o->item = d[1];
        o->level = d[0x1F];
        o->exp = exp;
        o->tid = be16(d + 6);
        for (i = 0; i < 4; i++) { o->moves[i] = d[2 + i]; o->pp[i] = d[0x17 + i] & 0x3F; o->ppups[i] = d[0x17 + i] >> 6; }
        for (i = 0; i < 5; i++) se[i] = be16(d + 0x0B + 2 * i);
        dv[1] = d[0x15] >> 4; dv[2] = d[0x15] & 15; dv[3] = d[0x16] >> 4; dv[4] = d[0x16] & 15;
        o->friendship = d[0x1B];
        o->pokerus = d[0x1C] ? ((d[0x1C] & 15) ? 1 : 2) : 0;
        o->shiny = (be16(d + 0x15) & 0x2FFF) == 0x2AAA;
        if (o->species < 252) {
            int gv = BASE2[o->species][6];
            o->gender = gv == 255 ? 2 : gv == 254 ? 1 : gv == 0 ? 0 : (dv[1] > (gv >> 4) ? 0 : 1);
        }
        if (s->game == GB_C && (d[0x1D] | d[0x1E])) {       /* Crystal's caught data */
            o->met_level = d[0x1D] & 0x3F;
            o->ot_gender = d[0x1E] >> 7;
            o->met_location = d[0x1E] & 0x7F;
        }
    }
    dv[0] = ((dv[1] & 1) << 3) | ((dv[2] & 1) << 2) | ((dv[3] & 1) << 1) | (dv[4] & 1);
    L = o->level;
    for (i = 0; i < 5; i++) {
        int q = isqrt_ceil((uint32_t)se[i]); if (q > 255) q = 255;
        int base = s->gen == 1 ? BASE1[o->species < 152 ? o->species : 0][i]
                               : BASE2[o->species < 252 ? o->species : 0][i];
        int v = ((base + dv[i]) * 2 + q / 4) * L / 100;
        o->stats[i] = i == 0 ? v + L + 10 : v + 5;
        o->ivs[i] = dv[i]; o->evs[i] = se[i];
    }
    if (s->gen == 2) {     /* Special splits into Sp. Atk and Sp. Def, same DV and stat experience */
        int q = isqrt_ceil((uint32_t)se[4]); if (q > 255) q = 255;
        const uint8_t *b = BASE2[o->species < 252 ? o->species : 0];
        o->stats[4] = ((b[4] + dv[4]) * 2 + q / 4) * L / 100 + 5;
        o->stats[5] = ((b[5] + dv[4]) * 2 + q / 4) * L / 100 + 5;
        o->ivs[5] = dv[4]; o->evs[5] = se[4];
    } else { o->stats[5] = o->ivs[5] = o->evs[5] = -1; }
    for (i = 0; i < 4; i++) o->ppmax[i] = o->moves[i] ? move_pp(s->gen, o->moves[i]) * (5 + o->ppups[i]) / 5 : 0;
    return 1;
}

int summary_gb(gb_save *s, int box, int slot, summary *o)
{
    gb_mon m;
    if (gb_get(s, box, slot, &m)) { defaults(o, s->gen); return 0; }
    return sum_gb(s, &m, o);
}

/* a record held outside a save (the Gen 1-2 Box); Gen 2 shows Crystal's caught
   data when it's there */
int summary_gb_mon(int gen, const gb_mon *m, summary *o)
{
    gb_save ctx;
    ctx.raw = 0; ctx.size = 0; ctx.gen = gen; ctx.game = gen == 1 ? GB_RBY : GB_C; ctx.boxes = 0; ctx.dirty = 0;
    return sum_gb(&ctx, m, o);
}

/* ---- Gen 3 ------------------------------------------------------------- */
static const uint8_t SUB[24][4] = {
    {0,1,2,3},{0,1,3,2},{0,2,1,3},{0,3,1,2},{0,2,3,1},{0,3,2,1},
    {1,0,2,3},{1,0,3,2},{2,0,1,3},{3,0,1,2},{2,0,3,1},{3,0,2,1},
    {1,2,0,3},{1,3,0,2},{2,1,0,3},{3,1,0,2},{2,3,0,1},{3,2,0,1},
    {1,2,3,0},{1,3,2,0},{2,1,3,0},{3,1,2,0},{2,3,1,0},{3,2,1,0},
};

int summary_g3(const uint8_t *pk, int deoxys_form, summary *o)
{
    uint8_t p[80];
    uint32_t pid = rd32(pk), key = pid ^ rd32(pk + 4), iv;
    uint16_t sum = 0, origins;
    int i, k, blank = 1;
    defaults(o, 3);
    for (i = 0; i < 80; i++) if (pk[i]) { blank = 0; break; }
    if (blank) return 0;
    for (i = 0; i < 32; i++) p[i] = pk[i];
    for (k = 0; k < 4; k++) {
        const uint8_t *sb = pk + 32 + 12 * SUB[pid % 24][k];
        for (i = 0; i < 12; i += 4) wr32(p + 32 + 12 * k + i, rd32(sb + i) ^ key);
    }
    for (i = 32; i < 80; i += 2) sum = (uint16_t)(sum + rd16(p + i));
    o->present = 1;
    if (sum != rd16(pk + 0x1C) || (p[0x13] & 1)) { bad_egg(o); return 1; }
    if (!rd16(p + 0x20)) { o->present = 0; return 0; }
    o->species = nds_national3(rd16(p + 0x20));
    if (o->species == 386) o->form = deoxys_form;
    iv = rd32(p + 0x48);
    o->egg = (p[0x13] & 4) || ((iv >> 30) & 1);
    o->language = p[0x12];
    nds_text3(p + 8, 10, o->language, o->nick);
    nds_text3(p + 0x14, 7, o->language, o->ot);
    o->tid = rd16(p + 4); o->sid = rd16(p + 6);
    o->item = rd16(p + 0x22);
    o->exp = rd32(p + 0x24);
    o->friendship = p[0x29];
    for (i = 0; i < 4; i++) { o->moves[i] = rd16(p + 0x2C + 2 * i); o->pp[i] = p[0x34 + i]; o->ppups[i] = (p[0x28] >> (2 * i)) & 3; }
    {   static const int ev_ofs[6] = { 0, 1, 2, 3, 4, 5 };   /* HP ATK DEF SPE SPA SPD */
        for (i = 0; i < 6; i++) o->evs[i] = p[0x38 + ev_ofs[i]]; }
    o->pokerus = p[0x44] ? ((p[0x44] & 15) ? 1 : 2) : 0;
    o->met_location = p[0x45];
    origins = rd16(p + 0x46);
    o->met_level = origins & 0x7F;
    o->version = (origins >> 7) & 15;
    o->ball = (origins >> 11) & 15;
    o->ot_gender = origins >> 15;
    o->ivs[ST_HP] = iv & 31; o->ivs[ST_ATK] = (iv >> 5) & 31; o->ivs[ST_DEF] = (iv >> 10) & 31;
    o->ivs[ST_SPE] = (iv >> 15) & 31; o->ivs[ST_SPA] = (iv >> 20) & 31; o->ivs[ST_SPD] = (iv >> 25) & 31;
    o->ability = nds_ability3(o->species, (int)(iv >> 31));
    o->nature = (int)(pid % 25);
    o->pid = pid;
    o->gender = nds_gender3(o->species, pid);
    o->shiny = (o->tid ^ o->sid ^ (pid >> 16) ^ (pid & 0xFFFF)) < 8;
    o->fateful = (int)(rd32(p + 0x4C) >> 31);
    o->level = level_from(o->species, o->exp, 3);
    stats345(o);
    for (i = 0; i < 4; i++) o->ppmax[i] = o->moves[i] ? move_pp(3, o->moves[i]) * (5 + o->ppups[i]) / 5 : 0;
    return 1;
}

/* ---- Gen 4 and 5 ------------------------------------------------------- */
int summary_nds(const uint8_t *pk, int gen, summary *o)
{
    uint8_t p[136];
    uint32_t pid, iv;
    int i, valid;
    defaults(o, gen);
    valid = nds_decrypt(pk, p);
    if (!rd16(p + 8)) return 0;
    o->present = 1;
    if (!valid || (p[4] & 4)) { bad_egg(o); return 1; }
    pid = rd32(p);
    o->species = rd16(p + 8);
    o->item = rd16(p + 0x0A);
    o->tid = rd16(p + 0x0C); o->sid = rd16(p + 0x0E);
    o->exp = rd32(p + 0x10);
    o->friendship = p[0x14];
    o->ability = p[0x15];
    o->language = p[0x17];
    for (i = 0; i < 6; i++) o->evs[i] = p[0x18 + i];
    for (i = 0; i < 4; i++) { o->moves[i] = rd16(p + 0x28 + 2 * i); o->pp[i] = p[0x30 + i]; o->ppups[i] = p[0x34 + i]; }
    iv = rd32(p + 0x38);
    o->ivs[ST_HP] = iv & 31; o->ivs[ST_ATK] = (iv >> 5) & 31; o->ivs[ST_DEF] = (iv >> 10) & 31;
    o->ivs[ST_SPE] = (iv >> 15) & 31; o->ivs[ST_SPA] = (iv >> 20) & 31; o->ivs[ST_SPD] = (iv >> 25) & 31;
    o->egg = (iv >> 30) & 1;
    o->fateful = p[0x40] & 1;
    o->gender = (p[0x40] >> 1) & 3;
    o->form = p[0x40] >> 3;
    o->nature = gen == 5 ? p[0x41] : (int)(pid % 25);
    o->pid = pid;
    if (gen == 4) { nds_text4(p + 0x48, 22, o->nick); nds_text4(p + 0x68, 16, o->ot); }
    else { nds_text5(p + 0x48, 22, o->nick); nds_text5(p + 0x68, 16, o->ot); }
    o->version = p[0x5F];
    o->met_year = 2000 + p[0x7B]; o->met_month = p[0x7C]; o->met_day = p[0x7D];
    o->met_location = rd16(p + 0x80);
    o->pokerus = p[0x82] ? ((p[0x82] & 15) ? 1 : 2) : 0;
    o->ball = p[0x83];
    if (gen == 4 && p[0x86] > o->ball) o->ball = p[0x86];
    o->met_level = p[0x84] & 0x7F;
    o->ot_gender = p[0x84] >> 7;
    o->shiny = (o->tid ^ o->sid ^ (pid >> 16) ^ (pid & 0xFFFF)) < 8;
    o->level = level_from(o->species, o->exp, gen);
    stats345(o);
    for (i = 0; i < 4; i++) o->ppmax[i] = o->moves[i] ? move_pp(gen, o->moves[i]) * (5 + o->ppups[i]) / 5 : 0;
    return 1;
}
