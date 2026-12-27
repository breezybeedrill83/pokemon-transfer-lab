// tb.cpp - Verilator test bench for lab_soc.
//
//   obj/Vlab_soc SDROOT SCRIPT OUTPREFIX
//
// SDROOT is a folder standing in for the Pocket's SD card. SCRIPT lines:
//   slot N FRAME /Assets/gba/common/X.gba      data slot N holds that file from FRAME on
//   press FRAME KEYS                           KEYS: U D L R A B X Y l r s(select) t(start)
//   shot FRAME                                 write OUTPREFIX-FRAME.ppm
//   end FRAME                                  stop
//   cart gb|gba SAVEFILE ...                   a cartridge in the slot (see cart_model.h)
#include "Vlab_soc.h"
#include "verilated.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include "cart_model.h"

static CartModel cart;
struct Poke { int frame; unsigned off, val; };
static std::vector<Poke> pokes;            // cartpoke FRAME OFFSET VALUE: the save changes under the Lab

static std::vector<uint32_t> work(1 << 19);    // 2 MiB
static std::string sdroot;

struct Slot { std::string path; int from_frame = 0; };
static std::map<int, Slot> slots;              // the Pocket's data slots

static void mkdirs(const std::string &p)
{
    for (size_t i = 1; i < p.size(); i++)
        if (p[i] == '/') mkdir(p.substr(0, i).c_str(), 0755);
}
static uint8_t wb(uint32_t a) { return (work[(a >> 2) & 0x7FFFF] >> (8 * (a & 3))) & 0xFF; }
static void wwb(uint32_t a, uint8_t v)
{
    uint32_t &w = work[(a >> 2) & 0x7FFFF];
    w = (w & ~(0xFFu << (8 * (a & 3)))) | ((uint32_t)v << (8 * (a & 3)));
}
static std::string wstr(uint32_t a)
{
    std::string s;
    for (uint32_t i = 0; i < 1024; i++) { uint8_t c = wb(a + i); if (!c) break; s += (char)c; }
    return s;
}

// Carry out one file command; returns the result code (0 = ok).
static uint32_t last_size;
static uint32_t host_size(const std::string &h) { struct stat st; return stat(h.c_str(), &st) ? 0 : (uint32_t)st.st_size; }
static int file_command(int cmd, int slot, uint32_t addr, uint32_t len, uint32_t off, int frame)
{
    last_size = 0;
    addr -= 0x10000000;
    if (cmd == 0x0190) {                      // path of a slot
        auto it = slots.find(slot);
        if (it == slots.end() || frame < it->second.from_frame) return 2;
        const std::string &p = it->second.path;
        for (size_t i = 0; i <= p.size(); i++) wwb(addr + i, i < p.size() ? p[i] : 0);
        last_size = host_size(sdroot + p);
        return 0;
    }
    if (cmd == 0x0192) {                      // open a file into a slot: len = flags, off = size
        std::string p = wstr(addr);
        if (p.empty() || p[0] != '/' || p.back() == '/') { printf("[tb] open: bad path '%s'\n", p.c_str()); return 4; }
        std::string host = sdroot + p;
        FILE *f = fopen(host.c_str(), "rb");
        if (!f && (len & 1)) { mkdirs(host); f = fopen(host.c_str(), "wb"); }
        if (!f) { printf("[tb] open %s: not found\n", p.c_str()); return 3; }   // as the Pocket: 3
        fclose(f);
        if (len & 2) { if (truncate(host.c_str(), off)) return 5; }          // bit 1: set the size
        slots[slot].path = p;
        slots[slot].from_frame = 0;
        last_size = host_size(host);
        printf("[tb] slot %d = %s (%u bytes)\n", slot, p.c_str(), last_size);
        return 0;
    }
    auto it = slots.find(slot);
    if (it == slots.end()) return 2;
    std::string host = sdroot + it->second.path;
    if (cmd == 0x0180) {                      // read
        FILE *f = fopen(host.c_str(), "rb");
        if (!f) return 4;
        fseek(f, off, SEEK_SET);
        std::vector<uint8_t> buf(len);
        size_t n = fread(buf.data(), 1, len, f);
        fclose(f);
        for (size_t i = 0; i < n; i++) wwb(addr + i, buf[i]);
        printf("[tb] read slot %d: %zu bytes\n", slot, n);
        return n == len ? 0 : 5;
    }
    if (cmd == 0x0184) {                      // write
        FILE *f = fopen(host.c_str(), "r+b");
        if (!f) { mkdirs(host); f = fopen(host.c_str(), "wb"); }
        if (!f) return 4;
        fseek(f, off, SEEK_SET);
        std::vector<uint8_t> buf(len);
        for (uint32_t i = 0; i < len; i++) buf[i] = wb(addr + i);
        fwrite(buf.data(), 1, len, f);
        fclose(f);
        printf("[tb] wrote slot %d (%s): %u bytes\n", slot, it->second.path.c_str(), len);
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: Vlab_soc SDROOT SCRIPT OUTPREFIX\n"); return 2; }
    sdroot = argv[1];
    std::map<int, uint32_t> presses;
    std::vector<int> shots;
    int end_frame = 600;
    std::ifstream sc(argv[2]);
    std::string line;
    while (std::getline(sc, line)) {
        std::istringstream ss(line);
        std::string k; ss >> k;
        if (k == "slot") {                    // slot N FRAME PATH (the path may hold spaces)
            int n, fr; ss >> n >> fr; std::string p; std::getline(ss, p);
            size_t b = p.find_first_not_of(' '); p = b == std::string::npos ? "" : p.substr(b);
            slots[n] = { p, fr };
        }
        else if (k == "press") {
            int fr; std::string keys; ss >> fr >> keys; uint32_t m = 0;
            for (char c : keys) m |= c=='U'?1:c=='D'?2:c=='L'?4:c=='R'?8:c=='A'?16:c=='B'?32:c=='X'?64:c=='Y'?128:
                                     c=='l'?256:c=='r'?512:c=='s'?1024:c=='t'?2048:0;
            presses[fr] = m;
        }
        else if (k == "shot") { int fr; ss >> fr; shots.push_back(fr); }
        else if (k == "end") ss >> end_frame;
        else if (k == "cartpoke") { int f; unsigned o, v; ss >> f >> std::hex >> o >> v; pokes.push_back({f, o, v}); }
        else if (k == "cart") { std::string kind, f, a, b; ss >> kind >> f >> a >> b; cart.load(kind, f, a, b); }
    }

    Verilated::commandArgs(argc, argv);
    Vlab_soc *top = new Vlab_soc;
    top->resetn = 0; top->clk = 0; top->pix_ce = 0;
    for (int i = 0; i < 10; i++) { top->clk = !top->clk; top->eval(); }
    top->resetn = 1;

    std::vector<uint8_t> frame(320 * 288 * 3);
    int fr = 0, x = 0, y = 0, prev_vs = 0, pending = 0, cyc = 0, press_left = 0;
    uint32_t cur_keys = 0;
    struct { int cmd, slot; uint32_t addr, len, off; int wait; } job = {};
    uint64_t t = 0;
    while (fr <= end_frame) {
        top->pix_ce = (cyc++ & 3) == 0;
        // WORK memory: answer next cycle
        top->work_ack = 0;
        if (top->work_req) {
            uint32_t a = top->work_addr & 0x7FFFF;
            if (top->work_we) {
                for (int b = 0; b < 4; b++) if (top->work_be & (1 << b))
                    work[a] = (work[a] & ~(0xFFu << 8*b)) | (top->work_wdata & (0xFFu << 8*b));
            }
            top->work_rdata = work[a];
            top->work_ack = 1;
        }
        // file commands: done after a short delay
        top->file_done = 0;
        if (top->file_start && !pending) {
            job = { top->file_cmd, top->file_slot, top->file_addr, top->file_len, top->file_offset, 200 };
            pending = 1;
        } else if (pending && --job.wait == 0) {
            top->file_result = file_command(job.cmd, job.slot, job.addr, job.len, job.off, fr);
            top->file_size = last_size;
            top->file_done = 1;
            pending = 0;
        }
        uint32_t loaded = 0;
        for (auto &s : slots) if (fr >= s.second.from_frame && s.first < 32) loaded |= 1u << s.first;
        top->slots_loaded = loaded;
        top->rtc_date = (2026u << 16) | (12u << 8) | 27u;
        top->buttons = cur_keys;

        top->cart_power = 1;
        top->clk = 1; top->eval(); cart.step(top); top->eval();
        top->clk = 0; top->eval(); cart.step(top); top->eval();
        t++;

        if (top->dbg_valid) { putchar(top->dbg_byte); fflush(stdout); }
        if (top->pix_ce) {
            if (top->vga_de) {
                if (x < 320 && y < 288) {
                    uint8_t *p = &frame[(y * 320 + x) * 3];
                    p[0] = top->vga_r; p[1] = top->vga_g; p[2] = top->vga_b;
                }
                x++;
            }
            static int prev_de = 0;
            if (prev_de && !top->vga_de) { y++; x = 0; }
            prev_de = top->vga_de;
            if (top->vga_vs && !prev_vs) {
                for (int s : shots) if (s == fr) {
                    char name[512]; snprintf(name, sizeof name, "%s-%04d.ppm", argv[3], fr);
                    FILE *o = fopen(name, "wb");
                    fprintf(o, "P6 320 288 255\n"); fwrite(frame.data(), 1, frame.size(), o); fclose(o);
                }
                fr++; y = 0; x = 0;
                for (auto &pk : pokes) if (pk.frame == fr && pk.off < cart.ram.size()) { cart.ram[pk.off] = (uint8_t)pk.val; printf("[tb] cart byte %x = %x\n", pk.off, pk.val); }
                if (press_left > 0 && --press_left == 0) cur_keys = 0;
                if (presses.count(fr)) { cur_keys = presses[fr]; press_left = 3; }
            }
            prev_vs = top->vga_vs;
        }
    }
    cart.save();
    printf("[tb] %d frames, %llu cycles\n", fr, (unsigned long long)t);
    delete top;
    return 0;
}
