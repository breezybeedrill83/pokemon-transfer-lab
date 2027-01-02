/* Mart tests: the Watts file, both shops, and every game's money. Needs no
   saves: it builds small blank ones (not playable) for each game.
   gcc -std=c99 -Ilib -o marttest test/mart_test.c lib/mart.c lib/items.c lib/mgift.c lib/g3.c lib/gb.c lib/nds.c lib/common.c
   ./marttest [EMERALD.sav] [-o FOLDER]      -o also writes the blank saves, for core/sim */
#include <stdio.h>
#include <string.h>
#include "mart.h"
#include "items.h"
#include "mgift.h"

static uint8_t raw[0x80000], before[0x80000];
static g3_save g3; static gb_save gb; static nds_save nds; static item_store st;
static int fails;
static const char *outdir;
static void check(const char *what, const char *who, int ok) { if (!ok) { printf("FAIL %s: %s\n", who, what); fails++; } }
static void w32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t r32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t build(int game)        /* IG-like: 0 R, 1 G, 2 C, 3 RS, 4 E, 5 FRLG, 6 DP, 7 Pt, 8 HGSS, 9 BW, 10 B2W2 */
{
    memset(raw, 0, sizeof raw);
    if (game < 3) {
        memset(&gb, 0, sizeof gb); gb.raw = raw; gb.size = 0x8000;
        gb.gen = game ? 2 : 1; gb.game = game == 0 ? GB_RBY : game == 1 ? GB_GS : GB_C; gb.boxes = game ? 14 : 12;
        raw[0x2009] = 1; raw[0x200A] = 2;
        if (!game) { raw[0x30C1] = 0xFF; raw[0x284C] = 0x80; raw[0x2605] = 1; }
        for (int b = 0; b < gb.boxes; b++) raw[game ? (b < 7 ? 0x4000 + b * 1104 : 0x6000 + (b - 7) * 1104) + 1 : (b < 6 ? 0x4000 + b * 1122 : 0x6000 + (b - 6) * 1122) + 1] = 0xFF;
        if (game) raw[game == 2 ? 0x247F + 1 : 0x247E + 1] = 0xFF;
        gb_commit(&gb);
        return 0x8000;
    }
    if (game < 6) {
        for (int i = 0; i < 14; i++) {
            uint8_t *s = raw + i * 0x1000; uint32_t sum = 0;
            if (i == 0) {
                w32(s + 10, 0x12345678);
                if (game == 4) { w32(s + 0xAC, 0xA5C3F017); s[0x900] = 1; }
                if (game == 5) { w32(s + 0xAC, 1); w32(s + 0xF20, 0x5EED1234); }
            }
            for (int k = 0; k < 0xF80; k += 4) sum += r32(s + k);
            sum = (sum >> 16) + sum;
            s[0xFF4] = (uint8_t)i; s[0xFF6] = (uint8_t)sum; s[0xFF7] = (uint8_t)(sum >> 8);
            w32(s + 0xFF8, 0x08012025); w32(s + 0xFFC, 5);
        }
        return 0x20000;
    }
    if (game < 9) {
        static const uint32_t G[3] = { 0xC100, 0xCF2C, 0xF628 }, S0[3] = { 0xC100, 0xCF2C, 0xF700 }, SL[3] = { 0x121E0, 0x121E4, 0x12310 };
        int k = game - 6;
        for (int p = 0; p < 2; p++) {
            uint8_t *a = raw + p * 0x40000 + G[k], *b = raw + p * 0x40000 + S0[k] + SL[k];
            w32(a - 0x14, 3 + p); w32(a - 0xC, G[k]); w32(a - 8, 0x20060623);
            w32(b - 0x14, 3 + p); w32(b - 0xC, SL[k]); w32(b - 8, 0x20060623);
        }
    }
    memset(&nds, 0, sizeof nds); nds.raw = raw; nds.gen = 5; nds.game = game == 9 ? NDS_BW : NDS_B2W2;
    if (game >= 9) nds_commit(&nds);
    return 0x80000;
}
static int reopen(int game, uint32_t size)
{
    if (game < 3) return gb_open(&gb, raw, size) || (gb.gen == 2 && item_open_gb(&st, &gb));
    if (game < 6) return g3_open(&g3, raw, size) || item_open_g3(&st, &g3);
    return nds_open(&nds, raw, size) || item_open_nds(&st, &nds);
}
static uint32_t money(int game) { return game < 3 ? money_gb(&gb) : game < 6 ? money_g3(&g3) : money_nds(&nds); }
static void set_money(int game, uint32_t v) { if (game < 3) money_set_gb(&gb, v); else if (game < 6) money_set_g3(&g3, v); else money_set_nds(&nds, v); }
static void commit(int game) { if (game < 3) gb_commit(&gb); else if (game < 6) g3_commit(&g3); else nds_commit(&nds); }

int main(int argc, char **argv)
{
    static const char *const N[11] = { "Red", "Gold", "Crystal", "Ruby", "Emerald", "FireRed", "Diamond", "Platinum", "HeartGold", "Black", "Black2" };
    static const int WANT[11] = { 0, GB_GS, GB_C, G3_RS, G3_E, G3_FRLG, NDS_DP, NDS_PT, NDS_HGSS, NDS_BW, NDS_B2W2 };
    const char *real = 0;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-o") && i + 1 < argc) outdir = argv[++i]; else real = argv[i];

    /* the Watts file */
    uint8_t f[64], old[64]; uint32_t v;
    watts_init(f, 0); check("new file reads 0", "watts", !watts_read(f, &v) && v == 0);
    for (uint32_t i = 1; i < 500; i++) {
        uint32_t want = i * 1997 % 1000000;
        memcpy(old, f, 64); uint32_t at = watts_update(f, want);
        check("update", "watts", !watts_read(f, &v) && v == want);
        for (int cut = 0; cut < 32; cut++) {               /* the write stops after cut bytes */
            uint8_t t[64]; uint32_t o, a; memcpy(t, old, 64); memcpy(t + at, f + at, cut);
            watts_read(old, &o); check("cut write keeps a good balance", "watts", !watts_read(t, &a) && (a == o || a == want));
        }
    }
    memset(f, 0x55, 64); check("junk refused", "watts", watts_read(f, &v) != 0);

    for (int g = 0; g < 11; g++) {
        uint32_t size = build(g);
        check("opens", N[g], !reopen(g, size));
        int got = g < 3 ? gb.game : g < 6 ? g3.game : nds.game;
        check("right game", N[g], got == (g ? WANT[g] : GB_RBY));
        static const uint32_t T[] = { 0, 9, 10, 123456, 999999 };
        for (int i = 0; i < 5; i++) { set_money(g, T[i]); check("money reads back", N[g], money(g) == T[i]); commit(g); check("valid after saving", N[g], !reopen(g, size) && money(g) == T[i]); }
        if (g >= 9) { set_money(g, 9999999); commit(g); check("7 digits", N[g], !reopen(g, size) && money(g) == 9999999); }
        set_money(g, 50000); commit(g); reopen(g, size);
        if (outdir) { char p[300]; snprintf(p, sizeof p, "%s/%s.sav", outdir, N[g]); FILE *o = fopen(p, "wb"); fwrite(raw, 1, size, o); fclose(o); }
        if (g == 5) {                                       /* before and after the game gives the cases */
            check("no TM Case yet", N[g], !mart_has_place(&st, 301) && mart_give(&st, 301, 1) == ITEM_ERR_NOT_HERE);
            check("no Berry Pouch yet", N[g], !mart_has_place(&st, 170) && mart_give(&st, 170, 1) == ITEM_ERR_NOT_HERE);
            uint8_t *k = g3_section(&g3, 1) + 0x3B8; k[0] = 364 & 255; k[1] = 1; k[2] = 0x35; k[3] = 0x12; k[4] = 365 & 255; k[5] = 1; k[6] = 0x35; k[7] = 0x12;
            g3_touch(&g3, 1);
        }
        int n; const mart_item *m = mart_list(g < 3 ? 2 : g < 6 ? 3 : g < 9 ? 4 : 5, &n);
        check("a shop only for Gens 3-5", N[g], g >= 3 ? n > 0 : m == 0);
        if (!m) continue;
        for (int i = 0; i < n; i++) {
            check(item_name(&st, m[i].item), N[g], mart_room(&st, m[i].item) > 0 && !mart_give(&st, m[i].item, 2));
        }
        commit(g); check("valid after buying", N[g], !reopen(g, size));
        for (int i = 0; i < n; i++) check("bought two", N[g], mart_have(&st, m[i].item) == 2);
        if (g == 5) { const uint8_t *q = g3_section(&g3, 1); check("case and pouch bytes", N[g], q[0x464] == (320 & 255) && q[0x465] == 1 && q[0x466] == (0x34 ^ 2) && q[0x467] == 0x12 && q[0x54C] == 169 && q[0x54E] == (0x34 ^ 2)); }
        check("nothing else there", N[g], item_entries(&st) == (g == 5 ? 10 : n));
        check("money untouched", N[g], money(g) == 50000);
        int room = item_room(&st, m[0].item);
        check("over the limit refused", N[g], item_add(&st, m[0].item, room + 1) == ITEM_ERR_FULL && item_count(&st, m[0].item) == 2);
        check("up to the limit", N[g], !item_add(&st, m[0].item, room) && !item_room(&st, m[0].item));
    }
    {   /* Pikachu 2's gifts: each price buys that gift */
        uint8_t it = 0; int i, w, last = 0;
        for (i = 0; (w = mg_pikachu2_gift(i, &it)) != 0; i++) { check("gift", "pikachu 2", mg_pikachu2_item(w) == it && w > last); last = w; }
        check("eleven gifts", "pikachu 2", i == 11 && last == 999);
    }

    if (real) {                                            /* a real save: only the money changes */
        FILE *o = fopen(real, "rb"); size_t n = o ? fread(raw, 1, 0x20000, o) : 0; if (o) fclose(o);
        check("opens", real, n == 0x20000 && !reopen(4, 0x20000));
        uint32_t was = money(4); printf("%s: $%u\n", real, was);
        check("sensible money", real, was <= 999999);
        memcpy(before, g3_section(&g3, 1), 0xF80);
        set_money(4, was ^ 1); commit(4); check("valid", real, !reopen(4, 0x20000) && money(4) == (was ^ 1));
        int diff = 0; for (int i = 0; i < 0xF80; i++) diff += before[i] != g3_section(&g3, 1)[i];
        check("one byte changed", real, diff == 1);
    }
    puts(fails ? "FAILED" : "all good");
    return fails != 0;
}
