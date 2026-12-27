/* hw.h - the Lab's hardware, as lab_soc.sv maps it */
#ifndef HW_H
#define HW_H
#include <stdint.h>

#define VRAM        ((volatile uint16_t *)0x20000000)
#define IO(o)       (*(volatile uint32_t *)(0x30000000 + (o)))
#define IO_BUTTONS  IO(0x00)
#define IO_FRAMES   IO(0x04)
#define IO_FCMD     IO(0x10)
#define IO_FSLOT    IO(0x14)
#define IO_FADDR    IO(0x18)
#define IO_FLEN     IO(0x1C)
#define IO_FOFF     IO(0x20)
#define IO_FSTAT    IO(0x24)
#define IO_SLOTS    IO(0x28)
#define IO_FSIZE    IO(0x2C)
#define IO_DEBUG    IO(0x30)
#define IO_DATE     IO(0x34)

#define WORK        ((uint8_t *)0x10000000)

enum { B_UP = 1, B_DOWN = 2, B_LEFT = 4, B_RIGHT = 8, B_A = 16, B_B = 32, B_X = 64, B_Y = 128,
       B_L = 256, B_R = 512, B_SELECT = 1024, B_START = 2048 };

/* Pocket target commands */
#define CMD_SLOT_PATH  0x0190
#define CMD_OPEN_FILE  0x0192
#define CMD_READ       0x0180
#define CMD_WRITE      0x0184

#define COLS 40
#define ROWS 36
#endif
