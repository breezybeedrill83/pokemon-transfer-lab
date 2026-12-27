/* xfer45.c - Gen 4 to Gen 5 (Poke Transfer) for the Pokemon Transfer Lab.
 *
 * Follows PKHeX PK4.ConvertToPK5, with the Lab's rule that nothing about the
 * Pokemon is edited away: where PKHeX would delete HM moves or an item Black
 * and White don't have, the Pokemon stays behind instead (as the real Poke
 * Transfer refuses HM knowers). Eggs stay behind too.
 *
 * Changes made, as Poke Transfer makes them: PP healed, friendship 70, met date = the
 * transfer date, met location Poke Transfer (or the crown beasts' / Celebi's
 * own location for event ones), met level = current level, nature stored in
 * its own byte, Platinum/HGSS location and ball bytes moved or cleared, and
 * nickname/OT re-encoded from the Gen 4 character set to UTF-16.
 */
#include "nds.h"
#include "nds_tables.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static const uint16_t HM4[] = { 15, 19, 57, 70, 127, 249, 250, 431, 432 };

static const uint16_t BAD45[] = {
    0x0024, 0x005F, 0x00AA, 0x00B0, 0x00BA, 0x00C2, 0x00C3, 0x00C5, 0x00C6, 0x00CA, 0x00CB, 0x00CE, 0x00CF,
    0x00D0, 0x00D4, 0x00D5, 0x00D8, 0x00DB, 0x00DD, 0x00DE, 0x00E3, 0x00E5, 0x00E6, 0x00F0, 0x00F5, 0x00F8,
    0x00FD, 0x00FE, 0x00FF, 0x0152, 0x0153, 0x015E, 0x015F, 0x2190, 0x2191, 0x2192, 0x2193, 0x2467, 0x2468,
    0x2469, 0x246A, 0x246B, 0x2485, 0x2486, 0x2487, 0x2488, 0x2489, 0x248A, 0x248B, 0x248C, 0x248D, 0x248E,
    0x248F, 0x25BA, 0x2648, 0x2649, 0x264A, 0x264B, 0x264C, 0x264D, 0x264E, 0x264F, 0x5186, 0xFF06, 0xFF3F,
    0xFFFF,
};

int nds_bw_holdable(uint16_t item)
{
    return item < BW_HELD_MAX && (BW_HELD[item >> 3] >> (item & 7)) & 1;
}

int nds_level(uint16_t species, uint32_t exp)
{
    const uint32_t *t;
    int lv = 1;
    if (species == 0 || species > 493) return 1;
    t = EXP_TABLE[GROWTH[species] % 6];
    if (exp >= t[99]) return 100;
    while (exp >= t[lv]) lv++;
    return lv;
}

static uint16_t g4char(uint16_t v)
{
    if (v < G4_INT_COUNT) return G4_INT[v];
    if (v >= G4_KOR_START && v < G4_KOR_START + G4_KOR_COUNT) return G4_KOR[v - G4_KOR_START];
    return 0xFFFF;
}

/* PK4.TransferTrash: decode, swap glyphs Gen 5 lacks for '?', write UTF-16
 * with the half-width gender symbols unless the text is full-width */
static void transfer_text(uint8_t *field, int bytes, int korean)
{
    uint16_t t[13];
    int n = 0, i, full = 0;
    for (i = 0; i < bytes; i += 2) {
        uint16_t v = rd16(field + i), c;
        unsigned k;
        if (v == 0xFFFF || v == 0) break;
        c = g4char(v);
        if (c == 0x246D) c = 0x2642;
        else if (c == 0x246E) c = 0x2640;
        for (k = 0; k < sizeof BAD45 / sizeof BAD45[0]; k++) if (BAD45[k] == c) { c = '?'; break; }
        t[n++] = c;
    }
    for (i = 0; i < n; i++) {
        uint16_t c = t[i];
        if ((c >> 12) == 0 || (c >> 12) == 0xE || c == 0x2640 || c == 0x2642) continue;
        full = 1;
    }
    for (i = 0; i < bytes; i++) field[i] = 0;
    for (i = 0; i < n; i++) {
        uint16_t c = t[i];
        if (korean || !full) { if (c == 0x2642) c = 0x246D; else if (c == 0x2640) c = 0x246E; }
        wr16(field + 2 * i, c);
    }
    if (2 * n < bytes) wr16(field + 2 * n, 0xFFFF);
}

int nds_pk4_check(const uint8_t *pk4)
{
    uint8_t p[NDS_PK_SIZE];
    uint16_t sp, item;
    int i;
    unsigned k;
    if (!nds_decrypt(pk4, p)) return NDS_X_BAD;
    sp = rd16(p + 0x08);
    if (sp == 0) return NDS_X_EMPTY;
    if (sp > 493 || (p[0x04] & 4)) return NDS_X_BAD;
    if ((rd32(p + 0x38) >> 30) & 1) return NDS_X_EGG;
    for (i = 0; i < 4; i++) {
        uint16_t mv = rd16(p + 0x28 + 2 * i);
        for (k = 0; k < sizeof HM4 / sizeof HM4[0]; k++) if (HM4[k] == mv) return NDS_X_HM;
    }
    item = rd16(p + 0x0A);
    if (item) {
        if (sp == 493) return NDS_X_ITEM;                 /* Arceus' plate would be taken */
        if (item >= 137 && item <= 148) return NDS_X_ITEM; /* mail */
        if (!nds_bw_holdable(item)) return NDS_X_ITEM;
    }
    return NDS_X_OK;
}

int nds_pk4_to_pk5(const uint8_t *pk4, uint8_t *pk5, int year, int month, int day)
{
    uint8_t p[NDS_PK_SIZE];
    uint32_t pid;
    uint16_t sp, loc = 30001;
    uint8_t ver, ball;
    int r = nds_pk4_check(pk4), lv;
    if (r != NDS_X_OK) return r;
    nds_decrypt(pk4, p);
    pid = rd32(p);
    sp = rd16(p + 0x08);
    ver = p[0x5F];

    p[0x14] = 70;                                 /* friendship */
    {   /* heal PP to the Gen 5 amounts (PKM.HealPP) */
        int i;
        for (i = 0; i < 4; i++) {
            uint16_t mv = rd16(p + 0x28 + 2 * i);
            int base = mv < PP5_COUNT ? PP5[mv] : 0;
            p[0x30 + i] = (uint8_t)(base * (5 + p[0x34 + i]) / 5);
        }
    }
    if (sp == 493) p[0x40] &= 0x07;               /* Arceus: normal form */
    p[0x41] = (uint8_t)(pid % 25);                /* nature */
    p[0x44] = p[0x45] = p[0x46] = p[0x47] = 0;    /* Pt/HGSS locations */
    if ((p[0x40] & 1) && ver >= 7 && ver <= 12 && ver != 9) {   /* fateful, from a Gen 4 game */
        if (sp == 243 || sp == 244 || sp == 245) loc = 30012;
        else if (sp == 251) loc = 30010;
    }
    wr16(p + 0x80, loc);
    ball = p[0x86] > p[0x83] ? p[0x86] : p[0x83];
    p[0x86] = p[0x87] = 0;
    p[0x83] = ball;
    transfer_text(p + 0x48, 22, p[0x17] == 8);
    transfer_text(p + 0x68, 16, p[0x17] == 8);
    lv = nds_level(sp, rd32(p + 0x10));
    p[0x84] = (uint8_t)((p[0x84] & 0x80) | lv);
    if (year >= 2000) p[0x7B] = (uint8_t)(year - 2000);
    p[0x7C] = (uint8_t)month;
    p[0x7D] = (uint8_t)day;
    nds_encrypt(p, pk5);
    return NDS_X_OK;
}

int nds_transfer45(nds_save *src, int sbox, int sslot, nds_save *dst, int dbox, int dslot,
                   int year, int month, int day)
{
    uint8_t *from = nds_box_slot(src, sbox, sslot), *to = nds_box_slot(dst, dbox, dslot);
    nds_mon_info m;
    int r;
    if (!from || !to) return NDS_X_RANGE;
    if (src->gen != 4 || dst->gen != 5) return NDS_X_GEN;
    nds_mon_decode(to, &m);
    if (m.present) return NDS_X_OCCUPIED;
    r = nds_pk4_to_pk5(from, to, year, month, day);
    if (r != NDS_X_OK) return r;
    nds_clear_slot(from);
    src->dirty = dst->dirty = 1;
    return NDS_X_OK;
}

int nds_transfer45_box(nds_save *src, int sbox, nds_save *dst, int dbox,
                       int year, int month, int day, uint32_t *left, uint8_t why[30])
{
    int i, b = 0, k = 0, moved = 0;
    *left = 0;
    if (src->gen != 4 || dst->gen != 5 || sbox < 0 || sbox >= src->boxes || dbox < 0 || dbox >= dst->boxes) return 0;
    for (i = 0; i < NDS_BOX_SLOTS; i++) {
        int r = nds_pk4_check(nds_box_slot(src, sbox, i));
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
        nds_transfer45(src, sbox, i, dst, (dbox + b) % dst->boxes, k, year, month, day);
        moved++;
    }
    return moved;
}
