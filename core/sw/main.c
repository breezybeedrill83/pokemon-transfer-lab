/* main.c - Pokemon Transfer Lab firmware: Trade, Transfer, item PC and Box,
 * Generations 1 to 5.
 *
 * Main menu
 *   TRADE     two games of one generation (a Gen 3 game may trade with the Box)
 *   TRANSFER  Gen 1 <-> Gen 2 (Time Capsule), Gen 3 -> Gen 4 (Pal Park, also
 *             from the Box), Gen 4 -> Gen 5 (Poke Transfer)
 *   PC        items between two games of one generation (Gens 2-5)
 *   BOX       a Gen 3 game and the Pokemon Box (rewards in the gift box)
 *
 * Picking a game: the Lab shows the ROM chosen for Cartridge A or B in the
 * Pocket's menu (core settings) and finds its save from the ROM's path, as
 * MIRLO64 does. A takes it, Y takes the Pokemon Box instead.
 *
 * Pokemon screens: two panels side by side.
 *   Up/Down slot   Left/Right panel   L/R box   A move one   SELECT move box
 *   Y gift box and back (when the Box is open)   START save   B back
 * Item screen: Up/Down item   Left/Right side   A one   X ten   Y all
 *
 * Saving writes a backup of each game's save first, to
 * /Saves/ptlab/common/backup/<platform>/<save>, replacing the last one.
 *
 * Data slots (data.json): 1 the Lab (.ptl), 2 the Box bank (the Lab's own save),
 * 10 Cartridge A ROM, 11 Cartridge B ROM; saves open into 20/21, backups 30.
 */
#include <stdint.h>
#include "hw.h"
#include "names.h"
#include "../../lib/g3.h"
#include "../../lib/box3.h"
#include "../../lib/gb.h"
#include "../../lib/nds.h"
#include "../../lib/xfer.h"
#include "../../lib/items.h"

/* ---------------------------------------------------------------- WORK layout */
#define SAVE_A   (WORK + 0x000000)       /* up to 512 KiB each */
#define SAVE_B   (WORK + 0x080000)
#define BANK     (WORK + 0x100000)       /* the Box bank, 122,500 bytes */
#define G3S_A    ((g3_save *)(WORK + 0x120000))
#define G3S_B    ((g3_save *)(WORK + 0x130000))
#define CHUNK    (WORK + 0x140000)       /* 64 KiB, for copying a save to its backup */
#define PATHBUF  ((char *)(WORK + 0x150000))
#define PATH_A   ((char *)(WORK + 0x150400))
#define PATH_B   ((char *)(WORK + 0x150800))
#define BKPATH   ((char *)(WORK + 0x150C00))   /* file commands take WORK addresses only */
#define CHUNK_SIZE 0x10000u
#define SAVE_MAX   0x80000u

enum { SLOT_LAB = 1, SLOT_BANK = 2, SLOT_CART_A = 10, SLOT_CART_B = 11,
       SLOT_SAVE_A = 20, SLOT_SAVE_B = 21, SLOT_BACKUP = 30 };
enum { M_TRADE, M_TRANSFER, M_PC, M_BOX };

/* ---------------------------------------------------------------- small libc */
void *memcpy(void *d, const void *s, unsigned n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, unsigned n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s) { while ((*d++ = *s++)) ; }
static int seq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static void dbg(const char *s) { while (*s) IO_DEBUG = (uint8_t)*s++; }

/* ---------------------------------------------------------------- text screen */
enum { C_BG = 0, C_WHITE = 1, C_BLUE = 2, C_RED = 3, C_GREEN = 4, C_YELLOW = 5, C_GREY = 6,
       C_PANEL = 7, C_LBLUE = 8, C_PINK = 9, C_DBLUE = 10 };
static uint16_t attr(int fg, int bg) { return (uint16_t)((bg << 12) | (fg << 8)); }

static void put(int row, int col, const char *s, uint16_t a)
{
    for (; *s && col < COLS; s++, col++) VRAM[row * COLS + col] = (uint16_t)(a | (uint8_t)*s);
}
static void putn(int row, int col, const char *s, int n, uint16_t a)
{
    for (; *s && n > 0 && col < COLS; s++, col++, n--) VRAM[row * COLS + col] = (uint16_t)(a | (uint8_t)*s);
}
static void fill(int row, int col, int n, uint16_t a)
{
    for (int i = 0; i < n && col + i < COLS; i++) VRAM[row * COLS + col + i] = (uint16_t)(a | ' ');
}
static void cls(void) { for (int r = 0; r < ROWS; r++) fill(r, 0, COLS, attr(C_WHITE, C_BG)); }
static int putnum(int row, int col, uint32_t v, uint16_t a)
{
    char b[12]; int i = 11; b[i] = 0;
    do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    put(row, col, b + i, a);
    return 11 - i;
}
static void status(const char *s)
{
    fill(ROWS - 1, 0, COLS, attr(C_WHITE, C_DBLUE));
    put(ROWS - 1, 1, s, attr(C_WHITE, C_DBLUE));
}
static void title_bar(const char *right)
{
    fill(0, 0, COLS, attr(C_WHITE, C_RED));
    put(0, 1, "POKEMON TRANSFER LAB", attr(C_WHITE, C_RED));
    if (right) put(0, COLS - slen(right) - 1, right, attr(C_WHITE, C_RED));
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
static void pause(int frames) { while (frames--) wait_frame(); }

/* ---------------------------------------------------------------- file commands */
static int file_cmd(uint32_t cmd, uint32_t slot, void *addr, uint32_t len, uint32_t off)
{
    IO_FSLOT = slot; IO_FADDR = (uint32_t)addr; IO_FLEN = len; IO_FOFF = off;
    IO_FCMD = cmd;
    while (IO_FSTAT & 1) ;
    return (int)((IO_FSTAT >> 8) & 0xFF);
}

/* "/Assets/gba/common/Pokemon Emerald.gba" -> "/Saves/gba/common/Pokemon Emerald.sav" */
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

/* /Saves/ptlab/common/backup/<platform>/<file name> */
static void backup_path(const char *save, char *out)
{
    const char *p = save + 7, *name = save + slen(save);
    int pl = 0;
    while (p[pl] && p[pl] != '/') pl++;
    while (name > save && name[-1] != '/') name--;
    scpy(out, "/Saves/ptlab/common/backup/");
    int n = slen(out);
    for (int i = 0; i < pl; i++) out[n++] = p[i];
    out[n++] = '/';
    scpy(out + n, name);
}

static const char *file_name(const char *path)
{
    const char *n = path + slen(path);
    while (n > path && n[-1] != '/') n--;
    return n;
}

static uint32_t today(void) { return IO_DATE; }

/* ---------------------------------------------------------------- one side */
enum { K_NONE, K_GB, K_G3, K_NDS, K_BANK };
typedef struct {
    int kind, gen;
    int save_slot;
    uint8_t *raw;
    uint32_t size;
    char *path;
    gb_save gb;
    nds_save nds;
    g3_save *g3;
    item_store items;
    int box, cur, top;
    const char *name;
} side;

static side SA, SB;

static const char *game_name(side *s)
{
    switch (s->kind) {
    case K_GB:   return s->gen == 1 ? "RED/BLUE/YEL" : s->gb.game == GB_C ? "CRYSTAL" : "GOLD/SILVER";
    case K_G3:   return s->g3->game == G3_E ? "EMERALD" : s->g3->game == G3_FRLG ? "FIRERED/LG" : "RUBY/SAPPH";
    case K_NDS:  switch (s->nds.game) {
                 case NDS_DP: return "DIAMOND/PRL"; case NDS_PT: return "PLATINUM";
                 case NDS_HGSS: return "HEARTGOLD/SS"; case NDS_BW: return "BLACK/WHITE";
                 default: return "BLACK2/WHITE2"; }
    case K_BANK: return "POKEMON BOX";
    }
    return "?";
}

/* reads the save of the ROM in cart_slot; 0 if fine, else a code for the screen */
static int load_side(side *s, int cart_slot, int save_slot, uint8_t *raw, char *path, g3_save *g3)
{
    uint32_t size;
    memset(s, 0, sizeof *s);
    s->save_slot = save_slot; s->raw = raw; s->path = path; s->g3 = g3;
    if (file_cmd(CMD_SLOT_PATH, cart_slot, PATHBUF, 256, 0)) return 1;
    if (save_path(PATHBUF, path)) return 2;
    if (file_cmd(CMD_OPEN_FILE, save_slot, path, 0, 0)) return 3;
    size = IO_FSIZE;
    if (size < GB_SAVE_SIZE || size > SAVE_MAX) return 4;
    if (file_cmd(CMD_READ, save_slot, raw, size, 0)) return 5;
    s->size = size;
    if (size >= NDS_SAVE_SIZE && !nds_open(&s->nds, raw, size)) {
        s->kind = K_NDS; s->gen = s->nds.gen; item_open_nds(&s->items, &s->nds);
    } else if (size >= G3_SAVE_SIZE && size < NDS_SAVE_SIZE && !g3_open(g3, raw, size)) {
        s->kind = K_G3; s->gen = 3; item_open_g3(&s->items, g3);
    } else if (size < G3_SAVE_SIZE && !gb_open(&s->gb, raw, size)) {
        s->kind = K_GB; s->gen = s->gb.gen; if (s->gen == 2) item_open_gb(&s->items, &s->gb);
    } else return 6;
    s->name = game_name(s);
    return 0;
}

static void use_bank(side *s)
{
    memset(s, 0, sizeof *s);
    s->kind = K_BANK; s->gen = 3; s->name = "POKEMON BOX";
}

/* backup (copied from the file as it is now), then the new save */
static int write_side(side *s)
{
    if (s->kind == K_BANK) {
        box3_seal(BANK);
        return file_cmd(CMD_WRITE, SLOT_BANK, BANK, BOX3_FILE_SIZE, 0) ? 10 : 0;
    }
    backup_path(s->path, BKPATH);
    if (file_cmd(CMD_OPEN_FILE, SLOT_BACKUP, BKPATH, 1 /* create */, 0)) return 1;
    for (uint32_t off = 0; off < s->size; off += CHUNK_SIZE) {
        uint32_t n = s->size - off < CHUNK_SIZE ? s->size - off : CHUNK_SIZE;
        if (file_cmd(CMD_READ, s->save_slot, CHUNK, n, off)) return 2;
        if (file_cmd(CMD_WRITE, SLOT_BACKUP, CHUNK, n, off)) return 3;
    }
    if (s->kind == K_GB) gb_commit(&s->gb);
    else if (s->kind == K_G3) g3_commit(s->g3);
    else nds_commit(&s->nds);
    if (file_cmd(CMD_WRITE, s->save_slot, s->raw, s->size, 0)) return 4;
    return 0;
}

/* ---------------------------------------------------------------- Pokemon in a side */
typedef struct { int present, egg, bad, gift; uint16_t species; } view;

static int nboxes(side *s)
{
    switch (s->kind) {
    case K_GB: return s->gb.boxes; case K_G3: return G3_BOXES;
    case K_NDS: return s->nds.boxes; case K_BANK: return BOX3_ALL_BOXES;
    }
    return 1;
}
static int nslots(side *s) { return s->kind == K_GB ? GB_BOX_SLOTS : 30; }

static void g3view(const g3_mon_info *m, view *v)
{
    v->present = m->present;
    v->egg = m->egg;
    v->bad = !m->valid;
    v->species = m->egg ? 0 : nds_national3(m->species);
}

static void look(side *s, int box, int slot, view *v)
{
    memset(v, 0, sizeof *v);
    if (s->kind == K_GB) {
        gb_mon_info m; gb_box_info(&s->gb, box, slot, &m);
        v->present = m.present; v->egg = m.egg; v->species = m.egg ? 0 : m.species;
    } else if (s->kind == K_G3) {
        g3_mon_info m; g3_box_info(s->g3, box, slot, &m); g3view(&m, v);
    } else if (s->kind == K_BANK) {
        g3_mon_info m; box3_info(BANK, box, slot, &m); g3view(&m, v);
        if (box == BOX3_GIFT_BOX && BANK[BOX3_GIFTTAG_OFF + slot]) v->gift = 1;
    } else if (s->kind == K_NDS) {
        nds_mon_info m; nds_box_info(&s->nds, box, slot, &m);
        v->present = m.present; v->egg = m.egg; v->bad = !m.valid; v->species = m.egg ? 0 : m.species;
    }
}

static int first_free(side *s, int box)
{
    for (int i = 0; i < nslots(s); i++) { view v; look(s, box, i, &v); if (!v.present) return i; }
    return -1;
}

/* messages for refusals */
enum { E_OK, E_FULL, E_EMPTY, E_BAD, E_EGG, E_HM, E_ITEM, E_SPECIES, E_MOVE, E_WAY, E_GIFT, E_OTHER };
static const char *const E_TEXT[] = {
    "MOVED", "NO ROOM IN THAT BOX", "NOTHING THERE", "THAT DATA IS DAMAGED", "EGGS CAN'T GO",
    "IT KNOWS AN HM", "ITS ITEM CAN'T GO", "NOT IN THAT GENERATION", "IT KNOWS A NEWER MOVE",
    "TRANSFERS ONLY GO FORWARD", "TAKE GIFTS TO A GEN 3 GAME FIRST", "CAN'T MOVE THAT ONE" };

static int from_x(int r)
{
    switch (r) {
    case NDS_X_OK: return E_OK; case NDS_X_EMPTY: return E_EMPTY; case NDS_X_BAD: return E_BAD;
    case NDS_X_EGG: return E_EGG; case NDS_X_HM: return E_HM; case NDS_X_ITEM: return E_ITEM;
    case NDS_X_FULL: case NDS_X_OCCUPIED: return E_FULL; case NDS_X_SPECIES: return E_SPECIES;
    case NDS_X_MOVE: return E_MOVE;
    }
    return E_OTHER;
}

static uint32_t seed(void) { return IO_FRAMES * 2654435761u; }

/* may Pokemon go from src to dst in this mode? */
static int can_go(int mode, side *src, side *dst)
{
    if (src->gen == dst->gen) return 1;
    if (mode != M_TRANSFER) return 0;
    if (src->gen + dst->gen == 3) return 1;          /* Gen 1 <-> 2 */
    return dst->gen == src->gen + 1 && src->gen >= 3;
}

static int move_one(int mode, side *src, side *dst)
{
    uint32_t d = today();
    int y = (int)(d >> 16), mo = (int)((d >> 8) & 0xFF), dy = (int)(d & 0xFF);
    view v;
    look(src, src->box, src->cur, &v);
    if (!v.present) return E_EMPTY;
    if (!can_go(mode, src, dst)) return E_WAY;
    if (src->gen != dst->gen) {                       /* Transfer */
        if (src->kind == K_GB) return from_x(gb_transfer(&src->gb, src->box, src->cur, &dst->gb, dst->box));
        int k = first_free(dst, dst->box);
        if (k < 0) return E_FULL;
        if (src->kind == K_G3) return from_x(nds_transfer34(src->g3, src->box, src->cur, &dst->nds, dst->box, k, y, mo, dy));
        if (src->kind == K_BANK) {
            if (v.gift) return E_GIFT;
            return from_x(nds_transfer34_raw(box3_slot(BANK, src->box, src->cur), &dst->nds, dst->box, k, y, mo, dy));
        }
        return from_x(nds_transfer45(&src->nds, src->box, src->cur, &dst->nds, dst->box, k, y, mo, dy));
    }
    if (src->kind == K_GB) {
        int r = gb_move(&src->gb, src->box, src->cur, &dst->gb, dst->box);
        return r == GB_OK ? E_OK : r == GB_ERR_FULL ? E_FULL : E_OTHER;
    }
    int k = first_free(dst, dst->box);
    if (k < 0) return E_FULL;
    if (src->kind == K_NDS) return nds_move(&src->nds, src->box, src->cur, &dst->nds, dst->box, k) ? E_OTHER : E_OK;
    if (src->kind == K_G3 && dst->kind == K_G3) return g3_move(src->g3, src->box, src->cur, dst->g3, dst->box, k) ? E_BAD : E_OK;
    if (src->kind == K_G3) {
        if (dst->box == BOX3_GIFT_BOX) return E_FULL;
        return box3_deposit(BANK, src->g3, src->box, src->cur, dst->box, k) ? E_OTHER : E_OK;
    }
    return box3_withdraw(BANK, src->box, src->cur, dst->g3, dst->box, k, seed(), g3_version_guess(dst->g3)) ? E_OTHER : E_OK;
}

static int move_box(int mode, side *src, side *dst, uint32_t *left)
{
    uint32_t d = today();
    int y = (int)(d >> 16), mo = (int)((d >> 8) & 0xFF), dy = (int)(d & 0xFF);
    uint8_t why[30];
    *left = 0;
    if (!can_go(mode, src, dst)) return -1;
    if (src->gen != dst->gen) {
        if (src->kind == K_GB) return gb_transfer_box(&src->gb, src->box, &dst->gb, dst->box, left, why);
        if (src->kind == K_G3) return nds_transfer34_box(src->g3, src->box, &dst->nds, dst->box, y, mo, dy, left, why);
        if (src->kind == K_NDS) return nds_transfer45_box(&src->nds, src->box, &dst->nds, dst->box, y, mo, dy, left, why);
        /* from the Box bank, one at a time, filling free slots from dst's box on */
        int moved = 0, b = 0, k = 0, nb = dst->nds.boxes;
        if (src->box == BOX3_GIFT_BOX) return -2;
        for (int i = 0; i < 30; i++) {
            view v; look(src, src->box, i, &v);
            if (!v.present) continue;
            for (; b < nb; b++, k = 0) {
                for (; k < 30; k++) { view t; look(dst, (dst->box + b) % nb, k, &t); if (!t.present) break; }
                if (k < 30) break;
            }
            if (b >= nb || nds_transfer34_raw(box3_slot(BANK, src->box, i), &dst->nds, (dst->box + b) % nb, k, y, mo, dy))
                *left |= 1u << i;
            else moved++;
        }
        return moved;
    }
    switch (src->kind) {
    case K_GB:  return gb_move_box(&src->gb, src->box, &dst->gb, dst->box, left);
    case K_NDS: return nds_move_box(&src->nds, src->box, &dst->nds, dst->box, left);
    case K_G3:
        if (dst->kind == K_G3) return g3_move_box(src->g3, src->box, dst->g3, dst->box, left);
        return box3_deposit_box(BANK, src->g3, src->box, dst->box == BOX3_GIFT_BOX ? 0 : dst->box, left);
    case K_BANK:
        return box3_withdraw_box(BANK, src->box, dst->g3, dst->box, left, seed(), g3_version_guess(dst->g3));
    }
    return 0;
}

static int gifts_waiting(void) { return BOX3_SLOTS - box3_free(BANK, BOX3_GIFT_BOX); }

/* ---------------------------------------------------------------- Pokemon screen */
static void draw_panel(side *p, int col, int focus)
{
    uint16_t head = attr(C_WHITE, focus ? C_BLUE : C_GREY);
    fill(2, col, 20, head);
    put(2, col + 1, p->name, head);
    fill(3, col, 20, attr(C_YELLOW, C_PANEL));
    if (p->kind == K_BANK && p->box == BOX3_GIFT_BOX) put(3, col + 4, "< GIFT BOX >", attr(C_YELLOW, C_PANEL));
    else {
        put(3, col + 4, "< BOX", attr(C_YELLOW, C_PANEL));
        int n = putnum(3, col + 10, (uint32_t)(p->box + 1), attr(C_YELLOW, C_PANEL));
        put(3, col + 11 + n, ">", attr(C_YELLOW, C_PANEL));
    }
    for (int i = 0; i < 30; i++) {
        int row = 4 + i;
        if (i >= nslots(p)) { fill(row, col, 20, attr(C_GREY, C_BG)); continue; }
        view v;
        look(p, p->box, i, &v);
        int sel = focus && i == p->cur;
        uint16_t a = sel ? attr(C_BG, C_YELLOW) : attr(v.present ? C_WHITE : C_GREY, C_PANEL);
        fill(row, col, 20, a);
        char num[4] = { (char)('0' + (i + 1) / 10), (char)('0' + (i + 1) % 10), ' ', 0 };
        put(row, col, num, a);
        if (!v.present) { put(row, col + 3, "-", a); continue; }
        if (v.gift) { put(row, col + 3, "GIFT EGG", a); put(row, col + 15, "NEW", sel ? a : attr(C_PINK, C_PANEL)); continue; }
        putn(row, col + 3, v.egg ? "EGG" : species_name(v.species), 11, a);
        if (v.bad) put(row, col + 15, "BAD", attr(C_RED, C_PANEL));
        else if (v.egg) put(row, col + 15, "EGG", sel ? a : attr(C_PINK, C_PANEL));
    }
}

static void draw_mons(int mode, side *l, side *r, int focus)
{
    static const char *const T[] = { "TRADE", "TRANSFER", "PC", "BOX" };
    title_bar(T[mode]);
    fill(1, 0, COLS, attr(C_WHITE, C_BG));
    draw_panel(l, 0, focus == 0);
    draw_panel(r, 20, focus == 1);
    fill(34, 0, COLS, attr(C_GREY, C_BG));
    if (mode == M_BOX) put(34, 1, "A MOVE SEL WHOLE BOX Y GIFT START SAVE", attr(C_GREY, C_BG));
    else if (mode == M_TRANSFER) put(34, 1, "A SEND  SEL SEND BOX  L/R BOX  START", attr(C_GREY, C_BG));
    else put(34, 1, "A MOVE  SEL WHOLE BOX  L/R BOX  START", attr(C_GREY, C_BG));
}

static void show_error(const char *what)
{
    status(what);
    pause(90);
}

static void box_status(int mode)
{
    if (mode == M_BOX) { status("DEPOSITED:"); putnum(ROWS - 1, 12, box3_deposits(BANK), attr(C_YELLOW, C_DBLUE)); }
    else status("READY");
}

static int save_both(side *l, side *r)
{
    int e = write_side(l);
    if (!e) e = write_side(r);
    return e;
}

static void run_mons(int mode, side *l, side *r)
{
    int focus = 0, dirty = 0, back_box = 0;
    side *bank = r->kind == K_BANK ? r : l->kind == K_BANK ? l : 0;
    if (bank && gifts_waiting() && mode != M_TRANSFER) { bank->box = BOX3_GIFT_BOX; focus = bank == r; }
    cls();
    draw_mons(mode, l, r, focus);
    if (bank && bank->box == BOX3_GIFT_BOX) status("GIFTS ARE WAITING! A TO TAKE ONE");
    else box_status(mode);
    for (;;) {
        uint32_t p = pressed();
        if (!p) continue;
        side *f = focus ? r : l, *o = focus ? l : r;
        int shown = 0;
        if (p & B_UP) f->cur = (f->cur + nslots(f) - 1) % nslots(f);
        if (p & B_DOWN) f->cur = (f->cur + 1) % nslots(f);
        if (p & (B_LEFT | B_RIGHT)) { focus ^= 1; f = focus ? r : l; o = focus ? l : r; }
        if (p & B_L) f->box = (f->box + nboxes(f) - 1) % nboxes(f);
        if (p & B_R) f->box = (f->box + 1) % nboxes(f);
        if (f->cur >= nslots(f)) f->cur = nslots(f) - 1;
        if ((p & B_Y) && bank) {
            if (bank->box == BOX3_GIFT_BOX) bank->box = back_box;
            else { back_box = bank->box; bank->box = BOX3_GIFT_BOX; }
            focus = bank == r; bank->cur = 0;
        }
        if (p & B_A) {
            int e = move_one(mode, f, o);
            if (e == E_OK) dirty = 1;
            draw_mons(mode, l, r, focus);
            if (e) show_error(E_TEXT[e]); else status(mode == M_TRANSFER ? "SENT" : "MOVED");
            shown = 1;
        }
        if (p & B_SELECT) {
            uint32_t left = 0;
            int n = move_box(mode, f, o, &left);
            draw_mons(mode, l, r, focus);
            if (n == -1) show_error(E_TEXT[E_WAY]);
            else if (n == -2) show_error(E_TEXT[E_GIFT]);
            else {
                if (n) dirty = 1;
                int c = 0; for (int i = 0; i < 30; i++) c += (left >> i) & 1;
                status("MOVED      LEFT BEHIND");
                putnum(ROWS - 1, 7, (uint32_t)n, attr(C_YELLOW, C_DBLUE));
                putnum(ROWS - 1, 24, (uint32_t)c, attr(C_YELLOW, C_DBLUE));
            }
            shown = 1;
        }
        if (p & B_START) {
            status("SAVING...");
            int e = save_both(l, r);
            if (e) { status("SAVE FAILED"); putnum(ROWS - 1, 13, (uint32_t)e, attr(C_YELLOW, C_DBLUE)); pause(120); }
            else { status("SAVED"); dirty = 0; dbg("saved\n"); }
            shown = 1;
        }
        if (p & B_B) {
            if (dirty) { status("NOT SAVED: B AGAIN TO LEAVE"); dirty = 0; shown = 1; }
            else return;
        }
        if (!shown) {
            draw_mons(mode, l, r, focus);
            if (bank && bank->box == BOX3_GIFT_BOX && gifts_waiting()) status("GIFTS: A TO TAKE ONE  Y BACK");
            else box_status(mode);
        }
    }
}

/* ---------------------------------------------------------------- item screen */
#define ITEM_ROWS 28

static void draw_items(side *s, int col, int focus)
{
    uint16_t head = attr(C_WHITE, focus ? C_BLUE : C_GREY);
    int n = item_entries(&s->items);
    fill(2, col, 20, head);
    put(2, col + 1, s->name, head);
    fill(3, col, 20, attr(C_YELLOW, C_PANEL));
    put(3, col + 1, s->gen <= 3 ? "PC ITEMS" : "BAG", attr(C_YELLOW, C_PANEL));
    putnum(3, col + 14, (uint32_t)n, attr(C_YELLOW, C_PANEL));
    if (s->cur >= n) s->cur = n ? n - 1 : 0;
    if (s->cur < s->top) s->top = s->cur;
    if (s->cur >= s->top + ITEM_ROWS) s->top = s->cur - ITEM_ROWS + 1;
    for (int i = 0; i < ITEM_ROWS; i++) {
        int k = s->top + i, row = 4 + i;
        uint16_t it, c;
        if (k >= n || item_entry(&s->items, k, &it, &c)) { fill(row, col, 20, attr(C_GREY, C_PANEL)); if (!n && !i) put(row, col + 1, "NO ITEMS", attr(C_GREY, C_PANEL)); continue; }
        int sel = focus && k == s->cur;
        uint16_t a = sel ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_PANEL);
        fill(row, col, 20, a);
        putn(row, col, item_name(&s->items, it), 15, a);
        put(row, col + 15, "x", a);
        putnum(row, col + 16, c, a);
    }
}

static void run_items(side *l, side *r)
{
    int focus = 0, dirty = 0;
    cls();
    for (;;) {
        title_bar("ITEM PC");
        draw_items(l, 0, focus == 0);
        draw_items(r, 20, focus == 1);
        fill(34, 0, COLS, attr(C_GREY, C_BG));
        put(34, 1, "A MOVE 1  X 10  Y ALL  START SAVE", attr(C_GREY, C_BG));
        if (!dirty) status("PICK AN ITEM TO MOVE");
        uint32_t p;
        while (!(p = pressed())) ;
        side *f = focus ? r : l, *o = focus ? l : r;
        int n = item_entries(&f->items);
        if ((p & B_UP) && n) f->cur = (f->cur + n - 1) % n;
        if ((p & B_DOWN) && n) f->cur = (f->cur + 1) % n;
        if (p & B_L) f->cur = f->cur > ITEM_ROWS ? f->cur - ITEM_ROWS : 0;
        if (p & B_R) f->cur = f->cur + ITEM_ROWS < n ? f->cur + ITEM_ROWS : (n ? n - 1 : 0);
        if (p & (B_LEFT | B_RIGHT)) focus ^= 1;
        if ((p & (B_A | B_X | B_Y)) && n) {
            uint16_t it, c;
            item_entry(&f->items, f->cur, &it, &c);
            int want = (p & B_Y) ? c : (p & B_X) ? 10 : 1;
            int r2 = item_move(&f->items, it, want, &o->items);
            if (r2 > 0) {
                dirty = 1;
                status("MOVED"); putnum(ROWS - 1, 7, (uint32_t)r2, attr(C_YELLOW, C_DBLUE));
            } else if (r2 == -ITEM_ERR_NOT_HERE) show_error("THAT GAME CAN'T KEEP IT");
            else if (r2 == -ITEM_ERR_FULL) show_error("NO ROOM FOR IT THERE");
            else show_error("CAN'T MOVE THAT");
        }
        if (p & B_START) {
            status("SAVING...");
            int e = save_both(l, r);
            if (e) { status("SAVE FAILED"); pause(120); } else { status("SAVED"); dirty = 0; dbg("saved\n"); }
            pause(30);
        }
        if (p & B_B) {
            if (dirty) { status("NOT SAVED: B AGAIN TO LEAVE"); dirty = 0; pause(30); }
            else return;
        }
    }
}

/* ---------------------------------------------------------------- menus */
static int menu(void)
{
    static const char *const items[4] = { "TRADE", "TRANSFER", "PC", "BOX" };
    static const char *const help[4] = {
        "TWO GAMES OF ONE GENERATION", "GEN 1-2, GEN 3 TO 4, GEN 4 TO 5",
        "ITEMS BETWEEN TWO GAMES", "A GEN 3 GAME AND THE POKEMON BOX" };
    static int cur = 0;
    for (;;) {
        cls();
        title_bar(0);
        put(6, 12, "SELECT A MODE", attr(C_YELLOW, C_BG));
        for (int i = 0; i < 4; i++) {
            uint16_t a = i == cur ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_BG);
            fill(10 + i * 3, 12, 16, a);
            put(10 + i * 3, 14, items[i], a);
            if (i == M_BOX && gifts_waiting()) put(10 + i * 3, 21, "GIFT!", i == cur ? attr(C_RED, C_YELLOW) : attr(C_PINK, C_BG));
        }
        put(24, 20 - slen(help[cur]) / 2, help[cur], attr(C_LBLUE, C_BG));
        put(28, 6, "GENERATIONS 1 TO 5", attr(C_GREY, C_BG));
        status("UP/DOWN CHOOSE   A START");
        for (;;) {
            uint32_t p = pressed();
            if (p & B_UP) { cur = (cur + 3) % 4; break; }
            if (p & B_DOWN) { cur = (cur + 1) % 4; break; }
            if (p & B_A) return cur;
        }
    }
}

/* shows the ROM picked for slot; returns 0 to use it, 2 for the Box, 1 for back */
static int ask_cart(int slot, const char *which, int allow_box)
{
    int shown = -1;
    cls();
    title_bar(0);
    put(8, 4, "CHOOSE ", attr(C_WHITE, C_BG));
    put(8, 11, which, attr(C_YELLOW, C_BG));
    put(16, 4, "TO CHANGE IT, OPEN THE POCKET MENU", attr(C_GREY, C_BG));
    put(17, 4, "AND PICK A ROM. THE LAB FINDS ITS", attr(C_GREY, C_BG));
    put(18, 4, "SAVE BY ITSELF.", attr(C_GREY, C_BG));
    for (;;) {
        int loaded = (IO_SLOTS >> slot) & 1;
        if (loaded != shown || (IO_FRAMES & 63) == 0) {
            fill(11, 0, COLS, attr(C_WHITE, C_BG));
            fill(12, 0, COLS, attr(C_WHITE, C_BG));
            if (loaded && !file_cmd(CMD_SLOT_PATH, slot, PATHBUF, 256, 0)) {
                put(11, 4, "ROM:", attr(C_GREY, C_BG));
                putn(12, 4, file_name(PATHBUF), 34, attr(C_WHITE, C_BG));
            } else put(11, 4, "NO ROM CHOSEN YET", attr(C_GREY, C_BG));
            status(allow_box ? (loaded ? "A USE IT  Y THE POKEMON BOX  B BACK" : "Y THE POKEMON BOX  B BACK")
                             : (loaded ? "A USE IT  B BACK" : "B BACK"));
            shown = loaded;
        }
        uint32_t p = pressed();
        if ((p & B_A) && loaded) return 0;
        if ((p & B_Y) && allow_box) return 2;
        if (p & B_B) return 1;
    }
}

static const char *load_error(int e)
{
    switch (e) {
    case 1: return "NO ROM CHOSEN";
    case 2: return "THE ROM ISN'T IN /ASSETS";
    case 3: return "NO SAVE FOR THAT ROM YET";
    case 4: return "THAT SAVE IS AN ODD SIZE";
    case 6: return "THAT ISN'T A GEN 1-5 SAVE";
    }
    return "COULDN'T READ THE SAVE";
}

static int pick(side *s, int cart, int save, uint8_t *raw, char *path, g3_save *g3, const char *which, int allow_box)
{
    for (;;) {
        int c = ask_cart(cart, which, allow_box);
        if (c == 1) return 1;
        if (c == 2) { use_bank(s); return 0; }
        status("READING THE SAVE...");
        int e = load_side(s, cart, save, raw, path, g3);
        if (!e) return 0;
        show_error(load_error(e));
    }
}

static void swap(side **a, side **b) { side *t = *a; *a = *b; *b = t; }

int main(void)
{
    dbg("lab up\n");
    /* the Box bank: the Lab's own save (slot 2), or a new one */
    if (!(IO_SLOTS & (1u << SLOT_BANK)) ||
        file_cmd(CMD_READ, SLOT_BANK, BANK, BOX3_FILE_SIZE, 0) || box3_check(BANK))
        box3_init(BANK);
    for (;;) {
        int mode = menu();
        side *l = &SA, *r = &SB;
        if (mode == M_BOX) {
            if (pick(l, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, "A GAME FOR THE BOX", 0)) continue;
            if (l->gen != 3) { show_error(l->gen > 3 ? "THE GEN 4-5 BOX ISN'T BUILT YET" : "THE BOX IS FOR GEN 3 GAMES"); continue; }
            use_bank(r);
            dbg("loaded\n");
            run_mons(mode, l, r);
            continue;
        }
        int boxok = mode != M_PC;
        if (pick(l, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, "CARTRIDGE A", boxok)) continue;
        if (pick(r, SLOT_CART_B, SLOT_SAVE_B, SAVE_B, PATH_B, G3S_B, "CARTRIDGE B", boxok && l->kind != K_BANK)) continue;
        if (l->kind != K_BANK && r->kind != K_BANK && seq(PATH_A, PATH_B)) { show_error("PICK TWO DIFFERENT GAMES"); continue; }
        if (mode == M_TRADE && l->gen != r->gen) { show_error("TRADES NEED ONE GENERATION"); continue; }
        if (mode == M_PC && (l->gen != r->gen || l->gen < 2)) {
            show_error(l->gen != r->gen ? "ITEMS NEED ONE GENERATION" : "GEN 1 ITEMS DON'T MOVE");
            continue;
        }
        if (mode == M_TRANSFER) {
            if (r->gen < l->gen) swap(&l, &r);            /* the older game on the left */
            int ok = (l->gen == 1 && r->gen == 2) || (l->gen >= 3 && r->gen == l->gen + 1);
            if (!ok) { show_error(l->gen == r->gen ? "SAME GENERATION: USE TRADE" : "THOSE TWO CAN'T TRANSFER"); continue; }
        }
        dbg("loaded\n");
        if (mode == M_PC) run_items(l, r); else run_mons(mode, l, r);
    }
}
