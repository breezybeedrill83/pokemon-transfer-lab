/* itemtool - command-line checks for lib/items.c.
 *
 *   itemtool list SAVE                 items the Lab can move, by pocket order
 *   itemtool dump SAVE                 item x count for every place (for comparing with PKHeX)
 *   itemtool move A B ITEM COUNT       move items from A to B (same generation)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../lib/items.h"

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

typedef struct { uint8_t *raw; uint32_t n; gb_save gb; g3_save g3; nds_save nds; item_store st; int kind; } game;

static void open_game(game *g, const char *path)
{
    g->raw = load(path, &g->n);
    if (g->n >= 0x80000 && !nds_open(&g->nds, g->raw, g->n)) { g->kind = 4; item_open_nds(&g->st, &g->nds); return; }
    if (g->n >= 0x20000 && !g3_open(&g->g3, g->raw, g->n)) { g->kind = 3; item_open_g3(&g->st, &g->g3); return; }
    if (!gb_open(&g->gb, g->raw, g->n)) { g->kind = 2; if (item_open_gb(&g->st, &g->gb)) { fprintf(stderr, "%s: Gen 1 items don't move\n", path); exit(1); } return; }
    fprintf(stderr, "%s: not a save the item PC knows\n", path); exit(1);
}
static void save_game(game *g, const char *path)
{
    if (g->kind == 4) nds_commit(&g->nds); else if (g->kind == 3) g3_commit(&g->g3); else gb_commit(&g->gb);
    store(path, g->raw, g->n);
}

int main(int argc, char **argv)
{
    static game a, b;
    if (argc < 3) return 2;
    open_game(&a, argv[2]);
    if (!strcmp(argv[1], "list") || !strcmp(argv[1], "dump")) {
        int i, n = item_entries(&a.st);
        for (i = 0; i < n; i++) {
            uint16_t it, c; item_entry(&a.st, i, &it, &c);
            if (argv[1][0] == 'l') printf("%3d %-14s x%u\n", it, item_name(&a.st, it), c);
            else printf("%ux%u\n", it, c);
        }
        return 0;
    }
    if (!strcmp(argv[1], "move") && argc >= 6) {
        int r;
        open_game(&b, argv[3]);
        r = item_move(&a.st, (uint16_t)atoi(argv[4]), atoi(argv[5]), &b.st);
        if (r < 0) { fprintf(stderr, "refused %d\n", -r); return 1; }
        printf("moved %d\n", r);
        save_game(&a, argv[2]); save_game(&b, argv[3]);
        return 0;
    }
    return 2;
}
