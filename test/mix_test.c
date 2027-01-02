/* Record mixing on two Ruby, Sapphire or Emerald saves (copies):
   gcc -std=c99 -Ilib -o mixtest test/mix_test.c lib/mix.c lib/ticket.c lib/g3.c lib/gb.c lib/nds.c lib/xfer34.c lib/xfer45.c lib/common.c
   ./mixtest A.sav B.sav OUT_A OUT_B [SEED [FUZZ DIR]]
   FUZZ (not 0) first fills both saves with made-up records; DIR gets both games'
   SaveBlocks before (a1 a2 b1 b2) and after (A1 A2 B1 B2), to compare with the games' own
   record mixing code run on the "before" ones. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mix.h"
#include "nds.h"
static uint8_t raw[2][G3_SAVE_SIZE], room[MIX_ROOM];
static g3_save s[2];
static uint32_t r;
static uint32_t R(uint32_t n) { r = r * 1103515245u + 12345u; return (r >> 8) % n; }
static uint8_t *at(g3_save *g, uint32_t o) { return g3_section(g, 1 + (int)(o / 0xF80)) + o % 0xF80; }
static void put(g3_save *g, uint32_t o, const uint8_t *d, int n) { while (n--) *at(g, o++) = *d++; }
static void name(uint8_t *d, int n, int who) { int i, l = 3 + who % 5; for (i = 0; i < n; i++) d[i] = i < l && i < n ? (uint8_t)(0xBB + (who * 7 + i * 5) % 26) : 0xFF; }
static void w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void sum32(uint8_t *p, int z) { uint32_t t = 0; int i; for (i = 0; i < z - 4; i += 4) t += p[i] | p[i + 1] << 8 | p[i + 2] << 16 | (uint32_t)p[i + 3] << 24; w16(p + z - 4, t); w16(p + z - 2, t >> 16); }

static void fuzz(int w)
{
    static const uint8_t KR[] = { 1, 2, 3, 5, 6, 7, 21, 22, 23, 24, 25, 41 }, KE[] = { 8, 9, 10, 11, 12, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39 };
    g3_save *g = &s[w];
    int e = g->game == G3_E, i, j;
    uint32_t B = e ? 0x1A9C : 0x1A08, T = e ? 0x27CC : 0x2738, N = e ? 0x2B50 : 0x2ABC, M = e ? 0x2E28 : 0x2D94, D = e ? 0x2E68 : 0x2DD4, C = e ? 0x3030 : 0x2F9C;
    uint8_t *me = g3_section(g, 0), b[256];
    for (i = 0; i < 20; i++) {                  /* bases of eight trainers; the first is the player's */
        int who = (int)R(12);
        for (j = 0; j < 160; j++) b[j] = (uint8_t)R(256);
        if (i && R(4) == 0) memset(b, 0, 160);
        else {
            b[0] = (uint8_t)(1 + R(30));
            b[1] = (uint8_t)((who & 1) << 4 | R(2) << 5 | (i ? R(2) : 0) << 6);
            name(b + 2, 7, who); b[9] = (uint8_t)who; b[10] = 1; b[11] = 2; b[12] = 3; b[13] = 2; w16(b + 14, R(40));
            if (!i) { memcpy(b + 2, me, 7); memcpy(b + 9, me + 10, 4); b[1] = (uint8_t)((me[8] & 1) << 4); }
            else if (R(8) == 0) { uint8_t *o = g3_section(&s[!w], 0); memcpy(b + 2, o, 7); memcpy(b + 9, o + 10, 4); b[1] = (uint8_t)((o[8] & 1) << 4 | R(2) << 6); }
        }
        put(g, B + 160u * (uint32_t)i, b, 160);
    }
    for (i = 0; i < 25; i++) {
        for (j = 0; j < 36; j++) b[j] = (uint8_t)R(256);
        b[0] = e && R(2) ? KE[R(sizeof KE)] : KR[R(sizeof KR)];
        b[1] = (uint8_t)R(2);
        for (j = 2; j < 30; j += 2) w16(b + j, 1 + R(411));
        if (b[0] == 36) b[13] = (uint8_t)R(14);
        if (b[0] == 7) { name(b + 2, 8, (int)R(9)); name(b + 12, 8, (int)R(9)); w16(b + 10, 1 + R(411)); w16(b + 20, 1 + R(411)); b[29] = (uint8_t)(1 + R(2)); b[30] = (uint8_t)(1 + R(2)); }
        if (b[0] == 23 || b[0] == 25) { b[18] = (uint8_t)R(120); if (b[0] == 25) b[10] = (uint8_t)R(120); }
        if (b[0] == 7 && R(4) == 0) b[13] = 0x1B;
        if (R(5) == 0) memcpy(b + 34, g3_section(&s[R(2)], 0) + 10, 2);
        if (R(5) == 0) memcpy(b + 32, g3_section(&s[R(2)], 0) + 10, 2);
        if (i == 24 || R(3) == 0 || (i >= 5 && R(2))) memset(b, 0, 36);
        put(g, T + 36u * (uint32_t)i, b, 36);
    }
    for (i = 0; i < 16; i++) { b[0] = (uint8_t)(R(3) ? 0 : 1 + R(4)); b[1] = b[0] ? (uint8_t)R(3) : 0; w16(b + 2, b[0] ? R(9) : 0); put(g, N + 4u * (uint32_t)i, b, 4); }
    for (j = 0; j < 64; j++) b[j] = (uint8_t)(1 + R(200));
    b[0] = (uint8_t)R(5); if (b[0] == 2) for (i = 0; i < 4; i++) { name(b + 5 + 11 * i, 11, (int)R(9)); b[50 + i] = 2; } if (b[0] == 3) for (i = 0; i < 4; i++) { b[4 + i] = (uint8_t)R(4); name(b + 8 + 7 * i, 7, 4); b[52 + i] = 2; }
    put(g, M, b, 64);
    for (i = 0; i < 5; i++) { w16(b, (30 + R(90)) | (100 + R(28)) << 7 | R(2) << 14); w16(b + 2, R(65536)); w16(b + 4, 100 + R(6)); w16(b + 6, 200); put(g, D + 8u * (uint32_t)i, b, 8); }
    for (i = 0; i < 2; i++) {                   /* Day Care: boxed Pokemon and mail */
        uint32_t o = C + (uint32_t)(e ? 140 : 80) * (uint32_t)i, q = e ? o + 80 : C + 160 + 56u * (uint32_t)i;
        uint8_t *k = g3_box_slot(g, (int)R(14), (int)R(30));
        memset(b, 0, 256);
        if (R(4) && !(i && !*at(g, C + 4) && !*at(g, C))) put(g, o, k, 80); else put(g, o, b, 80);
        if (R(3)) { for (j = 0; j < 36; j++) b[j] = (uint8_t)R(256); w16(b + 32, 121 + R(12)); name(b + 36, 8, (int)R(9)); name(b + 44, 11, 4); b[55] = 0x22;
            if (!e) { int l = 0; while (b[36 + l] != 0xFF) l++; for (; l < 6; l += 2) { b[36 + l] = 0xFC; b[37 + l] = 7; } b[36 + l] = 0xFF; } }
        put(g, q, b, 56);
    }
    for (i = -1; i < 5; i++) {
        uint8_t *p = me + (e ? 0x64C + 0xEC * (i + 1) : 0xA8 + 0xA4 * (i + 1));
        int z = e ? 0xEC : 0xA4, who = i < 0 ? 0 : (int)R(6);
        for (j = 0; j < z; j++) p[j] = (uint8_t)(1 + R(60));
        p[0] = (uint8_t)R(2); p[1] = (uint8_t)R(77); if (e) { static const uint8_t ok[] = { 11, 1, 6, 13, 43, 74, 75, 3, 66 }; p[1] = ok[R(9)]; }
        w16(p + 2, 1 + R(5)); name(p + 4, 8, who); memset(p + 12, 1 + who, 4);
        if (i < 0 || R(7) == 0) { uint8_t *o = i < 0 ? me : g3_section(&s[!w], 0); memcpy(p + 4, o, 8); memcpy(p + 12, o + 10, 4); }
        if (i >= 0 && R(4) == 0) memset(p, 0, (size_t)z);
        if (e) for (j = 0; j < 4; j++) { uint8_t *m = p + 0x34 + 44 * j; if (!m[0]) break; name(m + 0x20, 11, (int)R(9)); p[0xE4] = 2; p[0xE5] = p[0xE6] = p[0xE7] = 0; }
        sum32(p, z);
    }
    if (e) {
        for (j = 0; j < 64; j++) b[j] = (uint8_t)R(256);
        b[0] = (uint8_t)R(3); if (b[0] == 2) { b[2] = (uint8_t)R(6); b[3] = (uint8_t)R(6); } if (!b[0]) { b[0x2B] = (uint8_t)R(3); b[0x2C] = (uint8_t)R(3); }
        put(g, 0x3B58, b, 64);
        me[0xB2] = (uint8_t)((me[0xB2] & ~0x18) | R(3) << 3);
        for (i = 0; i < 4; i++) { uint8_t *p = me + 0xDC + 68 * i; for (j = 0; j < 68; j++) p[j] = (uint8_t)R(256); name(p + 56, 7, (int)R(8)); if (R(3) == 0) p[56] = 0xFF; if (!i || R(3) == 0) memcpy(p + 52, me + 10, 4); else { memset(p + 52, (int)R(3), 4); } p[2] = (uint8_t)R(3); sum32(p, 68); }
        for (i = 0; i < 54; i++) { uint8_t *p = me + 0x21C + 16 * i; for (j = 0; j < 16; j++) p[j] = (uint8_t)R(256); w16(p + 4, R(4) ? R(60) : 0); if (R(5) == 0) memcpy(p, g3_section(&s[R(2)], 0) + 10, 4); }
        for (i = 0; i < 6; i++) { uint8_t *p = me + 0x57C + 28 * i; for (j = 0; j < 28; j++) p[j] = (uint8_t)R(256); w16(p + 8, R(4) ? R(60) : 0); }
        for (i = 0xCE0; i < 0xD00; i += 2) w16(me + i, R(60));
        for (i = 0xD0C; i < 0xD1C; i += 2) w16(me + i, R(60));
        for (i = 0xDC8; i < 0xDD8; i += 2) w16(me + i, R(60));
        for (i = 0xDDA; i < 0xDF2; i += 2) w16(me + i, R(60));
        for (i = 0xE04; i < 0xE0C; i += 2) w16(me + i, R(60));
        for (i = 0xE1A; i < 0xE22; i += 2) w16(me + i, R(60));
        name(me + 0xEE1, 8, 3); name(me + 0xEE9, 8, 5);
    }
    *at(g, (e ? 0x1270u : 0x1220u) + 0x60 / 8) |= 1;
    i = (e ? 0x860 : 0x800) + 4; if (R(4)) *at(g, (e ? 0x1270u : 0x1220u) + (uint32_t)i / 8) |= (uint8_t)(1 << (i & 7));
    for (i = 0; i < 5; i++) g3_touch(g, i);
}
static void dump(const char *dir, const char *n1, const char *n2, int w)
{
    char p[512]; uint32_t z = s[w].game == G3_E ? 0x3D88 : 0x3AC0, o;
    FILE *f; snprintf(p, sizeof p, "%s/%s", dir, n1); f = fopen(p, "wb"); for (o = 0; o < z; o++) fputc(*at(&s[w], o), f); fclose(f);
    snprintf(p, sizeof p, "%s/%s", dir, n2); f = fopen(p, "wb"); fwrite(g3_section(&s[w], 0), 1, 0xF80, f); fclose(f);
}
int main(int c, char **v)
{
    mix_report m; int i; FILE *f;
    if (c < 5) return 2;
    for (i = 0; i < 2; i++) { f = fopen(v[1 + i], "rb"); if (!f || fread(raw[i], 1, G3_SAVE_SIZE, f) != G3_SAVE_SIZE || g3_open(&s[i], raw[i], G3_SAVE_SIZE)) { printf("can't open %s\n", v[1 + i]); return 1; } fclose(f); }
    if (c > 7 && (r = (uint32_t)strtoul(v[6], 0, 0)) != 0) { fuzz(0); fuzz(1); }
    if (c > 7) { dump(v[7], "a1", "a2", 0); dump(v[7], "b1", "b2", 1); }
    i = mix_records(&s[0], &s[1], room, c > 5 ? (uint32_t)strtoul(v[5], 0, 0) : 1, &m);
    if (i) { puts("not two Ruby, Sapphire or Emerald saves"); return 1; }
    for (i = 0; i < 2; i++) {
        mix_side *q = &m.side[i]; int a; uint32_t k;
        printf("%s: bases %d (%d new)%s, shows +%d, news +%d, trend %d, man %d, mail %d, tower %d, lady %d, apprentices %d, hall %d\n", v[1 + i], q->bases, q->bases_new, q->no_power ? " NO SECRET POWER" : "", q->shows_new, q->news_new, q->trend, q->man, q->mail, q->tower, q->lady, q->apprentices, q->hall);
        if (c > 7) dump(v[7], i ? "B1" : "A1", i ? "B2" : "A2", i);
        g3_commit(&s[i]);
        if (!g3_verify(raw[i], &a, &k)) { puts("BAD SAVE"); return 1; }
        f = fopen(v[3 + i], "wb"); fwrite(raw[i], 1, G3_SAVE_SIZE, f); fclose(f);
    }
    printf("Eon Ticket: %s\n", m.eon ? m.eon == 1 ? "first to second" : "second to first" : "-");
    return 0;
}
