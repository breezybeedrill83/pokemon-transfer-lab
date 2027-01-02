# The Pocket core

**Status: first hardware build. Never yet run on a Pocket.** Everything below
was checked in simulation only. Keep your own copies of your saves before using
it, and treat the first runs as a test.

## Installing

1. Download `pokemon-transfer-lab-pocket.zip` from the latest
   [release](https://github.com/breezybeedrill83/pokemon-transfer-lab/releases).
2. Copy its `Cores` and `Platforms` folders onto the SD card **by merging**:
   * The zip's `Cores` folder holds only `breezybeedrill83.PokemonTransferLab`.
     If the SD card's `Cores` folder is *replaced* rather than merged, every
     other core is removed, BreezyDS included.
   * `Platforms` holds standard `gb`, `gbc`, `gba` and `nds` files. Merging
     is fine. Replacing the folder would remove other cores' platform files.
3. The core appears in openFPGA under **Game Boy Advance** (the first of its
   platforms) as *Pokemon Transfer Lab*.
4. `tools/check_core_json.py` checks the definition files against Analogue's
   limits (CI runs it). Breaking one gives \"error in core setup\" on the Pocket.

## Using it

* **Picking games:** open the Pocket menu → *Load Cartridge A (Game Boy / Game
  Boy Color / GBA / DS)* and pick a ROM; do the same for B. The Lab finds the
  save in `/Saves/<platform>/common/` by itself. The pick is remembered next
  time. The last one picked for A (or B) is the one used.
* **The cartridge in the slot:** press SELECT on the cartridge screen (Gen 1–3
  only).
* **Buttons:**

  | Button | Does |
  |---|---|
  | A | menu: MOVE (TRADE in Trade mode; first, so A A moves), SUMMARY, RELEASE |
  | X | summary |
  | Y | one or many: the cursor turns green for many. Then A marks, SELECT marks the whole box, Y opens MOVE THEM / RELEASE THEM, B stops |
  | L / R | change box (the Pokémon Box's gift box comes after box 50) |
  | SELECT | whole box |
  | START | save |
  | B | back |

* **Mystery Gift & Records**, two of Ruby, Sapphire, Emerald: A mixes their records as
  the Record Corner does and shows what each save got; START saves both, after a
  backup of each. Secret Bases need Secret Power in that save. FireRed and LeafGreen
  have no records to mix.
* **Mystery Gift & Records**, Gold, Silver, Crystal: pick game A and game B as usual. SELECT
  takes the cartridge in the slot, or **Carrie** (Pokemon Stadium 2) if the slot
  is empty or A already is the cartridge. A gives the gifts, START saves (backups first), B leaves.
  * Two games: as over infrared. Each gets the gift the other picks from its
    Trainer ID (the games' own table and odds), five a day, one a day from each
    person; both need Mystery Gift unlocked (Carrie, Goldenrod Dept. Store 5F),
    and a gift waiting at a Pokemon Center stops it. Each also records the
    other for the Trainer House (Crystal).
  * Carrie: every gift in Stadium 2's table (its decorations, Tentacool Doll and
    Pikachu Bed included, and its items), with Stadium 2's odds, decoration
    first and an item if the decoration is owned; no Trainer ID limits, no
    daily limit, no need to unlock. Only an item can't come while another is
    waiting.
  * Decorations go to the PC when the game is continued; items wait at any
    Pokemon Center, 2F.
* **Mart**: SHOP, ADD EARNED WATTS, BUY WATTS WITH MONEY ($10 a Watt, any Gen 1-5
  game). SHOP asks for a game and opens its own shop; LEFT/RIGHT changes page:
  * Gen 1: Pokemon Stadium's prizes, and Surf for a Pikachu in a PC box.
  * Gen 2: Pokemon Pikachu 2 GS's gifts (Mystery Gift must be unlocked and no gift
    waiting; picked up at any Pokemon Center, 2F); Stadium 2's prizes.
  * Gens 3-5: items. Gen 4 also has Pokemon Ranger's Manaphy Egg, and
    HeartGold/SoulSilver the 27 Pokewalker routes.
  A buys (a Pokemon asks BUY or SUMMARY first; a "?" in the summary is only drawn
  when it is bought), START saves, B leaves. One pool of Watts pays for everything.
* **e-Reader** (Ruby, Sapphire): left/right turns the pages (six sets of eight trainers,
  the two cards packed with the games, the six Berries); A sends one, START saves. A
  trainer waits in Mossdeep's Game Corner; Norman gives the Berry in Petalburg Gym if
  you have no e-Reader Berry. A save holds one trainer and one kind of Berry.
* **Event Tickets**: pick a game; each ticket shows IN SAVE, NOT IN SAVE or NOT
  ACTIVE (in the bag, its event never turned on). A adds it or turns it on,
  START saves.
* **Releasing:** it asks first, with NO chosen. Nothing is gone until you save
  (with START, after the usual backup). Eggs and waiting gifts can't be released,
  as in the games.
* **Files the Lab makes:**
  * The Boxes, one per generation (Gen 1 to Gen 5): which one opens is decided by
    the game it's used with (Box mode: that game's; Trade: the same generation;
    Transfer: Gen 1 Box <-> Gen 2 game and Gen 2 Box <-> Gen 1 game through the Time
    Capsule, Gen 3 Box -> Gen 4 game and Gen 3 game -> Gen 4 Box (Pal Park), Gen 4 Box
    -> Gen 5 game (Poke Transfer)). Gen 1/2 Boxes: `Pokemon Box Gen 1.ptb` / `Gen 2.ptb`
    in `/Saves/ptlab/common/`, or else `/Saves/gb/common/Pokemon Transfer Lab Box Gen 1.ptb`
    and `/Saves/gbc/common/... Gen 2.ptb`. Gen 4/5 Boxes:
    `/Saves/nds/common/Pokemon Transfer Lab Box Gen 4.ptb` / `Gen 5.ptb` (Pokemon kept
    byte for byte, as the games box them). 50 boxes of 30; no rewards yet.
  * `/Saves/ptlab/common/Pokemon Box.ptb`: the Gen 3 Box. It is made the first
    time if missing. A damaged one is never overwritten (Box mode is turned off
    instead).
  * `/Saves/ptlab/common/backup/<platform>/<save>` and `backup/cart/<title>.sav`:
    the save as it was before the Lab's last write to it.
  * A core may list only 4 platforms (gba, nds, gbc, gb here), and the Pocket
    opens files only in its platforms' folders, so `/Saves/ptlab` is probably
    refused. Then backups go next to the save as `<save>.ptlbak`, and the Box
    goes to `/Saves/gba/common/Pokemon Transfer Lab Box.ptb`.
  * **If no backup can be made, nothing is saved.**

## How it's built (`core/pocket/`)

| Part | File | What it does |
|---|---|---|
| Top level | `fpga/core/core_top.v` | From Analogue's openFPGA template. Clocks: 29.7 MHz SoC, 7.425 MHz video (400×300, 320×288 seen, ~62 Hz), 74.25 MHz bridge. |
| WORK memory | `psram32.sv` | The two PSRAM chips side by side (32 bits an access), in their power-up asynchronous mode. 2 MiB used. |
| Files | `pocket_files.sv` | The firmware's file commands as APF target commands (0x0180/0x0184/0x0190/0x0192). Data passes through an 8 KiB staging RAM that APF reads and writes with no wait states, 8 KiB at a time. |
| Slots | `dist/.../data.json` | ROM pickers (deferload: the ROM itself is never loaded, only its path is asked for) and four slots with no file (Save A/B, Backup, Box) that the Lab opens by path. |
| Cartridge | `../rtl/cart_bus.sv` | Pin timing. `cartridge_adapter: 0` (power on, as CartTools). Game Boy /RES driven high, as CartTools does. |
| Bridge commands | `fpga/core/core_bridge_cmd.v` | The template's, plus 0x00B1 (cartridge notice) answered OK. |

**Tested in simulation:** `core/pocket/sim/` runs `pocket_files` and `psram32`
against a model of APF and of the PSRAM chips. The PSRAM model gives data only
70 ns after OE#, needs WE# low 45 ns, and faults any bus fight or address change
on the ADV# edge. 13 checks pass with no faults: the ROM's path, open, create
with size, 128 KiB read byte for byte, a 7-byte read that leaves the next bytes
alone, chunked and whole writes, a missing file, and an unknown slot. CI runs it
on every push.

**Not known until it runs on a Pocket:**
* the bridge's read timing (the staging RAM answers 1–2 cycles after the address);
* whether `/Saves/ptlab/...` folders get created;
* the PSRAM in asynchronous mode at these timings;
* the cartridge bus.

## Building

CI does it: the `pocket` job builds the firmware, runs Quartus 21.1 Lite in the
`raetro/quartus:21.1` container, turns `ap_core.rbf` into `bitstream.rbf_r` and
zips `core/pocket/dist` with it (`tools/package_core.sh`).

* Every build of `main` puts the latest zip on the `pocket-build` branch.
* **Publishing a release:** on GitHub, Releases → *Draft a new release* →
  choose a new tag (e.g. `v0.1.0`) → *Publish release*. The workflow then
  builds the core and attaches `pokemon-transfer-lab-pocket.zip` to that
  release by itself. Release notes to paste: `core/pocket/RELEASE_NOTES.md`.
