/* mix.c - record mixing. See mix.h. */
#include "mix.h"
#include "nds.h"
#include "ticket.h"

/* ---- where things are ---- */
typedef struct { uint16_t flags, vars, sys, bases, tv, news, man, trend, day, daystep, daymail, gift, seen2, seen3, tower, towers, towersize, party, size; } map;
static const map RS = { 0x1220, 0x1340, 0x800, 0x1A08, 0x2738, 0x2ABC, 0x2D94, 0x2DD4, 0x2F9C, 80, 160, 0x3A7C, 0x938, 0x3A8C, 0xA8, 0x14C, 0xA4, 0x238, 0x3AC0 };
static const map EM = { 0x1270, 0x139C, 0x860, 0x1A9C, 0x27CC, 0x2B50, 0x2E28, 0x2E68, 0x3030, 140, 80, 0x3B14, 0x988, 0x3B24, 0x64C, 0x738, 0xEC, 0x238, 0x3D88 };
#define LADY      0x3B58            /* Emerald's SaveBlock1 */
#define MY_APPR   0xB2              /* and SaveBlock2: the save id is bits 3-4 */
#define APPR      0xDC
#define HALL1     0x21C
#define HALL2     0x57C

#define BASES 20
#define BASE  160
#define SHOWS 25
#define MIXED 24                    /* the last place is never used */
#define SHOW  36
#define NEWS  16
#define APPR_SIZE 68

typedef struct {
    const map *m;
    uint8_t *b1, *b2;
    int e;
} game;

/* what one game sends */
typedef struct {
    uint8_t bases[BASES * BASE], tv[SHOWS * SHOW], news[NEWS * 4], man[64], trend[40], mail[2][56], tower[0xEC], lady[64], appr[2][APPR_SIZE];
    uint8_t hall1[9][2][16], hall2[2][28];
    uint8_t mons, full[2];          /* Day Care Pokemon; 1 if that one can't take mail */
} packet;

#define MAIL(g, i) ((g)->m->day + (g)->m->daymail + ((g)->e ? 140 : 56) * (i))

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | rd16(p + 2) << 16; }
static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { wr16(p, v); wr16(p + 2, v >> 16); }
static void cp(uint8_t *d, const uint8_t *s, uint32_t n) { while (n--) *d++ = *s++; }
static void zero(uint8_t *d, uint32_t n) { while (n--) *d++ = 0; }
static int eq(const uint8_t *a, const uint8_t *b, uint32_t n) { while (n--) if (*a++ != *b++) return 0; return 1; }
static void swap(uint8_t *a, uint8_t *b, uint32_t n) { while (n--) { uint8_t t = *a; *a++ = *b; *b++ = t; } }

static uint32_t seed;
static uint32_t rnd16(void) { seed = seed * 0x41C64E6Du + 0x6073u; return seed >> 16; }

static int flag(const game *g, int f) { return g->b1[g->m->flags + f / 8] >> (f & 7) & 1; }

/* text: 0xFF ends it, 0xFC starts a control code */
static int length(const uint8_t *s) { int n = 0; while (n < 32 && s[n] != 0xFF) n++; return n; }
static void strip(uint8_t *s)
{
    static const uint8_t LEN[] = { 1, 2, 2, 2, 4, 2, 2, 1, 2, 1, 1, 3, 2, 2, 2, 1, 3, 2, 2, 2, 2, 1, 1, 1, 1 };
    int i = 0, o = 0, n = length(s);
    while (i < n) {
        if (s[i] == 0xFC) { i++; i += i < n && s[i] < sizeof LEN ? LEN[s[i]] : 0; }
        else s[o++] = s[i++];
    }
    s[o] = 0xFF;
}
static int kana(const uint8_t *s, int n) { while (n-- && *s != 0xFF) { if (*s <= 0xA0 && *s) return 1; s++; } return 0; }

/* ---- Secret Bases ---- */
#define REG(b)    ((b)[1] >> 6)     /* 0 not registered, 1 registered, 2 new */
#define TOREG(b)  ((b)[1] & 15)
static void set_reg(uint8_t *b, int v) { b[1] = (uint8_t)((b[1] & 0x3F) | v << 6); }
static void set_toreg(uint8_t *b, int v) { b[1] = (uint8_t)((b[1] & 0xF0) | v); }
static void base_clear(const game *g, uint8_t *b) { uint8_t lang = g->e ? 0 : b[13]; int i; zero(b, BASE); b[13] = lang; for (i = 0; i < 7; i++) b[2 + i] = 0xFF; }

static int owner_is(const uint8_t *b, int gender, const uint8_t *id, const uint8_t *name)
{
    int i;
    if ((b[1] >> 4 & 1) != gender || !eq(b + 9, id, 4)) return 0;
    for (i = 0; i < 7 && (b[2 + i] != 0xFF || name[i] != 0xFF); i++) if (b[2 + i] != name[i]) return 0;
    return 1;
}
/* the player's own bases carry the party they'd fight with */
static void base_party(const game *g)
{
    uint8_t *p = g->b1 + g->m->bases + 0x34;
    int i, j, n = 0;
    if (g->e && !p[-0x34]) return;
    zero(p, BASE - 0x34);
    for (i = 0; i < 6; i++) {
        const uint8_t *k = g->b1 + g->m->party + 100 * i;
        g3_mon_info m;
        uint8_t ev[6];
        uint32_t sum = 0;
        g3_mon_decode(k, &m);
        if (!m.present || m.egg) continue;
        g3_mon_evs(k, ev);
        for (j = 0; j < 6; j++) sum += ev[j];
        wr32(p + 4 * n, m.pid);
        for (j = 0; j < 4; j++) wr16(p + 0x18 + 8 * n + 2 * j, m.moves[j]);
        wr16(p + 0x48 + 2 * n, m.species);
        wr16(p + 0x54 + 2 * n, m.item);
        p[0x60 + n] = k[0x54];
        p[0x66 + n] = (uint8_t)(sum / 6);
        n++;
    }
}
static void base_put(const game *g, int i, const uint8_t *b, int from_rs)
{
    uint8_t *d = g->b1 + g->m->bases + BASE * i;
    cp(d, b, BASE);
    set_reg(d, 2);
    if (g->e && from_rs) d[13] = 2;             /* English */
}
static void base_try(const game *g, const uint8_t *b, int from_rs)
{
    uint8_t *mine = g->b1 + g->m->bases;
    int i;
    if (!b[0]) return;
    for (i = 0; i < BASES; i++) if (mine[BASE * i] == b[0]) {       /* that spot is taken */
        uint8_t *d = mine + BASE * i;
        if (i && TOREG(d) != 1 && (REG(d) != 2 || TOREG(b) == 1)) base_put(g, i, b, from_rs);
        return;
    }
    for (i = 1; i < BASES; i++) if (!mine[BASE * i]) { base_put(g, i, b, from_rs); return; }
    for (i = 1; i < BASES; i++) if (!REG(mine + BASE * i) && !TOREG(mine + BASE * i)) { base_put(g, i, b, from_rs); return; }
}
static void bases_mix(const game *g, uint8_t *theirs, int from_rs)
{
    uint8_t *mine = g->b1 + g->m->bases, *b;
    int i, j, r;
    if (!flag(g, 0x60)) return;                 /* no Secret Power yet */
    for (i = 0; i < BASES; i++) {               /* my own base, as they have it */
        b = theirs + BASE * i;
        if (b[0] && owner_is(b, g->b2[8], g->b2 + 10, g->b2)) { base_clear(g, b); break; }
    }
    for (i = 1; i < BASES; i++) {               /* bases we both have: keep the newer one */
        b = mine + BASE * i;
        if (!b[0]) continue;
        if (REG(b) == 1) set_toreg(b, 1);
        for (j = 0; j < BASES; j++) {
            uint8_t *t = theirs + BASE * j;
            if (!t[0] || !owner_is(b, t[1] >> 4 & 1, t + 9, t + 2)) continue;
            if (rd16(b + 14) > rd16(t + 14)) base_clear(g, t);
            else { set_toreg(t, TOREG(b)); base_clear(g, b); }
            break;
        }
    }
    for (i = 0; i < BASES; i++) if (theirs[BASE * i]) theirs[BASE * i + 1] &= (uint8_t)~0x20;      /* not fought today */
    if (g->e) for (i = 0; i < BASES; i++) {
        b = theirs + BASE * i;
        if (TOREG(b) == 1) { base_try(g, b, from_rs); base_clear(g, b); }
    }
    base_try(g, theirs, from_rs);               /* theirs, then those they registered, then the rest */
    for (r = 1; r >= 0; r--) for (i = 1; i < BASES; i++) if (REG(theirs + BASE * i) == r) base_try(g, theirs + BASE * i, from_rs);
    for (i = 1; i < BASES; i++) { b = mine + BASE * i; if (TOREG(b) == 1) { set_reg(b, 1); set_toreg(b, 0); } }
    for (i = 1; i < BASES - 1; i++) for (j = i + 1; j < BASES; j++) {
        uint8_t *c = mine + BASE * j;
        b = mine + BASE * i;
        if ((!REG(b) && REG(c) == 1) || (REG(b) == 2 && REG(c) != 2)) swap(b, c, BASE);
    }
    for (i = 1; i < BASES; i++) if (REG(mine + BASE * i) == 2) set_reg(mine + BASE * i, 0);
    if ((mine[0] || !g->e) && rd16(mine + 14) != 0xFFFF) wr16(mine + 14, rd16(mine + 14) + 1);
}

/* ---- TV ---- */
static int group(int k) { return k >= 1 && k <= 20 ? 2 : k > 20 && k <= 40 ? 3 : k > 40 && k <= 60 ? 4 : 0; }
static int first_mix(const uint8_t *t) { int i; for (i = 5; i < MIXED; i++) if (!t[SHOW * i]) return i; return -1; }
static int try_show(uint8_t *d, uint8_t *s, const uint8_t *id)
{
    int k = group(s[0]);
    if (!k) return 0;
    if (id[0] == s[34] && id[1] == s[35]) return 0;
    if (k == 3) {
        if (id[0] == s[32] && id[1] == s[33]) return 0;
        cp(s + 32, s + 30, 2); cp(s + 30, id, 2);
    } else { cp(s + 34, s + 32, 2); cp(s + 32, id, 2); }
    cp(d, s, SHOW);
    d[1] = 1;
    if (k == 4) wr16(d + 22, 1);                /* a swarm: starts tomorrow */
    return 1;
}
static void pack_list(uint8_t *t, int from, int to, int size)
{
    int i, j;
    for (i = from; i < to; i++) if (!t[size * i]) for (j = i + 1; j < to; j++) if (t[size * j]) {
        cp(t + size * i, t + size * j, (uint32_t)size); zero(t + size * j, (uint32_t)size); break;
    }
}
static int seen(const game *g, uint32_t species)
{
    int n = species < 412 ? nds_national3((uint16_t)species) : 0;
    if (!n) return 0;
    n--;
    return (g->b2[0x5C + n / 8] & g->b1[g->m->seen2 + n / 8] & g->b1[g->m->seen3 + n / 8]) >> (n & 7) & 1;
}
/* kind, and where its two species are (0: none); from the 13th on, Emerald's only */
static const uint8_t SPECIES_AT[][3] = {
    { 1, 2, 0 }, { 2, 0, 0 }, { 3, 2, 0 }, { 4, 6, 0 }, { 5, 2, 28 }, { 6, 2, 0 }, { 7, 10, 20 }, { 21, 16, 0 }, { 22, 0, 0 }, { 23, 12, 14 }, { 24, 4, 0 }, { 25, 8, 4 }, { 41, 0, 0 },
    { 8, 18, 2 }, { 9, 0, 0 }, { 10, 22, 2 }, { 11, 0, 0 }, { 12, 0, 0 }, { 26, 0, 0 }, { 27, 0, 0 }, { 28, 0, 0 }, { 29, 0, 0 }, { 30, 2, 10 }, { 31, 8, 0 }, { 32, 0, 0 },
    { 33, 6, 4 }, { 34, 0, 0 }, { 35, 0, 0 }, { 36, 4, 6 }, { 37, 0, 0 }, { 38, 0, 0 }, { 39, 0, 0 },
};
static void tv_mix(const game *g, uint8_t *theirs, int me, const uint8_t *const id[2])
{
    uint8_t *t[2], *mine = g->b1 + g->m->tv;
    int i, j, done, n;
    t[me] = mine; t[!me] = theirs;
    for (;;) {
        done = 0;
        for (i = 0; i < 2; i++) {
            uint8_t *s = 0; int to;
            for (j = 0; j < MIXED && !s; j++) if (!t[i][SHOW * j + 1] && (uint8_t)(t[i][SHOW * j] - 1) < 60) s = t[i] + SHOW * j;
            if (!s) { if (++done == 2) goto mixed; continue; }
            to = first_mix(t[!i]);
            if (to >= 0) try_show(t[!i] + SHOW * to, s, id[!i]);
            zero(s, SHOW);
        }
    }
mixed:
    pack_list(mine, 0, 5, SHOW); pack_list(mine, 5, MIXED, SHOW);
    for (i = 5, n = 0; i < MIXED; i++) n += !mine[SHOW * i];
    for (i = 0; i < 5 - n; i++) zero(mine + SHOW * (5 + i), SHOW);          /* keeps five places free */
    pack_list(mine, 0, 5, SHOW); pack_list(mine, 5, MIXED, SHOW);
    for (i = 0; i < MIXED; i++) {
        uint8_t *s = mine + SHOW * i;
        int known = 0;
        if (!s[0]) continue;
        for (j = 0; j < (g->e ? 32 : 13); j++) if (SPECIES_AT[j][0] == s[0]) {
            known = 1;
            for (n = 1; n < 3; n++) if (SPECIES_AT[j][n] && !seen(g, rd16(s + SPECIES_AT[j][n]))) s[1] = 0;
        }
        if (!known) s[1] = 0;
        if (s[0] == 36) {                       /* Battle Frontier: three or four of them */
            int f = s[13];
            if (((f >= 1 && f <= 2) || (f >= 5 && f <= 13)) && !seen(g, rd16(s + 8))) s[1] = 0;
            if (f == 2 && !seen(g, rd16(s + 10))) s[1] = 0;
        }
        if ((s[0] == 7 || s[0] == 41) && !flag(g, g->m->sys + 4)) s[1] = 0; /* not before the Hall of Fame */
    }
}
static void news_mix(const game *g, uint8_t *theirs, int me)
{
    uint8_t *t[2], *mine = g->b1 + g->m->news;
    int i, j, k, to;
    t[me] = mine; t[!me] = theirs;
    for (i = 0; i < NEWS; i++) for (j = 0; j < 2; j++) {
        uint8_t *s = t[j] + 4 * i, *d = t[!j];
        if (!s[0]) continue;
        for (to = 0; to < NEWS && d[4 * to]; to++) ;
        for (k = 0; k < NEWS && d[4 * k] != s[0]; k++) ;
        if (to == NEWS || k < NEWS) continue;
        d[4 * to] = s[0]; d[4 * to + 1] = 1; cp(d + 4 * to + 2, s + 2, 2);
    }
    for (i = 0; i < NEWS; i++) if (mine[4 * i] > (g->e ? 4 : 3)) zero(mine + 4 * i, 4);
    pack_list(mine, 0, NEWS, 4);
    if (!flag(g, g->m->sys + 4)) for (i = 0; i < NEWS; i++) mine[4 * i + 1] = 0;
}

/* ---- Dewford's trends: both games end with the same five ---- */
static int trendier(const uint8_t *a, const uint8_t *b)
{
    uint32_t x = rd16(a), y = rd16(b), v[2][5] = { { x & 127, x >> 7 & 127, rd16(a + 2), rd16(a + 4), rd16(a + 6) }, { y & 127, y >> 7 & 127, rd16(b + 2), rd16(b + 4), rd16(b + 6) } };
    int i;
    for (i = 0; i < 5; i++) if (v[0][i] != v[1][i]) return v[0][i] > v[1][i];
    return 1;
}
static void trend_mix(const game *g, const uint8_t *a, const uint8_t *b)
{
    uint8_t all[80];
    int n = 0, i, j;
    for (i = 0; i < 10; i++) {
        const uint8_t *s = i < 5 ? a + 8 * i : b + 8 * (i - 5);
        for (j = 0; j < n && !eq(all + 8 * j + 4, s + 4, 4); j++) ;
        if (j == n) n++;
        else if ((rd16(all + 8 * j) & 127) >= (rd16(s) & 127)) continue;
        cp(all + 8 * j, s, 8);
    }
    for (i = 0; i < n; i++) for (j = i + 1; j < n; j++) if (trendier(all + 8 * j, all + 8 * i)) swap(all + 8 * i, all + 8 * j, 8);
    cp(g->b1 + g->m->trend, all, 40);
}

/* ---- the Mauville old man changes places ---- */
static void man_mix(const game *g, uint8_t *m, int from_rs, int any_rs)
{
    int i;
    if (g->e && any_rs) switch (m[0]) {         /* Emerald notes the language; Ruby and Sapphire don't */
    case 2:                                     /* the trader */
        for (i = 0; i < 4; i++) {
            uint8_t *s = m + 5 + 11 * i;
            if (from_rs) {
                if (s[0] == 0xFC && s[1] == 0x15) { strip(s); m[50 + i] = 1; }
                else m[50 + i] = 2;
            }
        }
        break;
    case 3: if (from_rs) for (i = 0; i < 4; i++) if (m[4 + i]) m[52 + i] = 2; break;    /* the storyteller */
    case 0: if (from_rs) m[0x2A] = 2; break;
    case 1: if (from_rs) m[2] = 2; break;
    case 4: if (from_rs) m[0x20] = 2; break;
    }
    cp(g->b1 + g->m->man, m, 64);
    m = g->b1 + g->m->man;                      /* he hasn't met this player today */
    if (m[0] == 0) m[0x29] = 0;
    else if (m[0] == 1 || m[0] == 3) m[1] = 0;
    else if (m[0] == 2) m[49] = 0;
    wr16(g->b1 + g->m->vars + 2 * 0x10, g->e ? 69 : 69u + m[0]);
}

/* ---- Day Care mail: each gives the other a Pokemon's mail, if both have a Pokemon
   that isn't holding anything ---- */
static void mail_mix(const game *g, packet *const p[2], int me, int any_rs, const game *both, const uint8_t *id0)
{
    uint32_t keep = seed;
    int i, j, at[2] = { -1, -1 };
    seed = rd16(id0);
    if (g->e && any_rs) for (i = 0; i < 2; i++) for (j = 0; j < p[i]->mons; j++) {
        uint8_t *m = p[i]->mail[j];
        int name = 2, nick = 2;
        if (!rd16(m + 32)) continue;
        if (length(m + 36) <= 5) name = 1; else strip(m + 36);
        if (m[44] == 0xFC && m[45] == 0x15) { strip(m + 44); nick = 1; }
        if (!both[i].e) m[55] = (uint8_t)(name | nick << 4);
    }
    for (i = 0; i < 2; i++) {
        int a = p[i]->mons > 0 && !p[i]->full[0], b = p[i]->mons > 1 && !p[i]->full[1];
        int x = rd16(p[i]->mail[0] + 32) != 0, y = rd16(p[i]->mail[1] + 32) != 0;
        if (a && b) at[i] = x == y ? (int)(rnd16() % 2) : y;
        else if (a || b) at[i] = b;
    }
    if (at[0] >= 0 && at[1] >= 0) swap(p[0]->mail[at[0]], p[1]->mail[at[1]], 56);
    for (i = 0; i < 2; i++) cp(g->b1 + MAIL(g, i), p[me]->mail[i], 56);
    seed = keep;
}

/* ---- Battle Tower ---- */
static void tower_sum(uint8_t *r, int size) { uint32_t s = 0; int i; for (i = 0; i < size - 4; i += 4) s += rd32(r + i); wr32(r + size - 4, s); }
/* Emerald's number for each of Ruby and Sapphire's trainer classes (54 and 55 have none) */
static const uint8_t CLASS[77] = { 11, 1, 6, 13, 14, 15, 16, 17, 3, 18, 12, 19, 20, 21, 23, 7, 10, 25, 26, 27, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 9, 22, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 4, 53, 54, 55, 56, 28, 57, 58, 43, 43, 5, 59, 60, 61, 62, 63, 64, 65, 66, 2, 68, 69, 70, 8, 24, 71, 67, 0, 72, 73, 74 };
#define RS_YOUNGSTER 36
#define EM_YOUNGSTER 43
static int three(const uint8_t *party) { return rd16(party) && rd16(party + 44) && rd16(party + 88); }

/* a record from one kind of game in the other's layout; 0 if it's empty */
static int tower_turn(const uint8_t *s, uint8_t *d, int to_e)
{
    static const uint16_t SAYS[12] = { 0xC3A, 0xC3A, 0xC01, 0xA2A, 0x607, 0xC01, 0x1039, 0x122E, 0xC04, 0xA3D, 0x630, 0xC04 };
    int i;
    zero(d, to_e ? 0xEC : 0xA4);
    if (!three(s + (to_e ? 0x1C : 0x34))) return 0;
    cp(d, s, 0x1C);                             /* level, class, streak, name, ID, greeting */
    if (to_e) {
        d[1] = s[1] < sizeof CLASS ? CLASS[s[1]] : EM_YOUNGSTER;
        for (i = 0; i < 12; i++) wr16(d + 0x1C + 2 * i, SAYS[i]);
        cp(d + 0x34, s + 0x1C, 132);
        d[0xE4] = 2;
        tower_sum(d, 0xEC);
    } else {
        for (i = 0; i < (int)sizeof CLASS && (CLASS[i] != s[1] || i == 54 || i == 55); i++) ;
        d[1] = (uint8_t)(i < (int)sizeof CLASS ? i : RS_YOUNGSTER);
        cp(d + 0x1C, s + 0x34, 132);
        tower_sum(d, 0xA4);
    }
    return 1;
}
/* in the place of the same player's, an empty one, or one of those with the shortest
   streak. A friend with no streak leaves the list as it is (the games could drop a
   real record for it). */
static void tower_mix(const game *g, const uint8_t *r)
{
    uint8_t *list = g->b2 + g->m->towers;
    const int z = g->m->towersize;
    int i, j, n = 0, at = -1;
    uint32_t low = 0x10000;
    if (!rd16(r + 2)) return;
    for (i = 0; i < 5 && at < 0; i++) {
        const uint8_t *k = list + z * i;
        if (!eq(k + 12, r + 12, 4)) continue;
        for (j = 0; j < 7 && k[4 + j] == r[4 + j] && r[4 + j] != 0xFF; j++) ;
        if (j == 7 || k[4 + j] == r[4 + j]) at = i;
    }
    for (i = 0; i < 5 && at < 0; i++) if (!rd16(list + z * i + 2)) at = i;
    if (at < 0) {
        for (i = 0; i < 5; i++) { uint32_t w = rd16(list + z * i + 2); if (w < low) { low = w; n = 0; } if (w == low) n++; }
        j = (int)(rnd16() % (uint32_t)n);
        for (i = 0; i < 5; i++) if (rd16(list + z * i + 2) == low && j-- == 0) at = i;
    }
    cp(list + z * at, r, (uint32_t)z);
}

/* ---- two Emeralds: the Lilycove lady, Apprentices, the Ranking Hall ---- */
static void lady_mix(const game *g, const uint8_t *theirs)
{
    uint8_t *l = g->b1 + LADY;
    int was_quiz = l[0] == 0, asked = l[0x2C], i;
    cp(l, theirs, 64);
    if (l[0] == 0) { l[1] = 0; l[0x2A] = 0; wr16(l + 0x16, 0xFFFF); }
    else if (l[0] == 1) l[1] = 0;
    else if (l[0] == 2) {
        l[1] = 0;
        if (l[2] == 5 || l[3] == 5) { l[4] = 0xFF; l[2] = l[3] = l[0x0C] = 0; l[0x0D] = (uint8_t)(rnd16() % 5); }
    }
    if (was_quiz && asked < 16 && l[0] == 0) {  /* not the question this player just had */
        for (i = 0; i < 4 && l[0x2B] == asked; i++) l[0x2B] = (uint8_t)(rnd16() % 16);
        if (l[0x2B] == asked) l[0x2B] = (uint8_t)((asked + 1) % 16);
        l[0x2C] = (uint8_t)asked;
    }
}
#define NEXT(g) ((g)->b2[MY_APPR] >> 3 & 3)
static void appr_get(const game *g, uint8_t d[2][APPR_SIZE])
{
    const uint8_t *s = g->b2 + APPR, *me = g->b2 + 10;
    int i, others = 0, mine = 0, at = 0, old = 0;
    cp(d[0], s, APPR_SIZE);
    d[1][56] = 0xFF;
    for (i = 0; i < 2; i++) {
        int k = (i + NEXT(g)) % 3 + 1;
        if (s[APPR_SIZE * k + 56] == 0xFF) continue;
        if (eq(s + APPR_SIZE * k + 52, me, 4)) { mine++; old = k; } else { others++; at = k; }
    }
    if (!others && mine) { others = mine; at = old; }
    if (others == 2) at = rnd16() > 0x3333 ? NEXT(g) + 1 : (NEXT(g) + 1) % 3 + 1;
    if (others) cp(d[1], s + APPR_SIZE * at, APPR_SIZE);
}
static void appr_mix(const game *g, uint8_t theirs[2][APPR_SIZE])
{
    uint8_t *mine = g->b2 + APPR;
    int i, j, n = 0, at = 0, next = NEXT(g);
    for (i = 0; i < 2; i++) {
        if (theirs[i][56] == 0xFF) continue;
        for (j = 0; j < 4 && !(eq(mine + APPR_SIZE * j + 52, theirs[i] + 52, 4) && mine[APPR_SIZE * j + 2] == theirs[i][2]); j++) ;
        if (j == 4) { n++; at = i; }
    }
    if (n == 1) cp(mine + APPR_SIZE * (next + 1), theirs[at], APPR_SIZE);
    if (n == 2) for (i = 0; i < 2; i++) cp(mine + APPR_SIZE * (((i ^ 1) + next) % 3 + 1), theirs[i], APPR_SIZE);
    if (n) g->b2[MY_APPR] = (uint8_t)((g->b2[MY_APPR] & ~0x18) | (next + n) % 3 << 3);
}
static void str(uint8_t *d, const uint8_t *s) { int i = 0; do d[i] = s[i]; while (s[i] != 0xFF && ++i < 8); }
static void hall_get(const game *g, packet *p)
{
    /* Tower singles, doubles, multis, Dome, Palace, Arena, Factory, Pike, Pyramid */
    static const uint16_t BEST[9] = { 0xCF0, 0xCF4, 0xCF8, 0xD14, 0xDD0, 0xDDE, 0xDEA, 0xE08, 0xE1E };
    int i, j;
    for (i = 0; i < 9; i++) for (j = 0; j < 2; j++) {
        uint8_t *d = p->hall1[i][j];
        cp(d, g->b2 + 10, 4); cp(d + 4, g->b2 + BEST[i] + 2 * j, 2); str(d + 6, g->b2); d[14] = 2;
    }
    for (j = 0; j < 2; j++) {
        uint8_t *d = p->hall2[j];
        cp(d, g->b2 + 10, 4); cp(d + 4, g->b2 + 0xEF1 + 4 * j, 4); cp(d + 8, g->b2 + 0xCFC + 2 * j, 2);
        str(d + 10, g->b2); str(d + 18, g->b2 + 0xEE1 + 8 * j); d[26] = 2;
    }
}
/* the best three of the three there and the new one; a player is only there once.
   ids: how many bytes of ID come first; the streak is right after them */
static void hall_best(uint8_t *list, const uint8_t *fresh, int ids, int size)
{
    uint8_t all[4 * 28];
    int i, j, known = 0;
    cp(all, list, (uint32_t)(3 * size)); zero(all + 3 * size, (uint32_t)size);
    for (i = 0; i < 3; i++) if (eq(all + size * i, fresh, (uint32_t)ids)) {
        known = 1;
        if (rd16(all + size * i + ids) < rd16(fresh + ids)) cp(all + size * i, fresh, (uint32_t)size);
    }
    if (!known) cp(all + 3 * size, fresh, (uint32_t)size);
    for (i = 0; i < 3; i++) {
        uint32_t top = 0; int at = -1;
        for (j = 0; j < 4; j++) if (rd16(all + size * j + ids) > top) { top = rd16(all + size * j + ids); at = j; }
        if (at < 0) return;
        cp(list + size * i, all + size * at, (uint32_t)size);
        wr16(all + size * at + ids, 0);
    }
}

/* ---- the whole exchange ---- */
static void take(const game *g, packet *p, int any_rs)
{
    const map *m = g->m;
    int i;
    base_party(g);
    for (i = 0; i < 5; i++) if (group(g->b1[m->tv + SHOW * i]) == 2) g->b1[m->tv + SHOW * i + 1] = 0;
    zero((uint8_t *)p, sizeof *p);
    cp(p->bases, g->b1 + m->bases, sizeof p->bases);
    cp(p->tv, g->b1 + m->tv, sizeof p->tv);
    cp(p->news, g->b1 + m->news, sizeof p->news);
    cp(p->man, g->b1 + m->man, 64);
    cp(p->trend, g->b1 + m->trend, 40);
    for (i = 0; i < 2; i++) {
        g3_mon_info k;
        g3_mon_decode(g->b1 + m->day + m->daystep * i, &k);
        p->mons = (uint8_t)(p->mons + (k.present != 0));
        p->full[i] = !k.present || k.item;
        cp(p->mail[i], g->b1 + MAIL(g, i), 56);
    }
    cp(p->tower, g->b2 + m->tower, m->towersize);
    if (!g->e) return;
    if (any_rs) {                               /* Emerald leaves out or changes what Ruby and Sapphire don't know */
        for (i = 0; i < MIXED; i++) {
            uint8_t *s = p->tv + SHOW * i;
            if ((s[0] == 25 && s[10] > 88) || (s[0] == 23 && s[18] > 88) || (s[0] == 7 && (s[29] == 1) != (s[30] == 1))) zero(s, SHOW);
        }
        for (i = 0; i < BASES; i++) if (p->bases[BASE * i + 13] == 1) base_clear(g, p->bases + BASE * i);
        for (i = 0; i < p->mons; i++) {
            uint8_t *n = p->mail[i] + 36;
            int k;
            if (!rd16(p->mail[i] + 32) || (p->mail[i][55] & 15) == 1) continue;
            strip(n);
            for (k = length(n); k < 6; k += 2) { n[k] = 0xFC; n[k + 1] = 7; }
            n[k] = 0xFF;
        }
        return;
    }
    for (i = 0; i < 4; i++) if (rd16(p->tower + 0x34 + 44 * i)) strip(p->tower + 0x34 + 44 * i + 0x20);
    tower_sum(p->tower, 0xEC);
    cp(p->lady, g->b1 + LADY, 64);
    appr_get(g, p->appr);
    hall_get(g, p);
}

static int count(const uint8_t *t, int from, int to, int size) { int i, n = 0; for (i = from; i < to; i++) n += t[size * i] != 0; return n; }
static uint32_t mark(const uint8_t *p, int n) { uint32_t h = 1; while (n--) h = h * 31 + *p++; return h; }    /* has it changed? */

/* p: both games' packets, used up here; was: this game's own, as it sent it */
static void give(const game *g, packet *const p[2], int me, const game *both, const packet *was, mix_side *r)
{
    const map *m = g->m;
    const int rs = !both[!me].e, any_rs = rs || !g->e;
    const uint8_t *const id[2] = { both[0].b2 + 10, both[1].b2 + 10 };
    packet *q = p[!me];
    uint8_t turned[0xEC], *const bases = g->b1 + m->bases, *const tv = g->b1 + m->tv, *const news = g->b1 + m->news;
    int i, j, n;
    uint32_t k;

    mail_mix(g, p, me, any_rs, both, id[0]);
    for (i = 0; i < 2; i++) r->mail |= !eq(g->b1 + MAIL(g, i), was->mail[i], 56) && (rd16(was->mail[i] + 32) || rd16(g->b1 + MAIL(g, i) + 32));

    bases_mix(g, q->bases, rs);
    r->no_power = (uint8_t)!flag(g, 0x60);
    r->bases = (uint8_t)count(bases, 1, BASES, BASE);
    for (i = 1; i < BASES; i++) if (bases[BASE * i]) {
        const uint8_t *b = bases + BASE * i;
        for (j = 1; j < BASES && !(was->bases[BASE * j] && owner_is(was->bases + BASE * j, b[1] >> 4 & 1, b + 9, b + 2)); j++) ;
        r->bases_new = (uint8_t)(r->bases_new + (j == BASES));
    }

    if (g->e && any_rs) for (j = 0; j < 2; j++) if (!both[j].e) for (i = 0; i < MIXED; i++) {
        uint8_t *s = p[j]->tv + SHOW * i;
        if (s[0] == 7) s[30] = kana(s + 12, 8) ? 1 : 2;
    }
    n = count(tv, 5, MIXED, SHOW);
    tv_mix(g, q->tv, me, id);
    i = count(tv, 5, MIXED, SHOW); r->shows_new = (uint8_t)(i > n ? i - n : 0);
    n = count(news, 0, NEWS, 4);
    news_mix(g, q->news, me);
    i = count(news, 0, NEWS, 4); r->news_new = (uint8_t)(i > n ? i - n : 0);
    man_mix(g, q->man, rs, any_rs);
    r->man = g->b1[m->man] != was->man[0];
    trend_mix(g, p[0]->trend, p[1]->trend);
    r->trend = !eq(g->b1 + m->trend + 4, was->trend + 4, 4);

    k = mark(g->b2 + m->towers, 5 * m->towersize);
    if (g->e == !rs) tower_mix(g, q->tower);
    else if (tower_turn(q->tower, turned, g->e)) tower_mix(g, turned);
    r->tower = k != mark(g->b2 + m->towers, 5 * m->towersize);
    if (!any_rs) {
        lady_mix(g, q->lady);
        r->lady = g->b1[LADY] != was->lady[0];
        k = mark(g->b2 + APPR, 4 * APPR_SIZE);
        appr_mix(g, q->appr);
        r->apprentices = k != mark(g->b2 + APPR, 4 * APPR_SIZE);
        k = mark(g->b2 + HALL1, 1032);
        for (i = 0; i < 9; i++) for (j = 0; j < 2; j++) hall_best(g->b2 + HALL1 + 16 * 3 * (2 * i + j), q->hall1[i][j], 4, 16);
        for (j = 0; j < 2; j++) hall_best(g->b2 + HALL2 + 28 * 3 * j, q->hall2[j], 8, 28);
        r->hall = k != mark(g->b2 + HALL1, 1032);
    }
    i = m->sys + 0x34; g->b1[m->flags + i / 8] |= (uint8_t)(1 << (i & 7));      /* has mixed records */
}

/* an Eon Ticket meant to be passed on: 1 if the save has one to give */
static int gift_take(const game *g, int really)
{
    uint8_t *k = g->b1 + g->m->gift;
    uint32_t s = 0;
    int i;
    for (i = 4; i < 16; i++) s += k[i];
    if (!k[4] || !k[5] || rd16(k + 6) != 275 || s != rd32(k)) return 0;
    if (really) { if (--k[5] == 0) zero(k, 16); else wr32(k, s - 1); }
    return 1;
}

/* SaveBlock1 in one piece, and back into its four sections */
static void gather(g3_save *s, game *g, uint8_t *room)
{
    uint32_t i, o;
    g->e = s->game == G3_E;
    g->m = g->e ? &EM : &RS;
    g->b2 = g3_section(s, 0);
    g->b1 = room;
    for (i = 0; i < 4; i++) { o = i * G3_SECTOR_DATA; cp(room + o, g3_section(s, 1 + (int)i), g->m->size - o < G3_SECTOR_DATA ? g->m->size - o : G3_SECTOR_DATA); }
}
static void scatter(g3_save *s, const game *g)
{
    uint32_t i, o;
    for (i = 0; i < 4; i++) { o = i * G3_SECTOR_DATA; cp(g3_section(s, 1 + (int)i), g->b1 + o, g->m->size - o < G3_SECTOR_DATA ? g->m->size - o : G3_SECTOR_DATA); g3_touch(s, 1 + (int)i); }
    g3_touch(s, 0);
}

int mix_records(g3_save *a, g3_save *b, uint8_t *room, uint32_t rnd, mix_report *out)
{
    g3_save *const s[2] = { a, b };
    game g[2];
    packet *p[2], *q[2];
    int i;
    for (i = 0; i < 2; i++) if (s[i]->game != G3_RS && s[i]->game != G3_E) return MIX_GAME;
    zero((uint8_t *)out, sizeof *out);
    seed = rnd;
    for (i = 0; i < 2; i++) {
        gather(s[i], &g[i], room + 0x3E00 * i);
        p[i] = (packet *)(room + 0x7C00 + 0x1600 * i);
        q[i] = (packet *)(room + 0xA800 + 0x1600 * i);
    }
    for (i = 0; i < 2; i++) take(&g[i], p[i], !g[0].e || !g[1].e);
    for (i = 0; i < 2; i++) {
        cp((uint8_t *)q[0], (const uint8_t *)p[0], sizeof(packet)); cp((uint8_t *)q[1], (const uint8_t *)p[1], sizeof(packet));
        give(&g[i], q, i, g, p[i], &out->side[i]);
    }
    for (i = 0; i < 2 && !out->eon; i++) if (gift_take(&g[i], 0)) {
        ticket_save t = { 0, s[!i], 0 };
        const ticket *k = ticket_get(&t, 0);    /* in these three games the Eon Ticket comes first */
        scatter(s[!i], &g[!i]);
        if (ticket_state(&t, k) != TICKET_NO || ticket_add(&t, k)) continue;
        gather(s[!i], &g[!i], room + 0x3E00 * !i);
        gift_take(&g[i], 1);
        out->eon = (uint8_t)(i + 1);
    }
    for (i = 0; i < 2; i++) scatter(s[i], &g[i]);
    return MIX_OK;
}
