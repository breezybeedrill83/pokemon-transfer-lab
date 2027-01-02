/* main.c - Pokemon Transfer Lab firmware: Trade, Transfer, item PC and Box,
 * Generations 1 to 5.
 *
 * Main menu
 *   TRADE     two games of one generation (a Gen 3 game may trade with the Box)
 *   TRANSFER  Gen 1 <-> Gen 2 (Time Capsule), Gen 3 -> Gen 4 (Pal Park, also
 *             from the Box), Gen 4 -> Gen 5 (Poke Transfer)
 *   ITEM PC   items between two games of one generation (Gens 2-5)
 *   BOX       a Gen 3 game and the Pokemon Box (rewards in the gift box)
 *   EVENT TICKETS  a game's event tickets, put into its save
 *   MART      a game's own shop, paid in Watts: Gen 3-5 items, Pikachu 2's gifts (Gen 2),
 *             Pokewalker routes (HeartGold/SoulSilver); Watts typed in, or bought with money
 *
 * Picking a game: the Lab shows the ROM chosen for Cartridge A or B in the
 * Pocket's menu (core settings) and finds its save from the ROM's path, as
 * MIRLO64 does. A takes it, Y takes the Pokemon Box instead.
 *
 * Pokemon screens: two panels side by side.
 *   Up/Down slot   Left/Right panel   L/R box   A move one   SELECT move box
 *   X summary (L/R or Left/Right page, Up/Down next Pokemon)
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
#include "../../lib/evolve.h"
#include "../../lib/summary.h"
#include "cart.h"
#include "../../lib/box12.h"
#include "../../lib/box45.h"
#include "../../lib/mgift.h"
#include "../../lib/mart.h"
#include "../../lib/walker.h"
#include "../../lib/ticket.h"
#include "../../lib/prize.h"
#include "../../lib/card.h"
#include "../../lib/mix.h"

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
#define WATTS    ((uint8_t *)(WORK + 0x151000))  /* the Watts file, 64 bytes */
#define CART_OLD ((uint8_t *)(WORK + 0x160000))  /* the cartridge's save as read, 128 KiB */
#define CART_TMP ((uint8_t *)(WORK + 0x180000))  /* read-back room, 128 KiB */
#define GBANK    ((uint8_t *)(WORK + 0x1A0000))  /* the Gen 1 or Gen 2 Box, 96 KiB */
#define NBANK    ((uint8_t *)(WORK + 0x1B8000))  /* the Gen 4 or Gen 5 Box, 205 KiB */
#define CHUNK_SIZE 0x10000u
#define SAVE_MAX   0x80000u

enum { SLOT_LAB = 1, SLOT_BANK = 2, SLOT_GBANK = 3, SLOT_NBANK = 4, SLOT_CART_A = 10, SLOT_CART_B = 11,
       SLOT_SAVE_A = 20, SLOT_SAVE_B = 21, SLOT_BACKUP = 30 };
enum { M_TRADE, M_TRANSFER, M_PC, M_BOX, M_TICKET, M_CARD, M_MART, M_GIFT };

/* ---------------------------------------------------------------- small libc */
void *memcpy(void *d, const void *s, unsigned n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, unsigned n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s) { while ((*d++ = *s++)) ; }
static int seq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static void dbg(const char *s) { while (*s) IO_DEBUG = (uint8_t)*s++; }

/* ---------------------------------------------------------------- text screen */
enum { C_BG = 0, C_WHITE = 1, C_BLUE = 2, C_RED = 3, C_GREEN = 4, C_YELLOW = 5, C_GREY = 6,
       C_PANEL = 7, C_LBLUE = 8, C_PINK = 9, C_DBLUE = 10, C_MINT = 13 };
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
static void cls_keep(void) { for (int r = 0; r < ROWS - 1; r++) fill(r, 0, COLS, attr(C_WHITE, C_BG)); }   /* all but the status line */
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
static int open_result;                     /* the last open's answer */
static uint32_t open_watch;
static const uint8_t *open_cap;             /* a failed open: the words the Pocket read, as it got them */
static int file_cmd(uint32_t cmd, uint32_t slot, void *addr, uint32_t len, uint32_t off)
{
    IO_FSLOT = slot; IO_FADDR = (uint32_t)addr; IO_FLEN = len; IO_FOFF = off;
    IO_FCMD = cmd;
    while (IO_FSTAT & 1) ;
    int res = (int)((IO_FSTAT >> 8) & 0xFF);
    if (cmd == CMD_OPEN_FILE) {
        open_result = res;
        open_watch = res ? IO_FSIZE : 0;
        open_cap = res ? (const uint8_t *)addr + 0x300 : 0;        /* a failed open: the Pocket's reads of the request, count << 16 | last address */
    }
    return res;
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
enum { OPEN_EXISTING = 0, OPEN_CREATE = 1, OPEN_SET_SIZE = 2 };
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

/* B: 1 to leave. With changes not saved it takes a second B in a row: any other
   button clears *warned (KEY_SINCE) */
static int may_leave(int unsaved, int *warned)
{
    if (!unsaved || *warned) return 1;
    status("NOT SAVED: B AGAIN TO LEAVE");
    *warned = 1;
    return 0;
}
#define KEY_SINCE(p, warned) do { if ((p) & ~(uint32_t)B_B) (warned) = 0; } while (0)

static uint32_t today(void) { return IO_DATE; }

/* ---------------------------------------------------------------- one side */
enum { K_NONE, K_GB, K_G3, K_NDS, K_BANK, K_GBANK, K_NBANK };   /* K_GBANK: the Gen 1 or Gen 2 Box; K_NBANK: Gen 4 or 5 */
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
    int cart;                    /* 1: the cartridge in the Pocket's slot */
    cart_info ci;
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
    case K_GBANK: return s->gen == 1 ? "GEN 1 BOX" : "GEN 2 BOX";
    case K_NBANK: return s->gen == 4 ? "GEN 4 BOX" : "GEN 5 BOX";
    }
    return "?";
}

/* reads the save of the ROM in cart_slot; 0 if fine, else a code for the screen */
/* the Pocket's answer to the last file command, for the error box */
static int last_answer;

/* "/Saves/gb/..." <-> "/Saves/gbc/..." in place; 0 if neither */
static int other_gb_folder(char *p)
{
    int n = slen(p);
    if (p[0] == '/' && p[7] == 'g' && p[8] == 'b' && p[9] == '/') {
        for (int i = n; i >= 9; i--) p[i + 1] = p[i];
        p[9] = 'c';
        return 1;
    }
    if (p[0] == '/' && p[7] == 'g' && p[8] == 'b' && p[9] == 'c' && p[10] == '/') {
        for (int i = 9; i <= n; i++) p[i] = p[i + 1];
        return 1;
    }
    return 0;
}

static int load_side(side *s, int cart_slot, int save_slot, uint8_t *raw, char *path, g3_save *g3)
{
    uint32_t size;
    memset(s, 0, sizeof *s);
    s->save_slot = save_slot; s->raw = raw; s->path = path; s->g3 = g3;
    last_answer = file_cmd(CMD_SLOT_PATH, cart_slot, PATHBUF, 256, 0);
    if (last_answer) { path[0] = 0; return 1; }
    if (save_path(PATHBUF, path)) { scpy(path, PATHBUF); return 2; }
    last_answer = file_cmd(CMD_OPEN_FILE, save_slot, path, 0, 0);
    if (last_answer == 3 && other_gb_folder(path)) {     /* a .gb played in a GBC core: its save is in gbc */
        last_answer = file_cmd(CMD_OPEN_FILE, save_slot, path, 0, 0);
        if (last_answer) other_gb_folder(path);         /* report the first place */
    }
    if (last_answer) return 3;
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

/* the cartridge in the slot; 0 if fine, else 100 + a CART_E_ code */
static int load_cart(side *s, int save_slot, uint8_t *raw, char *path, g3_save *g3)
{
    memset(s, 0, sizeof *s);
    s->save_slot = save_slot; s->raw = raw; s->path = path; s->g3 = g3; s->cart = 1;
    int e = cart_detect(&s->ci);
    if (!e) e = cart_read_save(&s->ci, raw);
    cart_off();
    if (e) return 100 + e;
    s->size = s->ci.save_size;
    memcpy(CART_OLD, raw, s->size);
    /* a path of its own, so backups go to .../backup/cart/<title>.sav */
    scpy(path, "/Saves/cart/common/");
    int n = slen(path);
    for (int i = 0; s->ci.title[i]; i++) path[n++] = s->ci.title[i] == '/' ? '-' : s->ci.title[i];
    scpy(path + n, ".sav");
    if (s->ci.gen == 3) {
        if (g3_open(g3, raw, s->size)) return 7;
        s->kind = K_G3; s->gen = 3; item_open_g3(&s->items, g3);
    } else {
        if (gb_open(&s->gb, raw, s->size) || s->gb.gen != s->ci.gen) return 7;
        s->kind = K_GB; s->gen = s->gb.gen; if (s->gen == 2) item_open_gb(&s->items, &s->gb);
    }
    static char cart_name[20];
    scpy(cart_name, "CART ");
    scpy(cart_name + 5, game_name(s));
    s->name = cart_name;
    return 0;
}

/* if /Saves/ptlab can't be made: next to the save, "X.sav" -> "X.ptlbak" */
static void backup_path_beside(const side *s, char *out)
{
    if (s->cart) {
        scpy(out, s->gen == 1 ? "/Saves/gb/common/" : s->gen == 2 ? "/Saves/gbc/common/" : "/Saves/gba/common/");
        int n = slen(out);
        const char *t = s->ci.title;
        for (int i = 0; t[i]; i++) out[n++] = t[i] == '/' ? '-' : t[i];
        scpy(out + n, " cart.ptlbak");
        return;
    }
    scpy(out, s->path);
    int n = slen(out);
    while (n > 0 && out[n - 1] != '.') n--;
    scpy(out + n, "ptlbak");
}

/* the backup file, created (or cut) to `size` bytes */
static int open_backup(const side *s, uint32_t size)
{
    backup_path(s->path, BKPATH);
    if (!file_cmd(CMD_OPEN_FILE, SLOT_BACKUP, BKPATH, OPEN_CREATE | OPEN_SET_SIZE, size)) return 0;
    backup_path_beside(s, BKPATH);
    return file_cmd(CMD_OPEN_FILE, SLOT_BACKUP, BKPATH, OPEN_CREATE | OPEN_SET_SIZE, size);
}

/* ---------------------------------------------------------------- the Lab's own files */
/* the Boxes and the Watts: opened by path, made if they aren't there. One that
   is damaged is left alone and not used. */
enum { BANK_NONE, BANK_OK, BANK_DAMAGED };
typedef struct {
    int slot;
    uint8_t *at;
    uint32_t size;
    int state, gen;
    char path[64];
} own_file;
enum { F_BOX3, F_BOX12, F_BOX45, F_WATTS };
/* the Watts share the Gen 4-5 Box's data slot: every write opens its file first */
static own_file files[4] = {
    { SLOT_BANK, BANK, BOX3_FILE_SIZE, 0, 3, "" }, { SLOT_GBANK, GBANK, BOX12_FILE_SIZE, 0, 0, "" },
    { SLOT_NBANK, NBANK, BOX45_FILE_SIZE, 0, 0, "" }, { SLOT_NBANK, WATTS, WATTS_FILE_SIZE, 0, 0, "" } };
static uint32_t watts_saved, watts;      /* in the file; on the screen (with purchases not saved yet) */

static int file_bad(int f)
{
    switch (f) {
    case F_BOX3:  return box3_check(BANK);
    case F_BOX12: return box12_check(GBANK, files[f].gen);
    case F_BOX45: return box45_check(NBANK, files[f].gen);
    }
    return watts_read(WATTS, &watts_saved);
}
static void file_new(int f)
{
    switch (f) {
    case F_BOX3:  box3_init(BANK); box3_seal(BANK); break;
    case F_BOX12: box12_init(GBANK, files[f].gen); break;
    case F_BOX45: box45_init(NBANK, files[f].gen); break;
    default:      watts_init(WATTS, 0); watts_saved = 0;
    }
}
/* paths: where it may be, best place first. BANK_OK, _DAMAGED, or _NONE */
static int open_own(int f, int gen, const char *const *paths, int n)
{
    own_file *o = &files[f];
    o->state = BANK_NONE; o->gen = gen;
    for (int i = 0; i < n; i++) {                    /* one that's there already, wherever it is */
        scpy(o->path, paths[i]); scpy(BKPATH, paths[i]);
        int r = file_cmd(CMD_OPEN_FILE, o->slot, BKPATH, OPEN_EXISTING, 0);
        if (r == 0) return o->state = file_cmd(CMD_READ, o->slot, o->at, o->size, 0) || file_bad(f) ? BANK_DAMAGED : BANK_OK;
        /* 3 not there, 4 a folder the Pocket refuses. Anything else is no clear
           answer, so nothing new is made (but in ptlab, which may be refused) */
        if (r != 3 && r != 4 && paths[i][7] != 'p') return BANK_NONE;
    }
    for (int i = 0; i < n; i++) {
        scpy(o->path, paths[i]); scpy(BKPATH, paths[i]);
        if (file_cmd(CMD_OPEN_FILE, o->slot, BKPATH, OPEN_CREATE | OPEN_SET_SIZE, o->size)) continue;
        file_new(f);
        if (file_cmd(CMD_WRITE, o->slot, o->at, o->size, 0)) continue;
        return o->state = BANK_OK;
    }
    return BANK_NONE;
}
/* n bytes of it from off, back into its file; 0 if fine */
static int write_own(int f, uint32_t off, uint32_t n)
{
    own_file *o = &files[f];
    if (o->state != BANK_OK) return 1;
    scpy(BKPATH, o->path);                          /* the slot may hold another file by now */
    return file_cmd(CMD_OPEN_FILE, o->slot, BKPATH, OPEN_EXISTING, 0) || file_cmd(CMD_WRITE, o->slot, o->at + off, n, off);
}

static void open_bank(void)
{
    static const char *const P[2] = { "/Saves/ptlab/common/Pokemon Box.ptb", "/Saves/gba/common/Pokemon Transfer Lab Box.ptb" };
    open_own(F_BOX3, 3, P, 2);
}
static int open_gbank(int gen)
{
    static const char *const P1[2] = { "/Saves/ptlab/common/Pokemon Box Gen 1.ptb", "/Saves/gb/common/Pokemon Transfer Lab Box Gen 1.ptb" };
    static const char *const P2[2] = { "/Saves/ptlab/common/Pokemon Box Gen 2.ptb", "/Saves/gbc/common/Pokemon Transfer Lab Box Gen 2.ptb" };
    return open_own(F_BOX12, gen, gen == 1 ? P1 : P2, 2);
}
static int open_nbank(int gen)
{
    static const char *const P4[1] = { "/Saves/nds/common/Pokemon Transfer Lab Box Gen 4.ptb" }, *const P5[1] = { "/Saves/nds/common/Pokemon Transfer Lab Box Gen 5.ptb" };
    return open_own(F_BOX45, gen, gen == 4 ? P4 : P5, 1);
}
static void open_watts(void)
{
    static const char *const P[4] = {
        "/Saves/gba/common/Pokemon Transfer Lab Watts.ptw", "/Saves/gbc/common/Pokemon Transfer Lab Watts.ptw",
        "/Saves/nds/common/Pokemon Transfer Lab Watts.ptw", "/Saves/gb/common/Pokemon Transfer Lab Watts.ptw" };
    watts_saved = 0;
    open_own(F_WATTS, 0, P, 4);
    watts = watts_saved;
}
/* the pool as shown, into the file; 0 if fine */
static int save_watts(void)
{
    if (files[F_WATTS].state != BANK_OK) return 1;
    if (watts == watts_saved) return 0;
    memcpy(WATTS + 0x100, WATTS, WATTS_FILE_SIZE);         /* so a failed write can be tried again */
    uint32_t at = watts_update(WATTS, watts);
    if (write_own(F_WATTS, at, WATTS_REC_SIZE)) { memcpy(WATTS, WATTS + 0x100, WATTS_FILE_SIZE); return 1; }
    watts_saved = watts;
    return 0;
}

/* backup (copied from the file as it is now), then the new save */
static int write_side(side *s)
{
    if (s->cart) {
        /* backup of the save as read, then the cartridge itself */
        if (open_backup(s, s->size)) return 1;
        if (file_cmd(CMD_WRITE, SLOT_BACKUP, CART_OLD, s->size, 0)) return 3;
        if (s->kind == K_GB) gb_commit(&s->gb); else g3_commit(s->g3);
        int e = cart_write_save(&s->ci, s->raw, CART_OLD, CART_TMP);
        if (e) return 100 + e;
        memcpy(CART_OLD, s->raw, s->size);
        return 0;
    }
    if (s->kind == K_GBANK) { box12_seal(GBANK); return write_own(F_BOX12, 0, BOX12_FILE_SIZE) ? 10 : 0; }
    if (s->kind == K_NBANK) { box45_seal(NBANK); return write_own(F_BOX45, 0, BOX45_FILE_SIZE) ? 10 : 0; }
    if (s->kind == K_BANK) { box3_seal(BANK); return write_own(F_BOX3, 0, BOX3_FILE_SIZE) ? 10 : 0; }
    if (open_backup(s, s->size)) return 1;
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
    case K_NDS: return s->nds.boxes; case K_BANK: return BOX3_ALL_BOXES; case K_GBANK: return BOX12_BOXES; case K_NBANK: return BOX45_BOXES;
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
    } else if (s->kind == K_NBANK) {
        nds_mon_info m; box45_info(NBANK, box, slot, &m);
        v->present = m.present; v->egg = m.egg; v->bad = !m.valid; v->species = m.egg ? 0 : m.species;
    } else if (s->kind == K_GBANK) {
        gb_mon m;
        if (box12_get(GBANK, box, slot, &m)) {
            gb_mon_info i; gb_save ctx; memset(&ctx, 0, sizeof ctx); ctx.gen = s->gen;
            gb_info(&ctx, &m, &i);
            v->present = 1; v->egg = i.egg; v->species = i.egg ? 0 : i.species;
        }
    }
}

static int first_free(side *s, int box)
{
    for (int i = 0; i < nslots(s); i++) { view v; look(s, box, i, &v); if (!v.present) return i; }
    return -1;
}

/* messages for refusals */
enum { E_OK, E_FULL, E_EMPTY, E_BAD, E_EGG, E_HM, E_ITEM, E_SPECIES, E_MOVE, E_WAY, E_GIFT, E_OTHER, E_EGG_STAY, E_GIFT_STAY };
static const char *const E_TEXT[] = {
    "MOVED", "NO ROOM IN THAT BOX", "NOTHING THERE", "THAT DATA IS DAMAGED", "EGGS CAN'T GO",
    "IT KNOWS AN HM", "ITS ITEM CAN'T GO", "NOT IN THAT GENERATION", "IT KNOWS A NEWER MOVE",
    "TRANSFERS ONLY GO FORWARD", "TAKE GIFTS TO A GEN 3 GAME FIRST", "CAN'T MOVE THAT ONE",
    "EGGS CAN'T BE RELEASED", "A GIFT CAN'T BE RELEASED" };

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

static int last_box, last_slot;      /* where the last move_one put the Pokemon */

/* into or out of the Gen 1-2 Box: same generation as it is, or across through
   the Time Capsule's rules (gb_check_12 / gb_convert_12) */
static int move_gbank(side *src, side *dst)
{
    gb_save ctx; memset(&ctx, 0, sizeof ctx);
    gb_mon m, out;
    if (src->kind == K_GBANK && dst->kind == K_GBANK) return E_WAY;
    if (src->kind == K_GBANK) {                                     /* withdraw */
        if (dst->kind != K_GB) return E_WAY;
        if (!box12_get(GBANK, src->box, src->cur, &m)) return E_EMPTY;
        if (gb_box_count(&dst->gb, dst->box) >= GB_BOX_SLOTS) return E_FULL;
        if (src->gen != dst->gen) {
            ctx.gen = src->gen;
            int r = gb_check_12(&ctx, &m);
            if (r) return from_x(r);
            if (gb_convert_12(&ctx, &m, &out)) return E_OTHER;
            m = out;
        }
        if (gb_add(&dst->gb, dst->box, &m)) return E_OTHER;
        box12_clear(GBANK, src->box, src->cur);
        last_box = dst->box; last_slot = gb_box_count(&dst->gb, dst->box) - 1;
        return E_OK;
    }
    if (src->kind != K_GB) return E_WAY;                            /* deposit */
    int k = box12_first_free(GBANK, dst->box);
    if (k < 0) return E_FULL;
    if (gb_get(&src->gb, src->box, src->cur, &m)) return E_EMPTY;
    if (src->gen != dst->gen) {
        int r = gb_check_12(&src->gb, &m);
        if (r) return from_x(r);
        if (gb_convert_12(&src->gb, &m, &out)) return E_OTHER;
        m = out;
    }
    if (box12_put(GBANK, dst->box, k, &m)) return E_OTHER;
    if (gb_release(&src->gb, src->box, src->cur)) { box12_clear(GBANK, dst->box, k); return E_OTHER; }
    GBANK[12]++; if (!GBANK[12]) { GBANK[13]++; if (!GBANK[13]) GBANK[14]++; }   /* deposits ever */
    last_box = dst->box; last_slot = k;
    return E_OK;
}

/* into or out of the Gen 4-5 Box: byte for byte within its generation; Pal Park
   (a Gen 3 game into the Gen 4 Box) and Poke Transfer (the Gen 4 Box to a Gen 5
   game) with the games' rules */
static int move_nbank(side *src, side *dst)
{
    uint32_t d = today();
    int y = (int)(d >> 16), mo = (int)((d >> 8) & 0xFF), dy = (int)(d & 0xFF);
    if (src->kind == K_NBANK && dst->kind == K_NBANK) return E_WAY;
    if (src->kind == K_NBANK) {                                     /* withdraw */
        if (dst->kind != K_NDS) return E_WAY;
        int k = first_free(dst, dst->box);
        if (k < 0) return E_FULL;
        int r;
        if (src->gen == dst->gen) {
            r = box45_withdraw(NBANK, src->box, src->cur, &dst->nds, dst->box, k);
            if (r) return r == BOX45_ERR_BAD ? E_SPECIES : r == BOX45_ERR_FULL ? E_FULL : E_OTHER;
        } else {
            r = box45_poketransfer(NBANK, src->box, src->cur, &dst->nds, dst->box, k, y, mo, dy);
            if (r) return from_x(r);
        }
        last_box = dst->box; last_slot = k;
        return E_OK;
    }
    int k = box45_first_free(NBANK, dst->box);                     /* deposit */
    if (k < 0) return E_FULL;
    if (src->kind == K_NDS) {
        int r = box45_deposit(NBANK, dst->box, k, &src->nds, src->box, src->cur);
        if (r) return r == BOX45_ERR_BAD ? E_BAD : E_OTHER;
    } else if (src->kind == K_G3) {
        int r = box45_palpark(NBANK, dst->box, k, g3_box_slot(src->g3, src->box, src->cur), y, mo, dy);
        if (r) return from_x(r);
        g3_release(src->g3, src->box, src->cur);
    } else return E_WAY;
    last_box = dst->box; last_slot = k;
    return E_OK;
}

static int move_one(int mode, side *src, side *dst)
{
    uint32_t d = today();
    int y = (int)(d >> 16), mo = (int)((d >> 8) & 0xFF), dy = (int)(d & 0xFF);
    view v;
    look(src, src->box, src->cur, &v);
    if (!v.present) return E_EMPTY;
    if (!can_go(mode, src, dst)) return E_WAY;
    if (src->kind == K_GBANK || dst->kind == K_GBANK) return move_gbank(src, dst);
    if (src->kind == K_NBANK || dst->kind == K_NBANK) return move_nbank(src, dst);
    if (src->gen != dst->gen) {                       /* Transfer */
        if (src->kind == K_GB) {
            int r = from_x(gb_transfer(&src->gb, src->box, src->cur, &dst->gb, dst->box));
            last_box = dst->box; last_slot = gb_box_count(&dst->gb, dst->box) - 1;
            return r;
        }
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
        last_box = dst->box; last_slot = gb_box_count(&dst->gb, dst->box) - 1;
        return r == GB_OK ? E_OK : r == GB_ERR_FULL ? E_FULL : E_OTHER;
    }
    int k = first_free(dst, dst->box);
    if (k < 0) return E_FULL;
    last_box = dst->box; last_slot = k;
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


static void draw_mons(int mode, side *l, side *r, int focus);

/* ---------------------------------------------------------------- trade evolutions */
static char nick[24];

/* the name the game shows for the Pokemon at box/slot */
static void nickname(side *s, int box, int slot)
{
    nick[0] = 0;
    if (s->kind == K_GB) {
        gb_mon m;
        if (!gb_get(&s->gb, box, slot, &m)) gb_text(m.nick, 11, nick);
    } else if (s->kind == K_G3) {
        uint8_t *pk = g3_box_slot(s->g3, box, slot);
        nds_text3(pk + 8, 10, pk[0x12], nick);
    } else if (s->kind == K_NDS || s->kind == K_NBANK) {
        uint8_t p[NDS_PK_SIZE];
        const uint8_t *pk = s->kind == K_NDS ? nds_box_slot(&s->nds, box, slot) : box45_slot(NBANK, box, slot);
        if (!pk) { scpy(nick, "?"); return; }
        nds_decrypt(pk, p);
        if (s->gen == 4) nds_text4(p + 0x48, 22, nick); else nds_text5(p + 0x48, 22, nick);
    }
    if (!nick[0]) scpy(nick, "?");
}

/* a message box over the bottom of the screen; waits for A (or B) */
static void say(const char *a, const char *b, const char *c)
{
    for (int r = 26; r < 34; r++) fill(r, 0, COLS, attr(C_WHITE, C_DBLUE));
    fill(26, 0, COLS, attr(C_YELLOW, C_DBLUE));
    put(28, 2, a, attr(C_WHITE, C_DBLUE));
    if (b) put(30, 2, b, attr(C_WHITE, C_DBLUE));
    if (c) put(32, 2, c, attr(C_WHITE, C_DBLUE));
    put(33, 36, "A>", attr(C_YELLOW, C_DBLUE));
    for (;;) { uint32_t p = pressed(); if (p & (B_A | B_B)) return; }
}

/* text with a name in it: "<pre><name><post>" into one line */
static char line1[48], line2[48];
static char *join(char *out, const char *a, const char *b, const char *c)
{
    int n = 0;
    for (; *a && n < 38; a++) out[n++] = *a;
    for (; b && *b && n < 38; b++) out[n++] = *b;
    for (; c && *c && n < 38; c++) out[n++] = *c;
    out[n] = 0;
    return out;
}

static int yes_no_from(int cur)
{
    for (;;) {
        fill(30, 28, 10, attr(C_WHITE, C_DBLUE)); fill(31, 28, 10, attr(C_WHITE, C_DBLUE));
        put(30, 30, "YES", cur == 0 ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_DBLUE));
        put(31, 30, "NO", cur == 1 ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_DBLUE));
        uint32_t p = pressed();
        if (p & (B_UP | B_DOWN)) cur ^= 1;
        if (p & B_A) return cur == 0;
        if (p & B_B) return 0;
    }
}

static int yes_no(void) { return yes_no_from(0); }

static void ask_box(const char *a, const char *b)
{
    for (int r = 26; r < 34; r++) fill(r, 0, COLS, attr(C_WHITE, C_DBLUE));
    fill(26, 0, COLS, attr(C_YELLOW, C_DBLUE));
    put(28, 2, a, attr(C_WHITE, C_DBLUE));
    if (b) put(29, 2, b, attr(C_WHITE, C_DBLUE));
}

/* a small menu in the message box: the item chosen, or -1 for B */
static int menu_box(const char *title, const char *const *items, int n)
{
    int cur = 0;
    for (;;) {
        for (int r = 26; r < 34; r++) fill(r, 0, COLS, attr(C_WHITE, C_DBLUE));
        fill(26, 0, COLS, attr(C_YELLOW, C_DBLUE));
        put(27, 2, title, attr(C_YELLOW, C_DBLUE));
        for (int i = 0; i < n; i++)
            put(28 + i, 4, items[i], i == cur ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_DBLUE));
        uint32_t p;
        while (!(p = pressed())) ;
        if (p & B_UP) cur = (cur + n - 1) % n;
        if (p & B_DOWN) cur = (cur + 1) % n;
        if (p & B_A) return cur;
        if (p & B_B) return -1;
    }
}

/* which move to forget for the new one: 0-3, or -1 to give up */
static int pick_forget(evo_result *r, uint16_t move, const char *name)
{
    int cur = 0, hgss = r->nds && r->nds->game == NDS_HGSS;
    for (;;) {
        cls();
        title_bar("FORGET A MOVE");
        put(3, 2, name, attr(C_YELLOW, C_BG));
        put(5, 2, "WHICH MOVE SHOULD BE FORGOTTEN?", attr(C_WHITE, C_BG));
        for (int i = 0; i < 5; i++) {
            uint16_t m = i < 4 ? r->moves[i] : move;
            uint16_t a = i == cur ? attr(C_BG, C_YELLOW) : attr(i < 4 ? C_WHITE : C_LBLUE, C_PANEL);
            int row = 8 + i * 2 + (i == 4);
            fill(row, 2, 34, a);
            put(row, 3, m ? move_name(m) : "-", a);
            if (m) { put(row, 24, "PP", a); putnum(row, 27, (uint32_t)move_pp(r->gen, m), a); }
            if (i == 4) put(row, 31, "NEW", a);
        }
        status("A FORGET IT   B KEEP ALL MOVES");
        uint32_t p;
        while (!(p = pressed())) ;
        if (p & B_UP) cur = (cur + 4) % 5;
        if (p & B_DOWN) cur = (cur + 1) % 5;
        if (p & B_B) return -1;
        if (p & B_A) {
            if (cur == 4) return -1;
            if (evo_is_hm(r->gen, hgss, r->moves[cur])) { status("HM MOVES CAN'T BE FORGOTTEN NOW."); pause(90); continue; }
            return cur;
        }
    }
}

/* as the games ask, for each move the new species wants */
static void learn_moves(evo_result *r, int mode, side *l, side *rr, int focus)
{
    char name[24];
    scpy(name, nick);
    for (int i = 0; i < r->nlearned; i++) say(join(line1, name, " LEARNED ", move_name(r->learned[i])), "", 0);
    for (int i = 0; i < r->nask; i++) {
        uint16_t m = r->ask[i];
        const char *mn = move_name(m);
        for (;;) {
            say(join(line1, name, " IS TRYING TO", 0), join(line2, "LEARN ", mn, "."), 0);
            say(join(line1, "BUT ", name, " CAN'T LEARN"), "MORE THAN FOUR MOVES.", 0);
            ask_box(join(line1, "DELETE AN OLDER MOVE TO MAKE", 0, 0), join(line2, "ROOM FOR ", mn, "?"));
            int forget = -1;
            if (yes_no()) {
                forget = pick_forget(r, m, name);
                draw_mons(mode, l, rr, focus);
                status("");
            }
            if (forget >= 0) {
                char old[16];
                scpy(old, move_name(r->moves[forget]));
                evo_learn(r, m, forget);
                say("1, 2, AND... POOF!", join(line1, name, " FORGOT ", old), join(line2, "AND... ", name, " LEARNED"));
                say(join(line1, mn, "!", 0), 0, 0);
                break;
            }
            ask_box(join(line1, "STOP LEARNING ", mn, "?"), 0);
            if (yes_no()) { say(join(line1, name, " DID NOT LEARN", 0), join(line2, mn, ".", 0), 0); break; }
        }
    }
}

/* Karrablast and Shelmet: the last one sent each way, until traded for each other */
typedef struct { int valid; side *in; int box, slot; uint16_t species; } pending;
static pending pend[2];

static uint16_t species_at(side *s, int box, int slot)
{
    view v; look(s, box, slot, &v);
    return v.present && !v.egg ? v.species : 0;
}

static void show_evolution(evo_result *r, side *where, int mode, side *l, side *rr, int focus)
{
    char name[24];
    scpy(name, nick);
    draw_mons(mode, l, rr, focus);
    say(join(line1, "WHAT? ", name, " IS EVOLVING!"), 0, 0);
    pause(30);
    say("CONGRATULATIONS! YOUR", join(line1, name, " EVOLVED INTO", 0), join(line2, species_name(r->to), "!", 0));
    nickname(where, r->box, r->slot);
    learn_moves(r, mode, l, rr, focus);
}

/* after a Pokemon has gone from src to dst by trade or Time Capsule */
static void after_trade(int mode, side *src, side *dst, side *l, side *rr, int focus)
{
    evo_result r;
    int box = last_box, slot = last_slot, ok = 0;
    if (src->kind >= K_BANK || dst->kind >= K_BANK) return;          /* a Box: no trade */
    if (src->gen != dst->gen && !(src->kind == K_GB && dst->kind == K_GB)) return;   /* Pal Park, Poke Transfer */
    nickname(dst, box, slot);
    if (dst->kind == K_GB) ok = evo_gb(&dst->gb, box, slot, src->gen != dst->gen, &r);
    else if (dst->kind == K_G3) ok = evo_g3(dst->g3, box, slot, &r);
    else if (dst->gen == 5) {
        uint16_t sp = species_at(dst, box, slot);
        int dir = dst == rr;                   /* 1: sent left to right */
        if (sp == 588 || sp == 616) {
            pending *o = &pend[!dir];
            uint16_t want = sp == 588 ? 616 : 588;
            if (o->valid && o->in == src && species_at(src, o->box, o->slot) == want) {
                /* traded for each other: both evolve */
                ok = evo_nds(&dst->nds, box, slot, want, &r);
                if (ok) show_evolution(&r, dst, mode, l, rr, focus);
                nickname(src, o->box, o->slot);
                ok = evo_nds(&src->nds, o->box, o->slot, sp, &r);
                o->valid = 0;
                if (ok) show_evolution(&r, src, mode, l, rr, focus);
                return;
            } else {
                pend[dir].valid = 1; pend[dir].in = dst; pend[dir].box = box; pend[dir].slot = slot; pend[dir].species = sp;
                return;
            }
        } else ok = evo_nds(&dst->nds, box, slot, 0, &r);
    } else ok = evo_nds(&dst->nds, box, slot, 0, &r);
    if (ok) show_evolution(&r, dst, mode, l, rr, focus);
}

/* a whole box by trade (or Time Capsule), one at a time so each can evolve */
static int trade_box(int mode, side *src, side *dst, uint32_t *left, side *l, side *rr, int focus)
{
    int moved = 0, home = dst->box, cur = src->cur, pos = 0, b = 0;
    int nb = nboxes(dst);
    *left = 0;
    if (!can_go(mode, src, dst)) return -1;
    for (int i = 0; i < nslots(src); i++) {
        int at = src->kind == K_GB ? pos : i;
        view v; look(src, src->box, at, &v);
        if (!v.present) { if (src->kind == K_GB) break; continue; }
        int box = -1;
        for (; b < nb; b++) {
            int bx = (home + b) % nb;
            if (src == dst && bx == src->box) continue;
            if (dst->kind == K_GB ? gb_box_count(&dst->gb, bx) < GB_BOX_SLOTS : first_free(dst, bx) >= 0) { box = bx; break; }
        }
        if (box < 0) { *left |= 1u << i; pos++; continue; }
        src->cur = at; dst->box = box;
        int e = move_one(mode, src, dst);
        dst->box = home;
        if (e) { *left |= 1u << i; pos++; continue; }
        moved++;
        after_trade(mode, src, dst, l, rr, focus);
    }
    src->cur = cur;
    return moved;
}


/* ---------------------------------------------------------------- summary screen */
static int lower_has(const char *s, const char *w)
{
    for (; *s; s++) {
        int i = 0;
        while (w[i] && (s[i] | 32) == w[i]) i++;
        if (!w[i]) return 1;
    }
    return 0;
}

static int read_summary(side *p, int box, int slot, summary *o)
{
    if (p->kind == K_GB) return summary_gb(&p->gb, box, slot, o);
    if (p->kind == K_NDS) return summary_nds(nds_box_slot(&p->nds, box, slot), p->gen, o);
    if (p->kind == K_BANK) return summary_g3(box3_slot(BANK, box, slot), 0, o);
    if (p->kind == K_NBANK) { const uint8_t *pk = box45_slot(NBANK, box, slot); if (!pk) { memset(o, 0, sizeof *o); return 0; } return summary_nds(pk, p->gen, o); }
    if (p->kind == K_GBANK) { gb_mon m; if (!box12_get(GBANK, box, slot, &m)) { memset(o, 0, sizeof *o); return 0; } return summary_gb_mon(p->gen, &m, o); }
    {
        int form = p->g3->game == G3_E ? 3 : p->g3->game == G3_FRLG ? (lower_has(p->path, "leaf") ? 2 : 1) : 0;
        return summary_g3(g3_box_slot(p->g3, box, slot), form, o);
    }
}

static void row(int r, const char *label, const char *value, uint16_t va)
{
    put(r, 2, label, attr(C_GREY, C_BG));
    put(r, 14, value, va);
}
static void rownum(int r, const char *label, uint32_t v)
{
    put(r, 2, label, attr(C_GREY, C_BG));
    putnum(r, 14, v, attr(C_WHITE, C_BG));
}

static int is_shiny(side *p, int box, int slot);

/* a Pokemon for sale: what it only gets when it's bought shows as "?" (values
   left at -1, nature at -2), so looking can't be used to pick a good one */
static int for_sale, sale_ability2;
static void num_or_q(int r, int c, int v, uint16_t a) { if (for_sale && v < 0) put(r, c, "?", a); else putnum(r, c, (uint32_t)v, a); }

static void draw_summary(side *p, int page, const summary *o, const view *v, int star)
{
    static const char *const PAGES[3] = { "INFO", "STATS", "MOVES" };
    char buf[48];
    uint16_t w = attr(C_WHITE, C_BG);
    cls();
    title_bar("SUMMARY");
    for (int i = 0; i < 3; i++)
        put(2, 2 + i * 9, PAGES[i], i == page ? attr(C_BG, C_YELLOW) : attr(C_GREY, C_BG));
    put(2, COLS - 1 - slen(p->name), p->name, attr(C_LBLUE, C_BG));
    if (v->gift) {
        put(5, 2, "A GIFT EGG IS WAITING HERE.", w);
        put(7, 2, "ITS TRAINER, ID AND NATURE ARE SET", attr(C_GREY, C_BG));
        put(8, 2, "WHEN A GAME TAKES IT FROM THE BOX.", attr(C_GREY, C_BG));
        status("B BACK");
        return;
    }
    if (o->bad) { put(5, 2, "BAD EGG: THIS DATA IS DAMAGED.", attr(C_RED, C_BG)); status("B BACK"); return; }
    /* name line, always shown */
    put(4, 2, o->nick, attr(C_YELLOW, C_BG));
    if (o->gender == 0) put(4, 14, "M", attr(C_LBLUE, C_BG));
    else if (o->gender == 1) put(4, 14, "F", attr(C_PINK, C_BG));
    else if (for_sale && o->gender == -2) put(4, 14, "?", attr(C_GREY, C_BG));
    if (star) put(4, 2 + slen(o->nick), "*", attr(C_YELLOW, C_BG));
    if (!o->egg) { put(4, 30, "LV", attr(C_GREY, C_BG)); putnum(4, 33, (uint32_t)o->level, w); }
    buf[0] = '#'; buf[1] = (char)('0' + o->species / 100); buf[2] = (char)('0' + o->species / 10 % 10); buf[3] = (char)('0' + o->species % 10); buf[4] = ' '; buf[5] = 0;
    put(5, 2, buf, attr(C_GREY, C_BG));
    put(5, 7, o->egg ? "EGG" : species_name(o->species), w);
    if (o->egg && o->species) { put(5, 11, "(", attr(C_GREY, C_BG)); put(5, 12, species_name(o->species), attr(C_GREY, C_BG)); }

    if (page == 0) {
        int r = 8;
        put(r, 2, "OT", attr(C_GREY, C_BG)); put(r, 14, o->ot, o->ot_gender == 1 ? attr(C_PINK, C_BG) : o->ot_gender == 0 ? attr(C_LBLUE, C_BG) : w); r++;
        rownum(r, "ID NO.", o->tid);
        r += 2;
        if (o->gen >= 2) { row(r++, "ITEM", o->item ? item_name_gen(o->gen, o->item) : "NONE", w); }
        if (o->nature >= 0) row(r++, "NATURE", nature_name(o->nature), w);
        else if (o->nature == -2) row(r++, "NATURE", "?", w);
        if (o->ability > 0) row(r++, "ABILITY", ability_name(o->ability), w);
        if (for_sale && sale_ability2) { put(r, 11, "OR", attr(C_GREY, C_BG)); put(r++, 14, ability_name(sale_ability2), w); }
        if (for_sale) row(r++, "SHINY", o->egg ? "NO (TRADE THE EGG FIRST)" : "?", w);
        rownum(r++, "EXP. POINTS", o->exp);
        if (o->friendship >= 0) { rownum(r, o->egg ? "EGG CYCLES" : "FRIENDSHIP", (uint32_t)o->friendship); r++; }
        r++;
        if (o->ball > 0) row(r++, "BALL", ball_name(o->ball), w);
        if (o->met_level >= 0) {
            put(r, 2, o->met_level ? "MET AT LV" : "MET", attr(C_GREY, C_BG));
            if (o->met_level) putnum(r, 14, (uint32_t)o->met_level, w);
            else put(r, 14, "FROM AN EGG", w);
            if (o->met_year > 2000 && o->met_month) {
                char d[12]; int y = o->met_year;
                d[0] = (char)('0' + y / 1000); d[1] = (char)('0' + y / 100 % 10); d[2] = (char)('0' + y / 10 % 10); d[3] = (char)('0' + y % 10);
                d[4] = '-'; d[5] = (char)('0' + o->met_month / 10); d[6] = (char)('0' + o->met_month % 10);
                d[7] = '-'; d[8] = (char)('0' + o->met_day / 10); d[9] = (char)('0' + o->met_day % 10); d[10] = 0;
                put(r, 22, d, w);
            } else if (for_sale) put(r, 22, "ON ?", w);
            r++;
        }
        if (o->version > 0) row(r++, "FROM", game_name_of(o->version), w);
        if (o->language > 0) row(r++, "LANGUAGE", language_name(o->language), w);
        if (o->pokerus) row(r++, "POKERUS", o->pokerus == 1 ? "INFECTED" : "CURED", attr(C_PINK, C_BG));
        if (o->fateful) row(r++, "", "FATEFUL ENCOUNTER", attr(C_LBLUE, C_BG));
    } else if (page == 1) {
        static const char *const N[6] = { "HP", "ATTACK", "DEFENSE", "SPEED", "SP. ATK", "SP. DEF" };
        int up = o->nature >= 0 ? o->nature / 5 + 1 : -1, dn = o->nature >= 0 ? o->nature % 5 + 1 : -1;
        if (up == dn) up = dn = -1;
        put(8, 14, "STAT", attr(C_GREY, C_BG));
        put(8, 22, o->gen <= 2 ? "DV" : "IV", attr(C_GREY, C_BG));
        put(8, 28, o->gen <= 2 ? "STAT EXP" : "EV", attr(C_GREY, C_BG));
        for (int i = 0; i < 6; i++) {
            int r = 10 + i * 2;
            if (o->gen == 1 && i == 5) break;
            put(r, 2, o->gen == 1 && i == 4 ? "SPECIAL" : N[i], i == up ? attr(C_RED, C_BG) : i == dn ? attr(C_LBLUE, C_BG) : attr(C_GREY, C_BG));
            if (i == up) put(r, 10, "+", attr(C_RED, C_BG));
            if (i == dn) put(r, 10, "-", attr(C_LBLUE, C_BG));
            num_or_q(r, 14, o->stats[i], w);
            num_or_q(r, 22, o->ivs[i], w);
            putnum(r, 28, (uint32_t)o->evs[i], w);
        }
        if (o->gen >= 3) put(24, 2, "+ RAISED BY ITS NATURE  - LOWERED", attr(C_GREY, C_BG));
        if (for_sale) put(26, 2, "? IS DRAWN WHEN YOU BUY IT.", attr(C_GREY, C_BG));
        else {
            put(26, 2, "STATS ARE WORKED OUT AS THE GAME DOES", attr(C_GREY, C_BG));
            put(27, 2, "(BOXED POKEMON DON'T STORE THEM).", attr(C_GREY, C_BG));
        }
    } else {
        put(8, 2, "MOVE", attr(C_GREY, C_BG));
        put(8, 24, "PP", attr(C_GREY, C_BG));
        put(8, 32, "PP UP", attr(C_GREY, C_BG));
        for (int i = 0; i < 4; i++) {
            int r = 10 + i * 3;
            if (!o->moves[i]) { put(r, 2, "-", attr(C_GREY, C_BG)); continue; }
            put(r, 2, move_name(o->moves[i]), w);
            int n = putnum(r, 22, (uint32_t)o->pp[i], w);
            put(r, 22 + n, "/", attr(C_GREY, C_BG));
            putnum(r, 23 + n, (uint32_t)o->ppmax[i], w);
            putnum(r, 34, (uint32_t)o->ppups[i], w);
        }
    }
    status(for_sale ? "L/R PAGE  B BACK" : "L/R PAGE  UP/DOWN POKEMON  B BACK");
}

/* the summary of the Pokemon under the cursor; Up/Down go through the box */
static void run_summary(side *p)
{
    int page = 0;
    for (;;) {
        summary o; view v;
        look(p, p->box, p->cur, &v);
        if (!v.present) return;
        if (!v.gift) read_summary(p, p->box, p->cur, &o); else memset(&o, 0, sizeof o);
        draw_summary(p, page, &o, &v, !v.gift && is_shiny(p, p->box, p->cur));
        for (;;) {
            uint32_t k = pressed();
            if (!k) continue;
            if (k & B_B) return;
            if (k & (B_LEFT | B_L)) { page = (page + 2) % 3; break; }
            if (k & (B_RIGHT | B_R)) { page = (page + 1) % 3; break; }
            if (k & (B_UP | B_DOWN)) {
                int step = (k & B_UP) ? nslots(p) - 1 : 1, c = p->cur;
                for (int i = 0; i < nslots(p); i++) {
                    c = (c + step) % nslots(p);
                    view t; look(p, p->box, c, &t);
                    if (t.present) break;
                }
                p->cur = c;
                break;
            }
        }
    }
}

/* ---------------------------------------------------------------- Pokemon screen */
/* the summary's own rule (Gen 1-2 DVs, Gen 3-5 PID and trainer IDs).
   Eggs: Gen 2 by their DVs; Gen 3-5 by the IDs of the game they're in now, the
   trainer who will hatch them (an Egg from another game still carries that
   game's ID). Eggs in the Lab's Box get none: it depends on the game they go to. */
static uint32_t save_ids(side *p)
{
    if (p->kind == K_NDS) return nds_trainer_id(&p->nds);
    if (p->kind == K_G3) { uint8_t name[8]; int g; uint32_t id; g3_trainer(p->g3, name, &g, &id); return id; }
    return 0;
}
static char *numstr(uint32_t v, char *b)
{
    char t[12]; int n = 0, k = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) b[k++] = t[--n];
    b[k] = 0;
    return b;
}

static int shiny_of(side *p, const summary *o)
{
    if (o->bad) return 0;
    if (!o->egg) return o->shiny;
    if (p->kind == K_BANK || p->kind == K_NBANK || o->gen < 2) return 0;      /* a Box has no trainer to hatch it */
    if (o->gen == 2) return o->shiny;
    uint32_t id = save_ids(p);
    return ((id & 0xFFFF) ^ (id >> 16) ^ (o->pid >> 16) ^ (o->pid & 0xFFFF)) < 8;
}
static int is_shiny(side *p, int box, int slot)
{
    summary o;
    if (!read_summary(p, box, slot, &o)) return 0;            /* 1 = a Pokemon there */
    return shiny_of(p, &o);
}

/* single (yellow cursor) or multiple (green cursor) selection, Gen 4 PC style */
static int multi;
static uint32_t marks[2];                    /* marked slots of each panel's box */

/* what a panel's rows show, kept while only the cursor, the marks or the other
   panel change: reading a box means decrypting 30 Pokemon */
typedef struct { view v; int level, star; } row_info;
static struct { side *of; int box; row_info row[30]; } panel[2];
static void read_panel(int k, side *p)
{
    panel[k].of = p; panel[k].box = p->box;
    for (int i = 0; i < nslots(p); i++) {
        row_info *r = &panel[k].row[i];
        summary o;
        look(p, p->box, i, &r->v);
        r->level = r->star = 0;
        if (r->v.present && !r->v.gift && !r->v.bad && read_summary(p, p->box, i, &o)) {
            r->star = shiny_of(p, &o);
            if (!r->v.egg) r->level = o.level;
        }
    }
}

static void draw_panel(side *p, int col, int focus)
{
    if (panel[!!col].of != p || panel[!!col].box != p->box) read_panel(!!col, p);
    uint32_t mk = marks[col ? 1 : 0];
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
        const row_info *in = &panel[!!col].row[i];
        const view v = in->v;
        int sel = focus && i == p->cur, marked = (mk >> i) & 1;
        uint16_t a = sel ? (multi ? attr(C_WHITE, C_GREEN) : attr(C_BG, C_YELLOW))
                   : attr(marked ? C_MINT : v.present ? C_WHITE : C_GREY, C_PANEL);
        fill(row, col, 20, a);
        char num[4] = { (char)('0' + (i + 1) / 10), (char)('0' + (i + 1) % 10), marked ? '+' : ' ', 0 };
        put(row, col, num, a);
        if (!v.present) { put(row, col + 3, "-", a); continue; }
        if (v.gift) { put(row, col + 3, "GIFT EGG", a); put(row, col + 15, "NEW", sel ? a : attr(C_PINK, C_PANEL)); continue; }
        const char *nm = v.egg ? "EGG" : species_name(v.species);
        putn(row, col + 3, nm, 11, a);
        if (in->star) {
            int n = slen(nm); if (n > 11) n = 11;
            put(row, col + 3 + n, "*", sel ? a : attr(C_YELLOW, C_PANEL));
        }
        if (in->level > 0) {                 /* the level, at the right: L5, L51, L100 */
            char lv[6]; lv[0] = 'L'; numstr((uint32_t)in->level, lv + 1);
            put(row, col + 19 - slen(lv), lv, sel ? a : attr(C_LBLUE, C_PANEL));   /* a blank column before the next panel */
        }
        if (v.bad) put(row, col + 15, "BAD", attr(C_RED, C_PANEL));
        else if (v.egg) put(row, col + 15, "EGG", sel ? a : attr(C_PINK, C_PANEL));
    }
}

static void draw_mons_as_read(int mode, side *l, side *r, int focus)
{
    static const char *const T[] = { "TRADE", "TRANSFER", "PC", "BOX" };
    title_bar(T[mode]);
    fill(1, 0, COLS, attr(C_WHITE, C_BG));
    draw_panel(l, 0, focus == 0);
    draw_panel(r, 20, focus == 1);
    fill(34, 0, COLS, attr(C_GREY, C_BG));
    if (multi) put(34, 1, "A MARK SEL ALL Y MARKED.. B STOP", attr(C_MINT, C_BG));
    else if (mode == M_TRANSFER) put(34, 1, "A MENU Y MULTI SEL SEND BOX START SAVE", attr(C_GREY, C_BG));
    else put(34, 1, "A MENU Y MULTI SEL WHOLE BOX START SAVE", attr(C_GREY, C_BG));
}

/* read again: after anything that may have changed a box */
static void draw_mons(int mode, side *l, side *r, int focus)
{
    panel[0].of = panel[1].of = 0;
    draw_mons_as_read(mode, l, r, focus);
}

static void show_error(const char *what)
{
    status(what);
    pause(90);
}
/* a reason that must be read: stays until A or B */
static void show_error_wait(const char *what)
{
    status(what);
    for (;;) { uint32_t p = pressed(); if (p & (B_A | B_B)) break; }
}

static int gbank_in_use;              /* this session's Box: 1 the Gen 1-2 one, 2 the Gen 4-5 one */
static void box_status(int mode)
{
    if (mode == M_BOX) { status("DEPOSITED:"); putnum(ROWS - 1, 12, gbank_in_use == 2 ? box45_deposits(NBANK) : gbank_in_use ? box12_deposits(GBANK) : box3_deposits(BANK), attr(C_YELLOW, C_DBLUE)); }
    else status("READY");
}

/* the cartridge first: if it fails, the SD card's game is still unchanged,
   so nothing that was moved is lost */
static int save_both(side *l, side *r)
{
    if (r->cart) { side *t = l; l = r; r = t; }
    int e = write_side(l);
    if (!e) e = write_side(r);
    return e;
}
static void save_failed(int e)
{
    if (e >= 100) { status(cart_error(e - 100)); pause(180); return; }
    status("SAVE FAILED"); putnum(ROWS - 1, 13, (uint32_t)e, attr(C_YELLOW, C_DBLUE)); pause(120);
}

/* ---------------------------------------------------------------- release and marked Pokemon */
/* release one Pokemon (the Lab's change; written with START, after a backup) */
static int release_one(side *s, int box, int slot)
{
    view v;
    look(s, box, slot, &v);
    if (!v.present) return E_EMPTY;
    if (v.gift) return E_GIFT_STAY;
    if (v.egg) return E_EGG_STAY;                   /* as the games: an Egg can't be released */
    int r;
    switch (s->kind) {
    case K_GB:   r = gb_release(&s->gb, box, slot); break;
    case K_G3:   r = g3_release(s->g3, box, slot); break;
    case K_NDS:  r = nds_release(&s->nds, box, slot); break;
    case K_GBANK: r = box12_clear(GBANK, box, slot); break;
    case K_NBANK: r = box45_clear(NBANK, box, slot); break;
    default:     r = box3_release(BANK, box, slot); break;
    }
    return r ? E_OTHER : E_OK;
}


static int count_bits(uint32_t m) { int c = 0; while (m) { c += m & 1; m >>= 1; } return c; }

/* the marked ones: released last slot first (a Gen 1-2 box closes up behind each) */
static int release_marked(side *s, uint32_t mk, int *kept)
{
    int n = 0;
    *kept = 0;
    for (int i = 29; i >= 0; i--) {
        if (!((mk >> i) & 1)) continue;
        if (release_one(s, s->box, i) == E_OK) n++; else (*kept)++;
    }
    return n;
}

/* the marked ones to the other game: its box, then the next ones with room, one
   at a time through move_one (so every rule and trade evolution applies) */
static int move_marked(int mode, side *src, side *dst, uint32_t mk, int *kept, side *l, side *rr, int focus)
{
    int moved = 0, home = dst->box, cur = src->cur, gone = 0, nb = nboxes(dst), full = 0;
    *kept = 0;
    if (!can_go(mode, src, dst)) return -1;
    for (int i = 0; i < nslots(src); i++) {
        if (!((mk >> i) & 1)) continue;
        int at = src->kind == K_GB ? i - gone : i;        /* a Gen 1-2 box closes up */
        int box = -1;
        for (int b = full; b < nb; b++) {            /* boxes before 'full' are known to be full */
            int bx = (home + b) % nb;
            if (src == dst && bx == src->box) { if (b == full) full++; continue; }
            if (dst->kind == K_BANK && bx == BOX3_GIFT_BOX) { if (b == full) full++; continue; }
            if (dst->kind == K_GB ? gb_box_count(&dst->gb, bx) < GB_BOX_SLOTS : first_free(dst, bx) >= 0) { box = bx; break; }
            if (b == full) full++;
        }
        if (box < 0) { (*kept)++; continue; }
        src->cur = at; dst->box = box;
        int e = move_one(mode, src, dst);
        dst->box = home;
        if (e) { (*kept)++; continue; }
        moved++; gone++;
        after_trade(mode, src, dst, l, rr, focus);
    }
    src->cur = cur;
    return moved;
}

static int confirm_release(const char *what, const char *count)
{
    ask_box(join(line1, "RELEASE ", what, count), "IT'S GONE FOR GOOD ONCE YOU SAVE.");
    return yes_no_from(1);                          /* NO is chosen to start with */
}

static void run_mons(int mode, side *l, side *r)
{
    int focus = 0, dirty = 0, warned = 0;
    int mark_box[2] = { l->box, r->box };
    multi = 0; marks[0] = marks[1] = 0;
    side *bank = r->kind == K_BANK ? r : l->kind == K_BANK ? l : 0;
    if (bank && gifts_waiting() && mode != M_TRANSFER) { bank->box = BOX3_GIFT_BOX; focus = bank == r; }
    cls();
    draw_mons(mode, l, r, focus);
    if (bank && bank->box == BOX3_GIFT_BOX) status("GIFTS ARE WAITING! A TO TAKE ONE");
    else box_status(mode);
    for (;;) {
        uint32_t p = pressed();
        if (!p) continue;
        KEY_SINCE(p, warned);
        const uint32_t keys = p;
        side *f = focus ? r : l, *o = focus ? l : r;
        int shown = 0;
        // a panel's marks belong to the box they were made in
        #define KEEP_MARKS() do { for (int s_ = 0; s_ < 2; s_++) { side *q = s_ ? r : l; \
            if (q->box != mark_box[s_]) { marks[s_] = 0; mark_box[s_] = q->box; } } } while (0)
        if (p & B_UP) f->cur = (f->cur + nslots(f) - 1) % nslots(f);
        if (p & B_DOWN) f->cur = (f->cur + 1) % nslots(f);
        if (p & (B_LEFT | B_RIGHT)) { focus ^= 1; f = focus ? r : l; o = focus ? l : r; }
        if (p & B_L) f->box = (f->box + nboxes(f) - 1) % nboxes(f);
        if (p & B_R) f->box = (f->box + 1) % nboxes(f);
        if (f->cur >= nslots(f)) f->cur = nslots(f) - 1;
        KEEP_MARKS();
        uint32_t *mk = &marks[focus];
        if (p & B_X) {
            view v; look(f, f->box, f->cur, &v);
            if (v.present) { run_summary(f); cls(); shown = 0; }
        }
        // ---- multiple selection: A marks, SELECT marks the box, Y acts, B stops
        if (multi) {
            if (p & B_A) { view v; look(f, f->box, f->cur, &v); if (v.present) *mk ^= 1u << f->cur; }
            if (p & B_SELECT) {
                uint32_t all = 0;
                for (int i = 0; i < nslots(f); i++) { view v; look(f, f->box, i, &v); if (v.present) all |= 1u << i; }
                *mk = (*mk & all) == all ? 0 : all;
            }
            if (p & B_B) { multi = 0; marks[0] = marks[1] = 0; }
            if (p & B_Y) {
                if (!*mk) multi = 0;
                else {
                    const char *const ITEMS[] = { mode == M_TRADE ? "TRADE THEM" : "MOVE THEM", "RELEASE THEM", "UNMARK ALL", "KEEP MARKING" };
                    char t[24]; scpy(t, "MARKED: "); int n = slen(t);
                    int c = count_bits(*mk); if (c >= 10) t[n++] = (char)('0' + c / 10); t[n++] = (char)('0' + c % 10); t[n] = 0;
                    int ch = menu_box(t, ITEMS, 4);
                    int kept = 0, done = -1;
                    if (ch == 0) done = move_marked(mode, f, o, *mk, &kept, l, r, focus);
                    if (ch == 1) {
                        char cnt[8]; int k = 0; if (c >= 10) cnt[k++] = (char)('0' + c / 10); cnt[k++] = (char)('0' + c % 10); cnt[k] = 0;
                        if (confirm_release(cnt, c == 1 ? " POKEMON?" : " POKEMON?")) done = release_marked(f, *mk, &kept);
                        else ch = 3;
                    }
                    if (ch == 2) *mk = 0;
                    if (ch == 0 || ch == 1) {
                        if (done > 0) dirty = 1;
                        *mk = 0; multi = 0;
                        draw_mons(mode, l, r, focus);
                        if (done == -1) show_error(E_TEXT[E_WAY]);
                        else {
                            char a[8], b[8], msg[48];
                            numstr((uint32_t)done, a); numstr((uint32_t)kept, b);
                            if (ch == 0) join(msg, mode == M_TRANSFER ? "SENT " : mode == M_TRADE ? "TRADED " : "MOVED ", a, 0);
                            else join(msg, "RELEASED ", a, 0);
                            if (kept) { int n = slen(msg); join(msg + n, ch == 0 ? "  STAYED " : "  KEPT ", b, ch == 0 ? "" : " (EGGS/GIFTS)"); }
                            status(msg);
                        }
                        shown = 1;
                    }
                }
            }
            p &= ~(uint32_t)(B_A | B_B | B_Y | B_SELECT);
        } else if (p & B_Y) multi = 1;
        // ---- one Pokemon: A opens its menu (MOVE first, so A A still moves)
        if (p & B_A) {
            view v; look(f, f->box, f->cur, &v);
            int ch = 0;
            if (v.present) {
                const char *const ITEMS[] = { mode == M_TRADE ? "TRADE" : "MOVE", "SUMMARY", "RELEASE", "CANCEL" };
                char nm[16]; scpy(nm, v.egg ? "EGG" : v.gift ? "GIFT EGG" : species_name(v.species));
                ch = menu_box(nm, ITEMS, 4);
                if (ch == 1) { run_summary(f); cls(); }
                if (ch == 2) {
                    if (v.egg || v.gift) { draw_mons(mode, l, r, focus); show_error(E_TEXT[v.gift ? E_GIFT_STAY : E_EGG_STAY]); }
                    else if (confirm_release(nm, "?")) {
                        int e = release_one(f, f->box, f->cur);
                        if (e == E_OK) dirty = 1;
                        draw_mons(mode, l, r, focus);
                        if (e) show_error(E_TEXT[e]); else status(join(line2, "BYE BYE, ", nm, "!"));
                    } else { draw_mons(mode, l, r, focus); box_status(mode); }
                    shown = 1;
                }
                if (ch == 3 || ch < 0) { draw_mons(mode, l, r, focus); box_status(mode); shown = 1; }
            }
            if (ch == 0) {
                int e = move_one(mode, f, o);
                if (e == E_OK) { dirty = 1; after_trade(mode, f, o, l, r, focus); }
                draw_mons(mode, l, r, focus);
                if (e) show_error(E_TEXT[e]); else status(mode == M_TRANSFER ? "SENT" : mode == M_TRADE ? "TRADED" : "MOVED");
                shown = 1;
            }
        }
        if (p & B_SELECT) {
            uint32_t left = 0;
            int trade = f->kind != K_BANK && o->kind != K_BANK && (f->gen == o->gen || (f->kind == K_GB && o->kind == K_GB));
            int n;
            if (f->kind == K_GBANK || o->kind == K_GBANK || f->kind == K_NBANK || o->kind == K_NBANK) {   /* one at a time, every rule */
                uint32_t all = 0; int kept = 0;
                for (int i = 0; i < nslots(f); i++) { view v; look(f, f->box, i, &v); if (v.present) all |= 1u << i; }
                n = move_marked(mode, f, o, all, &kept, l, r, focus);
                left = 0; for (int i = 0; i < kept; i++) left |= 1u << i;
            } else n = trade ? trade_box(mode, f, o, &left, l, r, focus) : move_box(mode, f, o, &left);
            draw_mons(mode, l, r, focus);
            if (n == -1) show_error(E_TEXT[E_WAY]);
            else if (n == -2) show_error(E_TEXT[E_GIFT]);
            else {
                if (n) dirty = 1;
                int c = 0; for (int i = 0; i < 30; i++) c += (left >> i) & 1;
                int tr = mode == M_TRADE;
                status(tr ? "TRADED      LEFT BEHIND" : "MOVED      LEFT BEHIND");
                putnum(ROWS - 1, tr ? 8 : 7, (uint32_t)n, attr(C_YELLOW, C_DBLUE));
                putnum(ROWS - 1, tr ? 25 : 24, (uint32_t)c, attr(C_YELLOW, C_DBLUE));
            }
            shown = 1;
        }
        if (p & B_START) {
            status("SAVING...");
            int e = save_both(l, r);
            if (e) save_failed(e);
            else { status("SAVED"); dirty = 0; dbg("saved\n"); }
            shown = 1;
        }
        if (p & B_B) {
            if (may_leave(dirty, &warned)) return;
            shown = 1;
        }
        if (!shown) {
            const uint32_t LOOKING = B_UP | B_DOWN | B_LEFT | B_RIGHT | B_L | B_R;
            if (keys & ~LOOKING) draw_mons(mode, l, r, focus); else draw_mons_as_read(mode, l, r, focus);
            if (bank && bank->box == BOX3_GIFT_BOX && gifts_waiting()) status("GIFTS: A TO TAKE ONE  L/R OTHER BOXES");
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
    int focus = 0, dirty = 0, warned = 0;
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
        KEY_SINCE(p, warned);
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
            if (may_leave(dirty, &warned)) return;
            pause(30);
        }
    }
}

/* ---------------------------------------------------------------- Mart */
/* a changed game, then the pool: a game that can't be written costs no Watts.
   *game_dirty is cleared once the game is written, so if only the Watts fail,
   START tries just them again. 1 if all is saved. */
static int save_with_watts(side *s, int *game_dirty)
{
    status("SAVING...");
    if (*game_dirty) {
        int e = write_side(s);
        if (e) { save_failed(e); return 0; }
        *game_dirty = 0;
    }
    if (save_watts()) { show_error_wait("GAME SAVED, WATTS NOT: START AGAIN"); return 0; }
    dbg("saved\n");
    return 1;
}
static void draw_watts(int r, int col)
{
    fill(r, col, 14, attr(C_WHITE, C_BG));
    put(r, col, "WATTS", attr(C_GREY, C_BG));
    putnum(r, col + 7, watts, attr(C_YELLOW, C_BG));
}

static uint32_t side_money(side *s) { return s->kind == K_GB ? money_gb(&s->gb) : s->kind == K_G3 ? money_g3(s->g3) : money_nds(&s->nds); }
static void set_side_money(side *s, uint32_t v)
{
    if (s->kind == K_GB) money_set_gb(&s->gb, v); else if (s->kind == K_G3) money_set_g3(s->g3, v); else money_set_nds(&s->nds, v);
}

/* how many, and yes or no: the number, or 0 */
static int ask_count(const char *name, uint32_t price, int max)
{
    int n = 1;
    char b[12];
    for (;;) {
        ask_box(join(line1, "BUY ", name, "?"), 0);
        put(30, 2, "HOW MANY", attr(C_GREY, C_DBLUE)); putnum(30, 12, (uint32_t)n, attr(C_YELLOW, C_DBLUE));
        put(31, 2, "COST", attr(C_GREY, C_DBLUE)); put(31, 12, join(line2, numstr(price * (uint32_t)n, b), " W", 0), attr(C_YELLOW, C_DBLUE));
        put(33, 2, "UP/DOWN 1  LEFT/RIGHT 10  A BUY  B NO", attr(C_GREY, C_DBLUE));
        uint32_t p;
        while (!(p = pressed())) ;
        if (p & B_UP) n++;
        if (p & B_DOWN) n--;
        if (p & B_RIGHT) n += 10;
        if (p & B_LEFT) n -= 10;
        if (n > max) n = max;
        if (n < 1) n = 1;
        if (p & B_A) return n;
        if (p & B_B) return 0;
    }
}

/* ---- the shop: one screen for every game it sells to ----
   Gen 1: Stadium's prizes. Gen 2: Pikachu 2's gifts, Stadium 2's prizes.
   Gens 3-5: the Mart's items; Gen 4 also Ranger's Manaphy Egg, and HeartGold and
   SoulSilver the Pokewalker's 27 routes. */
typedef struct {
    enum { S_ITEM, S_MON, S_GIFT, S_PRIZE, S_SURF } kind;
    const char *name, *more;            /* more: a TM's move, a Pokemon's gender */
    uint32_t price;
    int number;                         /* how many it has, or the level; -1 nothing */
    uint16_t item;
    const walker_mon *mon;
    const prize *prize;
} shop_row;

enum { P_MART, P_PIKACHU, P_PRIZE, P_ROUTE };                  /* what a page sells; a route is P_ROUTE + its number */
static int shop_pages(side *s) { return s->gen == 2 ? 2 : s->gen != 4 ? 1 : s->nds.game == NDS_HGSS ? 2 + WALKER_ROUTES : 2; }
static int shop_page(side *s, int page)
{
    if (s->gen == 1) return P_PRIZE;
    if (!page) return s->gen == 2 ? P_PIKACHU : P_MART;
    return page == 1 ? P_PRIZE : P_ROUTE + page - 2;
}
static int shop_rows(side *s, int what)
{
    int n;
    if (what >= P_ROUTE) return WALKER_MONS + WALKER_ITEMS;
    if (what == P_PIKACHU) return 11;
    if (what == P_PRIZE) { prize_list(s->gen, &n); return n + (s->gen == 1); }
    mart_list(s->gen, &n);
    return n;
}
static shop_row shop_get(side *s, int what, int i)
{
    shop_row r = { S_ITEM, "", "", 0, -1, 0, 0, 0 };
    uint16_t move = 0;
    if (what == P_PRIZE) {
        int n; const prize *z = prize_list(s->gen, &n);
        if (i == n) { r.kind = S_SURF; r.name = "SURF FOR YOUR PIKACHU"; r.price = PRIZE_SURF_WATTS; return r; }
        r.kind = S_PRIZE; r.prize = &z[i]; r.name = z[i].name; r.price = z[i].watts; r.number = z[i].level;
        return r;
    }
    if (what >= P_ROUTE && i < WALKER_MONS) {
        const walker_mon *m = &walker_get(what - P_ROUTE)->mons[i];
        r.kind = S_MON; r.mon = m; r.name = species_name(m->species); r.price = m->watts; r.number = m->level;
        if (m->gender < 2 && m->species != 29 && m->species != 32) r.more = m->gender ? "F" : "M";   /* the Nidorans' names say it */
        return r;
    }
    if (what == P_PIKACHU) {
        uint8_t it = 0;
        r.kind = S_GIFT; r.price = (uint32_t)mg_pikachu2_gift(i, &it); r.item = it;
    } else if (what >= P_ROUTE) {
        const walker_item *w = &walker_get(what - P_ROUTE)->items[i - WALKER_MONS];
        r.item = w->item; r.price = w->watts; move = w->move;
    } else {
        int n; const mart_item *m = &mart_list(s->gen, &n)[i];
        r.item = m->item; r.price = m->watts; move = m->move;
    }
    r.name = item_name(&s->items, r.item);
    if (move) r.more = move_name(move);
    if (r.kind == S_ITEM) r.number = mart_have(&s->items, r.item);
    return r;
}

/* the summary screen for a Pokemon not bought yet */
static void shop_summary(side *s, const shop_row *x)
{
    summary o; view v;
    int page = 0, a1 = 0, a2 = 0, fr = 70;
    const walker_mon *m = x->mon;
    const prize *z = x->prize;
    memset(&o, 0, sizeof o); memset(&v, 0, sizeof v);
    o.gen = s->gen; o.present = 1; o.met_level = o.ability = o.ball = o.version = o.language = o.ot_gender = -1;
    o.nature = s->gen >= 3 ? -2 : -1;
    for (int i = 0; i < 6; i++) o.stats[i] = o.ivs[i] = -1;
    o.tid = s->kind == K_GB ? 2000 : (uint16_t)save_ids(s);
    if (m) {
        walker_about(m->species, &a1, &a2, &fr);
        o.species = m->species; o.level = m->level; o.gender = m->gender; o.exp = m->exp;
        for (int i = 0; i < 4; i++) { o.moves[i] = m->moves[i]; o.pp[i] = o.ppmax[i] = m->pp[i]; }
        o.met_level = m->level;
    } else {
        o.species = z->species; o.level = z->level; o.item = z->item; o.exp = prize_exp(s->gen, z);
        o.gender = s->gen == 1 ? -1 : -2;
        for (int i = 0; i < 4; i++) { o.moves[i] = z->moves[i]; if (z->moves[i]) o.pp[i] = o.ppmax[i] = move_pp(s->gen, z->moves[i]); }
        if (s->gen == 4) { o.egg = 1; o.gender = 2; a1 = 93; fr = 10; o.fateful = 1; }
    }
    if (s->gen >= 3) { o.ability = a1; o.ball = 4; }
    o.friendship = s->gen == 1 ? -1 : fr;
    scpy(o.nick, o.egg ? "EGG" : species_name(o.species));
    scpy(o.ot, s->gen == 1 ? "STADIUM" : s->gen == 2 ? "Stadium" : "YOU");
    for_sale = 1; sale_ability2 = a2;
    for (;;) {
        draw_summary(s, page, &o, &v, 0);
        uint32_t k;
        while (!(k = pressed())) ;
        if (k & B_B) break;
        if (k & (B_LEFT | B_L)) page = (page + 2) % 3;
        if (k & (B_RIGHT | B_R)) page = (page + 1) % 3;
    }
    for_sale = 0;
    cls();
}

/* Surf for the first boxed Pikachu without it, or the next ones if that's refused */
static int shop_surf(side *s, uint32_t price)
{
    char b[12], title[24];
    int any = 0;
    for (int bx = 0; bx < s->gb.boxes; bx++) for (int k = 0; k < gb_box_count(&s->gb, bx); k++) {
        if (!prize_surf_ok(&s->gb, bx, k)) continue;
        gb_mon_info i; gb_box_info(&s->gb, bx, k, &i);
        const char *mv[4]; int at = -1;
        any = 1;
        nickname(s, bx, k); scpy(title, nick);
        ask_box(join(line1, "TEACH SURF TO ", title, "?"), join(line2, "LEVEL ", numstr(i.level, b), ""));
        put(29, 14, join(line2, "BOX ", numstr((uint32_t)bx + 1, b), ""), attr(C_GREY, C_DBLUE));
        if (!yes_no()) continue;
        for (int j = 3; j >= 0; j--) { mv[j] = move_name(i.moves[j]); if (!i.moves[j]) at = j; }
        if (at < 0) { at = menu_box("FORGET WHICH MOVE?", mv, 4); if (at < 0) return 0; }
        if (prize_surf(&s->gb, bx, k, at)) return 0;
        watts -= price;
        say(join(line1, title, " LEARNED SURF!", 0), 0, 0);
        return 1;
    }
    if (!any) say("NO PIKACHU IN THIS GAME'S BOXES", "THAT CAN LEARN IT.", "PUT YOURS IN A PC BOX FIRST.");
    return 0;
}

/* buys row r; 1 if the save changed */
static int shop_buy(side *s, const shop_row *r)
{
    char b[12];
    int can = (int)(watts / r->price);
    if (r->kind == S_ITEM) {
        int room = mart_room(&s->items, r->item), q;
        if (!mart_has_place(&s->items, r->item)) {
            show_error(mart_place(&s->items, r->item) == MART_CASE ? "THIS GAME HAS NO TM CASE YET" : "THIS GAME HAS NO BERRY POUCH YET");
            return 0;
        }
        if (!room) { show_error("NO ROOM FOR THAT ONE"); return 0; }
        if (!can) { show_error("NOT ENOUGH WATTS"); return 0; }
        q = ask_count(r->name, r->price, can < room ? can : room);
        if (!q || mart_give(&s->items, r->item, q)) return 0;
        watts -= (uint32_t)q * r->price;
        return 1;
    }
    if (r->kind == S_GIFT) {
        mg_state st; mg_state_of(&s->gb, &st);
        if (!st.unlocked) { show_error("UNLOCK MYSTERY GIFT FIRST (GOLDENROD)"); return 0; }
        if (st.waiting) { show_error("PICK UP THE WAITING GIFT FIRST"); return 0; }
    }
    if (!can) { show_error("NOT ENOUGH WATTS"); return 0; }
    ask_box(join(line1, "BUY ", r->name, "?"), join(line2, "IT COSTS ", numstr(r->price, b), " W."));
    if (!yes_no()) return 0;
    if (r->kind == S_SURF) return shop_surf(s, r->price);
    if (r->kind == S_GIFT) {
        mg_result g;
        if (mg_pikachu2(&s->gb, (int)r->price, &g) || g.code != MG_OK) { show_error("PIKACHU COULDN'T SEND IT"); return 0; }
        watts -= r->price;
        say("PIKACHU SENT A GIFT!", "IT'S WAITING AT THE POKEMON CENTER.", 0);
        return 1;
    }
    uint32_t d = today(), rnd = seed() ^ (IO_FRAMES << 9);
    int y = (int)(d >> 16), mo = (int)((d >> 8) & 0xFF), dy = (int)(d & 0xFF), bx = 0, sl = 0, e;
    if (r->kind == S_PRIZE) {
        e = s->kind == K_GB ? prize_give_gb(&s->gb, r->prize, rnd, &bx, &sl) : prize_give_egg(&s->nds, r->prize, rnd, lower_has(s->path, "pearl"), y, mo, dy, &bx, &sl);
        if (e) { show_error(e == PRIZE_FULL ? "EVERY BOX IS FULL" : "COULDN'T MAKE THAT ONE"); return 0; }
        watts -= r->price;
        if (s->gen == 2 && is_shiny(s, bx, sl)) say("* * *  A SHINY ONE!  * * *", 0, 0);
        say(join(line1, "YOU GOT ", r->name, "!"), join(line2, "IT'S IN BOX ", numstr((uint32_t)bx + 1, b), "."), 0);
        return 1;
    }
    e = walker_give(&s->nds, r->mon, rnd, y, mo, dy, &bx, &sl);
    if (e) { show_error(e == NDS_X_FULL ? "EVERY BOX IS FULL" : "COULDN'T MAKE THAT ONE"); return 0; }
    watts -= r->price;
    if (is_shiny(s, bx, sl)) say("* * *  A SHINY ONE!  * * *", 0, 0);
    say(join(line1, r->name, " CAME BACK FROM", 0), "THE POKEWALKER!", join(line2, "IT'S IN BOX ", numstr((uint32_t)bx + 1, b), "."));
    return 1;
}

static const char *shop_to(side *s, const shop_row *r)
{
    static const char *const TO[4] = { "TO THE ITEM PC", "TO THE BAG", "TO THE TM CASE", "TO THE BERRY POUCH" };
    return r->kind == S_MON || r->kind == S_PRIZE ? "TO THE BOX" : r->kind == S_SURF ? "TO A BOXED PIKACHU" : r->kind == S_GIFT ? "TO THE POKEMON CENTER" : TO[mart_place(&s->items, r->item)];
}

#define SHOP_ROWS 27
static void run_shop(side *s)
{
    int page = 0, cur = 0, top = 0, dirty = 0, warned = 0;
    const int pages = shop_pages(s);
    const char *const HELP = "A BUY   START SAVE   B BACK";
    status(HELP);
    for (;;) {
        const int what = shop_page(s, page), n = shop_rows(s, what);
        const walker_route *R = what >= P_ROUTE ? walker_get(what - P_ROUTE) : 0;
        const int locked = R && R->national && !walker_has_national(&s->nds);
        char b[12];
        if (cur >= n) cur = n - 1;
        if (cur < top) top = cur;
        if (cur >= top + SHOP_ROWS) top = cur - SHOP_ROWS + 1;
        const shop_row now = shop_get(s, what, cur);
        title_bar("MART");
        fill(1, 0, COLS, attr(C_WHITE, C_BG));
        fill(2, 0, COLS, attr(C_WHITE, C_BLUE));
        put(2, 1, s->name, attr(C_WHITE, C_BLUE));
        put(2, COLS - 1 - slen(shop_to(s, &now)), shop_to(s, &now), attr(C_WHITE, C_BLUE));
        fill(3, 0, COLS, attr(C_YELLOW, C_PANEL));
        const char *title = R ? R->name : what == P_PIKACHU ? "POKEMON PIKACHU 2 GS" : what == P_MART ? "MART" : s->gen == 1 ? "POKEMON STADIUM" : s->gen == 2 ? "POKEMON STADIUM 2" : "POKEMON RANGER";
        if (pages > 1) {
            put(3, 1, join(line1, "< ", title, " >"), attr(C_YELLOW, C_PANEL));
            char c[12];
            put(3, COLS - 1 - slen(join(line2, numstr((uint32_t)page + 1, b), "/", numstr((uint32_t)pages, c))), line2, attr(C_YELLOW, C_PANEL));
        } else put(3, 1, title, attr(C_YELLOW, C_PANEL));
        fill(4, 0, COLS, attr(C_WHITE, C_BG));
        draw_watts(4, 1);
        if (R && R->national) put(4, 21, "NATIONAL DEX ROUTE", attr(locked ? C_PINK : C_GREY, C_BG));
        fill(5, 0, COLS, attr(C_GREY, C_BG));
        put(5, 25, now.kind == S_MON || now.kind == S_PRIZE ? "LEVEL" : now.kind == S_ITEM ? "HAVE" : "", attr(C_GREY, C_BG)); put(5, 33, "PRICE", attr(C_GREY, C_BG));
        for (int i = 0; i < SHOP_ROWS + 1; i++) {
            int k = top + i, r = 6 + i;
            if (i >= SHOP_ROWS || k >= n) { fill(r, 0, COLS, attr(C_WHITE, C_BG)); continue; }
            const shop_row x = shop_get(s, what, k);
            uint16_t a = k == cur ? attr(C_BG, C_YELLOW) : attr(x.price > watts ? C_GREY : x.kind == S_MON || x.kind == S_PRIZE ? C_LBLUE : C_WHITE, C_PANEL);
            fill(r, 0, COLS, a);
            put(r, 1, x.name, a);
            put(r, 2 + slen(x.name), x.more, a);
            if (x.number >= 0) putnum(r, 25, (uint32_t)x.number, a);
            putnum(r, 33, x.price, a);
        }
        fill(34, 0, COLS, attr(C_GREY, C_BG));
        put(34, 1, pages > 1 ? "LEFT/RIGHT CHANGE PAGE   L/R SCROLL" : "UP/DOWN CHOOSE   L/R SCROLL", attr(C_GREY, C_BG));
        uint32_t p;
        while (!(p = pressed())) ;
        KEY_SINCE(p, warned);
        if (p & B_UP) cur = (cur + n - 1) % n;
        if (p & B_DOWN) cur = (cur + 1) % n;
        if (pages == 1 && (p & B_LEFT)) p |= B_L;
        if (pages == 1 && (p & B_RIGHT)) p |= B_R;
        if (p & B_L) cur = cur > SHOP_ROWS ? cur - SHOP_ROWS : 0;
        if (p & B_R) cur = cur + SHOP_ROWS < n ? cur + SHOP_ROWS : n - 1;
        if (pages > 1 && (p & B_LEFT)) { page = (page + pages - 1) % pages; cur = top = 0; }
        if (pages > 1 && (p & B_RIGHT)) { page = (page + 1) % pages; cur = top = 0; }
        if (p & B_A) {
            static const char *const WHAT[] = { "BUY", "SUMMARY", "CANCEL" };
            int ch = now.kind == S_MON || now.kind == S_PRIZE ? menu_box(now.name, WHAT, 3) : 0;
            if (ch == 1) shop_summary(s, &now);
            if (ch == 0 && locked) say("FAILURE: NATIONAL DEX REQUIRED", 0, 0);
            else if (ch == 0 && shop_buy(s, &now)) dirty = 1;
            status(dirty ? "START TO SAVE   B BACK" : HELP);
        }
        if (p & B_START) status(save_with_watts(s, &dirty) ? "SAVED" : "NOT SAVED: START AGAIN");
        if ((p & B_B) && may_leave(dirty || watts != watts_saved, &warned)) { watts = watts_saved; return; }
    }
}

/* a game's money into Watts */
static void run_mart_money(side *s)
{
    int dirty = 0, warned = 0, buy = 100;
    status("A BUY   START SAVE   B BACK");
    for (;;) {
        uint32_t money = side_money(s), max = money / MART_MONEY_PER_WATT;
        uint16_t w = attr(C_WHITE, C_BG), g = attr(C_GREY, C_BG), y = attr(C_YELLOW, C_BG);
        if (max > WATTS_MAX - watts) max = WATTS_MAX - watts;
        if (buy > (int)max) buy = (int)max;
        if (buy < 1) buy = 1;
        for (int r = 1; r < ROWS - 1; r++) fill(r, 0, COLS, w);
        title_bar("BUY WATTS");
        fill(3, 0, COLS, attr(C_WHITE, C_BLUE)); put(3, 1, s->name, attr(C_WHITE, C_BLUE));
        put(6, 4, "ITS MONEY", g); put(6, 20, "$", w); putnum(6, 21, money, w);
        put(8, 4, "YOUR WATTS", g); putnum(8, 21, watts, w);
        put(12, 4, "WATTS TO BUY", g); putnum(12, 21, (uint32_t)buy, y);
        put(14, 4, "COST", g); put(14, 20, "$", y); putnum(14, 21, (uint32_t)buy * MART_MONEY_PER_WATT, y);
        put(18, 4, "$10 BUYS 1 W.", g);
        put(21, 4, "UP/DOWN     10", g); put(22, 4, "LEFT/RIGHT  100", g); put(23, 4, "L/R         1000", g); put(24, 4, "SELECT      AS MANY AS IT CAN", g);
        uint32_t p;
        while (!(p = pressed())) ;
        KEY_SINCE(p, warned);
        int step = (p & B_UP) ? 10 : (p & B_DOWN) ? -10 : (p & B_RIGHT) ? 100 : (p & B_LEFT) ? -100 : (p & B_R) ? 1000 : (p & B_L) ? -1000 : 0;
        if (step) buy = step > 0 && buy == 1 ? step : buy + step;
        if (p & B_SELECT) buy = (int)max;
        if (p & B_A) {
            if (!max) show_error(watts >= WATTS_MAX ? "THE WATTS ARE FULL" : "NOT ENOUGH MONEY");
            else { set_side_money(s, money - (uint32_t)buy * MART_MONEY_PER_WATT); watts += (uint32_t)buy; dirty = 1; }
            status(dirty ? "START TO SAVE   B BACK" : "A BUY   START SAVE   B BACK");
        }
        if (p & B_START) status(save_with_watts(s, &dirty) ? "SAVED" : "NOT SAVED: START AGAIN");
        if ((p & B_B) && may_leave(dirty || watts != watts_saved, &warned)) { watts = watts_saved; return; }
    }
}

/* Watts earned elsewhere, typed in (or taken away, to put a slip right) */
static void run_mart_enter(void)
{
    static const uint32_t P10[6] = { 100000, 10000, 1000, 100, 10, 1 };
    uint32_t v = 0;
    int at = 3, minus = 0;
    status("A DONE   B BACK");
    for (;;) {
        uint16_t w = attr(C_WHITE, C_BG), g = attr(C_GREY, C_BG);
        for (int r = 1; r < ROWS - 1; r++) fill(r, 0, COLS, w);
        title_bar("EARNED WATTS");
        put(6, 4, "YOUR WATTS", g); putnum(6, 21, watts, w);
        put(11, 4, minus ? "TAKE AWAY" : "ADD", attr(minus ? C_PINK : C_MINT, C_BG));
        for (int i = 0; i < 6; i++) {
            char d[2] = { (char)('0' + v / P10[i] % 10), 0 };
            put(11, 21 + i * 2, d, i == at ? attr(C_BG, C_YELLOW) : w);
        }
        put(18, 4, "LEFT/RIGHT  DIGIT", g); put(19, 4, "UP/DOWN     CHANGE IT", g); put(20, 4, "X           ADD / TAKE AWAY", g);
        uint32_t p;
        while (!(p = pressed())) ;
        uint32_t d = v / P10[at] % 10;
        if (p & B_UP) v = d == 9 ? v - 9 * P10[at] : v + P10[at];
        if (p & B_DOWN) v = d == 0 ? v + 9 * P10[at] : v - P10[at];
        if (p & B_LEFT) at = (at + 5) % 6;
        if (p & B_RIGHT) at = (at + 1) % 6;
        if (p & B_X) minus ^= 1;
        if (p & B_B) return;
        if ((p & B_A) && v) {
            if (minus ? v > watts : v > WATTS_MAX - watts) { show_error(minus ? "YOU DON'T HAVE THAT MANY" : "THE MOST IT HOLDS IS 999999"); status("A DONE   B BACK"); continue; }
            uint32_t to = minus ? watts - v : watts + v;
            char b[12], c[12];
            ask_box(join(line1, minus ? "TAKE AWAY " : "ADD ", numstr(v, b), " W?"), join(line2, "THEN YOU HAVE ", numstr(to, c), " W."));
            if (!yes_no()) continue;
            watts = to;
            if (save_watts()) { watts = watts_saved; show_error_wait("THE WATTS COULDN'T BE SAVED"); continue; }
            dbg("saved\n");
            v = 0;
            status("SAVED   A DONE   B BACK");
        }
    }
}

/* ---------------------------------------------------------------- Mystery Gift */
static void gift_panel(side *s, int col, int carrie)
{
    uint16_t head = attr(C_WHITE, C_BLUE), w = attr(C_WHITE, C_BG), g = attr(C_GREY, C_BG), y = attr(C_YELLOW, C_BG);
    fill(3, col, 20, head);
    put(3, col + 1, carrie ? "CARRIE" : s->cart ? "CARTRIDGE" : s->name, head);
    if (carrie) {
        put(5, col + 1, "POKEMON STADIUM 2", w);
        put(7, col + 1, "EVERY GIFT IN HER", g);
        put(8, col + 1, "TABLE, NO LIMITS", g);
        return;
    }
    char nm[12]; gb_text(s->raw + 0x200B, 11, nm);
    put(5, col + 1, s->cart ? s->name : "", g);
    put(6, col + 1, "TRAINER", g); put(6, col + 9, nm, w);
    mg_state st; mg_state_of(&s->gb, &st);
    if (!st.unlocked) { put(8, col + 1, "NOT UNLOCKED YET", y); put(9, col + 1, "(CARRIE, GOLDENROD", g); put(10, col + 1, "DEPT. STORE 5F)", g); return; }
    put(8, col + 1, "GIFTS TODAY", g); putnum(8, col + 13, (uint32_t)st.today, w); put(8, col + 15, "/5", g);
    put(9, col + 1, "DECORATIONS", g); putnum(9, col + 13, (uint32_t)st.decos, w);
    put(11, col + 1, "WAITING AT THE", g);
    put(12, col + 1, "POKEMON CENTER:", g);
    putn(13, col + 1, st.waiting ? item_name(&s->items, st.waiting) : "NOTHING", 19, st.waiting ? y : w);
}

static const char *gift_refusal(int c)
{
    switch (c) {
    case MG_FIVE: return "ALREADY 5 GIFTS TODAY";
    case MG_ONCE: return "ALREADY ONE FROM THEM TODAY";
    case MG_WAITING: return "PICK UP THE WAITING GIFT FIRST";
    case MG_FRIEND: return "THE OTHER HAS A GIFT WAITING";
    }
    return "NOTHING";
}

/* one line per side: what it got */
static void gift_line(int row, const char *ab, side *s, const mg_result *g)
{
    char t[40];
    fill(row, 0, COLS, attr(C_WHITE, C_DBLUE)); fill(row + 1, 0, COLS, attr(C_WHITE, C_DBLUE));
    put(row, 2, join(t, ab, s->cart ? "CARTRIDGE" : s->name, 0), attr(C_YELLOW, C_DBLUE));
    if (g->code) { put(row + 1, 4, gift_refusal(g->code), attr(C_GREY, C_DBLUE)); return; }
    if (g->deco) join(t, mg_deco_name(g->id), " SENT HOME", 0);
    else join(t, item_name(&s->items, g->id), g->owned_already ? " (HAD THE DECORATION)" : "", 0);
    put(row + 1, 4, t, attr(C_WHITE, C_DBLUE));
}

static void run_gift(side *l, side *r, int carrie_l, int carrie_r)
{
    int dirty = 0, shown = 0, saved = 0, newday = 0, warned = 0;
    side *game = carrie_l ? r : l;
    uint32_t td = today();
    int ty = (int)(td >> 16), tm = (int)((td >> 8) & 0xFF), tdd = (int)(td & 0xFF);
    if (ty >= 2000 && tm >= 1 && tdd >= 1) {                  /* the games clear "today" only while played */
        if (!carrie_l && mg_new_day(&l->gb, ty, tm, tdd)) newday = 1;
        if (!carrie_r && mg_new_day(&r->gb, ty, tm, tdd)) newday = 1;
    }
    for (;;) {
        if (!shown) {
            cls();
            title_bar("MYSTERY GIFT");
            gift_panel(l, 0, carrie_l);
            gift_panel(r, 20, carrie_r);
            fill(34, 0, COLS, attr(C_GREY, C_BG));
            put(34, 1, "A GIFT  START SAVE  B BACK", attr(C_GREY, C_BG));
            status(saved ? "SAVED" : dirty ? "NOT SAVED YET" : newday ? "A NEW DAY: GIFT LIMITS RESET" : "READY");
            shown = 1; saved = 0; newday = 0;
        }
        uint32_t p = pressed();
        KEY_SINCE(p, warned);
        if (p & B_A) {
            mg_result a, b;
            uint32_t sd = seed() ^ (IO_FRAMES << 7);
            int e = 0;
            if (carrie_l || carrie_r) mg_carrie(&game->gb, sd, carrie_l ? &b : &a);
            else {
                e = mg_exchange(&l->gb, &r->gb, sd, &a, &b);
                if (!e && ty >= 2000) { mg_stamp(&l->gb, ty, tm, tdd); mg_stamp(&r->gb, ty, tm, tdd); }
            }
            cls();
            title_bar("MYSTERY GIFT");
            gift_panel(l, 0, carrie_l);
            gift_panel(r, 20, carrie_r);
            for (int k = 26; k < 34; k++) fill(k, 0, COLS, attr(C_WHITE, C_DBLUE));
            fill(26, 0, COLS, attr(C_YELLOW, C_DBLUE));
            if (e == MG_LOCKED) put(28, 2, carrie_l || carrie_r ? "UNLOCK MYSTERY GIFT FIRST (GOLDENROD)" : "BOTH NEED MYSTERY GIFT UNLOCKED", attr(C_WHITE, C_DBLUE));
            else {
                put(27, 2, carrie_l || carrie_r ? "A GIFT FROM CARRIE!" : "GIFTS EXCHANGED!", attr(C_YELLOW, C_DBLUE));
                if (!carrie_l) gift_line(29, "A: ", l, &a);
                if (!carrie_r) gift_line(carrie_l ? 29 : 31, "B: ", r, &b);
                if ((carrie_l || carrie_r) ? (carrie_l ? b.code : a.code) == MG_OK : (a.code == MG_OK || b.code == MG_OK)) dirty = 1;
            }
            fill(34, 0, COLS, attr(C_GREY, C_BG));
            put(34, 1, "A GIFT  START SAVE  B BACK", attr(C_GREY, C_BG));
            status(dirty ? "START TO SAVE" : "READY");
            continue;
        }
        if (p & B_START) {
            status("SAVING...");
            int e = carrie_l || carrie_r ? write_side(game) : save_both(l, r);
            if (e) save_failed(e); else { dirty = 0; saved = 1; dbg("saved\n"); }
            shown = 0;
        }
        if ((p & B_B) && may_leave(dirty, &warned)) return;
    }
}

/* ---------------------------------------------------------------- record mixing */
static void mix_cell(int row, int col, const char *s, int on) { put(row, col, s, attr(on ? C_MINT : C_GREY, C_BG)); }
static void run_mix(side *l, side *r)
{
    side *const s[2] = { l, r };
    static const char *const rows[10] = { "SECRET BASES", "TV SHOWS", "POKEMON NEWS", "DEWFORD TRENDS", "MAUVILLE MAN", "DAY CARE MAIL", "BATTLE TOWER", "LILYCOVE LADY", "APPRENTICES", "FRONTIER HALL" };
    const int both_e = l->g3->game == G3_E && r->g3->game == G3_E;
    mix_report m;
    int mixed = 0, dirty = 0, warned = 0;
    const char *st = "A MIX THEIR RECORDS   B BACK";
    for (;;) {
        cls();
        title_bar("RECORD MIXING");
        for (int i = 0; i < 2; i++) {
            put(3, i * 20 + 1, i ? "B:" : "A:", attr(C_YELLOW, C_BG));
            putn(3, i * 20 + 4, s[i]->cart ? "CARTRIDGE" : s[i]->name, 15, attr(C_WHITE, C_BG));
            if (s[i]->cart) put(4, i * 20 + 4, game_name(s[i]), attr(C_GREY, C_BG));
        }
        if (!mixed) {
            put(8, 2, "WHAT TWO PLAYERS SHARE AT THE", attr(C_WHITE, C_BG));
            put(9, 2, "RECORD CORNER, BOTH WAYS:", attr(C_WHITE, C_BG));
            for (int i = 0; i < (both_e ? 10 : 7); i++) put(12 + i, 4, rows[i], attr(C_LBLUE, C_BG));
            put(24, 2, "BOTH SAVES ARE BACKED UP FIRST.", attr(C_GREY, C_BG));
        } else {
            put(7, 23, "A", attr(C_YELLOW, C_BG)); put(7, 32, "B", attr(C_YELLOW, C_BG));
            for (int i = 0; i < (both_e ? 10 : 7); i++) put(9 + i * 2, 2, rows[i], attr(C_WHITE, C_BG));
            for (int k = 0; k < 2; k++) {
                const mix_side *q = &m.side[k];
                const uint8_t flags[7] = { q->trend, q->man, q->mail, q->tower, q->lady, q->apprentices, q->hall };
                const int c = 23 + k * 9;
                if (q->no_power) mix_cell(9, c, "NONE *", 0);
                else { putnum(9, c, q->bases, attr(C_WHITE, C_BG)); if (q->bases_new) { put(9, c + 3, "+", attr(C_MINT, C_BG)); putnum(9, c + 4, q->bases_new, attr(C_MINT, C_BG)); } }
                for (int i = 0; i < 2; i++) { int n = i ? q->news_new : q->shows_new; if (n) { put(11 + i * 2, c, "+", attr(C_MINT, C_BG)); putnum(11 + i * 2, c + 1, (uint32_t)n, attr(C_MINT, C_BG)); } else mix_cell(11 + i * 2, c, "SAME", 0); }
                for (int i = 0; i < (both_e ? 7 : 4); i++) mix_cell(15 + i * 2, c, flags[i] ? "NEW" : "SAME", flags[i]);
            }
            if (m.side[0].no_power || m.side[1].no_power) put(30, 2, "* NEEDS SECRET POWER FIRST", attr(C_GREY, C_BG));
            if (m.eon) put(31, 2, m.eon == 1 ? "A GAVE B AN EON TICKET" : "B GAVE A AN EON TICKET", attr(C_YELLOW, C_BG));
        }
        put(34, 1, mixed ? "A MIX AGAIN  START SAVE BOTH  B BACK" : "A MIX  B BACK", attr(C_GREY, C_BG));
        status(st);
        uint32_t p;
        while (!(p = pressed())) ;
        KEY_SINCE(p, warned);
        if (p & B_A) {
            status("MIXING...");
            mix_records(l->g3, r->g3, CHUNK, seed() ^ (IO_FRAMES << 7), &m);
            mixed = dirty = 1;
            st = "MIXED: START TO SAVE BOTH";
        }
        if (p & B_START) {
            if (!dirty) { st = "NOTHING TO SAVE"; continue; }
            status("SAVING...");
            int e = save_both(l, r);
            if (e) { save_failed(e); st = "NOT SAVED: START AGAIN"; }
            else { dirty = 0; st = "BOTH SAVED"; dbg("saved\n"); }
        }
        if ((p & B_B) && may_leave(dirty, &warned)) return;
    }
}

/* ---------------------------------------------------------------- e-Reader cards */
static void run_cards(side *s)
{
    static const char *const pages[8] = { "FREEZING RAY", "SEIZING POISON", "HIDDEN RUINS", "IRON DEFENSE", "CORDIAL BOND", "SOLID ARMOR", "FROM THE GAMES' BOXES", "BERRIES" };
    static const char *const berries[CARD_BERRIES][2] = {
        { "PUMKIN", "HELD: CURES FREEZING" }, { "DRASH", "HELD: CURES POISON" }, { "EGGANT", "HELD: CURES INFATUATION" },
        { "STRIB", "BIG HARVESTS. FOR POKEBLOCKS" }, { "CHILAN", "GROWS FAST. FOR POKEBLOCKS" }, { "NUTPEA", "FOR POKEBLOCKS" } };
    int page = 0, cur = 0, dirty = 0, warned = 0;
    const char *st = "A SEND IT  LEFT/RIGHT PAGE";
    card_unpack(CHUNK);
    for (;;) {
        const int berry = page == 7, first = page * 8, n = berry ? CARD_BERRIES : page == 6 ? CARD_TRAINERS - 48 : 8;
        const int in = berry ? card_berry_in(s->g3, CHUNK) : card_trainer_in(s->g3, CHUNK);
        char t[40];
        if (cur >= n) cur = n - 1;
        cls_keep();
        title_bar("E-READER");
        fill(2, 0, COLS, attr(C_WHITE, C_BLUE)); putn(2, 1, s->cart ? "CARTRIDGE" : s->name, 38, attr(C_WHITE, C_BLUE));
        put(4, 2, pages[page], attr(C_YELLOW, C_BG));
        putnum(4, 34, (uint32_t)page + 1, attr(C_GREY, C_BG)); put(4, 35, "/8", attr(C_GREY, C_BG));
        for (int i = 0; i < n; i++) {
            const int row = 6 + i * 3;
            const uint16_t a = i == cur ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_PANEL);
            fill(row, 0, COLS, a);
            if (berry) { put(row, 2, join(t, berries[i][0], " BERRY", 0), a); put(row + 1, 2, berries[i][1], attr(C_LBLUE, C_BG)); }
            else {
                card_info c;
                int col = 2;
                card_about(card_trainer(CHUNK, first + i), &c);
                put(row, 2, c.name, a);
                put(row, 14, "LV.", a); putnum(row, 17, c.level[0], a);
                for (int k = 0; k < 3; k++) { const char *nm = species_name(c.species[k]); put(row + 1, col, nm, attr(C_LBLUE, C_BG)); col += slen(nm) + 2; }
            }
            if (in == (berry ? i : first + i)) put(row, 31, "IN SAVE", i == cur ? a : attr(C_MINT, C_PANEL));
        }
        if (berry) {
            put(25, 2, card_berry_waits(s->g3) ? "NORMAN HAS IT, IN PETALBURG GYM." : "NORMAN GIVES IT, IN PETALBURG GYM,", attr(C_GREY, C_BG));
            if (!card_berry_waits(s->g3)) put(26, 2, "IF YOU HAVE NO E-READER BERRY YET.", attr(C_GREY, C_BG));
            put(28, 2, "A SAVE HOLDS ONE KIND: EVERY E-READER", attr(C_GREY, C_BG));
            put(29, 2, "BERRY IN IT BECOMES THE NEWEST KIND.", attr(C_GREY, C_BG));
        } else put(31, 2, "WAITS IN MOSSDEEP'S GAME CORNER", attr(C_GREY, C_BG));
        if (in == -2) put(32, 2, "ANOTHER CARD IS IN THIS SAVE", attr(C_YELLOW, C_BG));
        put(34, 1, "A SEND LEFT/RIGHT PAGE START SAVE", attr(C_GREY, C_BG));
        status(st);
        uint32_t p;
        while (!(p = pressed())) ;
        KEY_SINCE(p, warned);
        if (p & B_UP) cur = (cur + n - 1) % n;
        if (p & B_DOWN) cur = (cur + 1) % n;
        if (p & (B_LEFT | B_RIGHT)) { page = (page + (p & B_LEFT ? 7 : 1)) % 8; cur = 0; }
        if (p & B_A) {
            if (in == (berry ? cur : first + cur)) { st = berry && !card_berry_waits(s->g3) ? "THIS SAVE ALREADY HAS THAT BERRY" : "ALREADY WAITING IN THIS SAVE"; continue; }
            if (in != -1) {
                ask_box(berry ? "REPLACE THE BERRY IN THIS SAVE?" : "ONE TRAINER CAN WAIT AT A TIME.", berry ? "THE ONES IN THE BAG CHANGE TOO." : "REPLACE THE ONE THERE NOW?");
                if (!yes_no()) continue;
            }
            if (berry) card_send_berry(s->g3, card_berry(CHUNK, cur)); else card_send_trainer(s->g3, card_trainer(CHUNK, first + cur));
            dirty = 1; st = "SENT: START TO SAVE";
        }
        if (p & B_START) {
            if (!dirty) { st = "NOTHING TO SAVE"; continue; }
            status("SAVING...");
            int e = write_side(s);
            card_unpack(CHUNK);                 /* saving used that room */
            if (e) { save_failed(e); st = "NOT SAVED: START AGAIN"; }
            else { dirty = 0; st = "SAVED"; dbg("saved\n"); }
        }
        if ((p & B_B) && may_leave(dirty, &warned)) return;
    }
}

/* ---------------------------------------------------------------- menus */
static int menu(void)
{
    static const char *const items[8] = { "TRADE", "TRANSFER", "ITEM PC", "BOX", "EVENT TICKETS", "E-READER", "MART", "MYSTERY GIFT & RECORDS" };
    static const char *const help[8] = {
        "TWO GAMES OF ONE GENERATION", "GEN 1-2, GEN 3 TO 4, GEN 4 TO 5",
        "ITEMS BETWEEN TWO GAMES", "A GAME AND ITS GENERATION'S BOX",
        "ADD A GAME'S EVENT TICKETS TO ITS SAVE",
        "BATTLE-E CARDS FOR RUBY AND SAPPHIRE",
        "SPEND WATTS, GENS 1 TO 5",
        "TWO GEN 2 GAMES, OR TWO OF R/S/EMERALD" };
    static int cur = 0;
    for (;;) {
        cls();
        title_bar(0);
        put(3, 10, "SELECT A MODE", attr(C_YELLOW, C_BG));
        for (int i = 0; i < 8; i++) {
            uint16_t a = i == cur ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_BG);
            fill(6 + i * 3, 8, 26, a);
            put(6 + i * 3, 10, items[i], a);
            if (i == M_BOX && gifts_waiting()) put(6 + i * 3, 21, "GIFT!", i == cur ? attr(C_RED, C_YELLOW) : attr(C_PINK, C_BG));
        }
        put(29, 20 - slen(help[cur]) / 2, help[cur], attr(C_LBLUE, C_BG));
        put(31, 6, "GENERATIONS 1 TO 5", attr(C_GREY, C_BG));
        if (files[F_WATTS].state == BANK_OK) draw_watts(33, 6);
        status("UP/DOWN CHOOSE   A START");
        for (;;) {
            uint32_t p = pressed();
            if (p & B_UP) { cur = (cur + 7) % 8; break; }
            if (p & B_DOWN) { cur = (cur + 1) % 8; break; }
            if (p & B_A) return cur;
        }
    }
}

/* shows the ROM picked for slot; returns 0 to use it, 2 for the Box, 1 for back */
/* Mystery Gift's SELECT: 1 the cartridge, or Carrie if the slot is empty;
   2 Carrie (the cartridge is taken); 3 the cartridge only (Carrie is taken) */
static int mg_select;
static int ask_cart(int slot, const char *which, int allow_box, int allow_cart)
{
    int shown = -1;
    cls();
    title_bar(0);
    put(8, 4, "CHOOSE ", attr(C_WHITE, C_BG));
    put(8, 11, which, attr(C_YELLOW, C_BG));
    put(16, 4, "TO CHANGE IT, OPEN THE POCKET MENU", attr(C_GREY, C_BG));
    put(17, 4, "AND PICK A ROM. THE LAB FINDS ITS", attr(C_GREY, C_BG));
    put(18, 4, "SAVE BY ITSELF.", attr(C_GREY, C_BG));
    if (mg_select == 1) {
        put(21, 4, "OR PRESS SELECT FOR THE CARTRIDGE", attr(C_GREY, C_BG));
        put(22, 4, "IN THE SLOT, OR FOR CARRIE IF THE", attr(C_GREY, C_BG));
        put(23, 4, "SLOT IS EMPTY.", attr(C_GREY, C_BG));
    } else if (mg_select == 2) {
        put(21, 4, "OR PRESS SELECT FOR CARRIE", attr(C_GREY, C_BG));
        put(22, 4, "(STADIUM 2).", attr(C_GREY, C_BG));
    } else if (allow_cart) {
        put(21, 4, mg_select == 3 ? "OR PRESS SELECT FOR THE GEN 2" : "OR PRESS SELECT FOR THE GEN 1-3", attr(C_GREY, C_BG));
        put(22, 4, "CARTRIDGE IN THE POCKET'S SLOT.", attr(C_GREY, C_BG));
    }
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
        if ((p & B_SELECT) && (allow_cart || mg_select == 2)) return 3;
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
    case 7: return "THE CARTRIDGE'S SAVE ISN'T VALID";
    case 8: return "THE BOX FILE COULDN'T BE OPENED";
    }
    if (e >= 100) return cart_error(e - 100);
    return "COULDN'T READ THE SAVE";
}

/* why a save couldn't be opened: the path tried and the Pocket's answer */
static void hex4(char *o, uint32_t v)
{
    for (int i = 0; i < 4; i++) { int d = (v >> (12 - 4 * i)) & 15; o[i] = (char)(d < 10 ? '0' + d : 'A' + d - 10); }
    o[4] = 0;
}
/* what the Pocket read of an open request: "READ 66 WORDS, LAST 1104" */
static void watch_text(char *o)
{
    char n[12], h[5];
    unsigned c = open_watch >> 16; int k = 0;
    char t[8]; int m = 0; do { t[m++] = (char)('0' + c % 10); c /= 10; } while (c);
    while (m) n[k++] = t[--m]; n[k] = 0;
    hex4(h, open_watch & 0xFFFF);
    const char *parts[] = { "IT READ ", n, " WORDS, LAST ", h };
    int j = 0;
    for (int i = 0; i < 4; i++) for (const char *q = parts[i]; *q; q++) o[j++] = *q;
    o[j] = 0;
}

/* the path as the Pocket got it (first 40 bytes; '.' for a byte that isn't a letter) and its first word in hex */
static void got_lines(char *a, char *b)
{
    int j = 0;
    for (int w = 0; w < 10 && j < 38; w++) {
        uint32_t v = ((const volatile uint32_t *)open_cap)[w];
        for (int k = 3; k >= 0 && j < 38; k--) {
            char c = (char)(v >> (8 * k));
            if (c == 0) goto done;
            a[j++] = c >= 32 && c < 127 ? c : '.';
        }
    }
done:
    a[j] = 0;
    uint32_t v = ((const volatile uint32_t *)open_cap)[0];
    const char *h = "FIRST WORD ";
    int n = 0;
    for (; h[n]; n++) b[n] = h[n];
    hex4(b + n, v >> 16); hex4(b + n + 4, v & 0xFFFF);
}

static void show_load_error(int e, const char *path)
{
    static const char *const ANSWER[8] = { "OK", "CREATED", "BAD SLOT", "NOT FOUND", "MALFORMED PATH",
                                           "FAILED", "?", "NO ANSWER" };
    for (int r = 22; r < 34; r++) fill(r, 0, COLS, attr(C_WHITE, C_DBLUE));
    fill(22, 0, COLS, attr(C_YELLOW, C_DBLUE));
    put(23, 2, load_error(e), attr(C_YELLOW, C_DBLUE));
    if (path[0]) {
        put(25, 2, e == 2 ? "THE ROM IS AT:" : "LOOKED FOR:", attr(C_GREY, C_DBLUE));
        int n = slen(path);
        for (int line = 0; line < 4 && line * 38 < n; line++) {
            char buf[40]; int k = 0;
            for (int i = line * 38; i < n && k < 38; i++) buf[k++] = path[i];
            buf[k] = 0;
            put(26 + line, 1, buf, attr(C_WHITE, C_DBLUE));
        }
    }
    char num[4] = { (char)('0' + (last_answer & 7)), 0 };
    put(31, 2, "POCKET'S ANSWER:", attr(C_GREY, C_DBLUE));
    put(31, 19, num, attr(C_YELLOW, C_DBLUE));
    put(31, 21, ANSWER[last_answer & 7], attr(C_YELLOW, C_DBLUE));
    if ((e == 3 || e == 8) && last_answer) {
        char w[40]; watch_text(w); put(32, 2, w, attr(C_GREY, C_DBLUE));
        if (open_cap) {
            char g[40], h[24]; got_lines(g, h);
            put(29, 2, "IT GOT:", attr(C_GREY, C_DBLUE)); put(29, 10, h, attr(C_GREY, C_DBLUE));
            put(30, 1, g, attr(C_MINT, C_DBLUE));
        }
    }
    put(33, 36, "A>", attr(C_YELLOW, C_DBLUE));
    for (;;) { uint32_t p = pressed(); if (p & (B_A | B_B)) break; }
}

static int pick(side *s, int cart, int save, uint8_t *raw, char *path, g3_save *g3, const char *which,
                int allow_box, int allow_cart)
{
    for (;;) {
        int c = ask_cart(cart, which, allow_box, allow_cart);
        if (c == 1) return 1;
        if (c == 2) { use_bank(s); return 0; }    /* which Box is decided by the other game */
        if (c == 3 && mg_select == 2) return 4;  /* Carrie */
        status(c == 3 ? "READING THE CARTRIDGE..." : "READING THE SAVE...");
        int e = c == 3 ? load_cart(s, save, raw, path, g3) : load_side(s, cart, save, raw, path, g3);
        if (!e) return 0;
        if (c == 3 && mg_select == 1 && e == 100 + CART_E_EMPTY) return 4;   /* no cartridge: Carrie */
        if (c != 3 && e >= 1 && e <= 3) show_load_error(e, path);
        else show_error(load_error(e));
    }
}

static void swap(side **a, side **b) { side *t = *a; *a = *b; *b = t; }

/* "BOX NOT OPENED: 4, IT READ 66 WORDS, LAST 1104" (the Pocket's answer and reads) */
static void show_load_error(int e, const char *path);
static const char *box_fail_text(void)
{
    last_answer = open_result;
    show_load_error(8, BKPATH);
    return "THE BOX FILE COULDN'T BE OPENED";
}

/* the Box side made the Box of a generation (1-3); a reason if it can't be */
static const char *box_for(side *b, int gen)
{
    if (gen >= 4) {
        status("OPENING THE BOX...");
        if (open_nbank(gen) != BANK_OK)
            return files[F_BOX45].state == BANK_DAMAGED ? "THAT BOX FILE IS DAMAGED: NOT USED" : box_fail_text();
        memset(b, 0, sizeof *b);
        b->kind = K_NBANK; b->gen = gen; b->name = gen == 4 ? "GEN 4 BOX" : "GEN 5 BOX";
        gbank_in_use = 2;
        return 0;
    }
    if (gen == 3) {
        gbank_in_use = 0;
        if (files[F_BOX3].state != BANK_OK) return files[F_BOX3].state == BANK_DAMAGED ? "THE BOX FILE IS DAMAGED: NOT USED" : box_fail_text();
        use_bank(b);
        return 0;
    }
    status("OPENING THE BOX...");
    if (open_gbank(gen) != BANK_OK)
        return files[F_BOX12].state == BANK_DAMAGED ? "THAT BOX FILE IS DAMAGED: NOT USED" : box_fail_text();
    memset(b, 0, sizeof *b);
    b->kind = K_GBANK; b->gen = gen; b->name = gen == 1 ? "GEN 1 BOX" : "GEN 2 BOX";
    gbank_in_use = 1;
    return 0;
}

/* the event tickets of one game: what its save has, and A to add one */
static void run_tickets(side *s)
{
    ticket_save ts = { s->kind == K_GB ? &s->gb : 0, s->kind == K_G3 ? s->g3 : 0, s->kind == K_NDS ? &s->nds : 0 };
    int n = ticket_count(&ts), cur = 0, dirty = 0, warned = 0;
    status("A ADD IT   START SAVE   B BACK");
    for (;;) {
        cls_keep();
        title_bar("EVENT TICKETS");
        fill(2, 0, COLS, attr(C_WHITE, C_BLUE)); put(2, 1, s->name, attr(C_WHITE, C_BLUE));
        put(5, 2, "TICKET", attr(C_GREY, C_BG)); put(5, 24, "STATUS", attr(C_GREY, C_BG));
        for (int i = 0; i < n; i++) {
            const ticket *k = ticket_get(&ts, i);
            int st = ticket_state(&ts, k), r = 7 + i * 3;
            uint16_t a = i == cur ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_PANEL);
            fill(r, 0, COLS, a);
            put(r, 2, k->name, a);
            put(r, 24, st == TICKET_YES ? "IN SAVE" : st == TICKET_ITEM_ONLY ? "NOT ACTIVE" : "NOT IN SAVE", i == cur ? a : attr(st == TICKET_YES ? C_MINT : st ? C_YELLOW : C_GREY, C_PANEL));
            put(r + 1, 2, k->where, attr(C_LBLUE, C_BG));
        }
        put(34, 1, "UP/DOWN CHOOSE", attr(C_GREY, C_BG));
        uint32_t p;
        while (!(p = pressed())) ;
        KEY_SINCE(p, warned);
        if (p & B_UP) cur = (cur + n - 1) % n;
        if (p & B_DOWN) cur = (cur + 1) % n;
        if (p & B_A) {
            const ticket *k = ticket_get(&ts, cur);
            if (ticket_state(&ts, k) == TICKET_YES) status("THIS SAVE ALREADY HAS IT");
            else if (ticket_add(&ts, k)) status("NO ROOM IN THE KEY ITEMS POCKET");
            else { dirty = 1; status("ADDED: START TO SAVE"); }
        }
        if (p & B_START) {
            if (!dirty) { status("NOTHING TO SAVE"); continue; }
            status("SAVING...");
            int e = write_side(s);
            if (e) { save_failed(e); status("NOT SAVED: START AGAIN"); }
            else { dirty = 0; status("SAVED"); dbg("saved\n"); }
        }
        if (p & B_B) {
            if (may_leave(dirty, &warned)) return;
        }
    }
}

/* the Mart's own menu: what to do, then the game it's for */
static void run_mart(void)
{
    static const char *const items[3] = { "SHOP", "ADD EARNED WATTS", "BUY WATTS WITH MONEY" };
    static const char *const help[3] = { "FOR ANY GEN 1 TO 5 GAME", "TYPE IN WATTS YOU'VE EARNED", "FROM ANY GAME, GENS 1 TO 5: $10 A WATT" };
    int cur = 0;
    side *s = &SA;
    for (;;) {
        cls();
        title_bar("MART");
        draw_watts(5, 12);
        for (int i = 0; i < 3; i++) {
            uint16_t a = i == cur ? attr(C_BG, C_YELLOW) : attr(C_WHITE, C_BG);
            fill(10 + i * 3, 8, 24, a);
            put(10 + i * 3, 10, items[i], a);
        }
        put(21, 20 - slen(help[cur]) / 2, help[cur], attr(C_LBLUE, C_BG));
        put(25, 4, "ONE POOL FOR EVERY GENERATION.", attr(C_GREY, C_BG));
        status("UP/DOWN CHOOSE   A START   B BACK");
        uint32_t p;
        while (!(p = pressed())) ;
        if (p & B_UP) cur = (cur + 2) % 3;
        if (p & B_DOWN) cur = (cur + 1) % 3;
        if (p & B_B) return;
        if (!(p & B_A)) continue;
        if (cur == 1) { run_mart_enter(); continue; }
        if (pick(s, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, cur ? "A GAME TO PAY" : "A GAME TO SHOP FOR", 0, 1)) continue;
        dbg("loaded\n");
        cls();
        if (cur) run_mart_money(s); else run_shop(s);
    }
}

static const char *watts_problem(void)
{
    return files[F_WATTS].state == BANK_DAMAGED ? "THE WATTS FILE IS DAMAGED: NOT USED" : "THE WATTS FILE COULDN'T BE OPENED";
}

int main(void)
{
    dbg("lab up\n");
    /* the Box bank: the Lab's own save (slot 2), or a new one */
    open_bank();
    if (files[F_BOX3].state != BANK_OK) box3_init(BANK);     /* shown, never written */
    open_watts();
    for (;;) {
        int mode = menu();
        side *l = &SA, *r = &SB;
        if (mode == M_BOX) {
            if (pick(l, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, "A GAME FOR THE BOX", 0, 1)) continue;
            use_bank(r);
            { const char *why = box_for(r, l->gen); if (why) { show_error_wait(why); continue; } }
            dbg("loaded\n");
            run_mons(mode, l, r);
            continue;
        }
        if (mode == M_TICKET) {
            if (pick(l, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, "A GAME FOR THE TICKET", 0, 1)) continue;
            ticket_save ts = { l->kind == K_GB ? &l->gb : 0, l->kind == K_G3 ? l->g3 : 0, l->kind == K_NDS ? &l->nds : 0 };
            if (!ticket_count(&ts)) { show_error("THAT GAME HAD NO EVENT TICKETS"); continue; }
            dbg("loaded\n");
            cls();
            run_tickets(l);
            continue;
        }
        if (mode == M_CARD) {
            if (pick(l, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, "RUBY OR SAPPHIRE", 0, 1)) continue;
            if (l->kind != K_G3 || l->g3->game != G3_RS) { show_error("THE CARDS ARE RUBY/SAPPHIRE ONLY"); continue; }
            dbg("loaded\n");
            cls();
            run_cards(l);
            continue;
        }
        if (mode == M_MART) {
            if (files[F_WATTS].state != BANK_OK) { show_error_wait(watts_problem()); continue; }
            run_mart();
            continue;
        }
        if (mode == M_GIFT) {
            int cl = 0, cr = 0, e;
            mg_select = 1;
            e = pick(l, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, "GAME A", 0, 1);
            if (e == 1) { mg_select = 0; continue; }
            if (e == 4) { cl = 1; memset(l, 0, sizeof *l); l->name = "CARRIE"; l->gen = 2; }
            mg_select = cl ? 3 : l->cart ? 2 : 1;
            e = pick(r, SLOT_CART_B, SLOT_SAVE_B, SAVE_B, PATH_B, G3S_B, "GAME B", 0, !l->cart);
            mg_select = 0;
            if (e == 1) continue;
            if (e == 4) { if (cl) { show_error("CARRIE NEEDS A GAME TO GIFT"); continue; } cr = 1; memset(r, 0, sizeof *r); r->name = "CARRIE"; r->gen = 2; }
            if (!cl && !cr && l->kind == K_G3 && r->kind == K_G3) {
                if (l->g3->game == G3_FRLG || r->g3->game == G3_FRLG) { show_error("FIRERED/LEAFGREEN CAN'T MIX RECORDS"); continue; }
                if (!l->cart && !r->cart && seq(PATH_A, PATH_B)) { show_error("PICK TWO DIFFERENT GAMES"); continue; }
                dbg("loaded\n");
                run_mix(l, r);
                continue;
            }
            if ((!cl && (l->kind != K_GB || l->gen != 2)) || (!cr && (r->kind != K_GB || r->gen != 2))) { show_error("TWO OF GOLD/SILVER/CRYSTAL OR R/S/E"); continue; }
            if (!cl && !cr && !l->cart && !r->cart && seq(PATH_A, PATH_B)) { show_error("PICK TWO DIFFERENT GAMES"); continue; }
            dbg("loaded\n");
            run_gift(l, r, cl, cr);
            continue;
        }
        int boxok = mode != M_PC;
        if (pick(l, SLOT_CART_A, SLOT_SAVE_A, SAVE_A, PATH_A, G3S_A, "CARTRIDGE A", boxok, 1)) continue;
        if (pick(r, SLOT_CART_B, SLOT_SAVE_B, SAVE_B, PATH_B, G3S_B, "CARTRIDGE B", boxok && l->kind != K_BANK, !l->cart)) continue;
        if (l->kind == K_BANK || r->kind == K_BANK) {             /* which Box: the other game's generation */
            side *b = l->kind == K_BANK ? l : r, *g = l->kind == K_BANK ? r : l;
            int want = g->gen;
            if (mode == M_TRANSFER) want = g->gen == 5 ? 4 : g->gen == 4 ? 3 : g->gen == 3 ? 4 : g->gen == 2 ? 1 : 2;
            const char *why = want ? box_for(b, want) : "THAT TRANSFER HAS NO BOX";
            if (why) { show_error_wait(why); continue; }
        } else gbank_in_use = 0;
        if (l->kind < K_BANK && r->kind < K_BANK && seq(PATH_A, PATH_B)) { show_error("PICK TWO DIFFERENT GAMES"); continue; }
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
