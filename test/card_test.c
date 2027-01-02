/* e-Reader cards and the Eon Ticket record mixing passes on, on copies of two saves:
   gcc -std=c99 -Ilib -o cardtest test/card_test.c lib/card.c lib/mix.c lib/ticket.c lib/g3.c lib/gb.c lib/nds.c lib/xfer34.c lib/xfer45.c lib/common.c
   ./cardtest RUBY_OR_SAPPHIRE.sav ANY_RSE.sav [OUT] */
#include <stdio.h>
#include <string.h>
#include "card.h"
#include "mix.h"
#include "ticket.h"
static uint8_t raw[2][G3_SAVE_SIZE], room[CARD_ROOM], mroom[MIX_ROOM];
static int bad;
#define OK(c, ...) do { if (!(c)) { bad++; printf("WRONG: " __VA_ARGS__); puts(""); } } while (0)
static int load(const char *p, int k, g3_save *s) { FILE *f = fopen(p, "rb"); int n = f ? (int)fread(raw[k], 1, G3_SAVE_SIZE, f) : 0; if (f) fclose(f); return n != G3_SAVE_SIZE || g3_open(s, raw[k], G3_SAVE_SIZE); }
int main(int c, char **v)
{
    g3_save a, b; int i, j; card_info k; uint32_t t;
    if (c < 3 || load(v[1], 0, &a) || load(v[2], 1, &b)) { puts("can't open"); return 2; }
    card_unpack(room);
    for (i = 0; i < CARD_TRAINERS; i++) {
        const uint8_t *p = card_trainer(room, i); uint32_t sum = 0;
        for (j = 0; j < 184; j++) sum += (uint32_t)p[j] << 8 * (j & 3);
        OK(sum == (p[184] | p[185] << 8 | p[186] << 16 | (uint32_t)p[187] << 24), "trainer %d's sum", i);
        card_about(p, &k); OK(k.name[0] && k.species[0] && k.species[1] && k.species[2], "trainer %d", i);
        if (a.game != G3_RS) { OK(card_send_trainer(&a, p) == 1, "refusal"); continue; }
        OK(!card_send_trainer(&a, p) && card_trainer_in(&a, room) == i, "trainer %d isn't found again", i);
    }
    if (a.game == G3_RS) for (i = 0; i < CARD_BERRIES; i++) {
        OK(!card_send_berry(&a, card_berry(room, i)) && card_berry_in(&a, room) == i && card_berry_waits(&a), "Berry %d isn't found again", i);
        g3_commit(&a); OK(g3_verify(raw[0], &j, &t), "save after Berry %d", i);
        OK(!g3_open(&a, raw[0], G3_SAVE_SIZE) && card_berry_in(&a, room) == i && card_trainer_in(&a, room) == CARD_TRAINERS - 1, "Berry %d after saving", i);
    }
    OK(b.game == G3_FRLG || b.game == G3_RS || (card_send_trainer(&b, room) == 1 && card_send_berry(&b, room) == 1), "only Ruby and Sapphire take cards");
    if (b.game != G3_FRLG && a.game != G3_FRLG) {       /* a record mixing gift: 1, five Eon Tickets, item 275 */
        mix_report m; ticket_save tb = { 0, &b, 0 }; const ticket *eon = ticket_get(&tb, 0);
        const uint32_t o = a.game == G3_E ? 0x3B14 : 0x3A7C; int sec = 1 + (int)(o / 0xF80);
        uint8_t *g = g3_section(&a, sec) + o % 0xF80; int had = ticket_state(&tb, eon) != TICKET_NO;
        OK(mix_records(&a, &b, mroom, 1, &m) == MIX_OK && !m.eon, "a ticket from nowhere");
        memset(g, 0, 16); g[4] = 1; g[5] = 2; g[6] = 275 & 255; g[7] = 275 >> 8; g[0] = (uint8_t)(1 + 2 + (275 & 255) + 1); g3_touch(&a, sec);
        OK(mix_records(&a, &b, mroom, 2, &m) == MIX_OK && m.eon == !had, "the ticket to pass on");
        OK(had || (ticket_state(&tb, eon) == TICKET_YES && g[5] == 1), "the ticket that was passed on");
        OK(mix_records(&a, &b, mroom, 3, &m) == MIX_OK && !m.eon, "a second ticket for the same save");
        g3_commit(&a); g3_commit(&b);
        OK(g3_verify(raw[0], &j, &t) && g3_verify(raw[1], &j, &t), "saves after mixing");
    } else { mix_report m; OK(mix_records(&a, &b, mroom, 1, &m) == MIX_GAME, "FireRed can't mix"); }
    if (c > 3) { FILE *f = fopen(v[3], "wb"); fwrite(raw[0], 1, G3_SAVE_SIZE, f); fclose(f); }
    puts(bad ? "CARDS: WRONG" : "cards: all good"); return bad != 0;
}
