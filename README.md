# Pokémon Transfer Lab

An Analogue Pocket core styled after Pokémon Stadium 2's Pokémon Lab, for moving Pokémon and items between saves of Generations 1 to 5. Nothing about a Pokémon is edited; Pokémon only move, and between generations only the way the games' own tools allow (Time Capsule, Pal Park, Poké Transfer).

| Mode | What it does |
|---|---|
| Trade | Two games of one generation (Gen 1-5). A Gen 3 game can trade with the Pokémon Box. |
| Transfer | Gen 1 ↔ Gen 2 (Time Capsule rules), Gen 3 → 4 (Pal Park rules, also from the Box), Gen 4 → 5 (Poké Transfer rules). Pokémon that can't go stay and the reason is shown. |
| Item PC | Items between two games of one generation, Gens 2-5: PC item storage in Gen 2-3, the bag in Gen 4-5. |
| Box | A Gen 3 game and the Pokémon Box, with Pokémon Box's four reward Eggs in an easy-to-reach gift box. |
| Event Tickets | Shows which of a game's event tickets its save has, and adds the ones it doesn't: GS Ball (Crystal), Eon, Mystic and Aurora Tickets, Old Sea Map, Member Card, Oak's Letter, Azure Flute, Secret Key, Enigma Stone, Liberty Pass. |
| e-Reader | Ruby and Sapphire: sends the save any of the 50 Battle-e trainers that came out in North America (they wait in Mossdeep's Game Corner) or the six e-Reader Berries (from Norman). |
| Mart | Opens the shop of the game you pick: Gen 3-5 items, Pokemon Pikachu 2 GS's gifts (Gen 2), Pokemon Stadium 1 and 2's prizes (Gens 1 and 2), Pokemon Ranger's Manaphy Egg (Gen 4), Pokewalker routes (HeartGold/SoulSilver). SUMMARY shows a Pokemon before it is bought. The Watts are one pool for every generation: type in what you've earned, or buy them with any Gen 1-5 game's money ($10 a Watt). |
| Mystery Gift & Records | Two Gold, Silver or Crystal saves swap Mystery Gifts (or Carrie gives one); two Ruby, Sapphire or Emerald saves mix records: Secret Bases, TV shows and swarms, news, Dewford's trends, the Mauville man, Day Care mail, Battle Tower records, and between Emeralds the Lilycove lady, Apprentices and Ranking Hall. |

The libraries are written to run on the core's soft CPU (no heap, no libc). Every save library and every cross-generation conversion is checked against PKHeX, built from source, on real saves (see the test sections below).

The Gen 3 part came first; its notes follow.

## On the Analogue Pocket

**Test build, never yet run on a Pocket.** Download `pokemon-transfer-lab-pocket.zip` from [Releases](https://github.com/breezybeedrill83/pokemon-transfer-lab/releases) and merge its `Cores` and `Platforms` folders into the SD card's (don't replace them). Installing, using it, and what is and isn't known yet: [docs/pocket.md](docs/pocket.md).

## Files
- `lib/g3.h`, `lib/g3.c` — the library.
- `tools/g3tool.c` — command-line tool for testing on a computer.
- `test/check_g3.py` — a second, separately written reader, used to check the library.
- `test/run_tests.py` — the tests.
- `test/boot/bootcheck.c` — boots a ROM in the mGBA emulator with a save to check the real game accepts it.

## Build and try
```
gcc -std=c99 -O2 -o g3tool tools/g3tool.c lib/g3.c
./g3tool list  SAVE [BOX]
./g3tool move  SRC BOX SLOT  DST BOX SLOT
./g3tool movebox SRC BOX DST BOX
```
Boxes and slots count from 1. `move` and `movebox` change the files in place after copying each one to `backup/` (the core will keep its backups in its own Saves folder). Use copies of your saves.

## What it does
- Picks the save slot the game would load (both slots checked, counter compared, wrap-round handled as in the game).
- Detects the game (same test PKHeX uses).
- Moves one Pokémon to an empty slot, or a whole box: fills the free slots of the chosen box, then the following boxes in order (wrapping round). Bad Eggs and glitch data never move; whatever can't move or doesn't fit stays and is reported.
- Within Gen 3 the 80 stored bytes move unchanged: their encryption depends only on the Pokémon's own PID and OT ID.
- Writes like the game: a full new copy in the other slot with the save counter + 1. The previous save stays in the old slot, so the game falls back to it if the new one were damaged.

## Tests (all pass)
Test saves: the six Emerald saves from github.com/huderlem/gomons (`gen3/assets_test`), copied into `test/saves/`.
1. The library and the separate reader list identical box contents on all six saves (0 to 394 Pokémon each). In the PKHeX-made saves, boxes named "001-030", "151-180" etc. hold the matching Pokémon.
2. Write-back with no change: new slot, counter + 1, every sector's data identical, old slot and Hall of Fame untouched.
3. One Pokémon between two saves: identical 80 bytes at the destination, source empty, nothing else changed; moves onto a full slot or from an empty one refused.
4. Whole box into an empty save: in order from slot 1.
5. Box that overflows: chosen box first, then the following ones; no Pokémon lost or duplicated.
6. Box within one save.
7. Glitch Pokémon stay behind.
8. A damaged newest slot: the library opens the older one.

## Real game check (mGBA, test/boot/bootcheck.c)
`bootcheck` boots a ROM in mGBA with no window, presses a scripted series of buttons, takes screenshots and dumps the game's memory. Built against mGBA from github.com/mgba-emu/mgba (see the comment at the top of the file). Done on 2026-12-17 with the user's Emerald (BPEE, CRC32 1F1C08FB) and FireRed 1.1 (BPRE, CRC32 84EE4776) ROMs:
- **Emerald, fresh save + 9 Pokémon moved in; Emerald champion save after moving 9 out:** both load with no corruption message, and the PC in the game's memory is byte-for-byte the PC the library wrote.
- **The user's FireRed save + 31 Pokémon moved in from Emerald test saves (box overflow included):** loads and continues into the game; after the "Previously on your quest" replay, the game's PC in memory equals the library's, all 14 boxes. (During the replay FireRed shows an empty PC; that is the replay, not the save.)
- With the older save copy erased, FireRed still loads the new one, so the new copy is accepted on its own merits, not just as a fallback.

## Not checked yet
- Ruby/Sapphire saves (none found). The PC layout is the same in all five games.
- A Pokémon moved this way and then used in-game (battling, trading on).
- Party Pokémon, items, other generations, the cartridge slot.

## Gen 3 Box (`lib/box3.h`, `lib/box3.c`)
A bank in the style of Pokémon Box Ruby & Sapphire, in a file of the Lab's own: 50 boxes of 30 plus a gift box, 122,468 bytes (magic `PTLBOX3`, deposit count, rewards given, FNV-1a checksum).
- Pokémon are kept as the games store them and leave byte for byte, so Eggs keep their PID. A Gen 3 Egg hatches shiny or not against the hatching player's ID (hatching keeps PID and IVs and takes the player's ID: pokeemerald `src/egg_hatch.c`, pokefirered `src/daycare.c`), so moving an Egg to another game gives it a new chance, as with Pokémon Box.
- Rewards: Pokémon Box's four Eggs when the number of Pokémon ever deposited reaches 1 (Swablu, False Swipe), 100 (Zigzagoon, ExtremeSpeed), 500 (Skitty, Pay Day) and 1,499 (Pichu, Surf). Each is given once per bank. A reward waits in the gift box without a trainer; its first withdrawal gives it that game's trainer ID and makes its PID and IVs (PKHeX's BACD_U method). Its other fields match Pokémon Box's Eggs (OT ＡＺＵＳＡ, Poké Ball, met location 255), checked field by field against Project Pokémon's EventsGallery.
- Tool: `g3tool boxnew BANK`, `boxlist BANK [BOX|G]`, `deposit SAVE BOX SLOT BANK BBOX BSLOT`, `depositbox SAVE BOX BANK BBOX`, `withdraw BANK BBOX|G BSLOT SAVE BOX SLOT`, `withdrawbox BANK BBOX|G SAVE BOX`. `G3_SEED` fixes the seed for tests.
- Tests: `python3 test/run_box_tests.py` (7 groups, all pass). In mGBA, FireRed with all four reward Eggs and banked Pokémon, and Emerald with a banked box, load, and each game's in-memory PC equals the file.

## The core (`core/`)
- `rtl/lab_soc.sv`: PicoRV32 (rv32imc, `third_party/picorv32.v`, ISC licence), 256 KiB program RAM, a WORK memory port (2 MiB: saves and the bank; PSRAM on the Pocket), 40 × 36 text screen at 320 × 288 with a public-domain 8 × 8 font (`rtl/font8x8.hex`), buttons, frame counter, and a mailbox for the Pocket's file commands (0x0190 path of a slot, 0x0192 open, 0x0180 read, 0x0184 write).
- `sw/`: the firmware (`main.c` with all the libraries), built with clang for rv32imc: `sw/build.sh` (`-Oz`, about 233 KB of the 256 KiB RAM). Main menu TRADE / TRANSFER / ITEM PC / BOX / EVENT TICKETS / E-READER / MART / MYSTERY GIFT & RECORDS, all working for Gens 1-5. It shows the ROM picked for Cartridge A or B in the Pocket's menu (A uses it, Y uses the Pokémon Box instead) and finds each save from the ROM's path; it tells the generation from the save's size and layout. Pokémon screens: two panels, A moves one, SELECT a whole box, L/R change box, Y opens the gift box and back, START saves (a backup of each save first), B back. Item screen: A moves one, X ten, Y all. The file size and the date (for met dates in transfers) come from two registers the Pocket top level will fill (`+0x2C`, `+0x34`).
- `sim/`: Verilator test bench (`pip install verilator`; set VERILATOR_ROOT). It models the SD card as a folder and carries out the file commands. `sim/build.sh`, then `obj/Vlab_soc SDROOT SCRIPT OUTPREFIX`.
- Data slots used: 1 the Lab file (.ptl), 2 the Box bank (the Lab's own save), 10/11 Cartridge A/B ROMs, 20/21 their saves, 30 backups (`/Saves/ptlab/common/backup/<platform>/<save>`).
- Checked in simulation (scripts in `sim/scripts/`): Platinum → Black 2 (one, then a box: 13 sent, 17 left for lack of room; PKHeX: checksums valid, all 14 arrivals legal, backups equal the originals), Red → Silver Time Capsule (a Gen 2 Pokémon refused), Emerald → Diamond Pal Park, item PC Platinum → HeartGold, Box mode then Box → Diamond (9 sent, 3 HM knowers stayed). Earlier: a Box session on a copy of the LeafGreen save (deposit a box, the Swablu Egg appears, withdraw it, save: backup = original, both readers agree, the Egg has LeafGreen's trainer ID) and a Trade session FireRed ↔ LeafGreen (box moved, both saved, both backups = originals, nothing lost).
- Not done yet: the Pocket top level (APF bridge and its real target commands, PSRAM controller, video to the scaler, data.json/core.json), a Quartus build, anything on a Pocket. Firmware loaded from the .ptl file (so the Lab updates without rebuilding the FPGA) is planned.

## Repository rules

No games, BIOS files or saves are ever committed (see `.gitignore`). The save
tests in `test/` expect copies of your own saves in `test/saves/` and
`test/real/`; the CI only builds the tool, the firmware and the simulation.
Simulation scripts are in `core/sim/scripts/` and expect an SD-card folder
laid out like the Pocket's (`/Assets/...`, `/Saves/...`).

## Gen 4 and 5

`lib/nds.c` reads and writes Diamond, Pearl, Platinum, HeartGold, SoulSilver,
Black, White, Black 2 and White 2 saves (moves within a generation), and
`lib/xfer45.c` does Gen 4 -> 5 the way Poke Transfer does. Pokemon that know an
HM, Eggs, and Pokemon holding an item Black/White lack (or mail, or Arceus with
a plate) stay behind and are reported. `tools/ndstool.c` is the command-line
tool; `test/run_nds_tests.py` tests it against saves in `test/ds/` and, with
the checker in `test/pkhex/`, against PKHeX.

`lib/xfer34.c` does Gen 3 -> 4 the way Pal Park does (same refusals: HMs,
Eggs, items that can't come forward).

## Gen 1 and 2

`lib/gb.c` reads and writes Red, Blue, Yellow, Gold, Silver and Crystal saves
(international versions) and does the Time Capsule both ways: Gen 2 Pokemon,
Pokemon that know a Gen 2 move, and Eggs stay in Gen 2. A Pokemon going to
Gen 1 arrives with full HP. `tools/gbtool.c` and `test/run_gb_tests.py`.

## Trade evolutions

`lib/evolve.c`: after a trade (or Time Capsule), the receiving game's trade evolution happens as the games do it: held items (Metal Coat, King's Rock, Protector...) are needed and used up, an Everstone stops it, item evolutions don't happen over the Time Capsule, Karrablast and Shelmet evolve only when traded for each other, and FireRed/LeafGreen keep the item for non-Kanto results before the National Dex. The name changes if it was the species name; Gen 1 types and Gen 4-5 abilities follow; the receiving Pokedex records the new species. Moves the new species learns at its level are learned if a slot is free, otherwise the Lab asks like the games (delete an older move? which? stop learning?); HMs can't be forgotten. Data in `lib/evo_tables.h` (`tools/gen_evo_tables.py`, from `pkc evodata` and pokecrystal). `tools/evotool.c`; `test/run_evo_tests.py` checks 22 cases with PKHeX (legal results, items, moves, Pokedex identical to PKHeX's). Simulated: Platinum -> Diamond, Rhydon with a Protector becomes Rhyperior and is offered Hammer Arm (`core/sim/scripts/runevo.txt`).

`lib/summary.c`: press X on a Pokemon in any panel to see its summary, on three pages (Left/Right or L/R): **Info** (nickname, species and Pokedex number, gender, shiny, level, OT name and gender, trainer ID, held item, nature, ability, EXP, friendship or egg cycles, ball, met level and date, origin game, language, Pokerus, fateful encounter), **Stats** (the six stats worked out with the games' formulas, nature raise/lower marked, IVs or Gen 1-2 DVs, EVs or stat experience) and **Moves** (PP now/max, PP Ups). Up/Down go to the previous/next Pokemon in the box, B goes back. Works for Gens 1-5 and the Pokemon Box bank. `tools/sumtool.c` prints the same data; `test/run_summary_tests.py` compares it with PKHeX for every boxed Pokemon in the test saves (24 saves, all identical apart from glyphs the screen font can't show). Simulated: `core/sim/scripts/runsum.txt` (Emerald and Diamond).

**Cartridges (Gens 1–3, simulated only):** on the cartridge screen, SELECT uses the real cartridge in the Pocket's slot (Red/Blue/Yellow, Gold/Silver/Crystal, Ruby/Sapphire/Emerald/FireRed/LeafGreen). It is backed up first and checked again before writing (nothing is written if it changed). The cartridge is written before the SD card game, and Gen 3 Flash is rewritten only in the save slot the game isn't using. `core/rtl/cart_bus.sv` (pin timing), `core/sw/cart.c` (MBC and Flash), `core/sim/cart_model.h` (simulated cartridges). Details and results: [docs/cartridge.md](docs/cartridge.md). Not yet run on a Pocket.

## e-Reader cards and record mixing

**Cards** (`lib/card.c`, `lib/card_tables.h` packed by `tools/gen_card_tables.py` from a disassembly of the cards): a trainer or Berry is written where Ruby and Sapphire write it when they're sent a card. One trainer waits at a time, and every e-Reader Berry in a save becomes the newest kind, as in the games. Teams compared with Serebii's lists: 48 of 50 agree; for Heather and Sandy one Pokemon differs and the disassembly is followed. `test/card_test.c`.

**Record mixing** (`lib/mix.c`) follows pret's pokeruby and pokeemerald. `test/mix_test.c` fills two saves with made-up records and mixes them; the results were compared with the games' own code (pret's sources, compiled and run on the same saves) in 600 mixes: Ruby/Sapphire pairs and Emerald pairs all came out the same byte for byte, and mixed pairs did except for the class of a Battle Tower trainer the other game has no equal for, where the original reads past the end of a table and the Lab uses Youngster. One deliberate difference: a Battle Tower record of no wins isn't passed on (in the games it can push a real one out). An Eon Ticket goes across only if a save really holds one to pass on.

## Event tickets

`lib/ticket.c`. A ticket is a key item and a hidden switch; the games check both, so both are set, as the games' own delivery scripts do. A ticket in the bag whose switch is off is shown as NOT ACTIVE, and A turns it on. Switches are from pret's disassemblies and PKHeX, and agree with saves that got theirs from events (Emerald, Platinum, Black). The Azure Flute (Arceus) works in Diamond, Pearl and Platinum but was never given out officially. `test/ticket_test.c`.

## Mart

`lib/mart.c`. The pool is `/Saves/gba/common/Pokemon Transfer Lab Watts.ptw`: two records written in turn, so a write cut short leaves the other. Gen 4 sells Battle Revolution's items (12 Poke Coupons a Watt), Gen 3 Pokemon XD's plus Leftovers and Double Team (75 Coupons = 8 W; TMs 4 a Watt), Gen 5 Dream Radar's at the Lab's own prices. Items go to the Gen 3 item PC (TMs and Berries to FireRed/LeafGreen's TM Case and Berry Pouch, once the game has given them) or the Gen 4-5 bag. START writes the game first, then the pool. `test/mart_test.c` needs no saves and runs in CI.

**Pokewalker routes** (`lib/walker.c`, HeartGold/SoulSilver): all 27 routes, event ones included, are open. Each sells its six Pokemon and ten items for Watts; the twelve that need the National Dex in the game refuse a save without it. Pokemon are made by the game's own rules (PID, IVs, moves, met data: checked with PKHeX, all legal), except that one in 8192 is shiny, which the real Pokewalker never gives, so those fail a legality check. Tables: `tools/gen_walker_tables.py`; `test/walker_test.c`.

**Prizes** (`lib/prize.c`): Stadium's Hitmonlee and Hitmonchan (2,000 W), Bulbasaur, Charmander, Squirtle and Eevee (2,500), Omanyte and Kabuto (3,000), Amnesia Psyduck (6,000) and Surf for a boxed Pikachu (4,000); Stadium 2's Baton Pass Farfetch'd (4,000) and Earthquake Gligar (6,000); Ranger's Manaphy Egg (10,000), never shiny for the trainer who buys it, as in the game. As many as you like. All legal in PKHeX: `test/prize_test.c`.

## Item PC

`lib/items.c` moves items between two games of one generation (Gens 2-5).
Gen 2 and 3 use the PC item storage; Gen 4 and 5 have none, so their bags are
used (every pocket but Key Items). An item only goes where the receiving game
can keep it, within that place's limits; key items and HMs never move.
`lib/item_tables.h` is generated by `tools/gen_item_tables.py` from bag dumps
made with the PKHeX checker (`pkc bags SAVE`). `tools/itemtool.c` and
`test/run_item_tests.py`.

`lib/nds_tables.h`, `lib/g34_tables.h` and `lib/gb_tables.h` are game data (experience curves, growth rates, the Gen 4
character set, Gen 5 PP and held items) generated from PKHeX's source by
`tools/gen_nds_tables.py`, `tools/gen_g34_tables.py` and `tools/gen_gb_tables.py`.
