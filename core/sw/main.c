/* main.c - Pokemon Transfer Lab firmware, first build: Gen 3 Trade and Box.
 *
 * Screens
 *   Main menu: TRADE, TRANSFER, PC, BOX (Transfer and PC come later).
 *   Load: asks for Cartridge A (and B for Trade) from the Pocket's menu; the
 *         Lab finds each game's save from the ROM's path, as MIRLO64 does.
 *   Panels: two side by side, a game's PC box or the Box bank's.
 *     Up/Down  pick a slot        Left/Right  switch panel
 *     L/R      change box         A           move the Pokemon to the other side
 *     SELECT   move the whole box START       save both sides
 *     Y        jump to the gift box and back (Box mode)
 *     B        back to the menu (changes not saved are dropped)
 *   When a reward is waiting, the menu shows GIFT! beside BOX and Box opens
 *   on the gift box.
 *
 * Data slots (data.json): 1 the Lab (.ptl), 2 the Box bank (the Lab's own save),
 * 10 Cartridge A ROM, 11 Cartridge B ROM. Saves are opened into slots 20/21,
 * backups into 30.
 */
#include <stdint.h>
#include "hw.h"
#include "../../lib/g3.h"
#include "../../lib/box3.h"
#include "../../tools/g3_species_names.h"

/* ---------------------------------------------------------------- WORK layout */
#define SAVE_A   (WORK + 0x000000)
#define SAVE_B   (WORK + 0x020000)
#define BANK     (WORK + 0x040000)
#define ORIG_A   (WORK + 0x060000)       /* the save as loaded, for its backup */
#define ORIG_B   (WORK + 0x080000)
#define G3S_A    ((g3_save *)(WORK + 0x0A0000))
#define G3S_B    ((g3_save *)(WORK + 0x0B0000))
#define PATHBUF  ((char *)(WORK + 0x0C0000))
#define PATH_A   ((char *)(WORK + 0x0C0400))
#define PATH_B   ((char *)(WORK + 0x0C0800))
#define BKPATH   ((char *)(WORK + 0x0C0C00))   /* file commands take WORK addresses only */

enum { SLOT_LAB = 1, SLOT_BANK = 2, SLOT_CART_A = 10, SLOT_CART_B = 11,
       SLOT_SAVE_A = 20, SLOT_SAVE_B = 21, SLOT_BACKUP = 30 };

/* ---------------------------------------------------------------- small libc */
void *memcpy(void *d, const void *s, unsigned n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, unsigned n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s) { while ((*d++ = *s++)) ; }

static void dbg(const char *s) { while (*s) IO_DEBUG = (uint8_t)*s++; }

/* ---------------------------------------------------------------- text screen */
enum { C_BG = 0, C_WHITE = 1, C_BLUE = 2, C_RED = 3, C_GREEN = 4, C_YELLOW = 5, C_GREY = 6,
       C_PANEL = 7, C_LBLUE = 8, C_PINK = 9, C_DBLUE = 10 };
static uint16_t attr(int fg, int bg) { return (uint16_t)((bg << 12) | (fg << 8)); }

static void put(int row, int col, const char *s, uint16_t a)
{
    for (; *s && col < COLS; s++, col++) VRAM[row * COLS + col] = (uint16_t)(a | (uint8_t)*s);
}
static void fill(int row, int col, int n, uint16_t a)
{
    for (int i = 0; i < n && col + i < COLS; i++) VRAM[row * COLS + col + i] = (uint16_t)(a | ' ');
}
static void cls(void) { for (int r = 0; r < ROWS; r++) fill(r, 0, COLS, attr(C_WHITE, C_BG)); }
static void putnum(int row, int col, uint32_t v, uint16_t a)
{
    char b[12]; int i = 11; b[i] = 0;
    do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    put(row, col, b + i, a);
}
static void status(const char *s)
{
    fill(ROWS - 1, 0, COLS, attr(C_WHITE, C_DBLUE));
    put(ROWS - 1, 1, s, attr(C_WHITE, C_DBLUE));
}

/* ---------------------------------------------------------------- input */
static uint32_t prev_buttons;
static void wait_frame(void) { uint32_t f = IO_FRAMES; while (IO_FRAMES == f) ; }
static uint32_t pressed(void)        /* buttons newly down since the last call, once a frame */
{
    wait_frame();
    uint32_t b = IO_BUTTONS, p = b & ~prev_buttons;
    prev_buttons = b;
    return p;
}

/* ---------------------------------------------------------------- file commands */
static int file_cmd(uint32_t cmd, uint32_t slot, void *addr, uint32_t len, uint32_t off)
{
    IO_FSLOT = slot; IO_FADDR = (uint32_t)addr; IO_FLEN = len; IO_FOFF = off;
    IO_FCMD = cmd;
    while (IO_FSTAT & 1) ;
    return (int)((IO_FSTAT >> 8) & 0xFF);
}

/* "/Assets/gba/common/Pokemon Emerald.gba" -> "/Saves/gba/common/Pokemon Emerald.sav"
 * (the same turn MIRLO64 and BreezyDS make) */
static int save_path(const char *rom, char *out)
{
    const char *p = rom;
    if (p[0] == '/') p++;
    if (!(p[0] == 'A' && p[1] == 's' && p[2] == 's' && p[3] == 'e' && p[4] == 't' && p[5] == 's' && p[6] == '/'))
        return -1;
    scpy(out, "/Saves/");
    scpy(out + 7, p + 7);
    int n = slen(out);
    while (n > 0 && out[n - 1] != '.') n--;
    if (n == 0) return -1;
    scpy(out + n, "sav");
    return 0;
}

/* backup path: /Saves/ptlab/common/backup/<platform>/<file name> */
static void backup_path(const char *save, char *out)
{
    const char *p = save + 7;           /* after "/Saves/" */
    const char *plat = p;
    int pl = 0; while (p[pl] && p[pl] != '/') pl++;
    const char *name = save + slen(save);
    while (name > save && name[-1] != '/') name--;
    scpy(out, "/Saves/ptlab/common/backup/");
    int n = slen(out);
    for (int i = 0; i < pl; i++) out[n++] = plat[i];
    out[n++] = '/';
    scpy(out + n, name);
}

static int load_game(int cart_slot, int save_slot, uint8_t *raw, uint8_t *orig, char *path, g3_save *s)
{
    if (file_cmd(CMD_SLOT_PATH, cart_slot, PATHBUF, 256, 0)) return 1;
    if (save_path(PATHBUF, path)) return 2;
    if (file_cmd(CMD_OPEN_FILE, save_slot, path, 0, 0)) return 3;
    if (file_cmd(CMD_READ, save_slot, raw, G3_SAVE_SIZE, 0)) return 4;
    memcpy(orig, raw, G3_SAVE_SIZE);
    if (g3_open(s, raw, G3_SAVE_SIZE)) return 5;
    return 0;
}

static int write_game(int save_slot, uint8_t *raw, uint8_t *orig, const char *path, g3_save *s)
{
    char *bp = BKPATH;
    backup_path(path, bp);
    if (file_cmd(CMD_OPEN_FILE, SLOT_BACKUP, bp, 1 /* create */, 0)) return 1;
    if (file_cmd(CMD_WRITE, SLOT_BACKUP, orig, G3_SAVE_SIZE, 0)) return 2;
    g3_commit(s);
    if (file_cmd(CMD_WRITE, save_slot, raw, G3_SAVE_SIZE, 0)) return 3;
    memcpy(orig, raw, G3_SAVE_SIZE);   /* the next backup is of this state */
    return 0;
}

/* ---------------------------------------------------------------- panels */
enum { P_GAME, P_BANK };
typedef struct {
    int kind;
    g3_save *s;
    int box, cur;
    const char *name;
} panel;

static int pboxes(panel *p) { return p->kind == P_BANK ? BOX3_ALL_BOXES : G3_BOXES; }
static void pinfo(panel *p, int box, int slot, g3_mon_info *m)
{
    if (p->kind == P_BANK) box3_info(BANK, box, slot, m); else g3_box_info(p->s, box, slot, m);
}

static const char *const game_names[] = { "GEN 3 GAME", "RUBY/SAPPH", "EMERALD", "FIRERED/LG" };

static void draw_panel(panel *p, int col, int focus)
{
    uint16_t head = attr(C_WHITE, focus ? C_BLUE : C_GREY);
    fill(2, col, 20, head);
    put(2, col + 1, p->name, head);
    fill(3, col, 20, attr(C_YELLOW, C_PANEL));
    char bn[16];
    if (p->kind == P_BANK && p->box == BOX3_GIFT_BOX) scpy(bn, "< GIFT BOX >");
    else {
        scpy(bn, "< BOX    >");
        int b = p->box + 1;
        if (b >= 10) { bn[6] = (char)('0' + b / 10); bn[7] = (char)('0' + b % 10); }
        else bn[6] = (char)('0' + b);
    }
    put(3, col + 4, bn, attr(C_YELLOW, C_PANEL));
    for (int i = 0; i < 30; i++) {
        g3_mon_info m;
        pinfo(p, p->box, i, &m);
        int sel = focus && i == p->cur;
        uint16_t a = sel ? attr(C_BG, C_YELLOW) : attr(m.present ? C_WHITE : C_GREY, C_PANEL);
        fill(4 + i, col, 20, a);
        char num[4] = { (char)('0' + (i + 1) / 10), (char)('0' + (i + 1) % 10), ' ', 0 };
        put(4 + i, col, num, a);
        if (m.present) {
            put(4 + i, col + 3, m.species <= 412 ? g3_species_name[m.species] : "?", a);
            if (m.egg) put(4 + i, col + 15, "EGG", sel ? a : attr(C_PINK, C_PANEL));
            if (!m.valid) put(4 + i, col + 15, "BAD", attr(C_RED, C_PANEL));
        } else put(4 + i, col + 3, "-", a);
    }
}

static void draw_all(panel *l, panel *r, int focus, const char *title)
{
    fill(0, 0, COLS, attr(C_WHITE, C_RED));
    put(0, 1, "POKEMON TRANSFER LAB", attr(C_WHITE, C_RED));
    put(0, 40 - slen(title) - 1, title, attr(C_WHITE, C_RED));
    fill(1, 0, COLS, attr(C_WHITE, C_BG));
    draw_panel(l, 0, focus == 0);
    draw_panel(r, 20, focus == 1);
    fill(34, 0, COLS, attr(C_GREY, C_BG));
    put(34, 1, "A MOVE SEL BOX L/R BOX Y GIFT START SAVE", attr(C_GREY, C_BG));
}

static int first_free(panel *p, int box)
{
    for (int i = 0; i < 30; i++) { g3_mon_info m; pinfo(p, box, i, &m); if (!m.present) return i; }
    return -1;
}

static uint32_t version_of(g3_save *s) { return (uint32_t)g3_version_guess(s); }

/* move the selected Pokemon from src to dst's current box */
static int move_one(panel *src, panel *dst)
{
    int k = first_free(dst, dst->box);
    if (k < 0) return 100;
    if (src->kind == P_GAME && dst->kind == P_GAME)
        return g3_move(src->s, src->box, src->cur, dst->s, dst->box, k);
    if (src->kind == P_GAME)
        return box3_deposit(BANK, src->s, src->box, src->cur, dst->box, k);
    return box3_withdraw(BANK, src->box, src->cur, dst->s, dst->box, k, IO_FRAMES * 2654435761u, (int)version_of(dst->s));
}

static int move_box(panel *src, panel *dst, uint32_t *left)
{
    if (src->kind == P_GAME && dst->kind == P_GAME)
        return g3_move_box(src->s, src->box, dst->s, dst->box, left);
    if (src->kind == P_GAME)
        return box3_deposit_box(BANK, src->s, src->box, dst->box == BOX3_GIFT_BOX ? 0 : dst->box, left);
    return box3_withdraw_box(BANK, src->box, dst->s, dst->box, left, IO_FRAMES * 2654435761u, (int)version_of(dst->s));
}

static int gifts_waiting(void) { return BOX3_SLOTS - box3_free(BANK, BOX3_GIFT_BOX); }

/* ---------------------------------------------------------------- screens */
static int menu(void)
{
    static const char *const items[4] = { "TRADE", "TRANSFER", "PC", "BOX" };
    static const int ready[4] = { 1, 0, 0, 1 };
    int cur = 3;
    for (;;) {
        cls();
        fill(0, 0, COLS, attr(C_WHITE, C_RED));
        put(0, 1, "POKEMON TRANSFER LAB", attr(C_WHITE, C_RED));
        put(6, 12, "SELECT A MODE", attr(C_YELLOW, C_BG));
        for (int i = 0; i < 4; i++) {
            uint16_t a = i == cur ? attr(C_BG, C_YELLOW) : attr(ready[i] ? C_WHITE : C_GREY, C_BG);
            fill(10 + i * 3, 12, 16, a);
            put(10 + i * 3, 14, items[i], a);
            if (!ready[i]) put(10 + i * 3, 23, "SOON", i == cur ? a : attr(C_GREY, C_BG));
            if (i == 3 && gifts_waiting()) put(10 + i * 3, 21, "GIFT!", i == cur ? attr(C_RED, C_YELLOW) : attr(C_PINK, C_BG));
        }
        put(26, 4, "GEN 3 BUILD: RUBY SAPPHIRE EMERALD", attr(C_GREY, C_BG));
        put(27, 4, "FIRERED LEAFGREEN", attr(C_GREY, C_BG));
        status("UP/DOWN CHOOSE   A START");
        for (;;) {
            uint32_t p = pressed();
            if (p & B_UP) { cur = (cur + 3) % 4; break; }
            if (p & B_DOWN) { cur = (cur + 1) % 4; break; }
            if ((p & B_A) && ready[cur]) return cur;
        }
    }
}

static int ask_cart(int slot, const char *which)
{
    cls();
    fill(0, 0, COLS, attr(C_WHITE, C_RED));
    put(0, 1, "POKEMON TRANSFER LAB", attr(C_WHITE, C_RED));
    put(10, 4, "LOAD ", attr(C_WHITE, C_BG));
    put(10, 9, which, attr(C_YELLOW, C_BG));
    put(12, 4, "OPEN THE POCKET MENU AND PICK", attr(C_WHITE, C_BG));
    put(13, 4, "A GEN 3 ROM. THE LAB FINDS", attr(C_WHITE, C_BG));
    put(14, 4, "ITS SAVE BY ITSELF.", attr(C_WHITE, C_BG));
    status("B BACK");
    for (;;) {
        if (IO_SLOTS & (1u << slot)) return 0;
        if (pressed() & B_B) return 1;
    }
}

static void show_error(const char *what, int code)
{
    status(what);
    putnum(ROWS - 1, 1 + slen(what) + 1, (uint32_t)code, attr(C_YELLOW, C_DBLUE));
    for (int i = 0; i < 120; i++) wait_frame();
}

static void run_panels(int mode)
{
    panel l = { P_GAME, G3S_A, 0, 0, game_names[G3S_A->game] };
    panel r;
    if (mode == 3) { r.kind = P_BANK; r.s = 0; r.name = "POKEMON BOX"; }
    else { r.kind = P_GAME; r.s = G3S_B; r.name = game_names[G3S_B->game]; }
    r.box = 0; r.cur = 0;
    int focus = 0, dirty = 0, back_box = 0;
    if (mode == 3 && gifts_waiting()) { r.box = BOX3_GIFT_BOX; focus = 1; }
    const char *title = mode == 3 ? "BOX" : "TRADE";
    cls();
    draw_all(&l, &r, focus, title);
    if (mode == 3 && r.box == BOX3_GIFT_BOX) status("GIFTS ARE WAITING! A TO TAKE ONE");
    else {
        status(mode == 3 ? "DEPOSITED: " : "READY");
        if (mode == 3) putnum(ROWS - 1, 12, box3_deposits(BANK), attr(C_YELLOW, C_DBLUE));
    }
    for (;;) {
        uint32_t p = pressed();
        if (!p) continue;
        panel *f = focus ? &r : &l, *o = focus ? &l : &r;
        int msg = 0;
        if (p & B_UP) f->cur = (f->cur + 29) % 30;
        if (p & B_DOWN) f->cur = (f->cur + 1) % 30;
        if (p & (B_LEFT | B_RIGHT)) focus ^= 1;
        if (p & B_L) f->box = (f->box + pboxes(f) - 1) % pboxes(f);
        if (p & B_R) f->box = (f->box + 1) % pboxes(f);
        if ((p & B_Y) && mode == 3) {         /* gift box and back */
            if (r.box == BOX3_GIFT_BOX) r.box = back_box;
            else { back_box = r.box; r.box = BOX3_GIFT_BOX; }
            focus = 1; r.cur = 0;
        }
        if (p & B_A) {
            int e = move_one(f, o);
            msg = e ? 1 : 2;
            if (!e) dirty = 1;
            draw_all(&l, &r, focus, title);
            if (e) show_error(e == 100 ? "THAT BOX IS FULL" : "CAN'T MOVE THAT ONE", e);
            else status("MOVED");
        }
        if (p & B_SELECT) {
            uint32_t left = 0;
            int n = move_box(f, o, &left);
            if (n) dirty = 1;
            draw_all(&l, &r, focus, title);
            status("MOVED     LEFT BEHIND");
            putnum(ROWS - 1, 7, (uint32_t)n, attr(C_YELLOW, C_DBLUE));
            int c = 0; for (int i = 0; i < 30; i++) c += (left >> i) & 1;
            putnum(ROWS - 1, 23, (uint32_t)c, attr(C_YELLOW, C_DBLUE));
            msg = 3;
        }
        if (p & B_START) {
            status("SAVING...");
            int e = write_game(SLOT_SAVE_A, SAVE_A, ORIG_A, PATH_A, G3S_A);
            if (!e && mode == 0) e = write_game(SLOT_SAVE_B, SAVE_B, ORIG_B, PATH_B, G3S_B);
            if (!e && mode == 3) {
                box3_seal(BANK);
                e = file_cmd(CMD_WRITE, SLOT_BANK, BANK, BOX3_FILE_SIZE, 0) ? 10 : 0;
            }
            if (e) show_error("SAVE FAILED", e); else { status("SAVED"); dirty = 0; dbg("saved\n"); }
            msg = 4;
        }
        if (p & B_B) {
            if (dirty) { status("NOT SAVED: B AGAIN TO LEAVE"); dirty = 0; msg = 5; }
            else return;
        }
        if (!msg) draw_all(&l, &r, focus, title);
        if (!msg && mode == 3) { status("DEPOSITED: "); putnum(ROWS - 1, 12, box3_deposits(BANK), attr(C_YELLOW, C_DBLUE)); }
    }
}

int main(void)
{
    dbg("lab up\n");
    /* the Box bank: the Lab's own save (slot 2), or a new one */
    if (!(IO_SLOTS & (1u << SLOT_BANK)) ||
        file_cmd(CMD_READ, SLOT_BANK, BANK, BOX3_FILE_SIZE, 0) || box3_check(BANK))
        box3_init(BANK);
    for (;;) {
        int mode = menu();
        if (ask_cart(SLOT_CART_A, mode == 3 ? "A GAME FOR THE BOX" : "CARTRIDGE A")) continue;
        int e = load_game(SLOT_CART_A, SLOT_SAVE_A, SAVE_A, ORIG_A, PATH_A, G3S_A);
        if (e) { show_error("NO GEN 3 SAVE FOUND", e); continue; }
        if (mode == 0) {
            if (ask_cart(SLOT_CART_B, "CARTRIDGE B")) continue;
            e = load_game(SLOT_CART_B, SLOT_SAVE_B, SAVE_B, ORIG_B, PATH_B, G3S_B);
            if (e) { show_error("NO GEN 3 SAVE FOUND", e); continue; }
        }
        dbg("loaded\n");
        run_panels(mode);
    }
}
