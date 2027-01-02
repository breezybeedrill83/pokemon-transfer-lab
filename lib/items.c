/* items.c - the item PC. See items.h. */
#include "items.h"
#include "item_tables.h"

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static const item_pouch *P(const item_store *st, int k) { return &ITEM_POUCHES[st->pouch[k]]; }

static int legal(const item_pouch *p, uint16_t item)
{
    return item > 0 && item < ITEM_MAX_ID && (ITEM_LEGAL[p->legal][item >> 3] >> (item & 7)) & 1;
}

static void add_pouches(item_store *st, uint8_t *base_of_all)
{
    int i;
    st->npouch = 0;
    for (i = 0; i < ITEM_POUCH_COUNT && st->npouch < ITEMS_MAX_POUCHES; i++)
        if (ITEM_POUCHES[i].game == st->game) {
            st->pouch[st->npouch] = i;
            st->base[st->npouch] = base_of_all + ITEM_POUCHES[i].offset;
            st->npouch++;
        }
}

int item_open_gb(item_store *st, gb_save *s)
{
    *st = (item_store){0};
    if (s->gen != 2) return ITEM_ERR_GAME;      /* Gen 1 items don't move */
    st->gen = 2; st->gb = s;
    st->game = s->game == GB_C ? IG_C : IG_GS;
    add_pouches(st, s->raw);
    return ITEM_OK;
}

int item_open_g3(item_store *st, g3_save *s)
{
    *st = (item_store){0};
    st->gen = 3; st->g3 = s;
    st->game = s->game == G3_FRLG ? IG_FRLG : s->game == G3_E ? IG_E : IG_RS;
    /* the inventory is in SaveBlock1, section 1: 0x298 (FRLG) or 0x498 */
    add_pouches(st, g3_section(s, 1) + (s->game == G3_FRLG ? 0x298 : 0x498));
    return ITEM_OK;
}

int item_open_nds(item_store *st, nds_save *s)
{
    static const uint16_t BAG4[] = { 0x624, 0x630, 0x644 };   /* DP, Pt, HGSS */
    *st = (item_store){0};
    st->gen = s->gen; st->nds = s;
    switch (s->game) {
    case NDS_DP:   st->game = IG_DP;   add_pouches(st, s->raw + s->general + BAG4[0]); break;
    case NDS_PT:   st->game = IG_PT;   add_pouches(st, s->raw + s->general + BAG4[1]); break;
    case NDS_HGSS: st->game = IG_HGSS; add_pouches(st, s->raw + s->general + BAG4[2]); break;
    case NDS_BW:   st->game = IG_BW;   add_pouches(st, s->raw + 0x18400); break;
    case NDS_B2W2: st->game = IG_B2W2; add_pouches(st, s->raw + 0x18400); break;
    default: return ITEM_ERR_GAME;
    }
    return ITEM_OK;
}

/* ---- one pouch --------------------------------------------------------- */

static int pouch_len(const item_store *st, int k)
{
    const item_pouch *p = P(st, k);
    uint8_t *b = st->base[k];
    int n = 0;
    if (st->gen == 2) { n = b[0]; return n > p->capacity ? p->capacity : n; }
    while (n < p->capacity && rd16(b + 4 * n) != 0) n++;
    return n;
}

static void get(const item_store *st, int k, int i, uint16_t *item, uint16_t *count)
{
    uint8_t *b = st->base[k];
    if (st->gen == 2) { *item = b[1 + 2 * i]; *count = b[2 + 2 * i]; }
    else { *item = rd16(b + 4 * i); *count = rd16(b + 4 * i + 2); }
}

static void set_count(item_store *st, int k, int i, uint16_t count)
{
    uint8_t *b = st->base[k];
    if (st->gen == 2) b[2 + 2 * i] = (uint8_t)count;
    else wr16(b + 4 * i + 2, count);
}

static void remove_at(item_store *st, int k, int i)
{
    uint8_t *b = st->base[k];
    int n = pouch_len(st, k), j;
    if (st->gen == 2) {
        for (j = i; j < n - 1; j++) { b[1 + 2 * j] = b[3 + 2 * j]; b[2 + 2 * j] = b[4 + 2 * j]; }
        b[1 + 2 * (n - 1)] = 0xFF; b[2 + 2 * (n - 1)] = 0;
        b[0] = (uint8_t)(n - 1);
    } else {
        for (j = i; j < n - 1; j++) { wr16(b + 4 * j, rd16(b + 4 * j + 4)); wr16(b + 4 * j + 2, rd16(b + 4 * j + 6)); }
        wr16(b + 4 * (n - 1), 0); wr16(b + 4 * (n - 1) + 2, 0);
    }
}

static void append(item_store *st, int k, uint16_t item, uint16_t count)
{
    uint8_t *b = st->base[k];
    int n = pouch_len(st, k);
    if (st->gen == 2) {
        b[1 + 2 * n] = (uint8_t)item; b[2 + 2 * n] = (uint8_t)count;
        b[3 + 2 * n] = 0xFF;
        b[0] = (uint8_t)(n + 1);
    } else {
        wr16(b + 4 * n, item); wr16(b + 4 * n + 2, count);
    }
}

static int find(const item_store *st, int k, uint16_t item)
{
    int i, n = pouch_len(st, k);
    for (i = 0; i < n; i++) { uint16_t it, c; get(st, k, i, &it, &c); if (it == item) return i; }
    return -1;
}

static int pouch_for(const item_store *st, uint16_t item)
{
    int k;
    for (k = 0; k < st->npouch; k++) if (legal(P(st, k), item)) return k;
    return -1;
}

static void touch(item_store *st)
{
    if (st->gb) st->gb->dirty = 1;
    if (st->g3) g3_touch(st->g3, 1);
    if (st->nds) st->nds->dirty = 1;
}

/* ---- API --------------------------------------------------------------- */

int item_entries(const item_store *st)
{
    int k, n = 0;
    for (k = 0; k < st->npouch; k++) n += pouch_len(st, k);
    return n;
}

int item_entry(const item_store *st, int i, uint16_t *item, uint16_t *count)
{
    int k;
    for (k = 0; k < st->npouch; k++) {
        int n = pouch_len(st, k);
        if (i < n) { get(st, k, i, item, count); return ITEM_OK; }
        i -= n;
    }
    return ITEM_ERR_NONE;
}

int item_count(const item_store *st, uint16_t item)
{
    int k, total = 0;
    for (k = 0; k < st->npouch; k++) {
        int i = find(st, k, item);
        if (i >= 0) { uint16_t it, c; get(st, k, i, &it, &c); total += c; }
    }
    return total;
}

int item_room(const item_store *st, uint16_t item)
{
    int k = pouch_for(st, item), i;
    const item_pouch *p;
    if (k < 0) return 0;
    p = P(st, k);
    i = find(st, k, item);
    if (i >= 0) { uint16_t it, c; get(st, k, i, &it, &c); return c >= p->max ? 0 : p->max - c; }
    return pouch_len(st, k) < p->capacity ? p->max : 0;
}

static void give(item_store *dst, uint16_t item, int n)
{
    int k = pouch_for(dst, item), i = find(dst, k, item);
    if (i >= 0) { uint16_t it, c; get(dst, k, i, &it, &c); set_count(dst, k, i, (uint16_t)(c + n)); }
    else append(dst, k, item, (uint16_t)n);
}

int item_add(item_store *dst, uint16_t item, int n)
{
    if (pouch_for(dst, item) < 0) return ITEM_ERR_NOT_HERE;
    if (n < 1 || item_room(dst, item) < n) return ITEM_ERR_FULL;
    give(dst, item, n);
    touch(dst);
    return ITEM_OK;
}

int item_move(item_store *src, uint16_t item, int n, item_store *dst)
{
    int have = item_count(src, item), room, k, i, left;
    if (src->gen != dst->gen) return -ITEM_ERR_GEN;
    if (src == dst) return 0;
    if (have <= 0) return -ITEM_ERR_NONE;
    if (pouch_for(dst, item) < 0 || pouch_for(src, item) < 0) return -ITEM_ERR_NOT_HERE;
    room = item_room(dst, item);
    if (room <= 0) return -ITEM_ERR_FULL;
    if (n > have) n = have;
    if (n > room) n = room;

    give(dst, item, n);
    /* take (from wherever the source keeps it) */
    for (left = n, k = 0; k < src->npouch && left; k++) {
        i = find(src, k, item);
        if (i >= 0) {
            uint16_t it, c; get(src, k, i, &it, &c);
            if (c > left) { set_count(src, k, i, (uint16_t)(c - left)); left = 0; }
            else { left -= c; remove_at(src, k, i); }
        }
    }
    touch(src); touch(dst);
    return n;
}

const char *item_name(const item_store *st, uint16_t item)
{
    if (st->gen == 2) return item < 256 ? ITEM_NAME_POOL + ITEM_NAME2[item] : "?";
    if (st->gen == 3) return item < 377 ? ITEM_NAME_POOL + ITEM_NAME3[item] : "?";
    return item < ITEM_MAX_ID ? ITEM_NAME_POOL + ITEM_NAME45[item] : "?";
}

const char *item_name_gen(int gen, uint16_t item)
{
    if (gen == 2) return item < 256 ? ITEM_NAME_POOL + ITEM_NAME2[item] : "?";
    if (gen == 3) return item < 377 ? ITEM_NAME_POOL + ITEM_NAME3[item] : "?";
    return item < ITEM_MAX_ID ? ITEM_NAME_POOL + ITEM_NAME45[item] : "?";
}
