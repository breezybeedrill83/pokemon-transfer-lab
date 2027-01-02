/* Pokewalker tests on a HeartGold/SoulSilver save (a copy):
   gcc -std=c99 -Ilib -o walkertest test/walker_test.c lib/walker.c lib/evolve.c lib/items.c lib/nds.c lib/g3.c lib/gb.c lib/xfer34.c lib/xfer45.c lib/common.c
   ./walkertest SAVE OUT SEED    empties the boxes, adds all 162 Pokemon three times, writes OUT
                                 (then `pkc legal OUT 1 2 ...` and `pkc walkerdex OUT`) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "walker.h"
#include "items.h"

static uint8_t raw[0x80000];
int main(int argc, char **argv)
{
    nds_save s; item_store st; int fails = 0, n = 0, natures[25] = {0}, shinies = 0, force = argc > 4;      /* a fourth argument: only shiny ones */
    FILE *f = fopen(argv[1], "rb"); if (!f || fread(raw, 1, sizeof raw, f) != sizeof raw) return 2;
    fclose(f);
    if (nds_open(&s, raw, sizeof raw) || item_open_nds(&st, &s)) return 2;
    printf("national dex: %d\n", walker_has_national(&s));
    for (int b = 0; b < s.boxes; b++) for (int i = 0; i < 30; i++) nds_clear_slot(nds_box_slot(&s, b, i));
    uint32_t r = (uint32_t)atoi(argv[3]) * 2654435761u + 1;
    for (int pass = 0; pass < 3; pass++) for (int k = 0; k < WALKER_ROUTES; k++) for (int j = 0; j < WALKER_MONS; j++) {
        const walker_mon *m = &walker_get(k)->mons[j]; int box, slot; nds_mon_info i;
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        while (force && !walker_shiny(r)) r++;
        if (walker_give(&s, m, r, 2027, 1, 2, &box, &slot)) { printf("FAIL route %d\n", k); fails++; continue; }
        nds_box_info(&s, box, slot, &i);
        if (!i.valid || i.species != m->species || box * 30 + slot != n) { printf("FAIL %d\n", n); fails++; }
        uint32_t x = (i.otid & 0xFFFF) ^ (i.otid >> 16) ^ (i.pid & 0xFFFF) ^ (i.pid >> 16);
        if ((x < 8) != walker_shiny(r)) { printf("FAIL shiny\n"); fails++; }
        shinies += x < 8;
        natures[i.pid % 25]++; n++;
        if (j && m->watts < m[-1].watts) { printf("FAIL order\n"); fails++; }
    }
    for (int k = 0; k < WALKER_ROUTES; k++) for (int j = 0; j < WALKER_ITEMS; j++) {
        const walker_item *it = &walker_get(k)->items[j];
        int had = item_count(&st, it->item);
        if (had < 99 && (item_room(&st, it->item) < 1 || item_add(&st, it->item, 1) || item_count(&st, it->item) != had + 1)) { printf("FAIL item %s (had %d)\n", item_name(&st, it->item), had); fails++; }
    }
    int kinds = 0; for (int i = 0; i < 25; i++) kinds += natures[i] > 0;
    {   /* the odds, over consecutive frames as the Lab sees them */
        uint32_t c = 0; for (uint32_t i = 0; i < 1u << 26; i++) c += (uint32_t)walker_shiny((i * 2654435761u) ^ (i << 9));
        printf("shiny: 1 in %.0f\n", (double)(1u << 26) / c); if (c < 7900 || c > 8500) { puts("FAIL odds"); fails++; }
    }
    printf("%d Pokemon, %d shiny, %d natures, %s\n", n, shinies, kinds, fails ? "FAILED" : "all good");
    nds_commit(&s);
    f = fopen(argv[2], "wb"); fwrite(raw, 1, sizeof raw, f); fclose(f);
    return fails != 0;
}
