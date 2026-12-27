/* cart.h - Gen 1-3 Pokemon cartridges in the Pocket's slot */
#ifndef CART_H
#define CART_H
#include <stdint.h>

enum { CART_NONE, CART_GB, CART_GBA };

/* why a cartridge can't be used */
enum {
    CART_OK, CART_E_EMPTY, CART_E_UNKNOWN, CART_E_NOT_POKEMON, CART_E_JAPANESE,
    CART_E_NO_SAVE, CART_E_FLASH, CART_E_CHANGED, CART_E_ERASE, CART_E_PROGRAM,
    CART_E_VERIFY, CART_E_BUS
};

typedef struct {
    int kind;                  /* CART_GB or CART_GBA */
    int gen;                   /* 1, 2 or 3 */
    char title[17];            /* from the header */
    char code[5];              /* GBA game code, e.g. BPEE */
    uint8_t gb_type;           /* GB cartridge type byte (MBC) */
    uint8_t flash_maker, flash_device;
    uint32_t save_size;        /* 32 KiB (GB) or 128 KiB (GBA Flash) */
} cart_info;

int  cart_detect(cart_info *ci);                         /* CART_OK or a CART_E_ code */
int  cart_read_save(cart_info *ci, uint8_t *dst);
/* writes `next` over `prev` (the save as read): the cartridge must still hold
   `prev`; GB: changed bytes, GBA: changed 4 KiB sectors; all verified */
int  cart_write_save(cart_info *ci, const uint8_t *next, const uint8_t *prev, uint8_t *scratch);
void cart_off(void);
const char *cart_error(int e);
#endif
