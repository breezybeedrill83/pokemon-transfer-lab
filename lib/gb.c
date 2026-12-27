/* gb.c - Generation 1 and 2 save access and the Time Capsule. See gb.h. */
#include "gb.h"
#include "nds.h"
#include "nds_tables.h"
#include "gb_tables.h"

static void cpy(uint8_t *d, const uint8_t *s, uint32_t n) { while (n--) *d++ = *s++; }
static void mov(uint8_t *d, const uint8_t *s, uint32_t n) { if (d < s) cpy(d, s, n); else { d += n; s += n; while (n--) *--d = *--s; } }
static void clr(uint8_t *d, uint32_t n) { while (n--) *d++ = 0; }

/* ---- layout ------------------------------------------------------------ */

#define G1_CURIDX   0x284C
#define G1_CURBOX   0x30C0
#define G1_SUM_FROM 0x2598
#define G1_SUM_AT   0x3523
#define G1_LIST     1122        /* count + 21 + 20*33 + 20*11 + 20*11 */
#define G2_LIST     1102        /* count + 21 + 20*32 + 20*11 + 20*11 */
#define G2_STRIDE   1104

typedef struct { int curidx, curbox, sum_end, sum1, sum2; } g2_layout;
static const g2_layout GS = { 0x2724, 0x2D6C, 0x2D68, 0x2D69, 0x7E6D };
static const g2_layout CR = { 0x2700, 0x2D10, 0x2B82, 0x2D0D, 0x1F0D };

static const g2_layout *g2(const gb_save *s) { return s->game == GB_C ? &CR : &GS; }
static int esize(const gb_save *s) { return s->gen == 1 ? 33 : 32; }
static int list_size(const gb_save *s) { return s->gen == 1 ? G1_LIST : G2_LIST; }

static uint8_t g1_sum(const uint8_t *d, uint32_t n) { uint8_t a = 0; while (n--) a = (uint8_t)(a + *d++); return (uint8_t)~a; }
static uint16_t g2_sum(const uint8_t *raw, int end)
{
    uint16_t a = 0; int i;
    for (i = 0x2009; i <= end; i++) a = (uint16_t)(a + raw[i]);
    return a;
}
static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static int current_box(const gb_save *s)
{
    return s->gen == 1 ? (s->raw[G1_CURIDX] & 0x7F) : (s->raw[g2(s)->curidx] & 0x7F);
}

static uint8_t *bank_list(gb_save *s, int box)
{
    if (s->gen == 1) return s->raw + (box < 6 ? 0x4000 + box * G1_LIST : 0x6000 + (box - 6) * G1_LIST);
    return s->raw + (box < 7 ? 0x4000 + box * G2_STRIDE : 0x6000 + (box - 7) * G2_STRIDE);
}

/* the list the game treats as the truth for this box */
static uint8_t *box_list(gb_save *s, int box)
{
    if (s->gen == 1 && box == current_box(s)) return s->raw + G1_CURBOX;
    return bank_list(s, box);
}

static int list_ok(const uint8_t *l)
{
    return l[0] <= GB_BOX_SLOTS && l[1 + l[0]] == 0xFF;
}

static void list_init(uint8_t *l, int size)
{
    clr(l, (uint32_t)size);
    l[1] = 0xFF;
}

int gb_open(gb_save *s, uint8_t *raw, uint32_t size)
{
    int b;
    clr((uint8_t *)s, sizeof *s);
    s->raw = raw; s->size = size;
    if (size < GB_SAVE_SIZE) return GB_ERR_SIZE;
    if (g2_sum(raw, CR.sum_end) == rd16le(raw + CR.sum1)) { s->game = GB_C; s->gen = 2; s->boxes = 14; }
    else if (g2_sum(raw, GS.sum_end) == rd16le(raw + GS.sum1)) { s->game = GB_GS; s->gen = 2; s->boxes = 14; }
    else if (g1_sum(raw + G1_SUM_FROM, G1_SUM_AT - G1_SUM_FROM) == raw[G1_SUM_AT]) { s->game = GB_RBY; s->gen = 1; s->boxes = 12; }
    else return GB_ERR_NO_SAVE;

    if (s->gen == 1 && !(raw[G1_CURIDX] & 0x80)) {
        /* the boxes in the banks were never set up (the game does it the
         * first time the box is changed); set them up empty now */
        for (b = 0; b < 12; b++) list_init(bank_list(s, b), G1_LIST);
        raw[G1_CURIDX] |= 0x80;
        s->dirty = 1;
    }
    for (b = 0; b < s->boxes; b++)
        if (!list_ok(box_list(s, b))) list_init(box_list(s, b), list_size(s));
    if (!list_ok(raw + (s->gen == 1 ? G1_CURBOX : g2(s)->curbox)))
        list_init(raw + (s->gen == 1 ? G1_CURBOX : g2(s)->curbox), list_size(s));
    return GB_OK;
}

int gb_box_count(gb_save *s, int box)
{
    if (box < 0 || box >= s->boxes) return 0;
    return box_list(s, box)[0];
}

int gb_get(gb_save *s, int box, int slot, gb_mon *m)
{
    uint8_t *l;
    int es = esize(s);
    clr((uint8_t *)m, sizeof *m);
    if (box < 0 || box >= s->boxes) return GB_ERR_RANGE;
    l = box_list(s, box);
    if (slot < 0 || slot >= l[0]) return GB_ERR_EMPTY;
    m->list_species = l[1 + slot];
    cpy(m->data, l + 22 + slot * es, (uint32_t)es);
    cpy(m->ot, l + 22 + GB_BOX_SLOTS * es + slot * GB_NAME, GB_NAME);
    cpy(m->nick, l + 22 + GB_BOX_SLOTS * (es + GB_NAME) + slot * GB_NAME, GB_NAME);
    return GB_OK;
}

static int gen_of(const gb_save *s) { return s->gen; }

int gb_put(gb_save *s, int box, int slot, const gb_mon *m)
{
    uint8_t *l;
    int es = esize(s);
    if (box < 0 || box >= s->boxes) return GB_ERR_RANGE;
    l = box_list(s, box);
    if (slot < 0 || slot >= l[0]) return GB_ERR_EMPTY;
    l[1 + slot] = m->list_species;
    cpy(l + 22 + slot * es, m->data, (uint32_t)es);
    cpy(l + 22 + GB_BOX_SLOTS * es + slot * GB_NAME, m->ot, GB_NAME);
    cpy(l + 22 + GB_BOX_SLOTS * (es + GB_NAME) + slot * GB_NAME, m->nick, GB_NAME);
    s->dirty = 1;
    return GB_OK;
}

void gb_info(const gb_save *s, const gb_mon *m, gb_mon_info *i)
{
    clr((uint8_t *)i, sizeof *i);
    if (gen_of(s) == 1) {
        i->species = NAT1[m->data[0]];
        i->level = m->data[3];
        i->item = m->data[7];
        cpy(i->moves, m->data + 8, 4);
        i->tid = (uint16_t)((m->data[12] << 8) | m->data[13]);
    } else {
        i->species = m->data[0];
        i->egg = m->list_species == 0xFD;
        i->item = m->data[1];
        cpy(i->moves, m->data + 2, 4);
        i->tid = (uint16_t)((m->data[6] << 8) | m->data[7]);
        i->level = m->data[0x1F];
    }
    i->present = m->data[0] != 0;
}

void gb_box_info(gb_save *s, int box, int slot, gb_mon_info *i)
{
    gb_mon m;
    if (gb_get(s, box, slot, &m)) { clr((uint8_t *)i, sizeof *i); return; }
    gb_info(s, &m, i);
}

uint16_t gb_trainer_id(gb_save *s)
{
    const uint8_t *p = s->raw + (s->gen == 1 ? 0x2605 : 0x2009);
    return (uint16_t)((p[0] << 8) | p[1]);
}

static int species_ok(const gb_save *s, const gb_mon *m)
{
    if (s->gen == 1) return NAT1[m->data[0]] != 0;
    return m->data[0] >= 1 && m->data[0] <= 251;
}

/* ---- list editing ------------------------------------------------------ */

static void list_remove(gb_save *s, uint8_t *l, int slot)
{
    int es = esize(s), n = l[0], after = n - slot - 1;
    uint8_t *sp = l + 1, *e = l + 22, *ot = e + GB_BOX_SLOTS * es, *nk = ot + GB_BOX_SLOTS * GB_NAME;
    mov(sp + slot, sp + slot + 1, (uint32_t)after + 1);          /* includes the 0xFF */
    mov(e + slot * es, e + (slot + 1) * es, (uint32_t)(after * es));
    mov(ot + slot * GB_NAME, ot + (slot + 1) * GB_NAME, (uint32_t)(after * GB_NAME));
    mov(nk + slot * GB_NAME, nk + (slot + 1) * GB_NAME, (uint32_t)(after * GB_NAME));
    n--;
    sp[n + 1] = 0;
    clr(e + n * es, (uint32_t)es); clr(ot + n * GB_NAME, GB_NAME); clr(nk + n * GB_NAME, GB_NAME);
    l[0] = (uint8_t)n;
    s->dirty = 1;
}

static int list_add(gb_save *s, uint8_t *l, const gb_mon *m)
{
    int es = esize(s), n = l[0];
    uint8_t *e = l + 22, *ot = e + GB_BOX_SLOTS * es, *nk = ot + GB_BOX_SLOTS * GB_NAME;
    if (n >= GB_BOX_SLOTS) return GB_ERR_FULL;
    l[1 + n] = m->list_species;
    l[2 + n] = 0xFF;
    cpy(e + n * es, m->data, (uint32_t)es);
    cpy(ot + n * GB_NAME, m->ot, GB_NAME);
    cpy(nk + n * GB_NAME, m->nick, GB_NAME);
    l[0] = (uint8_t)(n + 1);
    s->dirty = 1;
    return GB_OK;
}

/* a record added at the end of a box (withdrawn from the Lab's Gen 1-2 Box) */
int gb_add(gb_save *s, int box, const gb_mon *m)
{
    if (box < 0 || box >= s->boxes) return GB_ERR_RANGE;
    if (!species_ok(s, m)) return GB_ERR_BAD_MON;
    return list_add(s, box_list(s, box), m);
}

/* release: taken out of the box list, the ones after it move up one */
int gb_release(gb_save *s, int box, int slot)
{
    uint8_t *l;
    if (box < 0 || box >= s->boxes) return GB_ERR_RANGE;
    l = box_list(s, box);
    if (slot < 0 || slot >= l[0]) return GB_ERR_EMPTY;
    list_remove(s, l, slot);
    return GB_OK;
}

int gb_move(gb_save *src, int sbox, int sslot, gb_save *dst, int dbox)
{
    gb_mon m;
    int r;
    if (src->gen != dst->gen) return GB_ERR_GEN;
    if (dbox < 0 || dbox >= dst->boxes) return GB_ERR_RANGE;
    if ((r = gb_get(src, sbox, sslot, &m)) != GB_OK) return r;
    if (!species_ok(src, &m)) return GB_ERR_BAD_MON;
    if (src == dst && sbox == dbox) return GB_OK;
    if (box_list(dst, dbox)[0] >= GB_BOX_SLOTS) return GB_ERR_FULL;
    list_remove(src, box_list(src, sbox), sslot);
    return list_add(dst, box_list(dst, dbox), &m);
}

/* next box (from dbox on, skipping skip) with room, or -1 */
static int box_with_room(gb_save *s, int dbox, gb_save *skips, int skip)
{
    int b;
    for (b = 0; b < s->boxes; b++) {
        int box = (dbox + b) % s->boxes;
        if (s == skips && box == skip) continue;
        if (box_list(s, box)[0] < GB_BOX_SLOTS) return box;
    }
    return -1;
}

int gb_move_box(gb_save *src, int sbox, gb_save *dst, int dbox, uint32_t *left)
{
    int i = 0, moved = 0, kept = 0;
    *left = 0;
    if (src->gen != dst->gen || sbox < 0 || sbox >= src->boxes || dbox < 0 || dbox >= dst->boxes) return 0;
    if (src == dst && sbox == dbox) return 0;
    while (i < box_list(src, sbox)[0]) {
        gb_mon m;
        int box;
        gb_get(src, sbox, i, &m);
        box = species_ok(src, &m) ? box_with_room(dst, dbox, src, sbox) : -1;
        if (box < 0) { *left |= 1u << (kept + moved); i++; kept++; continue; }
        gb_move(src, sbox, i, dst, box);
        moved++;
    }
    return moved;
}

/* ---- Time Capsule ------------------------------------------------------ */

static int catch_is_held(uint8_t v) { return (CATCH_IS_HELD[v >> 3] >> (v & 7)) & 1; }

static uint8_t gen2_item(uint8_t rate)
{
    if (catch_is_held(rate)) return rate;
    switch (rate) {
    case 0x19: return 0x92;                      /* Leftovers */
    case 0x2D: return 0x53;                      /* Bitter Berry */
    case 0x32: return 0xAE;                      /* Gold Berry */
    case 0x5A: case 0x64: case 0x78: case 0x87: case 0xBE:
    case 0xC3: case 0xDC: case 0xFA: case 0xFF: return 0xAD;   /* Berry */
    }
    return rate;
}

static int level_from_exp(uint16_t sp, uint32_t exp)
{
    const uint32_t *t;
    int lv = 1;
    if (sp == 0 || sp > 251) return 1;
    t = EXP_TABLE[GROWTH2[sp] % 6];
    if (exp >= t[99]) return 100;
    while (exp >= t[lv]) lv++;
    return lv;
}

static int isqrt_ceil(uint32_t v)
{
    uint32_t r = 0;
    while (r * r < v) r++;
    return (int)r;
}

int gb_check_12(const gb_save *src, const gb_mon *m)
{
    int i;
    if (!species_ok(src, m)) return NDS_X_BAD;
    if (src->gen == 1) return NDS_X_OK;          /* everything from Gen 1 exists in Gen 2 */
    if (m->list_species == 0xFD) return NDS_X_EGG;
    if (m->data[0] > 151) return NDS_X_SPECIES;
    for (i = 0; i < 4; i++) if (m->data[2 + i] > 165) return NDS_X_MOVE;
    return NDS_X_OK;
}

int gb_convert_12(const gb_save *src, const gb_mon *in, gb_mon *out)
{
    int r = gb_check_12(src, in);
    if (r != NDS_X_OK) return r;
    clr((uint8_t *)out, sizeof *out);
    cpy(out->ot, in->ot, GB_NAME);
    cpy(out->nick, in->nick, GB_NAME);
    if (src->gen == 1) {                          /* PK1.ConvertToPK2 */
        uint8_t sp = NAT1[in->data[0]];
        uint32_t exp = ((uint32_t)in->data[0x0E] << 16) | ((uint32_t)in->data[0x0F] << 8) | in->data[0x10];
        out->data[0] = sp;
        cpy(out->data + 1, in->data + 7, 0x1A);
        out->data[1] = gen2_item(in->data[7]);
        out->data[0x1B] = 70;                    /* friendship */
        out->data[0x1F] = (uint8_t)level_from_exp(sp, exp);
        out->list_species = sp;
    } else {                                      /* PK2.ConvertToPK1 */
        uint8_t sp = in->data[0], lv = in->data[0x1F];
        int dvhp, se, hp;
        out->data[0] = INT1[sp];
        cpy(out->data + 7, in->data + 1, 0x1A);
        out->data[3] = lv;
        out->data[5] = RB_TYPE1[sp];
        out->data[6] = RB_TYPE2[sp];
        if (!catch_is_held(out->data[7]) && out->data[7] != RB_CATCH[sp]) out->data[7] = RB_CATCH[sp];
        /* a Gen 2 box Pokemon is healthy: full HP (Gen 1 boxes keep HP) */
        dvhp = ((out->data[0x1B] >> 4 & 1) << 3) | ((out->data[0x1B] & 1) << 2) | ((out->data[0x1C] >> 4 & 1) << 1) | (out->data[0x1C] & 1);
        se = isqrt_ceil((uint32_t)((out->data[0x11] << 8) | out->data[0x12]));
        if (se > 255) se = 255;
        hp = (((RB_HP[sp] + dvhp) * 2 + se / 4) * lv) / 100 + lv + 10;
        out->data[1] = (uint8_t)(hp >> 8);
        out->data[2] = (uint8_t)hp;
        out->list_species = INT1[sp];
    }
    return NDS_X_OK;
}

int gb_transfer(gb_save *src, int sbox, int sslot, gb_save *dst, int dbox)
{
    gb_mon m, c;
    int r;
    if (src->gen == dst->gen) return NDS_X_GEN;
    if (dbox < 0 || dbox >= dst->boxes) return NDS_X_RANGE;
    if (gb_get(src, sbox, sslot, &m)) return NDS_X_EMPTY;
    if ((r = gb_convert_12(src, &m, &c)) != NDS_X_OK) return r;
    if (box_list(dst, dbox)[0] >= GB_BOX_SLOTS) return NDS_X_FULL;
    list_remove(src, box_list(src, sbox), sslot);
    list_add(dst, box_list(dst, dbox), &c);
    return NDS_X_OK;
}

int gb_transfer_box(gb_save *src, int sbox, gb_save *dst, int dbox, uint32_t *left, uint8_t why[20])
{
    int i = 0, k = 0;
    int moved = 0;
    *left = 0;
    for (k = 0; k < 20; k++) why[k] = NDS_X_EMPTY;
    if (src->gen == dst->gen || sbox < 0 || sbox >= src->boxes || dbox < 0 || dbox >= dst->boxes) return 0;
    k = 0;
    while (i < box_list(src, sbox)[0]) {
        gb_mon m, c;
        int r, box;
        gb_get(src, sbox, i, &m);
        r = gb_convert_12(src, &m, &c);
        box = r == NDS_X_OK ? box_with_room(dst, dbox, 0, -1) : -1;
        if (r == NDS_X_OK && box < 0) r = NDS_X_FULL;
        why[k] = (uint8_t)r;
        if (r != NDS_X_OK) { *left |= 1u << k; i++; k++; continue; }
        list_remove(src, box_list(src, sbox), i);
        list_add(dst, box_list(dst, box), &c);
        moved++; k++;
    }
    return moved;
}

/* ---- names for the screen ---------------------------------------------- */
int gb_text(const uint8_t *d, int n, char *out)
{
    int i, k = 0;
    for (i = 0; i < n; i++) {
        uint8_t c = d[i];
        char o = '?';
        if (c == 0x50) break;
        if (c == 0x5D) {               /* in-game trade OT: the game shows "TRAINER" */
            const char *t = "TRAINER";
            while (*t) out[k++] = *t++;
            continue;
        }
        if (c >= 0x80 && c <= 0x99) o = (char)('A' + c - 0x80);
        else if (c >= 0xA0 && c <= 0xB9) o = (char)('A' + c - 0xA0);
        else if (c >= 0xF6) o = (char)('0' + c - 0xF6);
        else switch (c) {
            case 0x7F: o = ' '; break; case 0x9A: o = '('; break; case 0x9B: o = ')'; break;
            case 0x9C: o = ':'; break; case 0x9D: o = ';'; break; case 0xBA: o = 'E'; break;
            case 0xE0: o = '\''; break; case 0xE3: o = '-'; break; case 0xE6: o = '?'; break;
            case 0xE7: o = '!'; break; case 0xE8: case 0xF2: o = '.'; break; case 0xEF: o = 'M'; break;
            case 0xF3: o = '/'; break; case 0xF1: o = 'X'; break; case 0xF4: o = ','; break; case 0xF5: o = 'F'; break;
        }
        out[k++] = o;
    }
    out[k] = 0;
    return k;
}

/* ---- writing ----------------------------------------------------------- */

int gb_commit(gb_save *s)
{
    if (s->gen == 1) {
        int b, cur = current_box(s);
        uint8_t *bank;
        /* keep the bank copy of the current box in step with the live one */
        cpy(bank_list(s, cur), s->raw + G1_CURBOX, G1_LIST);
        for (bank = s->raw + 0x4000, b = 0; b < 2; b++, bank += 0x2000) {
            int i;
            bank[6 * G1_LIST] = g1_sum(bank, 6 * G1_LIST);
            for (i = 0; i < 6; i++) bank[6 * G1_LIST + 1 + i] = g1_sum(bank + i * G1_LIST, G1_LIST);
        }
        s->raw[G1_SUM_AT] = g1_sum(s->raw + G1_SUM_FROM, G1_SUM_AT - G1_SUM_FROM);
    } else if (s->gen == 2) {
        const g2_layout *L = g2(s);
        uint16_t sum;
        cpy(s->raw + L->curbox, bank_list(s, current_box(s)), G2_LIST);
        sum = g2_sum(s->raw, L->sum_end);
        s->raw[L->sum1] = (uint8_t)sum; s->raw[L->sum1 + 1] = (uint8_t)(sum >> 8);
        s->raw[L->sum2] = (uint8_t)sum; s->raw[L->sum2 + 1] = (uint8_t)(sum >> 8);
    } else return GB_ERR_NO_SAVE;
    s->dirty = 0;
    return GB_OK;
}
