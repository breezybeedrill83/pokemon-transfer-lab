/* Stadium, Stadium 2 and Ranger prizes on a Gen 1, 2 or 4 save (a copy):
   gcc -std=c99 -Ilib -o prizetest test/prize_test.c lib/prize.c lib/evolve.c lib/nds.c lib/g3.c lib/gb.c lib/xfer34.c lib/xfer45.c lib/common.c
   ./prizetest SAVE OUT     empties box 1, buys each prize (the Egg 20 times), teaches
                            a boxed Pikachu Surf (Gen 1), writes OUT (then `pkc legal OUT 1`) */
#include <stdio.h>
#include <string.h>
#include "prize.h"
static uint8_t raw[0x80010];
int main(int argc, char **argv)
{
    gb_save g; nds_save d; int n, i, b, s, fails = 0;
    if (argc < 3) return 2;
    FILE *f = fopen(argv[1], "rb"); if (!f) { puts("can't open"); return 1; }
    size_t z = fread(raw, 1, sizeof raw, f); fclose(f);
    if (z < 0x10000) {
        if (gb_open(&g, raw, (uint32_t)z)) return 1;
        while (gb_box_count(&g, 0)) gb_release(&g, 0, 0);
        const prize *p = prize_list(g.gen, &n);
        for (i = 0; i < n; i++) if (prize_give_gb(&g, &p[i], 1234u + (uint32_t)i * 777, &b, &s) || b || s != i) { printf("prize %d failed\n", i); fails++; }
        for (b = 1; b < g.boxes && g.gen == 1; b++) for (s = 0; s < gb_box_count(&g, b); s++) if (prize_surf_ok(&g, b, s)) {
            int k = 0; gb_mon_info m; gb_box_info(&g, b, s, &m); while (k < 3 && m.moves[k]) k++;
            if (prize_surf(&g, b, s, k) || prize_surf_ok(&g, b, s)) fails++;
            printf("Surf: box %d slot %d\n", b + 1, s + 1); b = 99; break;
        }
        gb_commit(&g);
    } else {
        uint32_t id;
        if (nds_open(&d, raw, (uint32_t)z) || d.gen != 4) return 1;
        for (s = 0; s < 30; s++) nds_release(&d, 0, s);
        const prize *p = prize_list(4, &n);
        id = nds_trainer_id(&d);
        for (i = 0; i < 20; i++) if (prize_give_egg(&d, p, (uint32_t)i * 99991u, i & 1, 2027, 1, 2, &b, &s) || b || s != i) fails++;
        for (i = 0; i < 20; i++) { uint8_t *q = nds_box_slot(&d, 0, i); uint32_t pid = q[0] | q[1] << 8 | q[2] << 16 | (uint32_t)q[3] << 24;
            if ((((pid >> 16) ^ pid ^ id ^ (id >> 16)) & 0xFFFF) < 8) { puts("shiny for its own trainer"); fails++; } }
        nds_commit(&d);
    }
    f = fopen(argv[2], "wb"); fwrite(raw, 1, z, f); fclose(f);
    printf("%s: %s\n", argv[1], fails ? "FAILED" : "ok"); return fails != 0;
}
