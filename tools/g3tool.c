/* g3tool - test the Gen 3 library on save files from a computer.
 *
 *   g3tool list    SAVE [BOX]
 *   g3tool move    SRC BOX SLOT  DST BOX SLOT
 *   g3tool movebox SRC BOX       DST BOX
 *
 * Boxes and slots are counted from 1, as in the game. move and movebox change
 * the files in place, after copying each one to backup/<name> first (the core
 * will do the same in its own Saves folder). SRC and DST may be the same file.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "../lib/g3.h"
#include "../lib/box3.h"
#include "g3_species_names.h"

static const char *game_name[] = { "unknown", "Ruby/Sapphire", "Emerald", "FireRed/LeafGreen" };

/* Western Gen 3 character set, the common part. */
static void text(const uint8_t *s, int n, char *out)
{
    int i, o = 0;
    for (i = 0; i < n && s[i] != 0xFF; i++) {
        uint8_t c = s[i];
        char ch = '?';
        if (c == 0x00) ch = ' ';
        else if (c >= 0xA1 && c <= 0xAA) ch = (char)('0' + c - 0xA1);
        else if (c >= 0xBB && c <= 0xD4) ch = (char)('A' + c - 0xBB);
        else if (c >= 0xD5 && c <= 0xEE) ch = (char)('a' + c - 0xD5);
        else if (c == 0xAB) ch = '!';
        else if (c == 0xAC) ch = '?';
        else if (c == 0xAD) ch = '.';
        else if (c == 0xAE) ch = '-';
        else if (c == 0xB4) ch = '\'';
        else if (c == 0xB5) ch = 'm';   /* male sign */
        else if (c == 0xB6) ch = 'f';   /* female sign */
        out[o++] = ch;
    }
    out[o] = 0;
}

static uint8_t *load(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t *b;
    size_t n;
    if (!f) { perror(path); exit(1); }
    b = calloc(1, G3_SAVE_SIZE);
    n = fread(b, 1, G3_SAVE_SIZE, f);
    fclose(f);
    if (n != G3_SAVE_SIZE) { fprintf(stderr, "%s: %zu bytes, need %u\n", path, n, G3_SAVE_SIZE); exit(1); }
    return b;
}

static void store(const char *path, const uint8_t *b)
{
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(b, 1, G3_SAVE_SIZE, f) != G3_SAVE_SIZE) { perror(path); exit(1); }
    fclose(f);
}

static void backup(const char *path, const uint8_t *b)
{
    char out[1024];
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    mkdir("backup", 0755);
    snprintf(out, sizeof out, "backup/%s", base);
    store(out, b);
}

static uint8_t *load_bank(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t *b = calloc(1, BOX3_FILE_SIZE);
    if (!f || fread(b, 1, BOX3_FILE_SIZE, f) != BOX3_FILE_SIZE || box3_check(b)) {
        fprintf(stderr, "%s: not a Gen 3 Box file\n", path); exit(1);
    }
    fclose(f);
    return b;
}

static void store_bank(const char *path, uint8_t *b)
{
    FILE *f = fopen(path, "wb");
    box3_seal(b);
    if (!f || fwrite(b, 1, BOX3_FILE_SIZE, f) != BOX3_FILE_SIZE) { perror(path); exit(1); }
    fclose(f);
}

/* bank box argument: 1..50, or G for the gift box */
static int bank_box(const char *a) { return (a[0] == 'G' || a[0] == 'g') ? BOX3_GIFT_BOX : atoi(a) - 1; }

static void open_or_die(g3_save *s, uint8_t *raw, const char *path)
{
    int r = g3_open(s, raw, G3_SAVE_SIZE);
    if (r) { fprintf(stderr, "%s: no valid save slot (error %d)\n", path, r); exit(1); }
}

static void show_box(g3_save *s, int b)
{
    char name[32], nick[32];
    int i;
    text(g3_box_name(s, b), 9, name);
    printf("Box %d \"%s\" (%d free)\n", b + 1, name, g3_box_free(s, b));
    for (i = 0; i < G3_BOX_SLOTS; i++) {
        g3_mon_info m;
        g3_box_info(s, b, i, &m);
        if (!m.present) continue;
        text(m.nickname, 10, nick);
        printf("  %2d  %3u %-10s %-10s%s%s pid=%08X ot=%05u item=%u\n", i + 1, m.species,
               m.species <= 412 ? g3_species_name[m.species] : "?", nick,
               m.egg ? " egg" : "", m.valid ? "" : " BAD", m.pid,
               (unsigned)(m.otid & 0xFFFF), m.item);
    }
}

int main(int argc, char **argv)
{
    static g3_save a, b;
    if (argc >= 3 && !strcmp(argv[1], "list")) {
        uint8_t *raw = load(argv[2]);
        int active; uint32_t counter;
        int nslots = g3_verify(raw, &active, &counter);
        open_or_die(&a, raw, argv[2]);
        printf("%s: %s, %d valid slot(s), active slot %d, save counter %u\n",
               argv[2], game_name[a.game], nslots, active, counter);
        if (argc >= 4) show_box(&a, atoi(argv[3]) - 1);
        else for (int i = 0; i < G3_BOXES; i++) show_box(&a, i);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "resave")) {  /* open and write back, no change */
        uint8_t *raw = load(argv[2]);
        open_or_die(&a, raw, argv[2]);
        g3_commit(&a);
        store(argv[2], raw);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "dump")) {   /* same format as test/check_g3.py */
        uint8_t *raw = load(argv[2]);
        open_or_die(&a, raw, argv[2]);
        for (int bx = 0; bx < G3_BOXES; bx++)
            for (int i = 0; i < G3_BOX_SLOTS; i++) {
                g3_mon_info m;
                g3_box_info(&a, bx, i, &m);
                if (m.present) printf("%d %d %u %08X %s\n", bx + 1, i + 1, m.species, m.pid, m.valid ? "True" : "False");
            }
        return 0;
    }
    if ((argc == 8 && !strcmp(argv[1], "move")) || (argc == 6 && !strcmp(argv[1], "movebox"))) {
        int box = argc == 8;
        const char *sp = argv[2], *dp = argv[box ? 5 : 4];
        int same = !strcmp(sp, dp);
        uint8_t *sraw = load(sp), *draw = same ? sraw : load(dp);
        g3_save *dst = same ? &a : &b;
        int r;
        open_or_die(&a, sraw, sp);
        if (!same) open_or_die(&b, draw, dp);
        backup(sp, sraw);
        if (!same) backup(dp, draw);
        if (box) {
            r = g3_move(&a, atoi(argv[3]) - 1, atoi(argv[4]) - 1, dst, atoi(argv[6]) - 1, atoi(argv[7]) - 1);
            if (r) { fprintf(stderr, "move failed: error %d\n", r); return 1; }
            printf("moved 1\n");
        } else {
            uint32_t left;
            int n = g3_move_box(&a, atoi(argv[3]) - 1, dst, atoi(argv[5]) - 1, &left);
            printf("moved %d", n);
            if (left) {
                printf(", left behind slots:");
                for (int i = 0; i < 30; i++) if (left & (1u << i)) printf(" %d", i + 1);
            }
            printf("\n");
        }
        g3_commit(&a);
        store(sp, sraw);
        if (!same) { g3_commit(&b); store(dp, draw); }
        return 0;
    }
    /* ---- Gen 3 Box -------------------------------------------------------- */
    if (argc == 3 && !strcmp(argv[1], "boxnew")) {
        uint8_t *b = calloc(1, BOX3_FILE_SIZE);
        box3_init(b);
        store_bank(argv[2], b);
        return 0;
    }
    if ((argc == 3 || argc == 4) && !strcmp(argv[1], "boxlist")) {
        uint8_t *b = load_bank(argv[2]);
        char nick[32];
        printf("%s: %u deposited, rewards given %02X\n", argv[2], box3_deposits(b), b[BOX3_GIVEN_OFF]);
        for (int bx = 0; bx < BOX3_ALL_BOXES; bx++) {
            if (argc == 4 && bx != bank_box(argv[3])) continue;
            int used = BOX3_SLOTS - box3_free(b, bx);
            if (!used && argc == 3) continue;
            printf("%s (%d)\n", bx == BOX3_GIFT_BOX ? "Gift box" : "Box", bx == BOX3_GIFT_BOX ? 0 : bx + 1);
            for (int i = 0; i < BOX3_SLOTS; i++) {
                g3_mon_info m;
                box3_info(b, bx, i, &m);
                if (!m.present) continue;
                text(m.nickname, 10, nick);
                printf("  %2d  %3u %-10s%s%s pid=%08X ot=%05u%s\n", i + 1, m.species,
                       m.species <= 412 ? g3_species_name[m.species] : "?", m.egg ? " egg" : "",
                       m.valid ? "" : " BAD", m.pid, (unsigned)(m.otid & 0xFFFF),
                       (bx == BOX3_GIFT_BOX && b[BOX3_GIFTTAG_OFF + i]) ? " (reward, not yet withdrawn)" : "");
            }
        }
        return 0;
    }
    if ((argc == 8 || argc == 6) && (!strcmp(argv[1], "deposit") || !strcmp(argv[1], "depositbox"))) {
        int one = argc == 8;
        uint8_t *raw = load(argv[2]);
        const char *bp = argv[one ? 5 : 4];
        uint8_t *b = load_bank(bp);
        int r = 0;
        open_or_die(&a, raw, argv[2]);
        backup(argv[2], raw);
        if (one) {
            r = box3_deposit(b, &a, atoi(argv[3]) - 1, atoi(argv[4]) - 1, bank_box(argv[6]), atoi(argv[7]) - 1);
            if (r) { fprintf(stderr, "deposit failed: error %d\n", r); return 1; }
            printf("deposited 1\n");
        } else {
            uint32_t left;
            int n = box3_deposit_box(b, &a, atoi(argv[3]) - 1, bank_box(argv[5]), &left);
            printf("deposited %d", n);
            if (left) { printf(", left behind slots:"); for (int i = 0; i < 30; i++) if (left & (1u << i)) printf(" %d", i + 1); }
            printf("\n");
        }
        g3_commit(&a);
        store(argv[2], raw);
        store_bank(bp, b);
        return 0;
    }
    if ((argc == 8 || argc == 6) && (!strcmp(argv[1], "withdraw") || !strcmp(argv[1], "withdrawbox"))) {
        int one = argc == 8;
        uint8_t *b = load_bank(argv[2]);
        const char *sp = argv[one ? 5 : 4];
        uint8_t *raw = load(sp);
        uint32_t seed = (uint32_t)time(NULL) ^ (uint32_t)clock();
        const char *env = getenv("G3_SEED");
        if (env) seed = (uint32_t)strtoul(env, 0, 0);
        open_or_die(&a, raw, sp);
        backup(sp, raw);
        if (one) {
            int r = box3_withdraw(b, bank_box(argv[3]), atoi(argv[4]) - 1, &a, atoi(argv[6]) - 1, atoi(argv[7]) - 1,
                                  seed, g3_version_guess(&a));
            if (r) { fprintf(stderr, "withdraw failed: error %d\n", r); return 1; }
            printf("withdrew 1\n");
        } else {
            uint32_t left;
            int n = box3_withdraw_box(b, bank_box(argv[3]), &a, atoi(argv[5]) - 1, &left, seed, g3_version_guess(&a));
            printf("withdrew %d", n);
            if (left) { printf(", left behind slots:"); for (int i = 0; i < 30; i++) if (left & (1u << i)) printf(" %d", i + 1); }
            printf("\n");
        }
        g3_commit(&a);
        store(sp, raw);
        store_bank(argv[2], b);
        return 0;
    }
    fprintf(stderr, "usage:\n  g3tool list SAVE [BOX]\n  g3tool move SRC BOX SLOT DST BOX SLOT\n  g3tool movebox SRC BOX DST BOX\n"
                    "  g3tool boxnew BANK | boxlist BANK [BOX|G]\n"
                    "  g3tool deposit SAVE BOX SLOT BANK BBOX BSLOT | depositbox SAVE BOX BANK BBOX\n"
                    "  g3tool withdraw BANK BBOX|G BSLOT SAVE BOX SLOT | withdrawbox BANK BBOX|G SAVE BOX\n");
    return 2;
}
