/* xfer.h - moving Pokemon between generations (Gen 3 -> 4 needs both libraries). */
#ifndef XFER_H
#define XFER_H
#include "g3.h"
#include "nds.h"

int nds_transfer34(g3_save *src, int sbox, int sslot, nds_save *dst, int dbox, int dslot,
                   int year, int month, int day);
int nds_transfer34_box(g3_save *src, int sbox, nds_save *dst, int dbox,
                       int year, int month, int day, uint32_t *left, uint8_t why[30]);
#endif
