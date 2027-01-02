/* xfer34.c - Gen 3 to Gen 4 (Pal Park) for the Pokemon Transfer Lab.
 *
 * Builds the Gen 4 Pokemon the way PKHeX PK3.ConvertToPK4 does (which follows
 * what Pal Park writes), with the Lab's rule that nothing is edited away:
 * Pokemon that know an HM, Eggs, and Pokemon holding an item that can't come
 * forward stay behind and are reported instead.
 */
#include "nds.h"
#include "common.h"
#include "nds_tables.h"
#include "g34_tables.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { wr16(p, (uint16_t)v); wr16(p + 2, (uint16_t)(v >> 16)); }
static void zero(uint8_t *p, int n) { while (n--) *p++ = 0; }

/* position of substructure G, A, E, M for pid % 24 */
static const uint8_t SUB[24][4] = {
    {0,1,2,3},{0,1,3,2},{0,2,1,3},{0,3,1,2},{0,2,3,1},{0,3,2,1},
    {1,0,2,3},{1,0,3,2},{2,0,1,3},{3,0,1,2},{2,0,3,1},{3,0,2,1},
    {1,2,0,3},{1,3,0,2},{2,1,0,3},{3,1,0,2},{2,3,0,1},{3,2,0,1},
    {1,2,3,0},{1,3,2,0},{2,1,3,0},{3,1,2,0},{2,3,1,0},{3,2,1,0},
};

static const uint16_t HM3[] = { 15, 19, 57, 70, 148, 249, 127, 291 };
static const uint8_t TRASH[18] = { 0x00, 0x20, 0x0D, 0x02, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA1, 0x0C, 0x02, 0xE0, 0xFF };

/* decrypt to PKHeX's order: 32-byte header, then G A E M (12 bytes each).
 * Returns 1 if the checksum matches. */
static int g3_plain(const uint8_t *pk3, uint8_t *out)
{
    uint32_t pid = rd32(pk3), key = pid ^ rd32(pk3 + 4);
    uint16_t sum = 0;
    int i, k;
    for (i = 0; i < 32; i++) out[i] = pk3[i];
    for (k = 0; k < 4; k++) {
        const uint8_t *s = pk3 + 32 + 12 * SUB[pid % 24][k];
        for (i = 0; i < 12; i += 4) wr32(out + 32 + 12 * k + i, rd32(s + i) ^ key);
    }
    for (i = 32; i < 80; i += 2) sum = (uint16_t)(sum + rd16(out + i));
    return sum == rd16(pk3 + 0x1C);
}

static uint16_t national3(uint16_t raw) { return raw < NAT3_COUNT ? NAT3[raw] : 0; }
uint16_t nds_national3(uint16_t raw) { return national3(raw); }
int nds_ability3(uint16_t sp, int bit) { if (sp > 386) return 0; return (bit && ABIL3[sp][0] != ABIL3[sp][1]) ? ABIL3[sp][1] : ABIL3[sp][0]; }
int nds_gender3(uint16_t sp, uint32_t pid)
{
    uint8_t gr;
    if (sp > 386) return 2;
    gr = GENDER3[sp];
    if (gr == 255) return 2;
    if (gr == 254) return 1;
    if (gr == 0) return 0;
    return (pid & 0xFF) < gr ? 1 : 0;
}

static int lang_index(int lang)
{
    switch (lang) { case 1: return 0; case 2: return 1; case 3: return 2; case 4: return 3; case 5: return 4; case 7: return 5; }
    return 1;
}

static uint16_t quote(int left, int lang)
{
    if (lang == 2 || lang == 4 || lang == 7) return left ? 0x201C : 0x201D;
    if (lang == 3) return left ? 0x00AB : 0x00BB;
    if (lang == 5) return left ? 0x201E : 0x201C;
    return left ? 0x300E : 0x300F;
}

static uint16_t g3char(uint8_t b, int lang)
{
    if (b == 0xB1) return quote(1, lang);
    if (b == 0xB2) return quote(0, lang);
    return (lang == 1 ? G3_JP : G3_EN)[b];
}

/* StringConverter3.LoadString: the nickname as Unicode, for the nickname test */
static int g3_text(const uint8_t *d, int n, int lang, uint16_t *out)
{
    int i;
    for (i = 0; i < n; i++) {
        uint16_t c = g3char(d[i], lang);
        if (c == 0xFF) break;
        if (c == 0x246D) c = 0x2642; else if (c == 0x246E) c = 0x2640;
        out[i] = c;
    }
    return i;
}

static int nicknamed(uint16_t sp, const uint8_t *nick, int lang)
{
    uint16_t t[10];
    int n = g3_text(nick, 10, lang, t), i;
    const uint16_t *e;
    if (sp == 0 || sp > 386) return 1;
    e = NAME3_POOL + NAME3_INDEX[sp][lang_index(lang)];
    if (lang != 1 && lang != 2 && lang != 3 && lang != 4 && lang != 5 && lang != 7) return n != 0;
    for (i = 0; i < n; i++) if (e[i] != t[i]) return 1;
    return e[n] != 0;
}

static uint16_t g4value(uint16_t c)
{
    int i;
    for (i = 0; i < G4_INT_COUNT; i++) if (G4_INT[i] == c) return (uint16_t)i;
    for (i = 0; i < G4_KOR_COUNT; i++) if (G4_KOR[i] == c) return (uint16_t)(i + G4_KOR_START);
    if (c == 0x2019) return 0x1B3;
    return 0x1AC;
}

static int is_japanese3(uint8_t b) { return (b >= 0x01 && b <= 0xA0) || b == 0xB7; }

/* StringConverter345.TransferGlyphs34 then StringConverter4.SetString (no clearing) */
static void transfer_text(const uint8_t *src, int srclen, int lang, int maxlen, uint8_t *dest, int destlen)
{
    uint16_t t[12];
    int n = 0, i, full = 0;
    for (i = 0; i < srclen; i++) {
        uint8_t b = src[i];
        uint16_t c;
        if (b == 0xFF) break;
        c = g3char(b, is_japanese3(b) ? 1 : lang);
        if (c == 0xFF) {        /* invalid glyph: all question marks */
            for (n = 0; n < maxlen; n++) t[n] = lang == 1 ? 0xFF1F : '?';
            break;
        }
        t[n++] = c;
    }
    if (n > maxlen) n = maxlen;
    for (i = 0; i < n; i++) {
        uint16_t c = t[i];
        if ((c >> 12) == 0 || (c >> 12) == 0xE || c == 0x2640 || c == 0x2642) continue;
        full = 1;
    }
    for (i = 0; i < n; i++) {
        uint16_t c = t[i];
        if (!full) { if (c == 0x2642) c = 0x246D; else if (c == 0x2640) c = 0x246E; }
        wr16(dest + 2 * i, g4value(c));
    }
    if (2 * n != destlen) wr16(dest + 2 * n, 0xFFFF);
}

int nds_pk3_check(const uint8_t *pk3)
{
    uint8_t p[80];
    uint16_t raw, item;
    int i;
    unsigned k;
    int blank = 1;
    for (i = 0; i < 80; i++) if (pk3[i]) { blank = 0; break; }
    if (blank) return NDS_X_EMPTY;
    if (!g3_plain(pk3, p)) return NDS_X_BAD;
    raw = rd16(p + 0x20);
    if (raw == 0) return NDS_X_EMPTY;
    if (p[0x13] & 1) return NDS_X_BAD;
    if ((p[0x13] & 4) || ((rd32(p + 0x48) >> 30) & 1)) return NDS_X_EGG;
    if (national3(raw) == 0 || national3(raw) > 386) return NDS_X_BAD;
    for (i = 0; i < 4; i++) {
        uint16_t mv = rd16(p + 0x2C + 2 * i);
        for (k = 0; k < sizeof HM3 / sizeof HM3[0]; k++) if (HM3[k] == mv) return NDS_X_HM;
    }
    item = rd16(p + 0x22);
    if (item) {
        uint16_t i4 = item < ITEM34_COUNT ? ITEM34[item] : 128;
        if (i4 == 128 || i4 == 0) return NDS_X_ITEM;
    }
    return NDS_X_OK;
}

int nds_pk3_to_pk4(const uint8_t *pk3, uint8_t *pk4, int year, int month, int day)
{
    uint8_t p[80], q[NDS_PK_SIZE];
    uint32_t pid, iv, rib;
    uint16_t sp, mv[4];
    uint8_t ups[4], origins_ver, ball, lang;
    uint16_t origins;
    int r = nds_pk3_check(pk3), i, lv, k;
    if (r != NDS_X_OK) return r;
    g3_plain(pk3, p);
    zero(q, NDS_PK_SIZE);

    pid = rd32(p);
    sp = national3(rd16(p + 0x20));
    lang = p[0x12];
    iv = rd32(p + 0x48);
    rib = rd32(p + 0x4C);
    origins = rd16(p + 0x46);
    origins_ver = (uint8_t)((origins >> 7) & 0xF);
    ball = (uint8_t)((origins >> 11) & 0xF);

    wr32(q + 0x00, pid);
    wr16(q + 0x08, sp);
    wr32(q + 0x0C, rd32(p + 0x04));                   /* TID/SID */
    wr32(q + 0x10, rd32(p + 0x24));                   /* EXP */
    q[0x14] = 70;
    {   /* ability: second if the bit is set and the species has two */
        int second = (iv >> 31) & 1;
        q[0x15] = (second && ABIL3[sp][0] != ABIL3[sp][1]) ? ABIL3[sp][1] : ABIL3[sp][0];
    }
    {   /* markings: Gen 3 swaps bits 1 and 2 */
        uint8_t m = p[0x1B];
        m = (uint8_t)((m & ~6) | ((m >> 1) & 2) | ((m << 1) & 4));
        q[0x16] = m & 0xF;
    }
    q[0x17] = lang;
    for (i = 0; i < 6; i++) q[0x18 + i] = p[0x38 + i];    /* EVs, same order */
    for (i = 0; i < 6; i++) q[0x1E + i] = p[0x3E + i];    /* contest stats */
    for (i = 0; i < 4; i++) { mv[i] = rd16(p + 0x2C + 2 * i); ups[i] = (uint8_t)((p[0x28] >> (2 * i)) & 3); }
    /* FixMoves: no gaps; empty moves have no PP Ups */
    for (i = 0, k = 0; i < 4; i++) if (mv[i]) { mv[k] = mv[i]; ups[k] = ups[i]; k++; }
    for (; k < 4; k++) { mv[k] = 0; ups[k] = 0; }
    for (i = 0; i < 4; i++) {
        int base = move_pp(4, mv[i]);
        wr16(q + 0x28 + 2 * i, mv[i]);
        q[0x34 + i] = ups[i];
        q[0x30 + i] = (uint8_t)(base * (5 + ups[i]) / 5);
    }
    iv &= 0x3FFFFFFF;
    if (nicknamed(sp, p + 0x08, lang)) iv |= 0x80000000u;
    wr32(q + 0x38, iv);

    /* ribbons */
    {
        uint8_t r4 = 0, r5 = 0, r6 = 0, r7 = 0;
        int cnt[5], c;
        for (c = 0; c < 5; c++) cnt[c] = (rib >> (3 * c)) & 7;
        for (c = 0; c < 4; c++) {
            if (cnt[0] > c) r4 |= (uint8_t)(1 << c);
            if (cnt[1] > c) r4 |= (uint8_t)(1 << (4 + c));
            if (cnt[2] > c) r5 |= (uint8_t)(1 << c);
            if (cnt[3] > c) r5 |= (uint8_t)(1 << (4 + c));
            if (cnt[4] > c) r6 |= (uint8_t)(1 << c);
        }
        for (c = 0; c < 4; c++) if ((rib >> (15 + c)) & 1) r6 |= (uint8_t)(1 << (4 + c));   /* champion, winning, victory, artist */
        for (c = 0; c < 8; c++) if ((rib >> (19 + c)) & 1) r7 |= (uint8_t)(1 << c);         /* effort .. world */
        q[0x3C] = r4; q[0x3D] = r5; q[0x3E] = r6; q[0x3F] = r7;
    }
    {   /* fateful, gender from PID, form (Unown letter) */
        uint8_t g, gr = GENDER3[sp], form = 0;
        if (gr == 255) g = 2; else if (gr == 254) g = 1; else if (gr == 0) g = 0;
        else g = (pid & 0xFF) < gr ? 1 : 0;
        if (sp == 201) {
            uint32_t v = ((pid & 0x3000000) >> 18) | ((pid & 0x30000) >> 12) | ((pid & 0x300) >> 6) | (pid & 0x3);
            form = (uint8_t)(v % 28);
        }
        q[0x40] = (uint8_t)(((rib >> 31) & 1) | (g << 1) | (form << 3));
    }
    q[0x5F] = origins_ver;
    if (year >= 2000) q[0x7B] = (uint8_t)(year - 2000);
    q[0x7C] = (uint8_t)month;
    q[0x7D] = (uint8_t)day;
    wr16(q + 0x80, 0x37);                             /* Pal Park */
    q[0x82] = p[0x44];                                /* Pokerus */
    q[0x83] = ball <= 16 ? ball : 4;
    lv = nds_level(sp, rd32(p + 0x24));
    q[0x84] = (uint8_t)(lv | ((origins >> 15) << 7));

    /* nickname and OT, with Pal Park's leftover bytes underneath */
    {
        uint8_t *nick = q + 0x48, *ot = q + 0x68;
        int jp = lang == 1;
        if (lang == 2 || lang == 3 || lang == 4 || lang == 5 || lang == 7) {
            for (i = 0; i < 18; i++) nick[4 + i] = TRASH[i];
            nick[4] = lang == 2 ? 0x18 : lang == 4 ? 0x54 : 0x74;
            nick[16] = lang == 2 ? 0x48 : lang == 4 ? 0x84 : 0xA4;
        }
        transfer_text(p + 0x08, 10, lang, jp ? 5 : 10, nick, 22);
        for (i = 0; i < 16; i++) ot[i] = nick[i];
        transfer_text(p + 0x14, 7, lang, jp ? 5 : 7, ot, 16);
    }
    {
        uint16_t item = rd16(p + 0x22);
        if (item) wr16(q + 0x0A, ITEM34[item]);
    }
    nds_encrypt(q, pk4);
    return NDS_X_OK;
}

/* ---- into a save ---- */

int nds_transfer34_raw(uint8_t *pk3, nds_save *dst, int dbox, int dslot, int year, int month, int day)
{
    uint8_t *to = nds_box_slot(dst, dbox, dslot);
    nds_mon_info m;
    int r;
    if (!to) return NDS_X_RANGE;
    if (dst->gen != 4) return NDS_X_GEN;
    nds_mon_decode(to, &m);
    if (m.present) return NDS_X_OCCUPIED;
    r = nds_pk3_to_pk4(pk3, to, year, month, day);
    if (r != NDS_X_OK) return r;
    zero(pk3, 80);
    dst->dirty = 1;
    return NDS_X_OK;
}
#include "xfer.h"

static void g3_clear(uint8_t *pk3) { zero(pk3, 80); }

int nds_transfer34(g3_save *src, int sbox, int sslot, nds_save *dst, int dbox, int dslot,
                   int year, int month, int day)
{
    uint8_t *from = g3_box_slot(src, sbox, sslot), *to = nds_box_slot(dst, dbox, dslot);
    nds_mon_info m;
    int r;
    if (!from || !to) return NDS_X_RANGE;
    if (dst->gen != 4) return NDS_X_GEN;
    nds_mon_decode(to, &m);
    if (m.present) return NDS_X_OCCUPIED;
    r = nds_pk3_to_pk4(from, to, year, month, day);
    if (r != NDS_X_OK) return r;
    g3_clear(from);                 /* the game's ZeroBoxMonData */
    src->dirty = dst->dirty = 1;
    return NDS_X_OK;
}

int nds_transfer34_box(g3_save *src, int sbox, nds_save *dst, int dbox,
                       int year, int month, int day, uint32_t *left, uint8_t why[30])
{
    int i, b = 0, k = 0, moved = 0;
    *left = 0;
    if (dst->gen != 4 || sbox < 0 || sbox >= G3_BOXES || dbox < 0 || dbox >= dst->boxes) return 0;
    for (i = 0; i < NDS_BOX_SLOTS; i++) {
        int r = nds_pk3_check(g3_box_slot(src, sbox, i));
        why[i] = (uint8_t)r;
        if (r == NDS_X_EMPTY) continue;
        if (r != NDS_X_OK) { *left |= 1u << i; continue; }
        for (; b < dst->boxes; b++, k = 0) {
            int box = (dbox + b) % dst->boxes;
            for (; k < NDS_BOX_SLOTS; k++) {
                nds_mon_info t;
                nds_box_info(dst, box, k, &t);
                if (!t.present) break;
            }
            if (k < NDS_BOX_SLOTS) break;
        }
        if (b >= dst->boxes) { *left |= 1u << i; why[i] = NDS_X_FULL; continue; }
        nds_transfer34(src, sbox, i, dst, (dbox + b) % dst->boxes, k, year, month, day);
        moved++;
    }
    return moved;
}

/* ---- text for the screen ------------------------------------------------- */

/* one Unicode character as the Lab's 8x8 font can show it (capitals) */
char nds_ascii(uint16_t c)
{
    if (c >= 'a' && c <= 'z') return (char)(c - 32);
    if (c >= 0x20 && c < 0x7F) return (char)c;
    if (c >= 0xFF21 && c <= 0xFF3A) return (char)('A' + c - 0xFF21);     /* full-width letters */
    if (c >= 0xFF41 && c <= 0xFF5A) return (char)('A' + c - 0xFF41);
    if (c >= 0xFF10 && c <= 0xFF19) return (char)('0' + c - 0xFF10);
    if (c == 0x3000) return ' ';
    if (c == 0x2642 || c == 0x246D) return 'M';
    if (c == 0x2640 || c == 0x246E) return 'F';
    if (c == 0x2019 || c == 0x2018) return '\'';
    if (c == 0x201C || c == 0x201D || c == 0xAB || c == 0xBB) return '"';
    if (c == 0x2026) return '.';
    if ((c >= 0xC0 && c <= 0xC5) || (c >= 0xE0 && c <= 0xE5)) return 'A';
    if ((c >= 0xC8 && c <= 0xCB) || (c >= 0xE8 && c <= 0xEB)) return 'E';
    if ((c >= 0xCC && c <= 0xCF) || (c >= 0xEC && c <= 0xEF)) return 'I';
    if ((c >= 0xD2 && c <= 0xD6) || (c >= 0xF2 && c <= 0xF6)) return 'O';
    if ((c >= 0xD9 && c <= 0xDC) || (c >= 0xF9 && c <= 0xFC)) return 'U';
    if (c == 0xC7 || c == 0xE7) return 'C';
    if (c == 0xD1 || c == 0xF1) return 'N';
    if (c == 0xDF) return 'S';
    return '?';
}

int nds_text3(const uint8_t *d, int n, int lang, char *out)
{
    int i;
    for (i = 0; i < n; i++) {
        uint16_t c = g3char(d[i], lang);
        if (c == 0xFF) break;
        out[i] = nds_ascii(c);
    }
    out[i] = 0;
    return i;
}

int nds_text4(const uint8_t *d, int bytes, char *out)
{
    int i, k = 0;
    for (i = 0; i + 1 < bytes; i += 2) {
        uint16_t v = rd16(d + i), c;
        if (v == 0xFFFF || v == 0) break;
        c = v < G4_INT_COUNT ? G4_INT[v] : (v >= G4_KOR_START && v < G4_KOR_START + G4_KOR_COUNT) ? G4_KOR[v - G4_KOR_START] : '?';
        out[k++] = nds_ascii(c);
    }
    out[k] = 0;
    return k;
}

int nds_text5(const uint8_t *d, int bytes, char *out)
{
    int i, k = 0;
    for (i = 0; i + 1 < bytes; i += 2) {
        uint16_t c = rd16(d + i);
        if (c == 0xFFFF || c == 0) break;
        out[k++] = nds_ascii(c);
    }
    out[k] = 0;
    return k;
}
