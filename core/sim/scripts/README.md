# Simulation scripts

Each script drives the simulated Lab (`core/sim/obj/Vlab_soc SDROOT SCRIPT OUTPREFIX`).
SDROOT is a folder laid out like the Pocket's SD card; put copies of your own
saves where the script's ROM paths point (`/Assets/x/common/NAME.ext` ->
`/Saves/x/common/NAME.sav`).

| Script | What it does | Saves it needs |
|---|---|---|
| box.txt | Box mode: deposit a box, take a gift, save | a Gen 3 save |
| trade.txt | Gen 3 trade, box moved, save | two Gen 3 saves |
| gift.txt | menu shows GIFT!, Box opens on the gift box | a Gen 3 save, a bank with a gift |
| run45.txt | Transfer Platinum -> Black 2: one, then a box (HM knowers stay), save | Pokemon Platinum, Pokemon Black 2 |
| run12.txt | Time Capsule Red -> Silver, a Gen 2 Pokemon refused, save | Red, Silver |
| run34.txt | Pal Park Emerald -> Diamond, a box, save | Emerald, Diamond |
| runpc.txt | Item PC Platinum -> HeartGold: 1, all, 10, save | Pt, HG |
| runbox.txt | Box mode deposit, then Transfer from the Box to Diamond, save | LeafGreen, Diamond |
| runmart1.txt | Mart: 250 W typed in, then 1,100 W bought with Emerald's money | Emerald |
| runmart2.txt | Mart: items bought for Platinum, one refused for lack of Watts, save | Platinum, a pool with 1,200-1,999 W |
| runwalker.txt | Mart, Pokewalker pages: a Doduo looked at and bought, a Quiet Cave one refused without the National Dex, save | HeartGold, a pool with Watts |
| runticket.txt | Event tickets: one not active turned on, one added, save | FireRed |
| runcard.txt | e-Reader: two trainers (the second replaces the first) and a Berry, save | Ruby |
| runmix.txt | Record mixing Ruby and Emerald, both saved | Ruby, Emerald |
| runprize1.txt | Mart: Stadium's Psyduck looked at and bought, Surf taught to a boxed Pikachu | Red, a pool with 10,000 W or more |
| runprize2.txt | Mart: Stadium 2's Gligar | Gold, a pool with 6,000 W or more |
| runprize4.txt | Mart: Ranger's Manaphy Egg | Diamond, a pool with 10,000 W or more |
| runpika.txt | Mart: Pikachu 2 GS sends Gold a Rare Candy (999 W); a second gift refused | Gold with Mystery Gift unlocked, a pool with 999 W or more |

Key letters: U D L R (pad), A B X Y, l r (shoulders), s (select), t (start).

## Cartridge runs (docs/cartridge.md)

Run from a folder holding `cart.sav` (a copy of a save, standing in for the cartridge's memory) and the SD folder:

| Script | Cartridge | SD game |
|---|---|---|
| cartgb.txt | Red (MBC3) | Blue: `sd/Saves/gb/common/Blue.sav` |
| cartgbc.txt | Crystal (MBC3 + clock) | Gold: `sd/Saves/gbc/common/Gold.sav` |
| cartchanged.txt | Crystal, its save changed before saving: must write nothing | Gold |
| cartgba.txt | Ruby (Macronix Flash) | Sapphire: `sd/Saves/gba/common/Sapphire.sav` |
| cartmix.txt | Ruby, its records mixed | Sapphire |
| cartsanyo.txt | LeafGreen (Sanyo Flash) | FireRed: `sd/Saves/gba/common/FireRed.sav` |
