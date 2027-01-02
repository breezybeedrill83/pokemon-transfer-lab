/* box45 round trip on a real Gen 4 or Gen 5 save:
   gcc -std=c99 -Ilib -o t45 test/box45_roundtrip.c lib/box45.c lib/nds.c lib/xfer45.c lib/xfer34.c lib/g3.c lib/common.c
   ./t45 in.sav out.sav           deposit box 1 into the Box, check, withdraw it all back
   ./t45 in4.sav in5.sav out5.sav  deposit box 1 of a Gen 4 save, Poke Transfer what can go into a Gen 5 save */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "box45.h"

static uint8_t bank[BOX45_FILE_SIZE];
static uint8_t raw[NDS_SAVE_SIZE], raw2[NDS_SAVE_SIZE], orig[NDS_SAVE_SIZE];

static int load(const char *p, uint8_t *b)
{
    FILE *f = fopen(p, "rb"); if (!f) return 1;
    size_t n = fread(b, 1, NDS_SAVE_SIZE, f); fclose(f);
    return n != NDS_SAVE_SIZE;
}

int main(int argc, char **argv)
{
    nds_save s, t;
    if (argc < 3 || load(argv[1], raw) || nds_open(&s, raw, NDS_SAVE_SIZE)) { puts("can't open"); return 1; }
    memcpy(orig, raw, sizeof raw);
    box45_init(bank, s.gen);
    int k = 0;
    for (int i = 0; i < 30; i++) {
        nds_mon_info m; nds_box_info(&s, 0, i, &m);
        if (!m.present) continue;
        if (box45_deposit(bank, 0, i, &s, 0, i)) { printf("deposit %d failed\n", i); return 1; }
        k++;
    }
    printf("gen %d: deposited %d, Box box 1 holds %d, game box 1 free %d, deposits %u\n",
           s.gen, k, box45_count(bank, 0), nds_box_free(&s, 0), box45_deposits(bank));
    box45_seal(bank);
    printf("check %d (want 0), other gen %d (want %d)\n", box45_check(bank, s.gen), box45_check(bank, 9 - s.gen), BOX45_ERR_GEN);
    bank[5000] ^= 1; printf("damaged check %d (want %d)\n", box45_check(bank, s.gen), BOX45_ERR_FILE); bank[5000] ^= 1;
    if (argc == 4) {
        if (load(argv[2], raw2) || nds_open(&t, raw2, NDS_SAVE_SIZE) || s.gen != 4 || t.gen != 5) { puts("need a Gen 4 then a Gen 5 save"); return 1; }
        int dbox = 0, moved = 0, stayed = 0;
        for (int i = 0; i < 30; i++) {
            if (!box45_slot(bank, 0, i)) continue;
            int d = -1;
            for (; dbox < t.boxes; dbox++) { for (int j = 0; j < 30; j++) { nds_mon_info m; nds_box_info(&t, dbox, j, &m); if (!m.present) { d = j; break; } } if (d >= 0) break; }
            if (d < 0) break;
            int r = box45_poketransfer(bank, 0, i, &t, dbox, d, 2026, 12, 28);
            if (r) { stayed++; printf("  slot %d stays: %d\n", i + 1, r); } else { moved++; printf("  slot %d -> box %d slot %d\n", i + 1, dbox + 1, d + 1); }
        }
        printf("poke transfer: %d went, %d stayed\n", moved, stayed);
        nds_commit(&t);
        FILE *f = fopen(argv[3], "wb"); fwrite(raw2, 1, NDS_SAVE_SIZE, f); fclose(f);
        return 0;
    }
    for (int i = 0; i < 30; i++) if (box45_slot(bank, 0, i) && box45_withdraw(bank, 0, i, &s, 0, i)) { printf("withdraw %d failed\n", i); return 1; }
    printf("after withdraw: Box box 1 holds %d\n", box45_count(bank, 0));
    nds_commit(&s);
    /* the boxed Pokemon must be byte for byte as they were */
    int same = 1;
    for (int i = 0; i < 30; i++) if (memcmp(nds_box_slot(&s, 0, i), orig + (nds_box_slot(&s, 0, i) - raw), NDS_PK_SIZE)) { same = 0; printf("slot %d differs\n", i + 1); }
    printf("box 1 byte for byte: %s\n", same ? "yes" : "NO");
    FILE *f = fopen(argv[2], "wb"); fwrite(raw, 1, NDS_SAVE_SIZE, f); fclose(f);
    return !same;
}
