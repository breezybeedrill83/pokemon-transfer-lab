/* cart.c - Gen 1-3 Pokemon cartridges through the Pocket's slot.
 *
 * cart_bus.sv does one bus access at a time with the timing held in hardware;
 * this file does the rest: Game Boy MBC registers (MBC1, MBC3, MBC5) and the
 * 128 KiB GBA Flash chips Pokemon Ruby, Sapphire, Emerald, FireRed and
 * LeafGreen use (Macronix MX29L010, ID C2 09; Sanyo LE26FV10N1TS, ID 62 13).
 *
 * Order of probing (CartTools, docs/HARDWARE-NOTES: a GB read can't fight a
 * GBA cartridge; a GBA read can fight a GB one): Game Boy first, and GBA only
 * when the Game Boy read gave nothing but 0x00 or 0xFF.
 *
 * Writing: the save is read again first and must equal what was loaded (the
 * cartridge wasn't changed in between). Game Boy SRAM is written byte by byte
 * where it differs, Flash a 4 KiB sector at a time (erase, program, check).
 * The Gen 3 library writes a whole new save into the slot the game isn't
 * using, so the save the game would load stays whole until the new one is.
 */
#include "cart.h"
#include "hw.h"

#define IO_CMODE  IO(0x40)
#define IO_CADDR  IO(0x44)
#define IO_CDATA  IO(0x48)
#define IO_CCMD   IO(0x4C)
#define IO_CSTAT  IO(0x50)

enum { C_GB_RD = 1, C_GB_WR = 2, C_ROM_RD = 3, C_SAVE_RD = 4, C_SAVE_WR = 5 };

static int bus_err;

static uint32_t access(int cmd, uint32_t a, uint8_t d)
{
    IO_CADDR = a; IO_CDATA = d; IO_CCMD = (uint32_t)cmd;
    uint32_t s;
    while ((s = IO_CSTAT) & 1) ;
    if (s & 2) bus_err = 1;                    /* the hardware refused it */
    return IO_CDATA;
}
static uint8_t  gb_rd(uint16_t a)             { return (uint8_t)access(C_GB_RD, a, 0); }
static void     gb_wr(uint16_t a, uint8_t v)  { access(C_GB_WR, a, v); }
static uint16_t rom_rd(uint32_t byte)         { return (uint16_t)access(C_ROM_RD, byte >> 1, 0); }
static uint8_t  fl_rd(uint16_t a)             { return (uint8_t)access(C_SAVE_RD, a, 0); }
static void     fl_wr(uint16_t a, uint8_t v)  { access(C_SAVE_WR, a, v); }

static int set_mode(int m)
{
    IO_CMODE = 0;
    if (m) IO_CMODE = (uint32_t)m;
    for (volatile int i = 0; i < 2000; i++) ;  /* let /RES rise */
    return (int)((IO_CSTAT >> 2) & 3) == m;
}
void cart_off(void) { IO_CMODE = 0; }

static int starts(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }

/* ---------------------------------------------------------------- Game Boy */
static int gb_is_mbc1(uint8_t t) { return t >= 1 && t <= 3; }
static int gb_is_mbc3(uint8_t t) { return t >= 0x0F && t <= 0x13; }
static int gb_is_mbc5(uint8_t t) { return t >= 0x19 && t <= 0x1E; }

static void gb_ram(int on, int bank, uint8_t type)
{
    if (on && gb_is_mbc1(type)) gb_wr(0x6000, 1);     /* MBC1: RAM banking mode */
    gb_wr(0x4000, (uint8_t)bank);                     /* never 8-C: MBC3 clock registers */
    gb_wr(0x0000, on ? 0x0A : 0x00);
    if (!on && gb_is_mbc1(type)) gb_wr(0x6000, 0);
}

static int gb_probe(cart_info *ci, int *blank)
{
    uint8_t h[0x50];
    int ff = 0, zero = 0;
    for (int i = 0; i < 0x50; i++) {
        h[i] = gb_rd((uint16_t)(0x100 + i));
        ff += h[i] == 0xFF; zero += h[i] == 0x00;
    }
    *blank = ff == 0x50 || zero == 0x50;
    uint8_t x = 0;
    for (int i = 0x34; i <= 0x4C; i++) x = (uint8_t)(x - h[i] - 1);
    if (*blank || x != h[0x4D]) return CART_E_UNKNOWN;
    ci->kind = CART_GB;
    int n = 0;
    for (int i = 0x34; i < 0x44 && h[i] >= 0x20 && h[i] < 0x7F; i++) ci->title[n++] = (char)h[i];
    ci->title[n] = 0;
    ci->gb_type = h[0x47];
    if (starts(ci->title, "POKEMON RED") || starts(ci->title, "POKEMON BLUE") || starts(ci->title, "POKEMON YELLOW"))
        ci->gen = 1;
    else if (starts(ci->title, "POKEMON_GLD") || starts(ci->title, "POKEMON_SLV") || starts(ci->title, "PM_CRYSTAL"))
        ci->gen = 2;
    else return CART_E_NOT_POKEMON;
    if (h[0x4A] == 0) return CART_E_JAPANESE;          /* destination code 0 */
    if (!(gb_is_mbc1(ci->gb_type) || gb_is_mbc3(ci->gb_type) || gb_is_mbc5(ci->gb_type)) || h[0x49] != 3)
        return CART_E_NO_SAVE;                         /* Pokemon carts: 32 KiB SRAM */
    ci->save_size = 0x8000;
    return CART_OK;
}

static void gb_read(cart_info *ci, uint8_t *dst)
{
    for (int b = 0; b < 4; b++) {
        gb_ram(1, b, ci->gb_type);
        for (int i = 0; i < 0x2000; i++) dst[b * 0x2000 + i] = gb_rd((uint16_t)(0xA000 + i));
    }
    gb_ram(0, 0, ci->gb_type);
}

static int gb_write(cart_info *ci, const uint8_t *next, const uint8_t *prev)
{
    for (int pass = 0; pass < 2; pass++) {
        int bad = 0;
        for (int b = 0; b < 4; b++) {
            gb_ram(1, b, ci->gb_type);
            for (int i = 0; i < 0x2000; i++) {
                int o = b * 0x2000 + i;
                if (pass == 0 && next[o] == prev[o]) continue;
                if (pass == 1 && gb_rd((uint16_t)(0xA000 + i)) == next[o]) continue;
                gb_wr((uint16_t)(0xA000 + i), next[o]);
            }
            for (int i = 0; i < 0x2000; i++)
                if (gb_rd((uint16_t)(0xA000 + i)) != next[b * 0x2000 + i]) bad++;
        }
        gb_ram(0, 0, ci->gb_type);
        if (!bad) return CART_OK;
    }
    return CART_E_VERIFY;
}

/* ---------------------------------------------------------------- GBA */
static void fl_cmd(uint8_t c)
{
    fl_wr(0x5555, 0xAA); fl_wr(0x2AAA, 0x55); fl_wr(0x5555, c);
}
static void fl_bank(int b) { fl_cmd(0xB0); fl_wr(0x0000, (uint8_t)b); }

static int gba_probe(cart_info *ci)
{
    uint8_t h[0x20];
    for (int i = 0; i < 0x20; i += 2) {
        uint16_t w = rom_rd(0xA0 + (uint32_t)i);
        h[i] = (uint8_t)w; h[i + 1] = (uint8_t)(w >> 8);
    }
    uint8_t c = 0;
    for (int i = 0; i < 0x1D; i++) c = (uint8_t)(c - h[i]);
    if ((uint8_t)(c - 0x19) != h[0x1D] || h[0x12] != 0x96) return CART_E_UNKNOWN;
    ci->kind = CART_GBA; ci->gen = 3;
    int n = 0;
    for (int i = 0; i < 12 && h[i] >= 0x20 && h[i] < 0x7F; i++) ci->title[n++] = (char)h[i];
    ci->title[n] = 0;
    for (int i = 0; i < 4; i++) ci->code[i] = (char)h[0x0C + i];
    ci->code[4] = 0;
    if (!(starts(ci->code, "AXV") || starts(ci->code, "AXP") || starts(ci->code, "BPE") ||
          starts(ci->code, "BPR") || starts(ci->code, "BPG")))
        return CART_E_NOT_POKEMON;
    if (ci->code[3] == 'J') return CART_E_JAPANESE;
    /* Flash ID: enter ID mode, read, leave (the Sanyo chip wants the long exit) */
    fl_cmd(0x90);
    ci->flash_maker = fl_rd(0); ci->flash_device = fl_rd(1);
    fl_cmd(0xF0); fl_wr(0x0000, 0xF0);
    if (!((ci->flash_maker == 0xC2 && ci->flash_device == 0x09) ||
          (ci->flash_maker == 0x62 && ci->flash_device == 0x13)))
        return CART_E_FLASH;
    ci->save_size = 0x20000;
    return CART_OK;
}

static void gba_read(uint8_t *dst)
{
    for (int b = 0; b < 2; b++) {
        fl_bank(b);
        for (uint32_t i = 0; i < 0x10000; i++) dst[(b << 16) | i] = fl_rd((uint16_t)i);
    }
    fl_bank(0);
}

/* wait for the chip to finish: reads give the written value once it has */
static int fl_wait(uint16_t a, uint8_t want, uint32_t tries)
{
    while (tries--) if (fl_rd(a) == want) return 1;
    return 0;
}

static int gba_sector(const uint8_t *data, int sector)
{
    int bank = sector >> 4;
    uint16_t base = (uint16_t)((sector & 15) << 12);
    fl_bank(bank);
    fl_cmd(0x80); fl_wr(0x5555, 0xAA); fl_wr(0x2AAA, 0x55); fl_wr(base, 0x30);
    if (!fl_wait(base, 0xFF, 400000)) { fl_wr(0x0000, 0xF0); return CART_E_ERASE; }
    for (int i = 0; i < 0x1000; i++) if (fl_rd((uint16_t)(base + i)) != 0xFF) return CART_E_ERASE;
    for (int i = 0; i < 0x1000; i++) {
        uint8_t v = data[i];
        if (v == 0xFF) continue;
        fl_cmd(0xA0); fl_wr((uint16_t)(base + i), v);
        if (!fl_wait((uint16_t)(base + i), v, 4000)) { fl_wr(0x0000, 0xF0); return CART_E_PROGRAM; }
    }
    for (int i = 0; i < 0x1000; i++) if (fl_rd((uint16_t)(base + i)) != data[i]) return CART_E_VERIFY;
    return CART_OK;
}

static int gba_write(const uint8_t *next, const uint8_t *prev)
{
    for (int s = 0; s < 32; s++) {
        const uint8_t *n = next + s * 0x1000, *p = prev + s * 0x1000;
        int same = 1;
        for (int i = 0; i < 0x1000; i++) if (n[i] != p[i]) { same = 0; break; }
        if (same) continue;
        int e = gba_sector(n, s);
        if (e) e = gba_sector(n, s);           /* one more try */
        if (e) { fl_bank(0); return e; }
    }
    fl_bank(0);
    return CART_OK;
}

/* ---------------------------------------------------------------- the API */
int cart_detect(cart_info *ci)
{
    int blank;
    for (unsigned i = 0; i < sizeof *ci; i++) ((uint8_t *)ci)[i] = 0;
    bus_err = 0;
    if (!((IO_CSTAT >> 4) & 1)) return CART_E_EMPTY;   /* the slot isn't powered */
    if (!set_mode(1)) return CART_E_BUS;
    int e = gb_probe(ci, &blank);
    if (ci->kind == CART_GB || !blank) { if (e) cart_off(); return bus_err ? CART_E_BUS : e; }
    if (!set_mode(2)) { cart_off(); return CART_E_BUS; }
    e = gba_probe(ci);
    if (e == CART_E_UNKNOWN) { cart_off(); return CART_E_EMPTY; }
    if (e) cart_off();
    return bus_err ? CART_E_BUS : e;
}

int cart_read_save(cart_info *ci, uint8_t *dst)
{
    bus_err = 0;
    if (ci->kind == CART_GB) { if (!set_mode(1)) return CART_E_BUS; gb_read(ci, dst); }
    else { if (!set_mode(2)) return CART_E_BUS; gba_read(dst); }
    return bus_err ? CART_E_BUS : CART_OK;
}

int cart_write_save(cart_info *ci, const uint8_t *next, const uint8_t *prev, uint8_t *scratch)
{
    /* the same cartridge, holding the same save, as when it was read */
    cart_info now;
    int e = cart_detect(&now);
    if (e) return e == CART_E_EMPTY ? CART_E_CHANGED : e;
    if (now.kind != ci->kind || now.gen != ci->gen) return CART_E_CHANGED;
    for (int i = 0; i < 16; i++) if (now.title[i] != ci->title[i]) return CART_E_CHANGED;
    if ((e = cart_read_save(ci, scratch))) return e;
    for (uint32_t i = 0; i < ci->save_size; i++) if (scratch[i] != prev[i]) return CART_E_CHANGED;
    bus_err = 0;
    e = ci->kind == CART_GB ? gb_write(ci, next, prev) : gba_write(next, prev);
    if (!e && (e = cart_read_save(ci, scratch)) == 0)
        for (uint32_t i = 0; i < ci->save_size; i++) if (scratch[i] != next[i]) { e = CART_E_VERIFY; break; }
    cart_off();
    return bus_err && !e ? CART_E_BUS : e;
}

const char *cart_error(int e)
{
    switch (e) {
    case CART_E_EMPTY:       return "NO CARTRIDGE IN THE SLOT";
    case CART_E_UNKNOWN:     return "CAN'T READ THAT CARTRIDGE";
    case CART_E_NOT_POKEMON: return "THAT'S NOT A GEN 1-3 POKEMON GAME";
    case CART_E_JAPANESE:    return "JAPANESE CARTS AREN'T SUPPORTED YET";
    case CART_E_NO_SAVE:     return "THAT CART HAS NO SAVE THE LAB KNOWS";
    case CART_E_FLASH:       return "UNKNOWN SAVE CHIP ON THE CART";
    case CART_E_CHANGED:     return "THE CARTRIDGE CHANGED: NOTHING WRITTEN";
    case CART_E_ERASE:       return "THE CART'S SAVE CHIP WOULDN'T ERASE";
    case CART_E_PROGRAM:     return "THE CART'S SAVE CHIP WOULDN'T WRITE";
    case CART_E_VERIFY:      return "THE CART'S SAVE DIDN'T CHECK OUT";
    case CART_E_BUS:         return "CARTRIDGE BUS ERROR";
    }
    return "CARTRIDGE ERROR";
}
