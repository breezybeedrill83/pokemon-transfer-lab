/* evolve.c - trade evolutions. See evolve.h. */
#include "evolve.h"
#include "evo_tables.h"
#include "nds_tables.h"
#include "gb_tables.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { wr16(p, (uint16_t)v); wr16(p + 2, (uint16_t)(v >> 16)); }
static void cpy(uint8_t *d, const uint8_t *s, int n) { while (n-- > 0) *d++ = *s++; }
static void zero(void *d, int n) { uint8_t *p = d; while (n-- > 0) *p++ = 0; }

static const uint16_t EVERSTONE[6] = { 0, 0, 0x70, 195, 229, 229 };

/* ---- tables ------------------------------------------------------------ */

int evo_growth5(uint16_t sp) { return sp < 650 ? GROWTH5[sp] : 0; }

const char *move_name(uint16_t move) { return move < 560 ? MOVE_NAME_POOL + MOVE_NAME_INDEX[move] : "?"; }

int move_pp(int gen, uint16_t move)
{
    switch (gen) {
    case 1: return move < sizeof MOVE_PP1 ? MOVE_PP1[move] : 0;
    case 2: return move < sizeof MOVE_PP2 ? MOVE_PP2[move] : 0;
    case 3: return move < sizeof MOVE_PP3 ? MOVE_PP3[move] : 0;
    case 4: return move < sizeof MOVE_PP4 ? MOVE_PP4[move] : 0;
    default: return move < sizeof MOVE_PP5 ? MOVE_PP5[move] : 0;
    }
}

int evo_is_hm(int gen, int hgss, uint16_t m)
{
    switch (gen) {
    case 1: return m == 15 || m == 19 || m == 57 || m == 70 || m == 148;
    case 2: return m == 15 || m == 19 || m == 57 || m == 70 || m == 148 || m == 250 || m == 127;
    case 3: return m == 15 || m == 19 || m == 57 || m == 70 || m == 148 || m == 249 || m == 127 || m == 291;
    case 4: return m == 15 || m == 19 || m == 57 || m == 70 || m == 249 || m == 127 || m == 431 || (hgss ? m == 250 : m == 432);
    default: return m == 15 || m == 19 || m == 57 || m == 70 || m == 127 || m == 291;
    }
}

uint16_t evo_target(int gen, uint16_t sp, uint16_t item, uint16_t partner, int tc)
{
    int i;
    if (EVERSTONE[gen] && item == EVERSTONE[gen]) return 0;
    for (i = 0; i < EVO_RULE_COUNT; i++) {
        const evo_rule *e = &EVO_RULES[i];
        if (e->gen != gen || e->from != sp) continue;
        if (e->kind == 0) return e->to;
        if (e->kind == 1 && !tc && item == e->item) return e->to;
        if (e->kind == 2 && ((sp == 588 && partner == 616) || (sp == 616 && partner == 588))) return e->to;
    }
    return 0;
}

static const uint8_t *name_of(int gen, int lang, uint16_t sp, int *len)
{
    int i;
    for (i = 0; i < EVO_NAME_COUNT; i++)
        if (EVO_NAMES[i].gen == gen && EVO_NAMES[i].lang == lang && EVO_NAMES[i].species == sp) {
            *len = EVO_NAMES[i].len;
            return EVO_NAME_POOL + EVO_NAMES[i].offset;
        }
    return 0;
}

static int level_of(const uint8_t *growth_tab_unused, uint16_t sp, uint32_t exp, int gen)
{
    const uint32_t *t;
    int g, lv = 1;
    (void)growth_tab_unused;
    if (sp >= 650) return 1;
    g = gen == 2 ? GROWTH2[sp < 252 ? sp : 0] : GROWTH5[sp];
    t = EXP_TABLE[g % 6];
    if (exp >= t[99]) return 100;
    while (exp >= t[lv]) lv++;
    return lv;
}

/* moves the new species learns at exactly this level, in order */
static int moves_at(int game, uint16_t sp, int level, uint16_t *out)
{
    int i, k, n = 0;
    for (i = 0; i < EVO_LEARN_COUNT; i++) {
        const evo_learnset *l = &EVO_LEARN[i];
        if (l->game != game || l->species != sp) continue;
        for (k = 0; k < l->count && n < EVO_MAX_LEARN; k++)
            if (EVO_LEARN_POOL[l->offset + 2 * k] == level) out[n++] = EVO_LEARN_POOL[l->offset + 2 * k + 1];
        break;
    }
    return n;
}

static void set_flag(uint8_t *base, int bit) { base[bit >> 3] |= (uint8_t)(1 << (bit & 7)); }
static int get_flag(const uint8_t *base, int bit) { return (base[bit >> 3] >> (bit & 7)) & 1; }

/* ---- move slots per generation ---------------------------------------- */
/* the Pokemon is kept decoded in r while learning: */
static uint8_t work[136];          /* the decoded data of the Pokemon being changed */
static gb_mon work_gb;

static void write_move(evo_result *r, int slot, uint16_t move);
static void store(evo_result *r);

/* offer the new moves: learn while a slot is free, queue the rest */
static void offer(evo_result *r, int game)
{
    uint16_t list[EVO_MAX_LEARN];
    int level, n, i, k;
    switch (r->gen) {
    case 1: level = work_gb.data[3]; break;
    case 2: level = work_gb.data[0x1F]; break;
    case 3: level = level_of(0, r->to, rd32(work + 0x24), 3); break;
    default: level = level_of(0, r->to, rd32(work + 0x10), r->gen); break;
    }
    n = moves_at(game, r->to, level, list);
    for (i = 0; i < n; i++) {
        uint16_t m = list[i];
        int known = 0, free = -1;
        for (k = 0; k < 4; k++) { if (r->moves[k] == m) known = 1; if (!r->moves[k] && free < 0) free = k; }
        if (known) continue;
        if (free >= 0 && !r->nask) { write_move(r, free, m); r->learned[r->nlearned++] = m; }
        else r->ask[r->nask++] = m;
    }
    store(r);
}

static void write_move(evo_result *r, int slot, uint16_t move)
{
    int pp = move_pp(r->gen, move);
    r->moves[slot] = move;
    switch (r->gen) {
    case 1: work_gb.data[8 + slot] = (uint8_t)move; work_gb.data[0x1D + slot] = (uint8_t)pp; break;
    case 2: work_gb.data[2 + slot] = (uint8_t)move; work_gb.data[0x17 + slot] = (uint8_t)pp; break;
    case 3:
        wr16(work + 0x2C + 2 * slot, move);
        work[0x34 + slot] = (uint8_t)pp;
        work[0x28] &= (uint8_t)~(3 << (2 * slot));
        break;
    default:
        wr16(work + 0x28 + 2 * slot, move);
        work[0x30 + slot] = (uint8_t)pp;
        work[0x34 + slot] = 0;
        break;
    }
}

/* ---- Gen 3 coding ------------------------------------------------------ */
static const uint8_t SUB[24][4] = {
    {0,1,2,3},{0,1,3,2},{0,2,1,3},{0,3,1,2},{0,2,3,1},{0,3,2,1},
    {1,0,2,3},{1,0,3,2},{2,0,1,3},{3,0,1,2},{2,0,3,1},{3,0,2,1},
    {1,2,0,3},{1,3,0,2},{2,1,0,3},{3,1,0,2},{2,3,0,1},{3,2,0,1},
    {1,2,3,0},{1,3,2,0},{2,1,3,0},{3,1,2,0},{2,3,1,0},{3,2,1,0},
};
static void g3_dec(const uint8_t *pk, uint8_t *out)
{
    uint32_t pid = rd32(pk), key = pid ^ rd32(pk + 4);
    int i, k;
    cpy(out, pk, 32);
    for (k = 0; k < 4; k++) {
        const uint8_t *s = pk + 32 + 12 * SUB[pid % 24][k];
        for (i = 0; i < 12; i += 4) wr32(out + 32 + 12 * k + i, rd32(s + i) ^ key);
    }
}
static void g3_enc(uint8_t *plain, uint8_t *pk)
{
    uint32_t pid = rd32(plain), key = pid ^ rd32(plain + 4);
    uint16_t sum = 0;
    int i, k;
    for (i = 32; i < 80; i += 2) sum = (uint16_t)(sum + rd16(plain + i));
    wr16(plain + 0x1C, sum);
    cpy(pk, plain, 32);
    for (k = 0; k < 4; k++) {
        uint8_t *d = pk + 32 + 12 * SUB[pid % 24][k];
        for (i = 0; i < 12; i += 4) wr32(d + i, rd32(plain + 32 + 12 * k + i) ^ key);
    }
}
static uint16_t internal3(uint16_t nat)
{
    uint16_t i;
    if (nat < 252) return nat;
    for (i = 252; i < 412; i++) if (nds_national3(i) == nat) return i;
    return 0;
}

/* SaveBlock1 offset -> pointer, touching its section */
static uint8_t *sb1(g3_save *s, uint32_t off, int touch)
{
    int id = 1 + (int)(off / 0xF80);
    if (touch) g3_touch(s, id);
    return g3_section(s, id) + off % 0xF80;
}

static int frlg_national(g3_save *s)
{
    uint8_t *sb2 = g3_section(s, 0);
    return sb2[0x1B] == 0xB9 && rd16(sb1(s, 0x109C, 0)) == 0x6258 && (sb1(s, 0xFE8, 0)[0] & 1);
}

/* ---- writing back ------------------------------------------------------ */
static void store(evo_result *r)
{
    if (r->gen <= 2) gb_put(r->gb, r->box, r->slot, &work_gb);
    else if (r->gen == 3) { g3_enc(work, g3_box_slot(r->g3, r->box, r->slot)); r->g3->dirty = 1; }
    else { nds_encrypt(work, nds_box_slot(r->nds, r->box, r->slot)); r->nds->dirty = 1; }
}

int evo_learn(evo_result *r, uint16_t move, int forget)
{
    int hgss = r->nds && r->nds->game == NDS_HGSS;
    if (forget < 0 || forget > 3) return -1;
    if (evo_is_hm(r->gen, hgss, r->moves[forget])) return -1;
    /* reload the stored data: the caller may have done other work since */
    if (r->gen <= 2) gb_get(r->gb, r->box, r->slot, &work_gb);
    else if (r->gen == 3) g3_dec(g3_box_slot(r->g3, r->box, r->slot), work);
    else nds_decrypt(nds_box_slot(r->nds, r->box, r->slot), work);
    write_move(r, forget, move);
    store(r);
    return 0;
}

/* ---- Gen 1 and 2 ------------------------------------------------------- */
static const int LANGS12[] = { 2, 3, 4, 5, 7 };

static int gb_name_is(const uint8_t *nick, const uint8_t *name)
{
    int i;
    for (i = 0; i < 11; i++) {
        if (nick[i] != name[i]) return 0;
        if (name[i] == 0x50) return 1;
    }
    return 1;
}

int evo_gb(gb_save *s, int box, int slot, int tc, evo_result *r)
{
    gb_mon_info info;
    uint16_t to;
    int i, game;
    zero(r, sizeof *r);
    if (gb_get(s, box, slot, &work_gb)) return 0;
    gb_info(s, &work_gb, &info);
    if (!info.present || info.egg) return 0;
    to = evo_target(s->gen, info.species, s->gen == 2 ? info.item : 0, 0, tc);
    if (!to) return 0;
    r->evolved = 1; r->gen = s->gen; r->from = info.species; r->to = to;
    r->gb = s; r->box = box; r->slot = slot;
    if (s->gen == 2 && info.item) {
        /* an item evolution uses the item up */
        for (i = 0; i < EVO_RULE_COUNT; i++)
            if (EVO_RULES[i].gen == 2 && EVO_RULES[i].from == info.species && EVO_RULES[i].kind == 1) work_gb.data[1] = 0;
    }
    /* name: if it is the old species' name in one of the languages */
    for (i = 0; i < 5; i++) {
        int n1, n2;
        const uint8_t *old = name_of(s->gen, LANGS12[i], r->from, &n1), *nw = name_of(s->gen, LANGS12[i], to, &n2);
        if (old && nw && gb_name_is(work_gb.nick, old)) { cpy(work_gb.nick, nw, 11); break; }
    }
    if (s->gen == 1) {
        work_gb.data[0] = INT1[to];
        work_gb.list_species = INT1[to];
        work_gb.data[5] = RB_TYPE1[to];
        work_gb.data[6] = RB_TYPE2[to];
        for (i = 0; i < 4; i++) r->moves[i] = work_gb.data[8 + i];
        set_flag(s->raw + 0x25A3, to - 1);       /* caught */
        set_flag(s->raw + 0x25B6, to - 1);       /* seen */
        game = EG_RB;
    } else {
        int caught = s->game == GB_C ? 0x2A27 : 0x2A4C, seen = s->game == GB_C ? 0x2A47 : 0x2A6C;
        work_gb.data[0] = (uint8_t)to;
        work_gb.list_species = (uint8_t)to;
        for (i = 0; i < 4; i++) r->moves[i] = work_gb.data[2 + i];
        set_flag(s->raw + caught, to - 1);
        set_flag(s->raw + seen, to - 1);
        game = s->game == GB_C ? EG_C : EG_GS;
    }
    s->dirty = 1;
    offer(r, game);
    return 1;
}

/* ---- Gen 3 ------------------------------------------------------------- */
static const uint16_t SEEN3[4][2] = { { 0, 0 }, { 0x938, 0x3A8C }, { 0x988, 0x3B24 }, { 0x5F8, 0x3A18 } };   /* by g3 game */

int evo_g3(g3_save *s, int box, int slot, evo_result *r)
{
    uint8_t *pk = g3_box_slot(s, box, slot);
    uint16_t sp, item, to;
    int lang, i, n1, n2, game;
    const uint8_t *old, *nw;
    zero(r, sizeof *r);
    if (!pk) return 0;
    g3_dec(pk, work);
    {   uint16_t sum = 0; for (i = 32; i < 80; i += 2) sum = (uint16_t)(sum + rd16(work + i)); if (sum != rd16(work + 0x1C)) return 0; }
    if ((work[0x13] & 4) || ((rd32(work + 0x48) >> 30) & 1)) return 0;   /* Egg */
    sp = nds_national3(rd16(work + 0x20));
    item = rd16(work + 0x22);
    to = evo_target(3, sp, item, 0, 0);
    if (!to) return 0;
    r->evolved = 1; r->gen = 3; r->from = sp; r->to = to;
    r->g3 = s; r->box = box; r->slot = slot;
    for (i = 0; i < EVO_RULE_COUNT; i++)
        if (EVO_RULES[i].gen == 3 && EVO_RULES[i].from == sp && EVO_RULES[i].kind == 1 && EVO_RULES[i].item == item) {
            /* FireRed/LeafGreen keep the item for a non-Kanto result without the National Dex */
            if (s->game != G3_FRLG || to <= 151 || frlg_national(s)) wr16(work + 0x22, 0);
            break;
        }
    wr16(work + 0x20, internal3(to));
    lang = work[0x12];
    old = name_of(3, lang, sp, &n1); nw = name_of(3, lang, to, &n2);
    if (old && nw) {
        int same = 1;
        for (i = 0; i < 10; i++) { if (work[8 + i] != old[i]) { same = 0; break; } if (old[i] == 0xFF) break; }
        if (same) {     /* as the game writes a species name: name, end mark, zeros */
            int end = 0;
            for (i = 0; i < 10; i++) { if (end) work[8 + i] = 0; else { work[8 + i] = nw[i]; if (nw[i] == 0xFF) end = 1; } }
        }
    }
    for (i = 0; i < 4; i++) r->moves[i] = rd16(work + 0x2C + 2 * i);
    /* Pokedex: caught and seen in SaveBlock2, seen copies in SaveBlock1 */
    {
        uint8_t *sb2 = g3_section(s, 0);
        int g = s->game == G3_E ? 2 : s->game == G3_FRLG ? 3 : 1;
        set_flag(sb2 + 0x28, to - 1);
        set_flag(sb2 + 0x5C, to - 1);
        g3_touch(s, 0);
        for (i = 0; i < 2; i++) {
            uint32_t off = SEEN3[g][i] + (uint32_t)((to - 1) >> 3);
            *sb1(s, off, 1) |= (uint8_t)(1 << ((to - 1) & 7));
        }
    }
    game = s->game == G3_E ? EG_E : s->game == G3_FRLG ? EG_FRLG : EG_RS;
    offer(r, game);
    return 1;
}

/* ---- Gen 4 and 5 ------------------------------------------------------- */
static const evo_ability *ability_of(uint16_t sp)
{
    int i;
    for (i = 0; i < EVO_ABILITY_COUNT; i++) if (EVO_ABILITY[i].species == sp) return &EVO_ABILITY[i];
    return 0;
}

void nds_dex4(nds_save *s, uint16_t sp, int gender, int lang)
{
    static const uint16_t DEX4[] = { 0x12DC, 0x1328, 0x12B8 };   /* DP, Pt, HGSS, in the general block */
    uint8_t *d = s->raw + s->general + DEX4[s->game == NDS_DP ? 0 : s->game == NDS_PT ? 1 : 2];
    int bit = sp - 1, g1 = gender == 1;
    uint8_t *caught = d + 4, *seen = d + 4 + 0x40, *first = d + 4 + 0x80, *second = d + 4 + 0xC0;
    set_flag(caught, bit);
    if (!get_flag(seen, bit)) {
        if (g1) { set_flag(first, bit); set_flag(second, bit); }
        else { first[bit >> 3] &= (uint8_t)~(1 << (bit & 7)); second[bit >> 3] &= (uint8_t)~(1 << (bit & 7)); }
    } else if (get_flag(first, bit) == get_flag(second, bit)) {
        if (g1) set_flag(second, bit); else second[bit >> 3] &= (uint8_t)~(1 << (bit & 7));
    }
    set_flag(seen, bit);
    if (sp == 422 && (d[0x108] & 3) == 3) d[0x108] &= 0xFE;      /* Shellos: the West Sea one seen first */
    if (s->game != NDS_DP) {     /* language flags (D/P keep them for a few species only, none of these) */
        int l = lang - 1, li;
        if (l == 3) li = 4; else if (l == 4) li = 3; else if (l > 5) li = 0; else if (l < 0) li = 1; else li = l;
        d[0x108 + (s->game == NDS_HGSS ? 0x3C : 0x20) + sp] |= (uint8_t)(1 << (li & 7));
    }
}

static void dex5(nds_save *s, uint16_t sp, int gender, int shiny, int lang)
{
    uint8_t *d = s->raw + (s->game == NDS_B2W2 ? 0x21400 : 0x21600);
    int bit = sp - 1, region = (shiny ? 2 : 0) | (gender & 1), k, shown = 0;
    set_flag(d + 0x5C + region * 0x54, bit);
    set_flag(d + 0x8, bit);
    for (k = 0; k < 4; k++) shown |= get_flag(d + 0x1AC + k * 0x54, bit);
    if (!shown) set_flag(d + 0x1AC + region * 0x54, bit);
    if (sp <= 493) {
        int li = lang - 1;
        if (li > 5) li--;
        if (li >= 0 && li <= 5) set_flag(d + (s->game == NDS_B2W2 ? 0x328 : 0x320), bit * 7 + li);
    }
}

int evo_nds(nds_save *s, int box, int slot, uint16_t partner, evo_result *r)
{
    uint8_t *pk = nds_box_slot(s, box, slot);
    uint16_t sp, item, to;
    uint32_t pid;
    int i, lang, gender, game;
    const evo_ability *ab;
    zero(r, sizeof *r);
    if (!pk || !nds_decrypt(pk, work)) return 0;
    if ((rd32(work + 0x38) >> 30) & 1) return 0;
    sp = rd16(work + 0x08); item = rd16(work + 0x0A);
    to = evo_target(s->gen, sp, item, partner, 0);
    if (!to) return 0;
    r->evolved = 1; r->gen = s->gen; r->from = sp; r->to = to;
    r->nds = s; r->box = box; r->slot = slot;
    for (i = 0; i < EVO_RULE_COUNT; i++)
        if (EVO_RULES[i].gen == s->gen && EVO_RULES[i].from == sp && EVO_RULES[i].kind == 1 && EVO_RULES[i].item == item) { wr16(work + 0x0A, 0); break; }
    wr16(work + 0x08, to);
    pid = rd32(work);
    ab = ability_of(to);
    if (ab) {
        uint8_t a1, a2, h;
        if (s->gen == 4) {
            int hg = s->game == NDS_HGSS;
            a1 = ab->a4[hg ? 2 : 0]; a2 = ab->a4[hg ? 3 : 1];
            work[0x15] = (pid & 1) && a2 ? a2 : a1;
        } else {
            int b2 = s->game == NDS_B2W2;
            a1 = ab->a5[b2 ? 3 : 0]; a2 = ab->a5[b2 ? 4 : 1]; h = ab->a5[b2 ? 5 : 2];
            if (work[0x42] & 1) work[0x15] = h;
            else work[0x15] = ((pid >> 16) & 1) && a2 ? a2 : a1;
        }
    }
    lang = work[0x17];
    if (!((rd32(work + 0x38) >> 31) & 1)) {      /* not nicknamed: the new species' name */
        int n; const uint8_t *nw = name_of(s->gen, lang, to, &n);
        if (nw) cpy(work + 0x48, nw, 22);
    }
    for (i = 0; i < 4; i++) r->moves[i] = rd16(work + 0x28 + 2 * i);
    gender = (work[0x40] >> 1) & 3;
    if (s->gen == 4) { nds_dex4(s, to, gender, lang); game = s->game == NDS_DP ? EG_DP : s->game == NDS_PT ? EG_PT : EG_HGSS; }
    else {
        uint32_t ot = rd32(work + 0x0C);
        int shiny = ((ot & 0xFFFF) ^ (ot >> 16) ^ (pid >> 16) ^ (pid & 0xFFFF)) < 8;
        dex5(s, to, gender, shiny, lang);
        game = s->game == NDS_BW ? EG_BW : EG_B2W2;
    }
    offer(r, game);
    return 1;
}
