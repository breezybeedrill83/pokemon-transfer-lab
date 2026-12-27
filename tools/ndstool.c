/* ndstool - command-line checks for lib/nds.c (Gen 4 and 5 saves).
 *
 *   ndstool info SAVE                 game, trainer ID, Pokemon per box, checksum check
 *   ndstool list SAVE BOX             one line per slot
 *   ndstool move A BOX SLOT B BOX SLOT   move one Pokemon (A may equal B), writes both
 *   ndstool movebox A BOX B BOX       move a whole box
 *   ndstool reseal SAVE OUT           recompute checksums only (should change nothing)
 *   ndstool slots SAVE                box:slot:species:PID:valid:egg per Pokemon
 *   ndstool dump SAVE BOX SLOT        decrypted 136 bytes in hex
 *   ndstool xfer A BOX SLOT B BOX SLOT   Gen 4 -> Gen 5 one Pokemon (date 2026-12-27)
 *   ndstool xferbox A BOX B BOX       Gen 4 -> Gen 5 whole box
 *   ndstool conv34 G3SAVE BOX SLOT    Gen 3 -> Gen 4 one Pokemon, decrypted hex (or refusal)
 *   ndstool xfer34box G3SAVE BOX G4SAVE BOX   Gen 3 -> Gen 4 whole box, writes both
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../lib/nds.h"
#include "../lib/xfer.h"

static const char *GAME[] = { "?", "Diamond/Pearl", "Platinum", "HeartGold/SoulSilver", "Black/White", "Black 2/White 2" };

static uint8_t *load(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb");
    uint8_t *d;
    long len;
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    d = malloc((size_t)len);
    if (fread(d, 1, (size_t)len, f) != (size_t)len) { perror(path); exit(1); }
    fclose(f);
    *n = (uint32_t)len;
    return d;
}

static void store(const char *path, const uint8_t *d, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(d, 1, n, f) != n) { perror(path); exit(1); }
    fclose(f);
}

static void open_or_die(nds_save *s, uint8_t *raw, uint32_t n, const char *path)
{
    int r = nds_open(s, raw, n);
    if (r) { fprintf(stderr, "%s: not a Gen 4/5 save (%d)\n", path, r); exit(1); }
}

int main(int argc, char **argv)
{
    nds_save a, b;
    uint8_t *ra, *rb;
    uint32_t na, nb;
    if (argc < 3) { fprintf(stderr, "usage: see source\n"); return 2; }
    ra = load(argv[2], &na);
    if (!strcmp(argv[1], "conv34") && argc >= 5) {
        g3_save g; uint8_t e[NDS_PK_SIZE], p[NDS_PK_SIZE]; int i, r;
        if (g3_open(&g, ra, na)) { fprintf(stderr, "not a Gen 3 save\n"); return 1; }
        r = nds_pk3_to_pk4(g3_box_slot(&g, atoi(argv[3]) - 1, atoi(argv[4]) - 1), e, 2026, 12, 27);
        if (r) { printf("refused %d\n", r); return 0; }
        nds_decrypt(e, p);
        for (i = 0; i < NDS_PK_SIZE; i++) printf("%02X", p[i]);
        printf("\n");
        return 0;
    }
    if (!strcmp(argv[1], "xfer34box") && argc >= 6) {
        g3_save g; uint32_t left; uint8_t why[30]; int moved, i;
        if (g3_open(&g, ra, na)) { fprintf(stderr, "not a Gen 3 save\n"); return 1; }
        rb = load(argv[4], &nb); open_or_die(&b, rb, nb, argv[4]);
        moved = nds_transfer34_box(&g, atoi(argv[3]) - 1, &b, atoi(argv[5]) - 1, 2026, 12, 27, &left, why);
        printf("moved %d left %08X why", moved, left);
        for (i = 0; i < 30; i++) printf(" %d", why[i]);
        printf("\n");
        g3_commit(&g); store(argv[2], ra, na);
        nds_commit(&b); store(argv[4], rb, nb);
        return 0;
    }
    open_or_die(&a, ra, na, argv[2]);

    if (!strcmp(argv[1], "info")) {
        int box, total = 0, bad = 0;
        uint8_t *copy = malloc(na);
        nds_save c;
        uint32_t id = nds_trainer_id(&a);
        printf("game %s gen %d boxes %d trainer %u/%u\n", GAME[a.game], a.gen, a.boxes, id & 0xFFFF, id >> 16);
        for (box = 0; box < a.boxes; box++) {
            int slot, n = 0;
            for (slot = 0; slot < NDS_BOX_SLOTS; slot++) {
                nds_mon_info m;
                nds_box_info(&a, box, slot, &m);
                if (m.present) { n++; if (!m.valid) bad++; }
            }
            printf("%d%s", n, box + 1 < a.boxes ? " " : "\n");
            total += n;
        }
        printf("total %d bad %d\n", total, bad);
        memcpy(copy, ra, na);
        nds_open(&c, copy, na);
        nds_commit(&c);
        printf("reseal %s\n", memcmp(copy, ra, na) ? "CHANGED" : "same");
        return 0;
    }
    if (!strcmp(argv[1], "list") && argc >= 4) {
        int box = atoi(argv[3]) - 1, slot;
        for (slot = 0; slot < NDS_BOX_SLOTS; slot++) {
            nds_mon_info m;
            nds_box_info(&a, box, slot, &m);
            if (!m.present) continue;
            printf("%2d species %3u%s%s item %u moves %u %u %u %u pid %08X ot %u/%u ver %u form %u%s\n",
                   slot + 1, m.species, m.egg ? " EGG" : "", m.valid ? "" : " BAD", m.item,
                   m.moves[0], m.moves[1], m.moves[2], m.moves[3], m.pid, m.otid & 0xFFFF, m.otid >> 16,
                   m.version, m.form, m.fateful ? " fateful" : "");
        }
        return 0;
    }
    if (!strcmp(argv[1], "slots")) {
        int box, slot;
        for (box = 0; box < a.boxes; box++) for (slot = 0; slot < NDS_BOX_SLOTS; slot++) {
            nds_mon_info m;
            nds_box_info(&a, box, slot, &m);
            if (m.present) printf("%d:%d:%u:%08X:%d:%d\n", box + 1, slot + 1, m.species, m.pid, m.valid, m.egg);
        }
        return 0;
    }
    if (!strcmp(argv[1], "dump") && argc >= 5) {
        uint8_t p[NDS_PK_SIZE]; int i;
        uint8_t *pk = nds_box_slot(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1);
        if (!pk) return 1;
        nds_decrypt(pk, p);
        for (i = 0; i < NDS_PK_SIZE; i++) printf("%02X", p[i]);
        printf("\n");
        return 0;
    }
    if (!strcmp(argv[1], "conv45") && argc >= 5) {
        uint8_t e[NDS_PK_SIZE], p[NDS_PK_SIZE]; int i, r;
        r = nds_pk4_to_pk5(nds_box_slot(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1), e, 2026, 12, 27);
        if (r) { printf("refused %d\n", r); return 0; }
        nds_decrypt(e, p);
        for (i = 0; i < NDS_PK_SIZE; i++) printf("%02X", p[i]);
        printf("\n");
        return 0;
    }
    if (!strcmp(argv[1], "xfer") && argc >= 8) {
        int r;
        rb = load(argv[5], &nb); open_or_die(&b, rb, nb, argv[5]);
        r = nds_transfer45(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1, &b, atoi(argv[6]) - 1, atoi(argv[7]) - 1, 2026, 12, 27);
        if (r) { fprintf(stderr, "transfer refused %d\n", r); return 1; }
        nds_commit(&a); store(argv[2], ra, na);
        nds_commit(&b); store(argv[5], rb, nb);
        return 0;
    }
    if (!strcmp(argv[1], "xferbox") && argc >= 6) {
        uint32_t left; uint8_t why[30]; int moved, i;
        rb = load(argv[4], &nb); open_or_die(&b, rb, nb, argv[4]);
        moved = nds_transfer45_box(&a, atoi(argv[3]) - 1, &b, atoi(argv[5]) - 1, 2026, 12, 27, &left, why);
        printf("moved %d left %08X why", moved, left);
        for (i = 0; i < 30; i++) printf(" %d", why[i]);
        printf("\n");
        nds_commit(&a); store(argv[2], ra, na);
        nds_commit(&b); store(argv[4], rb, nb);
        return 0;
    }
    if (!strcmp(argv[1], "reseal") && argc >= 4) {
        nds_commit(&a);
        store(argv[3], ra, na);
        return 0;
    }
    if (!strcmp(argv[1], "move") && argc >= 8) {
        int same = !strcmp(argv[2], argv[5]), r;
        nds_save *d = &a;
        if (!same) { rb = load(argv[5], &nb); open_or_die(&b, rb, nb, argv[5]); d = &b; }
        r = nds_move(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1, d, atoi(argv[6]) - 1, atoi(argv[7]) - 1);
        if (r) { fprintf(stderr, "move failed %d\n", r); return 1; }
        nds_commit(&a); store(argv[2], ra, na);
        if (!same) { nds_commit(&b); store(argv[5], rb, nb); }
        return 0;
    }
    if (!strcmp(argv[1], "movebox") && argc >= 6) {
        int same = !strcmp(argv[2], argv[4]), moved;
        uint32_t left;
        nds_save *d = &a;
        if (!same) { rb = load(argv[4], &nb); open_or_die(&b, rb, nb, argv[4]); d = &b; }
        moved = nds_move_box(&a, atoi(argv[3]) - 1, d, atoi(argv[5]) - 1, &left);
        printf("moved %d left %08X\n", moved, left);
        nds_commit(&a); store(argv[2], ra, na);
        if (!same) { nds_commit(&b); store(argv[4], rb, nb); }
        return 0;
    }
    fprintf(stderr, "bad command\n");
    return 2;
}
