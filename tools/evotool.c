/* evotool - command-line checks for lib/evolve.c.
 *
 *   evotool evolve SAVE BOX SLOT [PARTNER] [FORGET...]
 *       treats the Pokemon in BOX SLOT as just received by trade: evolves it
 *       if the game would, learns moves (FORGET = 1-4 for the slot to replace
 *       for each move offered, 0 to skip), saves, prints what happened.
 *       PARTNER: species traded the other way (Karrablast/Shelmet). A Gen 1/2
 *       save takes "tc" as PARTNER for a Time Capsule trade.
 *   evotool candidates SAVE           Pokemon that would evolve if traded now:
 *       box:slot species item target
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../lib/evolve.h"
#include "../tools/../core/sw/names.h"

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

int main(int argc, char **argv)
{
    static gb_save gb; static g3_save g3; static nds_save nds;
    uint8_t *raw; uint32_t n; evo_result r; int ok, kind, i, k, fi;
    if (argc >= 3 && !strcmp(argv[1], "candidates")) {
        raw = load(argv[2], &n);
        if (n >= 0x80000 && !nds_open(&nds, raw, n)) {
            for (int b = 0; b < nds.boxes; b++) for (int c = 0; c < 30; c++) {
                nds_mon_info m; nds_box_info(&nds, b, c, &m);
                if (!m.present || m.egg) continue;
                uint16_t partner = m.species == 588 ? 616 : m.species == 616 ? 588 : 0;
                uint16_t t = evo_target(nds.gen, m.species, m.item, partner, 0);
                if (t) printf("%d:%d %u %u %u\n", b + 1, c + 1, m.species, m.item, t);
            }
        } else if (n >= 0x20000 && n < 0x80000 && !g3_open(&g3, raw, n)) {
            for (int b = 0; b < 14; b++) for (int c = 0; c < 30; c++) {
                g3_mon_info m; g3_box_info(&g3, b, c, &m);
                if (!m.present || m.egg || !m.valid) continue;
                uint16_t sp = nds_national3(m.species), t = evo_target(3, sp, m.item, 0, 0);
                if (t) printf("%d:%d %u %u %u\n", b + 1, c + 1, sp, m.item, t);
            }
        } else if (!gb_open(&gb, raw, n)) {
            for (int b = 0; b < gb.boxes; b++) for (int c = 0; c < gb_box_count(&gb, b); c++) {
                gb_mon_info m; gb_box_info(&gb, b, c, &m);
                if (!m.present || m.egg) continue;
                uint16_t t = evo_target(gb.gen, m.species, gb.gen == 2 ? m.item : 0, 0, 0);
                if (t) printf("%d:%d %u %u %u\n", b + 1, c + 1, m.species, m.item, t);
            }
        }
        return 0;
    }
    if (argc < 5 || strcmp(argv[1], "evolve")) { fprintf(stderr, "see source\n"); return 2; }
    raw = load(argv[2], &n);
    int box = atoi(argv[3]) - 1, slot = atoi(argv[4]) - 1;
    int partner = 0, tc = 0;
    fi = 5;
    if (argc > 5 && !strcmp(argv[5], "tc")) { tc = 1; fi = 6; }
    else if (argc > 5 && atoi(argv[5]) > 4) { partner = atoi(argv[5]); fi = 6; }
    if (n >= 0x80000 && !nds_open(&nds, raw, n)) { kind = 4; ok = evo_nds(&nds, box, slot, (uint16_t)partner, &r); }
    else if (n >= 0x20000 && n < 0x80000 && !g3_open(&g3, raw, n)) { kind = 3; ok = evo_g3(&g3, box, slot, &r); }
    else if (!gb_open(&gb, raw, n)) { kind = 2; ok = evo_gb(&gb, box, slot, tc, &r); }
    else { fprintf(stderr, "not a save\n"); return 1; }
    if (!ok) { printf("no evolution\n"); return 0; }
    printf("evolved %s -> %s\n", species_name(r.from), species_name(r.to));
    for (i = 0; i < r.nlearned; i++) printf("learned %s\n", move_name(r.learned[i]));
    for (i = 0; i < r.nask; i++) {
        int f = fi + i < argc ? atoi(argv[fi + i]) : 0;
        printf("wants %s:", move_name(r.ask[i]));
        for (k = 0; k < 4; k++) printf(" [%d]%s", k + 1, move_name(r.moves[k]));
        if (f >= 1 && f <= 4) {
            if (evo_learn(&r, r.ask[i], f - 1)) printf(" -> can't forget an HM\n");
            else printf(" -> learned in slot %d\n", f);
        } else printf(" -> not learned\n");
    }
    printf("moves:"); for (k = 0; k < 4; k++) printf(" %s", r.moves[k] ? move_name(r.moves[k]) : "-"); printf("\n");
    if (kind == 4) nds_commit(&nds); else if (kind == 3) g3_commit(&g3); else gb_commit(&gb);
    store(argv[2], raw, n);
    return 0;
}
