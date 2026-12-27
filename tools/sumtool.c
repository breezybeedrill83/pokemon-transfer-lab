/* sumtool - prints lib/summary.c's view of every boxed Pokemon, in the same
 * form as the PKHeX checker's `pkc summary`, for comparing. */
#include <stdio.h>
#include <stdlib.h>
#include "../lib/summary.h"
#include "../lib/g3.h"
#include "../lib/nds.h"

static uint8_t *load(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb"); uint8_t *d; long len;
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    d = malloc((size_t)len);
    if (fread(d, 1, (size_t)len, f) != (size_t)len) exit(1);
    fclose(f); *n = (uint32_t)len; return d;
}

static void show(int b, int s, const summary *o)
{
    int i;
    if (o->bad) { printf("%d:%d bad\n", b, s); return; }
    printf("%d:%d sp=%u egg=%d lv=%d exp=%u item=%u tid=%u", b, s, o->species, o->egg, o->level, o->exp, o->item, o->tid);
    if (o->gen >= 2) printf(" fr=%d", o->friendship);
    if (o->gen >= 3) printf(" nat=%d abil=%d ball=%d lang=%d ver=%d metlv=%d gender=%d shiny=%d sid=%u",
                            o->nature, o->ability, o->ball, o->language, o->version, o->met_level, o->gender, o->shiny, o->sid);
    else if (o->gen == 2) printf(" gender=%d shiny=%d", o->gender, o->shiny);
    printf(" mv=");
    for (i = 0; i < 4; i++) printf("%s%u/%d/%d", i ? "," : "", o->moves[i], o->pp[i], o->ppups[i]);
    printf(" st="); for (i = 0; i < 6; i++) printf("%s%d", i ? "," : "", o->stats[i]);
    printf(" iv="); for (i = 0; i < 6; i++) printf("%s%d", i ? "," : "", o->ivs[i]);
    printf(" ev="); for (i = 0; i < 6; i++) printf("%s%d", i ? "," : "", o->evs[i]);
    printf(" | %s | %s\n", o->nick, o->ot);
}

int main(int argc, char **argv)
{
    static gb_save gb; static g3_save g3; static nds_save nds;
    uint32_t n; uint8_t *raw; summary o; int b, s;
    if (argc < 2) return 2;
    raw = load(argv[1], &n);
    if (n >= 0x80000 && !nds_open(&nds, raw, n)) {
        for (b = 0; b < nds.boxes; b++) for (s = 0; s < 30; s++) if (summary_nds(nds_box_slot(&nds, b, s), nds.gen, &o)) show(b + 1, s + 1, &o);
    } else if (n >= 0x20000 && n < 0x80000 && !g3_open(&g3, raw, n)) {
        for (b = 0; b < 14; b++) for (s = 0; s < 30; s++) if (summary_g3(g3_box_slot(&g3, b, s), 0, &o)) show(b + 1, s + 1, &o);
    } else if (!gb_open(&gb, raw, n)) {
        for (b = 0; b < gb.boxes; b++) for (s = 0; s < gb_box_count(&gb, b); s++) if (summary_gb(&gb, b, s, &o)) show(b + 1, s + 1, &o);
    }
    return 0;
}
