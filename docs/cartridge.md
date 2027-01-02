# Cartridges in the Pocket's slot (Gens 1–3)

The Lab can use the real Pokémon cartridge in the Pocket's slot as one of the
two games: on the "Choose cartridge" screen, press **SELECT**. Only one side can
be the cartridge (there is one slot). It works in Trade, Transfer, Item PC and Box.

| Games | Cartridge | Save |
|---|---|---|
| Red, Blue, Yellow | MBC1 / MBC3 / MBC5 | 32 KiB SRAM |
| Gold, Silver, Crystal | MBC3 with clock | 32 KiB SRAM (the clock is never touched) |
| Ruby, Sapphire, Emerald, FireRed, LeafGreen | GBA | 128 KiB Flash: Macronix MX29L010 (C2 09) or Sanyo LE26FV10N1TS (62 13) |

Japanese cartridges are turned away (their saves use another layout).

## Status

**Simulated only. Not yet run on a Pocket.** The Pocket top level and Quartus
build don't exist yet (see the main README). Until a real run has checked
reading and writing, treat cartridge saves as at risk and keep your own copy.

## How it's built

* `core/rtl/cart_bus.sv` does one bus access at a time with the timing held in
  hardware: GB read/write, GBA ROM halfword read, GBA save byte read/write.
  With no mode set every pin is in Analogue's template idle state. It drives
  nothing unless the slot is powered. A mode changes only through "off". GBA
  writes are save-space only, and CS1#/CS2# are never low together.
* `core/sw/cart.c` does the rest: probing, MBC banking and the Flash command
  sequences.
  * Probing goes **Game Boy first**. The GBA probe runs only if the Game Boy
    read gave all 0x00 or 0xFF. A GB-mode read can't fight a GBA cartridge, but
    a GBA-mode read can fight a GB one.
  * Games are recognised by header title (GB) or game code (GBA).
* Pin mapping, idle state, timing and the probe order are from Analogue's
  template HDL and the notes in
  [openFPGA-CartTools](https://github.com/kroy-the-rabbit/openfpga-carttools)
  (docs/HARDWARE-NOTES.md). The code here is written from those notes, not
  copied (CartTools is GPL-2.0). CartTools has read and restored Pokémon
  Silver's save on real hardware. It reads GBA Flash up to 64 KiB, so the
  128 KiB Flash path here (bank switching, erase, program) is new and untested
  on hardware.

## Saving to a cartridge

1. The save as first read is written to
   `/Saves/ptlab/common/backup/cart/<header title>.sav` (replacing the last backup).
2. The cartridge is checked again: same game, same title, and its save must be
   byte-for-byte what was loaded. If anything changed, nothing is written
   ("THE CARTRIDGE CHANGED: NOTHING WRITTEN").
3. **The cartridge is written before the SD card game.** If the cartridge fails,
   the SD game is unchanged, so a Pokémon can't be lost between the two.
4. How each kind is written:
   * GB SRAM: only the bytes that differ, then everything is read back. One more
     pass if any byte is wrong.
   * GBA Flash: only the 4 KiB sectors that differ (erase, program, read back,
     one retry). The Gen 3 library writes the whole new save into the slot the
     game *isn't* using, so the save the game would load stays whole until the
     new one is complete.
5. Finally the whole save is read back and compared.

## Simulation

`core/sim/cart_model.h` is a cartridge for the test bench. It models GB MBC1,
MBC3 and MBC5 with SRAM, and a GBA ROM with Macronix or Sanyo 128 KiB Flash.
The Flash model includes data polling, and its programming can only clear bits.

The model reports faults for:
* bus fights;
* GBA ROM writes;
* CS1#/CS2# low together;
* a GB cart strobed while held in reset;
* writes into MBC3 clock registers;
* Flash written while busy.

Script line: `cart gb FILE TITLE TYPE` / `cart gba FILE CODE mx|sanyo`, plus
`cartpoke FRAME OFFSET VALUE` (the save changes under the Lab).

Results (copies of saves; PKHeX checked every written save):

| Run | Result |
|---|---|
| Red cart → Blue (SD) | 414 bytes written, 0 faults; both checksums valid; Bulbasaur moved; backup = original |
| Crystal cart (MBC3+clock) → Gold | 408 bytes, 0 faults; valid; 280→279 / 257→258 |
| Ruby cart (Macronix) → Sapphire | 0 faults; only sectors 14–27 (the unused slot) rewritten; valid; 48→47 / 21→22 |
| LeafGreen cart (Sanyo) → FireRed | same, 152→151 / 0→1 |
| Crystal, save changed before saving | refused; 0 bytes written to the cart; Gold unchanged |

## For the Pocket top level (to do)

* Join `cart_b*_out/_dir/_in` into the template's tri-state `cart_tran_bank0..3`
  (bank0 is always driven). Also join `cart_pin30_out/_dir` to `cart_tran_pin30`
  and `cart_pin30_release` to `cart_pin30_pwroff_reset`. Leave `cart_tran_pin31`
  as the template has it.
* `cart_power` from APF command 0x00B1. Bit 16 says cart power will be on after
  reset exit.
* core.json `cartridge_adapter`: 0 (power on, no adapter checks), as CartTools.
* Set `CLK_MHZ` to the SoC's real clock so the bus timing stays right.
