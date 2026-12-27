**First Pocket build: a test release, never yet run on a Pocket.** Keep your own copies of your saves.

### Install
Unzip `pokemon-transfer-lab-pocket.zip` and **merge** its `Cores` and `Platforms` folders into the SD card's.
Don't replace the folders: the zip's `Cores` holds only this core, so replacing would remove your other cores (BreezyDS included).
The Lab is listed under **Game Boy Advance** as *Pokemon Transfer Lab*.

### Use
- Pocket menu → **Load Cartridge A / B** (Game Boy, Game Boy Color, GBA or DS): pick a ROM; the Lab finds its save in `/Saves` by itself.
- **SELECT** on the cartridge screen uses the Gen 1–3 cartridge in the slot.
- Buttons: A menu (move, summary, release), Y one/many (green cursor: A marks, Y acts on the marked ones), X summary, L/R box, SELECT whole box, START save, B back.
- Before any save is written, the save as it was goes to `/Saves/ptlab/common/backup/` (or next to it as `.ptlbak`). If no backup can be made, nothing is written.

### What's in it
Trade (Gens 1–5), Transfer (Time Capsule, Pal Park, Poké Transfer), item PC (Gens 2–5), the Gen 3 Pokémon Box with its four reward Eggs, trade evolutions with move learning, summaries, and Gen 1–3 cartridges.

### Checked in simulation only
- the save libraries, against PKHeX
- the firmware, in a full-system simulation
- the Pocket file path and PSRAM, against models of APF and the PSRAM chips
- the cartridge bus, against cartridge models

The build meets timing. **Unknown until it runs on a Pocket:**
- bridge timing
- whether the Pocket creates the `ptlab` folders
- the PSRAM timing
- the cartridge bus

See `docs/pocket.md`.
