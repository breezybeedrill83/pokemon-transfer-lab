/* gbtool - command-line checks for lib/gb.c (Gen 1 and 2 saves).
 *
 *   gbtool info SAVE                game, trainer ID, Pokemon per box, checksum check
 *   gbtool slots SAVE               box:slot:species:00000000:1:egg per Pokemon
 *   gbtool list SAVE BOX
 *   gbtool move A BOX SLOT B BOX    (A may equal B)
 *   gbtool movebox A BOX B BOX
 *   gbtool xfer A BOX SLOT B BOX    Time Capsule, one Pokemon
 *   gbtool xferbox A BOX B BOX      Time Capsule, whole box
 *   gbtool conv SAVE BOX SLOT       converted entry in hex (or the refusal)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../lib/gb.h"

static const char *GAME[] = { "?", "Red/Blue/Yellow", "Gold/Silver", "Crystal" };

static uint8_t *load(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb"); uint8_t *d; long len;
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    d = malloc((size_t)len);
    if (fread(d, 1, (size_t)len, f) != (size_t)len) { perror(path); exit(1); }
    fclose(f); *n = (uint32_t)len; return d;
}
static void store(const char *path, const uint8_t *d, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(d, 1, n, f) != n) { perror(path); exit(1); }
    fclose(f);
}
static void open_or_die(gb_save *s, uint8_t *raw, uint32_t n, const char *p)
{
    if (gb_open(s, raw, n)) { fprintf(stderr, "%s: not a Gen 1/2 save\n", p); exit(1); }
}

int main(int argc, char **argv)
{
    gb_save a, b; uint8_t *ra, *rb; uint32_t na, nb;
    if (argc < 3) return 2;
    ra = load(argv[2], &na); open_or_die(&a, ra, na, argv[2]);
    if (!strcmp(argv[1], "info")) {
        int box, total = 0; uint8_t *copy = malloc(na); gb_save c;
        printf("game %s gen %d boxes %d trainer %u\n", GAME[a.game], a.gen, a.boxes, gb_trainer_id(&a));
        for (box = 0; box < a.boxes; box++) { int n = gb_box_count(&a, box); total += n; printf("%d%s", n, box + 1 < a.boxes ? " " : "\n"); }
        printf("total %d\n", total);
        memcpy(copy, ra, na); gb_open(&c, copy, na); gb_commit(&c);
        printf("reseal %s\n", memcmp(copy, ra, na) ? "CHANGED" : "same");
        return 0;
    }
    if (!strcmp(argv[1], "slots")) {
        int box, i;
        for (box = 0; box < a.boxes; box++) for (i = 0; i < gb_box_count(&a, box); i++) {
            gb_mon_info m; gb_box_info(&a, box, i, &m);
            printf("%d:%d:%u:00000000:1:%d\n", box + 1, i + 1, m.species, m.egg);
        }
        return 0;
    }
    if (!strcmp(argv[1], "list") && argc >= 4) {
        int box = atoi(argv[3]) - 1, i;
        for (i = 0; i < gb_box_count(&a, box); i++) {
            gb_mon_info m; gb_box_info(&a, box, i, &m);
            printf("%2d species %3u%s lv %u item %u moves %u %u %u %u tid %u\n", i + 1, m.species, m.egg ? " EGG" : "",
                   m.level, m.item, m.moves[0], m.moves[1], m.moves[2], m.moves[3], m.tid);
        }
        return 0;
    }
    if (!strcmp(argv[1], "conv") && argc >= 5) {
        gb_mon m, c; int r, i;
        if (gb_get(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1, &m)) return 1;
        r = gb_convert_12(&a, &m, &c);
        if (r) { printf("refused %d\n", r); return 0; }
        for (i = 0; i < (a.gen == 1 ? 32 : 33); i++) printf("%02X", c.data[i]);
        printf(":");
        for (i = 0; i < 11; i++) printf("%02X", c.ot[i]);
        printf(":");
        for (i = 0; i < 11; i++) printf("%02X", c.nick[i]);
        printf("\n");
        return 0;
    }
    if ((!strcmp(argv[1], "move") || !strcmp(argv[1], "xfer")) && argc >= 7) {
        int same = !strcmp(argv[2], argv[5]), r; gb_save *d = &a;
        if (!same) { rb = load(argv[5], &nb); open_or_die(&b, rb, nb, argv[5]); d = &b; }
        r = !strcmp(argv[1], "move") ? gb_move(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1, d, atoi(argv[6]) - 1)
                                     : gb_transfer(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1, d, atoi(argv[6]) - 1);
        if (r) { fprintf(stderr, "refused %d\n", r); return 1; }
        gb_commit(&a); store(argv[2], ra, na);
        if (!same) { gb_commit(&b); store(argv[5], rb, nb); }
        return 0;
    }
    if ((!strcmp(argv[1], "movebox") || !strcmp(argv[1], "xferbox")) && argc >= 6) {
        int same = !strcmp(argv[2], argv[4]), moved, i; uint32_t left; uint8_t why[20]; gb_save *d = &a;
        if (!same) { rb = load(argv[4], &nb); open_or_die(&b, rb, nb, argv[4]); d = &b; }
        if (!strcmp(argv[1], "movebox")) { moved = gb_move_box(&a, atoi(argv[3]) - 1, d, atoi(argv[5]) - 1, &left); printf("moved %d left %05X\n", moved, left); }
        else {
            moved = gb_transfer_box(&a, atoi(argv[3]) - 1, d, atoi(argv[5]) - 1, &left, why);
            printf("moved %d left %05X why", moved, left);
            for (i = 0; i < 20; i++) printf(" %d", why[i]);
            printf("\n");
        }
        gb_commit(&a); store(argv[2], ra, na);
        if (!same) { gb_commit(&b); store(argv[4], rb, nb); }
        return 0;
    }
    return 2;
}
