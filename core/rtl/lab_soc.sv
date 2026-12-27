// lab_soc.sv - Pokemon Transfer Lab: soft CPU, memories, text video, file mailbox.
//
// Memory map (CPU byte addresses)
//   0x0000_0000  RAM   256 KiB  program, data, stack (block RAM)
//   0x1000_0000  WORK  2 MiB    save files and the Box bank (on the Pocket: PSRAM;
//                               here an external port so the top level decides)
//   0x2000_0000  VRAM  40 x 36 text cells, 16 bits each: [7:0] char, [11:8] fg, [15:12] bg
//   0x3000_0000  IO
//        +0x00  buttons (read): bit 0 up, 1 down, 2 left, 3 right, 4 A, 5 B, 6 X, 7 Y,
//                               8 L, 9 R, 10 select, 11 start (Pocket cont1_key order)
//        +0x04  frame counter (read): counts vertical blanks
//        +0x10  file command (write starts it): 0x0190 path of slot, 0x0192 open file
//               into slot, 0x0180 read slot to WORK, 0x0184 write WORK to slot
//        +0x14  slot id      +0x18  WORK address   +0x1C  length   +0x20  file offset
//        +0x24  status (read): bit 0 busy, [15:8] result (0 = ok)
//        +0x28  slot loaded (read): bit n = data slot n holds a file
//        +0x2C  file size (read): size of the file the last command named
//               (on the Pocket, from the data slot table APF keeps)
//        +0x34  date (read): year << 16 | month << 8 | day (from the Pocket's clock)
//        +0x30  debug out (write): a byte to the simulation's console
//        +0x40  cartridge mode (write): 0 off, 1 Game Boy, 2 GBA (off between the two)
//        +0x44  cartridge address (write)   +0x48 write data (write) / read data (read)
//        +0x4C  cartridge command (write starts it): 1 GB read, 2 GB write,
//               3 GBA ROM halfword read, 4 GBA save byte read, 5 GBA save byte write
//        +0x50  cartridge status (read): bit 0 busy, 1 refused, [3:2] mode, 4 slot powered
//
// The file mailbox stands in for the Pocket's target commands (core_bridge_cmd).
// The top level carries a command out on file_* and answers with file_done.
module lab_soc #(
    parameter RAM_WORDS = 65536,              // 256 KiB
    parameter FIRMWARE  = "firmware.hex",
    parameter CLK_MHZ   = 50
) (
    input  logic        clk,
    input  logic        resetn,

    // WORK memory port (32-bit words, byte enables)
    output logic        work_req,
    output logic        work_we,
    output logic [3:0]  work_be,
    output logic [20:0] work_addr,            // word address, 2 MiB
    output logic [31:0] work_wdata,
    input  logic [31:0] work_rdata,
    input  logic        work_ack,

    // buttons
    input  logic [15:0] buttons,

    // file commands
    output logic        file_start,
    output logic [15:0] file_cmd,
    output logic [15:0] file_slot,
    output logic [31:0] file_addr,
    output logic [31:0] file_len,
    output logic [31:0] file_offset,
    input  logic        file_done,
    input  logic [7:0]  file_result,
    input  logic [31:0] slots_loaded,
    input  logic [31:0] file_size,
    input  logic [31:0] rtc_date,

    // cartridge connector (the top level joins out/dir into the tri-state pins)
    input  logic        cart_power,
    output logic [7:0]  cart_b3_out, output logic cart_b3_dir, input logic [7:0] cart_b3_in,
    output logic [7:0]  cart_b2_out, output logic cart_b2_dir, input logic [7:0] cart_b2_in,
    output logic [7:0]  cart_b1_out, output logic cart_b1_dir, input logic [7:0] cart_b1_in,
    output logic [3:0]  cart_b0_out,
    output logic        cart_pin30_out, output logic cart_pin30_dir,
    output logic        cart_pin30_release,

    // video, 320 x 288 visible
    input  logic        pix_ce,               // one pixel per enable
    output logic [7:0]  vga_r, vga_g, vga_b,
    output logic        vga_hs, vga_vs, vga_de,

    // debug console
    output logic        dbg_valid,
    output logic [7:0]  dbg_byte
);
    // ---------------------------------------------------------------- CPU
    logic        mem_valid, mem_instr, mem_ready;
    logic [31:0] mem_addr, mem_wdata, mem_rdata;
    logic [3:0]  mem_wstrb;

    picorv32 #(
        .ENABLE_MUL(1), .ENABLE_DIV(1), .COMPRESSED_ISA(1), .BARREL_SHIFTER(1),
        .ENABLE_IRQ(0), .PROGADDR_RESET(32'h0), .STACKADDR(RAM_WORDS * 4)
    ) cpu (
        .clk(clk), .resetn(resetn),
        .mem_valid(mem_valid), .mem_instr(mem_instr), .mem_ready(mem_ready),
        .mem_addr(mem_addr), .mem_wdata(mem_wdata), .mem_wstrb(mem_wstrb), .mem_rdata(mem_rdata),
        .mem_la_read(), .mem_la_write(), .mem_la_addr(), .mem_la_wdata(), .mem_la_wstrb(),
        .pcpi_valid(), .pcpi_insn(), .pcpi_rs1(), .pcpi_rs2(),
        .pcpi_wr(1'b0), .pcpi_rd(32'h0), .pcpi_wait(1'b0), .pcpi_ready(1'b0),
        .irq(32'h0), .eoi(), .trace_valid(), .trace_data()
    );

    wire sel_ram  = mem_addr[31:28] == 4'h0;
    wire sel_work = mem_addr[31:28] == 4'h1;
    wire sel_vram = mem_addr[31:28] == 4'h2;
    wire sel_io   = mem_addr[31:28] == 4'h3;

    // ---------------------------------------------------------------- RAM
    logic [31:0] ram [0:RAM_WORDS-1];
    initial $readmemh(FIRMWARE, ram);
    logic [31:0] ram_q;
    logic        ram_ack;
    always_ff @(posedge clk) begin
        ram_ack <= 1'b0;
        if (mem_valid && sel_ram && !ram_ack) begin
            ram_q <= ram[mem_addr[$clog2(RAM_WORDS)+1:2]];
            for (int b = 0; b < 4; b++)
                if (mem_wstrb[b]) ram[mem_addr[$clog2(RAM_WORDS)+1:2]][8*b +: 8] <= mem_wdata[8*b +: 8];
            ram_ack <= 1'b1;
        end
    end

    // ---------------------------------------------------------------- WORK
    assign work_req   = mem_valid && sel_work && !work_ack;
    assign work_we    = |mem_wstrb;
    assign work_be    = mem_wstrb;
    assign work_addr  = mem_addr[22:2];
    assign work_wdata = mem_wdata;

    // ---------------------------------------------------------------- VRAM
    // Two 16-bit cells per 32-bit word: cell 2k in bits 15:0, cell 2k+1 in 31:16.
    // (PicoRV32 gives word addresses; halfword stores come as byte enables.)
    localparam COLS = 40, ROWS = 36;
    logic [31:0] vram [0:COLS*ROWS/2-1];
    initial for (int i = 0; i < COLS*ROWS/2; i++) vram[i] = 32'h0F200F20;
    logic [31:0] vram_cpu_q;
    logic        vram_ack;
    always_ff @(posedge clk) begin
        vram_ack <= 1'b0;
        if (mem_valid && sel_vram && !vram_ack) begin
            vram_cpu_q <= vram[mem_addr[11:2]];
            for (int b = 0; b < 4; b++)
                if (mem_wstrb[b]) vram[mem_addr[11:2]][8*b +: 8] <= mem_wdata[8*b +: 8];
            vram_ack <= 1'b1;
        end
    end

    // ---------------------------------------------------------------- IO
    logic [31:0] io_q;
    logic        io_ack;
    logic [31:0] frames;
    logic        busy;
    logic [7:0]  result;
    logic [31:0] fsize;
    logic [1:0]  c_mode_req, c_mode;
    logic        c_mode_we, c_start, c_busy, c_refused;
    logic [2:0]  c_cmd;
    logic [23:0] c_addr;
    logic [7:0]  c_wdata;
    logic [15:0] c_rdata;
    cart_bus #(.CLK_MHZ(CLK_MHZ)) cart (
        .clk, .resetn, .cart_power,
        .mode_req(c_mode_req), .mode_we(c_mode_we), .cmd(c_cmd), .cmd_start(c_start),
        .addr(c_addr), .wdata(c_wdata), .rdata(c_rdata), .busy(c_busy), .mode(c_mode),
        .refused(c_refused),
        .b3_out(cart_b3_out), .b3_dir(cart_b3_dir), .b3_in(cart_b3_in),
        .b2_out(cart_b2_out), .b2_dir(cart_b2_dir), .b2_in(cart_b2_in),
        .b1_out(cart_b1_out), .b1_dir(cart_b1_dir), .b1_in(cart_b1_in),
        .b0_out(cart_b0_out), .pin30_out(cart_pin30_out), .pin30_dir(cart_pin30_dir),
        .pin30_release(cart_pin30_release));
    always_ff @(posedge clk) begin
        io_ack     <= 1'b0;
        file_start <= 1'b0;
        c_mode_we  <= 1'b0;
        c_start    <= 1'b0;
        dbg_valid  <= 1'b0;
        if (!resetn) begin
            busy <= 1'b0; result <= 8'h0;
        end else begin
            if (file_done) begin busy <= 1'b0; result <= file_result; fsize <= file_size; end
            if (mem_valid && sel_io && !io_ack) begin
                io_ack <= 1'b1;
                case (mem_addr[7:0])
                    8'h00: io_q <= {16'h0, buttons};
                    8'h04: io_q <= frames;
                    8'h24: io_q <= {16'h0, result, 7'h0, busy};
                    8'h28: io_q <= slots_loaded;
                    8'h2C: io_q <= fsize;
                    8'h34: io_q <= rtc_date;
                    8'h48: io_q <= {16'h0, c_rdata};
                    8'h50: io_q <= {27'h0, cart_power, c_mode, c_refused, c_busy | c_start};
                    default: io_q <= 32'h0;
                endcase
                if (|mem_wstrb) case (mem_addr[7:0])
                    8'h10: begin file_cmd <= mem_wdata[15:0]; file_start <= 1'b1; busy <= 1'b1; end
                    8'h14: file_slot   <= mem_wdata[15:0];
                    8'h18: file_addr   <= mem_wdata;
                    8'h1C: file_len    <= mem_wdata;
                    8'h20: file_offset <= mem_wdata;
                    8'h30: begin dbg_byte <= mem_wdata[7:0]; dbg_valid <= 1'b1; end
                    8'h40: begin c_mode_req <= mem_wdata[1:0]; c_mode_we <= 1'b1; end
                    8'h44: c_addr  <= mem_wdata[23:0];
                    8'h48: c_wdata <= mem_wdata[7:0];
                    8'h4C: begin c_cmd <= mem_wdata[2:0]; c_start <= 1'b1; end
                    default: ;
                endcase
            end
        end
    end

    always_comb begin
        mem_ready = ram_ack | (sel_work & work_ack) | vram_ack | io_ack;
        mem_rdata = sel_ram  ? ram_q :
                    sel_work ? work_rdata :
                    sel_vram ? vram_cpu_q :
                               io_q;
    end

    // ---------------------------------------------------------------- video
    // 320 x 288 visible inside 400 x 300 (timing for simulation; the Pocket's
    // scaler takes its own from the top level)
    localparam HV = 320, HT = 400, VV = 288, VT = 300;
    logic [8:0] hc, vc;
    logic [7:0] font [0:1023];
    initial $readmemh("font8x8.hex", font);
    logic [23:0] pal [0:15];
    initial begin
        pal[0]  = 24'h101820; pal[1]  = 24'hf8f8f8; pal[2]  = 24'h3060c0; pal[3]  = 24'hd03030;
        pal[4]  = 24'h30a050; pal[5]  = 24'he8c040; pal[6]  = 24'h888898; pal[7]  = 24'h202838;
        pal[8]  = 24'h70a8f0; pal[9]  = 24'hf09090; pal[10] = 24'h204070; pal[11] = 24'h604020;
        pal[12] = 24'hb0b0c0; pal[13] = 24'h80d8a0; pal[14] = 24'hf0e0a0; pal[15] = 24'hffffff;
    end
    logic [15:0] tcell;
    logic [7:0]  glyph_row;
    logic [2:0]  px;
    logic        vis;
    always_ff @(posedge clk) begin
        if (!resetn) begin hc <= 0; vc <= 0; frames <= 0; end
        else if (pix_ce) begin
            if (hc == HT - 1) begin
                hc <= 0;
                if (vc == VT - 1) begin vc <= 0; end
                else vc <= vc + 1;
                if (vc == VV - 1) frames <= frames + 1;
            end else hc <= hc + 1;
            // stage 1: tcell and glyph row
            begin
                logic [10:0] idx;
                idx = (vc[8:3]) * COLS + hc[8:3];
                tcell <= idx[0] ? vram[idx[10:1]][31:16] : vram[idx[10:1]][15:0];
            end
            px        <= hc[2:0];
            vis       <= hc < HV && vc < VV;
            vga_hs    <= hc >= HV + 16 && hc < HV + 48;
            vga_vs    <= vc >= VV + 2 && vc < VV + 4;
        end
    end
    assign glyph_row = font[{tcell[6:0], vc[2:0]}];
    always_comb begin
        logic on;
        on = glyph_row[px];
        {vga_r, vga_g, vga_b} = vis ? (on ? pal[tcell[11:8]] : pal[tcell[15:12]]) : 24'h0;
        vga_de = vis;
    end
endmodule
