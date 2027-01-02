/* Event ticket tests on any saves (copies):
   gcc -std=c99 -Ilib -o tickettest test/ticket_test.c lib/ticket.c lib/gb.c lib/g3.c lib/nds.c lib/common.c
   ./tickettest SAVE [OUT]     what the save has; then adds every ticket, saves, reopens, checks */
#include <stdio.h>
#include <string.h>
#include "ticket.h"
static uint8_t raw[0x80000]; static g3_save g3; static gb_save gb; static nds_save nds;
static int open_any(ticket_save *s, uint32_t n)
{
    memset(s, 0, sizeof *s);
    if (n == 0x80000) { s->nds = &nds; return nds_open(&nds, raw, n); }
    if (n >= 0x20000) { s->g3 = &g3; return g3_open(&g3, raw, n); }
    s->gb = &gb; return gb_open(&gb, raw, n);
}
int main(int argc, char **argv)
{
    static const char *const ST[] = { "no", "ITEM ONLY", "yes" };
    FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
    uint32_t n = (uint32_t)fread(raw, 1, sizeof raw, f); fclose(f);
    ticket_save s; int fails = 0;
    if (open_any(&s, n)) { puts("can't open"); return 2; }
    int c = ticket_count(&s);
    printf("%s: %d tickets;", argv[1], c);
    for (int i = 0; i < c; i++) { const ticket *t = ticket_get(&s, i); printf(" %s=%s", t->name, ST[ticket_state(&s, t)]); }
    for (int i = 0; i < c; i++) if (ticket_add(&s, ticket_get(&s, i))) { printf(" FULL"); fails++; }
    if (s.gb) gb_commit(&gb); else if (s.g3) g3_commit(&g3); else nds_commit(&nds);
    if (open_any(&s, n)) { puts(" FAIL reopen"); return 1; }
    for (int i = 0; i < c; i++) if (ticket_state(&s, ticket_get(&s, i)) != TICKET_YES) { printf(" FAIL %d", i); fails++; }
    printf(" -> %s\n", fails ? "FAILED" : "all yes after saving");
    if (argc > 2) { f = fopen(argv[2], "wb"); fwrite(raw, 1, n, f); fclose(f); }
    return fails != 0;
}
