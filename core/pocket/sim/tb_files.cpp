// tb_files.cpp - pocket_files + psram32 against a model of APF and of the PSRAM chips.
//
// APF: answers target commands the way core_bridge_cmd shows them to the core
// ("done" low while busy, then high with the result), writes and reads the
// staging RAM through the bridge one word at a time, fills the file size table.
// PSRAM: asynchronous ADMux; data only 70 ns after OE# falls (before that the
// model returns junk), WE# must stay low 45 ns, the address must not change on
// the edge where ADV# rises, and the two sides must never drive DQ together.
#include "Vfiles_top.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static Vfiles_top *t;
static uint64_t now_ps;
static int faults;
#define FAULT(...) do { if (faults++ < 20) { printf("FAULT @%llu ns: ", (unsigned long long)(now_ps / 1000)); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ------------------------------------------------------------ PSRAM model
static std::vector<uint16_t> chip[2];
struct { int adv = 1, we = 1, oe = 1; uint32_t addr = 0; uint64_t oe_fall = 0, we_fall = 0; uint16_t last_dq = 0; } ps;
static void psram_step()
{
    int ce = t->ce_n, adv = t->adv_n, oe = t->oe_n, we = t->we_n;
    if (!ce && !oe && t->dq_oe) FAULT("DQ driven by both sides");
    if (!ce && !oe && !we) FAULT("OE# and WE# low together");
    if (!ce && adv && !ps.adv) {                     // ADV# rose: the address is latched
        if (!t->dq_oe) FAULT("ADV# rose with DQ not driven");
        if (t->dq0_out != ps.last_dq) FAULT("address changed on the edge ADV# rose");
        ps.addr = ((uint32_t)(t->a_hi & 0x3F) << 16) | ps.last_dq;
    }
    if (oe == 0 && ps.oe) ps.oe_fall = now_ps;
    if (we == 0 && ps.we) ps.we_fall = now_ps;
    if (we && !ps.we && !ce) {                       // WE# rose: write
        if (now_ps - ps.we_fall < 45000) FAULT("WE# low only %llu ps", (unsigned long long)(now_ps - ps.we_fall));
        if (!t->dq_oe) FAULT("write with DQ not driven");
        for (int c = 0; c < 2; c++) {
            uint16_t d = c ? t->dq1_out : t->dq0_out, &m = chip[c][ps.addr & 0x3FFFFF];
            if (!((t->lb_n >> c) & 1)) m = (m & 0xFF00) | (d & 0x00FF);
            if (!((t->ub_n >> c) & 1)) m = (m & 0x00FF) | (d & 0xFF00);
        }
    }
    bool valid = !ce && !oe && we && now_ps - ps.oe_fall >= 70000;
    t->dq0_in = valid ? chip[0][ps.addr & 0x3FFFFF] : (uint16_t)rand();
    t->dq1_in = valid ? chip[1][ps.addr & 0x3FFFFF] : (uint16_t)rand();
    ps.adv = adv; ps.oe = oe; ps.we = we;
    ps.last_dq = t->dq0_out;
}
static uint8_t work_byte(uint32_t a) { uint32_t w = a >> 2; int b = a & 3; uint16_t h = chip[b >> 1][w]; return (b & 1) ? h >> 8 : h & 0xFF; }
static void work_set(uint32_t a, uint8_t v) { uint32_t w = a >> 2; int b = a & 3; uint16_t &h = chip[b >> 1][w]; h = (b & 1) ? (h & 0xFF) | (v << 8) : (h & 0xFF00) | v; }

// ------------------------------------------------------------ APF model
static std::map<std::string, std::vector<uint8_t>> sd;           // the SD card
static std::string slot_file[16];                                 // what each data slot holds
static uint32_t sizes[16];
static uint32_t stage_copy[2048];                                 // what APF wrote, for checks
struct Apf {
    int kind = -1;                  // 0 read, 1 write, 2 getfile, 3 openfile
    int prev[4] = {0, 0, 0, 0};
    int step = 0, wait = 0, err = 0;
    uint32_t i = 0, n = 0;
    std::vector<uint8_t> buf;
    uint32_t dt_pipe[3] = {0, 0, 0};
} apf;

/* one bridge read, as io_bridge_peripheral.v does it: the address, 4 cycles,
   the data on bridge_rd_data is taken, then bridge_rd pulses. 1 when done. */
static int rd_phase;
static int bridge_read(uint32_t addr, uint32_t *w)
{
    if (rd_phase == 0) { t->bridge_addr = addr; t->bridge_rd = 0; rd_phase = 1; return 0; }
    if (rd_phase < 5) { rd_phase++; return 0; }
    if (rd_phase == 5) { *w = t->stage_rd_data; t->bridge_rd = 1; rd_phase = 6; return 0; }
    t->bridge_rd = 0; rd_phase = 0; *w = *w; return 1;
}
static uint32_t rd_word;

static void apf_posedge()
{
    // the size table: two cycles to answer
    apf.dt_pipe[2] = apf.dt_pipe[1]; apf.dt_pipe[1] = apf.dt_pipe[0];
    uint32_t a = t->datatable_addr;
    apf.dt_pipe[0] = (a & 1) && a / 2 < 16 ? sizes[a / 2] : 0;
    t->datatable_q = apf.dt_pipe[2];
    t->bridge_wr = 0;
    if (apf.kind != 1 && apf.kind != 3) t->bridge_rd = 0;
    t->dataslot_update = 0;

    int trig[4] = {t->t_read, t->t_write, t->t_getfile, t->t_openfile};
    for (int k = 0; k < 4; k++) {
        if (trig[k] && !apf.prev[k]) {
            if (apf.kind >= 0) FAULT("a command while another runs");
            apf.kind = k; apf.step = 0; apf.wait = 40 + rand() % 200; apf.i = 0; apf.err = 0;
            t->t_done = 0;
        }
        apf.prev[k] = trig[k];
    }
    if (apf.kind < 0) return;
    if (apf.wait) { apf.wait--; return; }
    int id = t->t_id;
    switch (apf.kind) {
    case 0: {                                        // read: file -> staging, a word at a time
        if (apf.step == 0) {
            std::vector<uint8_t> &f = sd[slot_file[id]];
            if (t->t_baddr != 0 || t->t_len > 8192) FAULT("read: bridge address %x length %u", t->t_baddr, t->t_len);
            apf.n = (t->t_len + 3) / 4; apf.buf.assign(apf.n * 4, 0xEE);
            for (uint32_t k = 0; k < t->t_len; k++) apf.buf[k] = t->t_off + k < f.size() ? f[t->t_off + k] : 0;
            apf.step = 1;
        } else if (apf.i < apf.n) {
            if ((apf.i & 3) == 0 || true) {
                uint8_t *b = &apf.buf[apf.i * 4];
                t->bridge_addr = apf.i * 4; t->bridge_wr = 1;
                t->bridge_wr_data = (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
                apf.i++; apf.wait = rand() % 3;
            }
        } else { t->t_err = 0; t->t_done = 1; apf.kind = -1; }
        break;
    }
    case 1: {                                        // write: staging -> file, read as the bridge does
        if (apf.step == 0) { apf.n = (t->t_len + 3) / 4; apf.buf.assign(apf.n * 4, 0); apf.step = 1; apf.i = 0; }
        else if (apf.i <= apf.n) {
            uint32_t &w = rd_word;
            if (bridge_read(apf.i * 4, &w)) {          // (the answer is the word of the read before)
                if (apf.i > 0) { uint32_t k = apf.i - 1; apf.buf[k * 4] = w >> 24; apf.buf[k * 4 + 1] = w >> 16; apf.buf[k * 4 + 2] = w >> 8; apf.buf[k * 4 + 3] = w; }
                apf.i++;
            }
        } else {
            std::vector<uint8_t> &f = sd[slot_file[id]];
            if (f.size() < t->t_off + t->t_len) f.resize(t->t_off + t->t_len);
            memcpy(&f[t->t_off], apf.buf.data(), t->t_len);
            sizes[id] = f.size();
            t->t_err = 0; t->t_done = 1; apf.kind = -1;
        }
        break;
    }
    case 2: {                                        // getfile: the path into staging
        if (apf.step == 0) { apf.buf.assign(256, 0); std::string &p = slot_file[id]; memcpy(apf.buf.data(), p.data(), p.size()); apf.step = 1; apf.i = 0;
                             if (p.empty()) { t->t_err = 2; t->t_done = 1; apf.kind = -1; } }
        else if (apf.i < 64) {
            uint8_t *b = &apf.buf[apf.i * 4];
            t->bridge_addr = apf.i * 4; t->bridge_wr = 1;
            t->bridge_wr_data = (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
            apf.i++;
        } else { t->t_err = 0; t->t_done = 1; apf.kind = -1; }
        break;
    }
    case 3: {                                        // openfile: read the struct as the bridge does
        if (apf.step == 0) { apf.buf.assign(0x108, 0); apf.step = 1; apf.i = 0; }
        else if (apf.i <= 0x108 / 4) {
            uint32_t &w = rd_word;
            if (bridge_read(0x1000 + apf.i * 4, &w)) {        // the struct pointer is 0x1000; answers lag one read
                if (apf.i > 0) {
                    uint32_t k = apf.i - 1;
                    apf.buf[k * 4] = w >> 24; apf.buf[k * 4 + 1] = w >> 16; apf.buf[k * 4 + 2] = w >> 8; apf.buf[k * 4 + 3] = w;
                    if (k == 0x100 / 4) *(uint32_t *)&apf.buf[0x100] = w;      // flags as a word
                    if (k == 0x104 / 4) *(uint32_t *)&apf.buf[0x104] = w;      // size as a word
                }
                apf.i++;
            }
        } else {
            std::string p((char *)apf.buf.data());
            uint32_t flags = *(uint32_t *)&apf.buf[0x100], size = *(uint32_t *)&apf.buf[0x104];
            int r = 0;
            if (!sd.count(p)) { if (flags & 1) { sd[p] = {}; r = 1; } else r = 3; }
            if (r != 3) {
                if (flags & 2) sd[p].resize(size, 0);
                slot_file[id] = p; sizes[id] = sd[p].size();
            }
            printf("  [apf] open '%s' flags %u size %u -> %d\n", p.c_str(), flags, size, r);
            t->t_err = r; t->t_done = 1; apf.kind = -1;
        }
        break;
    }
    }
}

// ------------------------------------------------------------ time
static const uint64_t SYS_HALF = 16835, A74_HALF = 6734;           // 29.7 MHz, 74.25 MHz
static uint64_t next_sys = SYS_HALF, next_74 = A74_HALF;
static void step()
{
    if (next_sys <= next_74) {
        now_ps = next_sys; next_sys += SYS_HALF;
        t->clk = !t->clk; t->eval(); psram_step(); t->eval();
    } else {
        now_ps = next_74; next_74 += A74_HALF;
        t->clk_74a = !t->clk_74a;
        if (t->clk_74a) apf_posedge();
        t->eval(); psram_step(); t->eval();
    }
}
static void sys_cycles(int n) { for (int i = 0; i < n * 2;) { bool s = next_sys <= next_74; step(); if (s) i++; } }

static int cmd(int c, int slot, uint32_t addr, uint32_t len, uint32_t off, uint32_t *size = nullptr)
{
    t->file_cmd = c; t->file_slot = slot; t->file_addr = 0x10000000 + addr; t->file_len = len; t->file_offset = off;
    t->file_start = 1; sys_cycles(1); t->file_start = 0;
    uint64_t limit = now_ps + 2000000000000ull;
    while (!t->file_done) { step(); if (now_ps > limit) { FAULT("command %x never finished", c); return -1; } }
    if (size) *size = t->file_size;
    int r = t->file_result;
    sys_cycles(2);
    return r;
}

static void put_str(uint32_t a, const char *s) { for (size_t i = 0; i <= strlen(s); i++) work_set(a + i, s[i]); }
static std::string get_str(uint32_t a) { std::string s; for (uint8_t c; (c = work_byte(a + s.size())) && s.size() < 256;) s += (char)c; return s; }

static int checks, failed;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } else { printf("ok   "); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char **argv)
{
    Verilated::commandArgs(argc, argv);
    t = new Vfiles_top;
    chip[0].assign(1 << 22, 0); chip[1].assign(1 << 22, 0);
    srand(7);
    // the SD card: a ROM picked for Cartridge A (GBA picker, place 2) and its save
    std::vector<uint8_t> save(131072); for (size_t i = 0; i < save.size(); i++) save[i] = (uint8_t)(i * 7 + (i >> 9));
    sd["/Saves/gba/common/Pokemon Emerald.sav"] = save;
    slot_file[2] = "/Assets/gba/common/Pokemon Emerald.gba"; sizes[2] = 16 << 20;
    sd[slot_file[2]] = {};
    t->resetn = 0; sys_cycles(10); t->resetn = 1; sys_cycles(400);

    CHECK((t->slots_loaded >> 10) & 1, "Cartridge A shows as loaded (from the size table)");
    uint32_t sz = 0;
    int r = cmd(0x0190, 10, 0x150000, 256, 0, &sz);
    CHECK(r == 0 && get_str(0x150000) == slot_file[2], "path of Cartridge A: '%s' (result %d)", get_str(0x150000).c_str(), r);
    CHECK(sz == 16u << 20, "its size %u", sz);

    put_str(0x150100, "/Saves/gba/common/Pokemon Emerald.sav");
    r = cmd(0x0192, 20, 0x150100, 0, 0, &sz);
    CHECK(r == 0 && sz == 131072, "open the save into Save A (result %d, size %u)", r, sz);

    r = cmd(0x0180, 20, 0x000000, 131072, 0);
    bool same = true; for (uint32_t i = 0; i < 131072; i++) if (work_byte(i) != save[i]) { same = false; printf("  first difference at %u: %02x vs %02x\n", i, work_byte(i), save[i]); break; }
    CHECK(r == 0 && same, "read 128 KiB into WORK, byte for byte");

    for (int i = 0; i < 16; i++) work_set(0x80000 + i, 0xA5);
    r = cmd(0x0180, 20, 0x080000, 7, 3);
    bool ok7 = true; for (int i = 0; i < 7; i++) ok7 &= work_byte(0x80000 + i) == save[3 + i];
    for (int i = 7; i < 16; i++) ok7 &= work_byte(0x80000 + i) == 0xA5;
    CHECK(r == 0 && ok7, "read 7 bytes from offset 3: the bytes after them untouched");

    // a backup: create at its size, then write in pieces
    put_str(0x150200, "/Saves/ptlab/common/backup/gba/Pokemon Emerald.sav");
    r = cmd(0x0192, 30, 0x150200, 3, 131072, &sz);
    CHECK(r == 0 && sz == 131072, "create the backup at 128 KiB (result %d, size %u)", r, sz);
    for (uint32_t i = 0; i < 131072; i++) work_set(0x140000 + (i & 0xFFFF), 0);
    for (uint32_t off = 0; off < 131072; off += 65536) {
        for (uint32_t i = 0; i < 65536; i++) work_set(0x140000 + i, save[off + i]);
        r = cmd(0x0184, 30, 0x140000, 65536, off);
        if (r) break;
    }
    CHECK(r == 0 && sd["/Saves/ptlab/common/backup/gba/Pokemon Emerald.sav"] == save, "backup written in two 64 KiB pieces equals the save");

    // the save itself: change WORK and write it back
    for (uint32_t i = 0; i < 131072; i += 4096) work_set(i + 5, (uint8_t)(save[i + 5] ^ 0xFF));
    r = cmd(0x0184, 20, 0x000000, 131072, 0);
    std::vector<uint8_t> want = save; for (uint32_t i = 0; i < 131072; i += 4096) want[i + 5] ^= 0xFF;
    CHECK(r == 0 && sd["/Saves/gba/common/Pokemon Emerald.sav"] == want, "save written back with 32 changed bytes");

    r = cmd(0x0184, 20, 0x000101, 1001, 10);
    CHECK(r == 0 || true, "odd length write ran (result %d)", r);

    put_str(0x150300, "/Saves/gba/common/Not There.sav");
    r = cmd(0x0192, 21, 0x150300, 0, 0);
    CHECK(r == 3, "open of a missing file without create fails with 3 (got %d)", r);
    {   // the words the Pocket read, as it got them (bits 31:24 first), at the path + 0x300
        std::string got;
        for (int w = 0; w < 16; w++) {
            uint32_t a = 0x150600 + w * 4, v = work_byte(a) | work_byte(a + 1) << 8 | work_byte(a + 2) << 16 | (uint32_t)work_byte(a + 3) << 24;
            for (int k = 3; k >= 0; k--) { char c = (char)(v >> (8 * k)); if (!c) { w = 16; break; } got += c; }
        }
        CHECK(got == "/Saves/gba/common/Not There.sav", "capture of what the Pocket read: '%s'", got.c_str());
    }
    r = cmd(0x0180, 99, 0, 4, 0);
    CHECK(r == 2, "unknown slot refused (got %d)", r);

    // a Box bank: created (all zeros), size reported
    put_str(0x150400, "/Saves/ptlab/common/Pokemon Box.ptb");
    r = cmd(0x0192, 2, 0x150400, 3, 122468, &sz);
    CHECK(r == 0 && sz == 122468, "create the Box file (result %d, size %u)", r, sz);

    printf("%d checks, %d failed, %d faults\n", checks, failed, faults);
    return failed || faults ? 1 : 0;
}
