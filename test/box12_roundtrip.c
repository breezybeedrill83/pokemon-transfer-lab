/* box12 round trip on a real Gen 1 or Gen 2 save: gcc -std=c99 -Ilib -o t12 test/box12_roundtrip.c lib/box12.c lib/gb.c; ./t12 in.sav out.sav */ lib/common.c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "box12.h"
static uint8_t raw[0x10000], orig[0x10000], bank[BOX12_FILE_SIZE];
static int load(const char *f, uint8_t *b) { FILE *p = fopen(f, "rb"); int n = (int)fread(b, 1, sizeof raw, p); fclose(p); return n; }
int main(int c, char **v)
{
    int n = load(v[1], raw); memcpy(orig, raw, n);
    gb_save s; if (gb_open(&s, raw, n)) { puts("open"); return 1; }
    box12_init(bank, s.gen);
    printf("gen %d, box 1 has %d\n", s.gen, gb_box_count(&s, 0));
    int k = gb_box_count(&s, 0);
    for (int i = 0; i < k; i++) if (box12_deposit(bank, 0, &s, 0, 0)) { puts("deposit failed"); return 1; }
    printf("after deposit: game box 1 %d, bank box 1 %d, deposits %u\n", gb_box_count(&s, 0), box12_count(bank, 0), box12_deposits(bank));
    box12_seal(bank); printf("check %d (want 0), wrong gen %d\n", box12_check(bank, s.gen), box12_check(bank, 3 - s.gen));
    bank[1000] ^= 1; printf("damaged check %d (want nonzero)\n", box12_check(bank, s.gen)); bank[1000] ^= 1;
    for (int i = 0; i < k; i++) if (box12_withdraw(bank, 0, i, &s, 0)) { puts("withdraw failed"); return 1; }
    gb_commit(&s);
    printf("after withdraw: game box 1 %d, bank box 1 %d\n", gb_box_count(&s, 0), box12_count(bank, 0));
    /* the box list byte for byte the same as before (same order back) */
    gb_save o; gb_open(&o, orig, n);
    int same = 1; for (int i = 0; i < k; i++) { gb_mon a, b; gb_get(&o, 0, i, &a); gb_get(&s, 0, i, &b);
        same &= !memcmp(&a, &b, sizeof a) || (!memcmp(a.data, b.data, 33 - (s.gen == 2)) && !memcmp(a.ot, b.ot, 11) && !memcmp(a.nick, b.nick, 11) && a.list_species == b.list_species); }
    printf("round trip identical: %s\n", same ? "yes" : "NO");
    FILE *p = fopen(v[2], "wb"); fwrite(raw, 1, n, p); fclose(p);
    return !same;
}
