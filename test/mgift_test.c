/* Mystery Gift tests on Gen 2 saves (copies):
   gcc -std=c99 -Ilib -o tmg test/mgift_test.c lib/mgift.c lib/gb.c lib/common.c
   ./tmg gold.sav silver.sav crystal.sav */
#include <stdio.h>
#include <string.h>
#include "mgift.h"

static uint8_t A[0x8100], B[0x8100], C[0x8100], keep[0x8100];
static uint32_t load(const char *p, uint8_t *d) { FILE *f = fopen(p, "rb"); if (!f) return 0; uint32_t n = fread(d, 1, sizeof A, f); fclose(f); return n; }
static const char *code(int c) { static const char *n[] = { "OK", "LOCKED", "FIVE A DAY", "ONCE PER PERSON", "GIFT WAITING", "FRIEND NOT READY", "NOT GEN 2" }; return n[c]; }
static void show(const char *who, mg_result *r)
{
    if (r->code) printf("  %s: nothing (%s)\n", who, code(r->code));
    else if (r->deco) printf("  %s: decoration %s\n", who, mg_deco_name(r->id));
    else printf("  %s: item 0x%02X%s\n", who, r->id, r->owned_already ? " (had the decoration)" : "");
}
static int only_mg_changed(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) if (a[i] != b[i] && (i < MG_BASE || i >= MG_BASE + 78)) { printf("  byte 0x%X changed outside the block\n", i); return 0; }
    return 1;
}

int main(int argc, char **argv)
{
    gb_save a, b, c; mg_result ra, rb; int fails = 0;
    uint32_t na = load(argv[1], A), nb = load(argv[2], B), nc = load(argv[3], C);
    if (gb_open(&a, A, na) || gb_open(&b, B, nb) || gb_open(&c, C, nc)) { puts("can't open"); return 1; }
    printf("locked exchange: %d (want %d)\n", mg_exchange(&a, &b, 1, &ra, &rb), MG_LOCKED);
    A[MG_BASE + 1] = A[MG_BASE + 3] = 0; B[MG_BASE + 1] = B[MG_BASE + 3] = 0;     /* as if Carrie unlocked it */
    memcpy(keep, A, na);
    puts("day 1:");
    for (int k = 0; k < 2; k++) {
        int e = mg_exchange(&a, &b, 1234 + k, &ra, &rb);
        printf(" exchange %d -> %d\n", k + 1, e); show("gold", &ra); show("silver", &rb);
        if (k == 1 && (ra.code != MG_WAITING && ra.code != MG_ONCE)) { puts("  FAIL: a second gift from the same person"); fails++; }
    }
    fails += !only_mg_changed(keep, A, na);
    mg_state st; mg_state_of(&a, &st);
    printf(" gold: unlocked %d, today %d, waiting 0x%02X, decorations %d\n", st.unlocked, st.today, st.waiting, st.decos);
    { char nm[12]; gb_text(A + MG_BASE + 28, 11, nm); printf(" gold's partner name now: %s\n", nm); }
    printf(" gold's trainer house party: "); for (int i = 0; i < 38; i++) printf("%02X", A[MG_BASE + 40 + i]); puts("");
    /* five a day: four more partners */
    A[MG_BASE + 2] = 0;
    for (int k = 0; k < 6; k++) { C[0x2009] = (uint8_t)k; C[0x200A] = 0x77; C[MG_BASE + 2] = 0; C[MG_BASE + 3] = 0; mg_exchange(&a, &c, 99 + k, &ra, &rb); A[MG_BASE + 2] = 0; printf(" partner %d: %s\n", k + 2, code(ra.code)); }
    mg_state_of(&a, &st); if (st.today != 5) { printf("FAIL: today %d\n", st.today); fails++; }
    /* Carrie: 3000 gifts on a fresh copy, counting */
    load(argv[3], C); gb_open(&c, C, nc);
    int deco = 0, item = 0, wait = 0, seen[43] = {0}, items[256] = {0};
    for (int k = 0; k < 3000; k++) {
        mg_carrie(&c, 777 + k * 2654435761u, &ra);
        if (ra.code == MG_WAITING) wait++; else if (ra.deco) { deco++; seen[ra.id]++; } else { item++; items[ra.id]++; C[MG_BASE + 2] = 0; }
    }
    mg_state_of(&c, &st);
    printf("carrie x3000: %d decorations (%d kinds), %d items, %d refused; decorations owned %d\n", deco, st.decos, item, wait, st.decos);
    printf(" stadium 2 extras: tentacool doll %d, pikachu bed %d, big lapras %d, surf pikachu %d\n", seen[39], seen[3], seen[42], seen[20]);
    int kinds = 0; for (int i = 0; i < 256; i++) kinds += items[i] != 0; printf(" item kinds %d (want 34), hp up %d, pp up %d\n", kinds, items[0x26], items[0x3E]);
    /* a new day clears the count; the same day doesn't */
    mg_stamp(&a, 2026, 12, 30);
    if (!mg_new_day(&a, 2026, 12, 31) || A[MG_BASE + 3] != 0) { puts("FAIL: new day"); fails++; }
    A[MG_BASE + 3] = 3; mg_stamp(&a, 2026, 12, 31);
    if (mg_new_day(&a, 2026, 12, 31) || A[MG_BASE + 3] != 3) { puts("FAIL: same day"); fails++; }
    A[MG_BASE + 20] = 0; if (!mg_new_day(&a, 2026, 12, 31)) { puts("FAIL: no stamp"); fails++; }
    /* Pikachu 2 GS */
    { static const int w[] = { 1, 99, 100, 450, 998, 999 }; static const uint8_t want[] = { 0xB9, 0xB9, 0xAD, 0x2B, 0x27, 0x20 };
      for (int i = 0; i < 6; i++) if (mg_pikachu2_item(w[i]) != want[i]) { printf("FAIL: %d W gave 0x%02X\n", w[i], mg_pikachu2_item(w[i])); fails++; } }
    C[MG_BASE + 2] = 0; C[MG_BASE + 3] = 5;                        /* five today: Pikachu 2 doesn't count them */
    mg_pikachu2(&c, 999, &ra); printf("pikachu 2, 999 W with 5 gifts today: %s item 0x%02X\n", code(ra.code), ra.id);
    if (ra.code || C[MG_BASE + 2] != 0x20 || C[MG_BASE + 3] != 5) { puts("FAIL: pikachu 2"); fails++; }
    mg_pikachu2(&c, 100, &ra); if (ra.code != MG_WAITING) { puts("FAIL: pikachu 2 with an item waiting"); fails++; }
    printf("%s\n", fails ? "FAILED" : "all good");
    return fails;
}
