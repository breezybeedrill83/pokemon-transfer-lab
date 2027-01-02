/* card.c - Battle-e cards. See card.h. */
#include "card.h"
#include "card_tables.h"
#include "nds.h"

#define TRAINER_AT 0x498u           /* SaveBlock2 */
#define BERRY_AT   0x3160u          /* SaveBlock1 */
#define BERRY_VAR  (0x1340u + 2 * 0x2D)
#define SB1_RAM    0x02025734u      /* where SaveBlock1 sits in the Western games */
#define TEXT1      0x4BCu           /* the Berry's two lines of text, 45 bytes each */

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

void card_unpack(uint8_t *o)
{
    const uint8_t *p = CARD_PACK;
    uint8_t *const end = o + CARD_RAW;
    while (o < end) {
        int f = *p++ | 0x100;
        for (; f > 1 && o < end; f >>= 1) {
            if (f & 1) {
                unsigned v = p[0] | (unsigned)p[1] << 8, n = (v >> 12) + 3;
                const uint8_t *q = o - (v & 0xFFF) - 1;
                p += 2;
                while (n--) *o++ = *q++;
            } else *o++ = *p++;
        }
    }
}
const uint8_t *card_trainer(const uint8_t *r, int i) { return r + CARD_TRAINER_SIZE * (unsigned)i; }
const uint8_t *card_berry(const uint8_t *r, int i) { return r + CARD_TRAINER_SIZE * CARD_TRAINERS + CARD_BERRY_SIZE * (unsigned)i; }

void card_about(const uint8_t *t, card_info *c)
{
    int i;
    c->cls = t[1];
    for (i = 0; i < 8 && t[4 + i] != 0xFF; i++) {
        uint8_t k = t[4 + i];
        c->name[i] = k >= 0xBB && k < 0xD5 ? (char)('A' + k - 0xBB) : k >= 0xD5 && k < 0xEF ? (char)('A' + k - 0xD5) : ' ';
    }
    c->name[i] = 0;
    for (i = 0; i < 3; i++) {
        const uint8_t *m = t + 0x34 + 44 * i;
        c->species[i] = nds_national3((uint16_t)(m[0] | m[1] << 8));
        c->level[i] = m[12];
    }
}

static uint8_t *at(g3_save *s, uint32_t off) { return g3_section(s, 1 + (int)(off / G3_SECTOR_DATA)) + off % G3_SECTOR_DATA; }
static int same(const uint8_t *a, const uint8_t *b, unsigned n) { while (n--) if (*a++ != *b++) return 0; return 1; }

int card_trainer_in(g3_save *s, const uint8_t *room)
{
    const uint8_t *t = g3_section(s, 0) + TRAINER_AT;
    uint32_t any = 0, sum = 0;
    int i;
    if (s->game != G3_RS) return -1;
    for (i = 0; i < 46; i++) { any |= rd32(t + 4 * i); sum += rd32(t + 4 * i); }
    if (!any || sum != rd32(t + 0xB8)) return -1;
    for (i = 0; i < CARD_TRAINERS; i++) if (same(t, card_trainer(room, i), CARD_TRAINER_SIZE)) return i;
    return -2;
}
int card_berry_in(g3_save *s, const uint8_t *room)
{
    const uint8_t *b = at(s, BERRY_AT);
    uint32_t sum = 0;
    int i;
    if (s->game != G3_RS || !b[0x14] || !b[0x0A]) return -1;
    for (i = 0; i < 0x52C; i++) if (i < 0x0C || i >= 0x14) sum += b[i];     /* not its two pointers */
    if (sum != rd32(b + 0x52C)) return -1;
    for (i = 0; i < CARD_BERRIES; i++) if (same(b, card_berry(room, i), 7)) return i;
    return -2;
}
int card_berry_waits(g3_save *s) { const uint8_t *v = at(s, BERRY_VAR); return (v[0] | v[1] << 8) == 1; }

int card_send_trainer(g3_save *s, const uint8_t *t)
{
    uint8_t *d = g3_section(s, 0) + TRAINER_AT;
    unsigned i;
    if (s->game != G3_RS) return 1;
    for (i = 0; i < CARD_TRAINER_SIZE; i++) d[i] = t[i];
    g3_touch(s, 0);
    return 0;
}
int card_send_berry(g3_save *s, const uint8_t *b)
{
    uint8_t *d = at(s, BERRY_AT), *v = at(s, BERRY_VAR);
    unsigned i;
    if (s->game != G3_RS) return 1;
    for (i = 0; i < CARD_BERRY_SIZE; i++) d[i] = b[i];
    wr32(d + 0x0C, SB1_RAM + BERRY_AT + TEXT1);
    wr32(d + 0x10, SB1_RAM + BERRY_AT + TEXT1 + 45);
    v[0] = 1; v[1] = 0;
    g3_touch(s, 1 + (int)(BERRY_AT / G3_SECTOR_DATA));
    g3_touch(s, 1 + (int)(BERRY_VAR / G3_SECTOR_DATA));
    return 0;
}
