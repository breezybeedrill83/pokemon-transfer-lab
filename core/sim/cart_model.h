// cart_model.h - a cartridge in the simulated Pocket slot.
//
//   cart gb  SAVEFILE TITLE TYPE     TITLE: ~ for a space; TYPE: 0x03 MBC1, 0x13 MBC3, 0x10 MBC3+RTC, 0x1B MBC5
//   cart gba SAVEFILE CODE CHIP      CODE: BPEE, AXVE...; CHIP: mx (Macronix C2 09) or sanyo (62 13)
//
// The save file is the cartridge's battery memory; it is written back when the
// simulation ends. The model checks the bus as it goes: both sides driving the
// same lines, a GBA ROM write, CS1# and CS2# low together, a Game Boy cartridge
// talked to while held in reset, and Flash programmed without being erased.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

struct CartModel {
    bool present = false, gba = false;
    std::string file;
    std::vector<uint8_t> rom, ram;
    int faults = 0, writes = 0;

    // Game Boy
    int type = 0, rom_bank = 1, ram_bank = 0, mbc1_mode = 0;
    bool ram_on = false;
    int prev_wr = 1;
    // GBA
    uint32_t latch = 0;
    int prev_cs1 = 1, prev_rd = 1, prev_gwr = 1;
    int fstate = 0, fbank = 0, busy = 0;
    uint8_t busy_val = 0;           // what reads give while busy (data polling)
    bool idmode = false, fprog = false, fbanksel = false;
    uint8_t maker = 0xC2, device = 0x09;
    int over_program = 0;

    void fault(const char *m) { if (faults++ < 10) printf("[cart] FAULT: %s\n", m); }

    bool load(const std::string &kind, const std::string &f, const std::string &a, const std::string &b)
    {
        present = true; gba = kind == "gba"; file = f;
        FILE *fp = fopen(f.c_str(), "rb");
        ram.assign(gba ? 0x20000 : 0x8000, 0xFF);
        if (fp) { size_t n = fread(ram.data(), 1, ram.size(), fp); fclose(fp); printf("[cart] %s save %s (%zu bytes)\n", kind.c_str(), f.c_str(), n); }
        if (!gba) {
            rom.assign(0x100000, 0);
            type = (int)strtol(b.c_str(), nullptr, 0);
            for (size_t i = 0; i < 16 && i < a.size(); i++) rom[0x134 + i] = a[i] == '~' ? ' ' : a[i];   // ~ stands for a space
            rom[0x147] = type; rom[0x148] = 5; rom[0x149] = 3; rom[0x14A] = 1;
            uint8_t x = 0; for (int i = 0x134; i <= 0x14C; i++) x = x - rom[i] - 1;
            rom[0x14D] = x;
        } else {
            rom.assign(0x100000, 0);
            const char *title = "POKEMON EMER";
            if (a.rfind("AXV", 0) == 0) title = "POKEMON RUBY";
            if (a.rfind("AXP", 0) == 0) title = "POKEMON SAPP";
            if (a.rfind("BPR", 0) == 0) title = "POKEMON FIRE";
            if (a.rfind("BPG", 0) == 0) title = "POKEMON LEAF";
            for (int i = 0; i < 12; i++) rom[0xA0 + i] = title[i];
            for (int i = 0; i < 4; i++) rom[0xAC + i] = a[i];
            rom[0xB0] = '0'; rom[0xB1] = '1'; rom[0xB2] = 0x96;
            uint8_t c = 0; for (int i = 0xA0; i <= 0xBC; i++) c = c - rom[i];
            rom[0xBD] = (uint8_t)(c - 0x19);
            if (b == "sanyo") { maker = 0x62; device = 0x13; }
        }
        return true;
    }

    void save()
    {
        if (!present) return;
        FILE *fp = fopen(file.c_str(), "wb");
        if (fp) { fwrite(ram.data(), 1, ram.size(), fp); fclose(fp); }
        printf("[cart] wrote %s; %d writes, %d faults\n", file.c_str(), writes, faults);
    }

    // ------------------------------------------------------------ Game Boy
    int gb_ram_index(uint16_t a) const
    {
        int bank = ram_bank;
        if (type <= 3 && mbc1_mode == 0) bank = 0;
        return ((bank & 3) << 13) | (a & 0x1FFF);
    }
    void gb_write(uint16_t a, uint8_t v, bool cs)
    {
        if (a < 0x2000) ram_on = (v & 0x0F) == 0x0A;
        else if (a < 0x4000) rom_bank = v;
        else if (a < 0x6000) ram_bank = v;
        else if (a < 0x8000) { if (type <= 3) mbc1_mode = v & 1; }
        else if (a >= 0xA000 && a < 0xC000) {
            if (!cs) { fault("GB SRAM write without /CS"); return; }
            if (!ram_on) { fault("GB SRAM write with RAM disabled"); return; }
            if ((type == 0x10 || type == 0x13) && ram_bank > 3) { fault("GB write into MBC3 RTC register"); return; }
            ram[gb_ram_index(a)] = v; writes++;
        }
    }
    uint8_t gb_read(uint16_t a, bool cs) const
    {
        if (a < 0x4000) return rom[a];
        if (a < 0x8000) return rom[((rom_bank ? rom_bank : 1) * 0x4000 + (a - 0x4000)) % rom.size()];
        if (a >= 0xA000 && a < 0xC000 && cs && ram_on) {
            if ((type == 0x10 || type == 0x13) && ram_bank > 3) return 0x00;
            return ram[gb_ram_index(a)];
        }
        return 0xFF;
    }

    // ------------------------------------------------------------ GBA Flash
    uint8_t flash_read(uint16_t a)
    {
        if (busy > 0) { busy--; return busy_val; }    // data polling: DQ7 inverted until done
        if (idmode && a < 2) return a == 0 ? maker : device;
        return ram[(fbank << 16) | a];
    }
    void flash_write(uint16_t a, uint8_t v)
    {
        if (busy > 0) { fault("Flash written while busy"); return; }
        if (fprog) {
            uint8_t &c = ram[(fbank << 16) | a];
            if ((c & v) != v) over_program++;
            c &= v; writes++; fprog = false; busy = 2; busy_val = (uint8_t)((v ^ 0x80) & 0x80); return;
        }
        if (fbanksel) {
            if (a != 0) fault("Flash bank select not at 0x0000");
            fbank = v & 1; fbanksel = false; return;
        }
        if (v == 0xF0) { fstate = 0; idmode = false; return; }
        switch (fstate) {
        case 0: fstate = (a == 0x5555 && v == 0xAA) ? 1 : 0; break;
        case 1: fstate = (a == 0x2AAA && v == 0x55) ? 2 : 0; break;
        case 2:
            fstate = 0;
            if (a != 0x5555) { fault("Flash command not at 0x5555"); break; }
            if (v == 0x90) idmode = true;
            else if (v == 0x80) fstate = 3;
            else if (v == 0xA0) fprog = true;
            else if (v == 0xB0) fbanksel = true;
            else fault("unknown Flash command");
            break;
        case 3: fstate = (a == 0x5555 && v == 0xAA) ? 4 : 0; break;
        case 4: fstate = (a == 0x2AAA && v == 0x55) ? 5 : 0; break;
        case 5:
            fstate = 0;
            if (v == 0x30) {
                uint32_t s = (fbank << 16) | (a & 0xF000);
                for (int i = 0; i < 0x1000; i++) ram[s + i] = 0xFF;
                writes++; busy = 20; busy_val = 0x00;
            } else if (v == 0x10) { fault("chip erase"); for (auto &c : ram) c = 0xFF; busy = 50; busy_val = 0x00; }
            else fault("unknown Flash erase command");
            break;
        }
    }

    // ------------------------------------------------------------ the pins, every half cycle
    template <class T> void step(T *t)
    {
        if (!present) return;
        int phi = (t->cart_b0_out >> 3) & 1, wr = (t->cart_b0_out >> 2) & 1,
            rd = (t->cart_b0_out >> 1) & 1, cs1 = t->cart_b0_out & 1;
        (void)phi;
        t->cart_b1_in = 0xFF; t->cart_b2_in = 0xFF; t->cart_b3_in = 0xFF;
        if (!gba) {
            if (!t->cart_pin30_release) { if (!rd || !wr) fault("GB cart strobed while held in reset"); prev_wr = wr; return; }
            uint16_t a = (uint16_t)((t->cart_b2_out << 8) | t->cart_b3_out);
            bool cs = !cs1;
            if (!rd) {
                if (!t->cart_b2_dir || !t->cart_b3_dir) fault("GB read with the address not driven");
                if (t->cart_b1_dir) fault("bus fight on D0-D7");
                t->cart_b1_in = gb_read(a, cs);
            }
            if (wr && !prev_wr) {
                if (!t->cart_b1_dir) fault("GB write with data not driven");
                gb_write(a, t->cart_b1_out, cs);
            }
            if (!rd && !wr) fault("GB /RD and /WR low together");
            prev_wr = wr;
            return;
        }
        int cs2 = t->cart_pin30_dir ? t->cart_pin30_out : 1;
        if (!cs1 && !cs2) fault("CS1# and CS2# low together");
        // ROM
        if (!cs1 && prev_cs1)
            latch = ((uint32_t)t->cart_b1_out << 16) | (t->cart_b2_out << 8) | t->cart_b3_out;
        if (!cs1 && !rd) {
            if (t->cart_b2_dir || t->cart_b3_dir) fault("bus fight on AD0-AD15");
            uint32_t o = (latch * 2) % rom.size();
            t->cart_b3_in = rom[o]; t->cart_b2_in = rom[o + 1];
        }
        if (!cs1 && rd && !prev_rd) latch++;
        if (!cs1 && wr && !prev_gwr) fault("GBA ROM write");
        // save
        if (!cs2) {
            uint16_t a = (uint16_t)((t->cart_b2_out << 8) | t->cart_b3_out);
            static int was_rd = 1;
            if (!rd) {
                if (t->cart_b1_dir) fault("bus fight on save data");
                static uint8_t held; if (was_rd) held = flash_read(a);
                t->cart_b1_in = held;
            }
            was_rd = rd;
            if (wr && !prev_gwr) {
                if (!t->cart_b1_dir) fault("GBA save write with data not driven");
                flash_write(a, t->cart_b1_out);
            }
        }
        prev_cs1 = cs1; prev_rd = rd; prev_gwr = wr;
    }
};
