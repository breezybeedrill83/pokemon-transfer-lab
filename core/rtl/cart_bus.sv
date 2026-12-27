// cart_bus.sv - one access at a time on the Pocket's cartridge connector.
//
// The firmware asks for single accesses (GB read/write, GBA ROM halfword read,
// GBA save byte read/write); this module holds the pin timing. Banking (MBC
// registers) and Flash command sequences are the firmware's job.
//
// Pin use, from Analogue's core_top template and the GB/GBA connector pinouts
// (see docs/cartridge.md):
//   bank3[7:0]  GB A0-A7      GBA AD0-AD7
//   bank2[7:0]  GB A8-A15     GBA AD8-AD15
//   bank1[7:0]  GB D0-D7      GBA A16-A23, and save data D0-D7
//   bank0[7:4]  PHI, /WR, /RD, /CS (GB: SRAM select; GBA: ROM select)
//   pin30       GB /RES (driven high, clamp released)     GBA /CS2 (save select)
//
// Each bank has out / in / dir (1 = the FPGA drives). The top level joins them
// into the template's tri-state ports. With mode 0 every pin is in the
// template's idle state: banks 1-3 inputs, strobes driven high, pin 30 clamp on.
//
// Safety:
//   * nothing is driven unless cart_power says the slot is powered and a mode
//     is set; a mode can change only through mode 0 (off)
//   * GBA writes are only ever save-space writes (CS2#); CS1# and CS2# are
//     never low together; ROM space is never written
//   * GB data lines are driven only during a write strobe
module cart_bus #(
    parameter int CLK_MHZ = 50
) (
    input  logic        clk,
    input  logic        resetn,
    input  logic        cart_power,          // APF 0x00B1: slot is powered

    // firmware side
    input  logic [1:0]  mode_req,            // 0 off, 1 GB, 2 GBA
    input  logic        mode_we,
    input  logic [2:0]  cmd,                 // 1 GB read, 2 GB write, 3 GBA ROM read16,
                                             // 4 GBA save read8, 5 GBA save write8
    input  logic        cmd_start,
    input  logic [23:0] addr,                // GB: 16-bit address; GBA ROM: halfword
                                             // address; GBA save: byte address (16-bit)
    input  logic [7:0]  wdata,
    output logic [15:0] rdata,
    output logic        busy,
    output logic [1:0]  mode,
    output logic        refused,             // last command was not allowed

    // connector
    output logic [7:0]  b3_out, output logic b3_dir, input logic [7:0] b3_in,
    output logic [7:0]  b2_out, output logic b2_dir, input logic [7:0] b2_in,
    output logic [7:0]  b1_out, output logic b1_dir, input logic [7:0] b1_in,
    output logic [3:0]  b0_out,              // {PHI, /WR, /RD, /CS}, always driven
    output logic        pin30_out, output logic pin30_dir,
    output logic        pin30_release        // cart_pin30_pwroff_reset
);
    // nanoseconds to clock cycles, at least 1
    function automatic int ns(input int t);
        int c;
        c = (t * CLK_MHZ + 999) / 1000;
        return c < 1 ? 1 : c;
    endfunction

    // GB: a 1 MHz bus; generous so slow MBC and SRAM chips keep up
    localparam int GB_SETUP = ns(240);       // address stable before /RD or /WR
    localparam int GB_PULSE = ns(480);       // /RD or /WR low
    localparam int GB_HOLD  = ns(240);       // address held after
    // GBA: as CartTools' tested timing, rounded up
    localparam int A_SETUP  = ns(40);
    localparam int A_LATCH  = ns(60);
    localparam int A_TURN   = ns(60);
    localparam int A_READ   = ns(160);
    localparam int A_WRITE  = ns(160);
    localparam int A_HOLD   = ns(100);

    typedef enum logic [3:0] {
        IDLE, GB_ADDR, GB_STROBE, GB_END,
        A_ADDR, A_CS, A_TURNAROUND, A_RD, A_WR, A_END
    } state_t;
    state_t st;
    logic [15:0] cnt;
    logic [2:0]  op;
    logic [23:0] a;
    logic [7:0]  wd;

    logic phi, wr_n, rd_n, cs_n, cs2_n;
    logic ad_drive, hi_drive, gb_data_drive;
    logic [15:0] ad_val;
    logic [7:0]  hi_val;

    assign busy = st != IDLE;

    always_ff @(posedge clk) begin
        if (!resetn) begin
            st <= IDLE; mode <= 2'd0; refused <= 1'b0; rdata <= 16'h0;
            phi <= 1'b1; wr_n <= 1'b1; rd_n <= 1'b1; cs_n <= 1'b1; cs2_n <= 1'b1;
            ad_drive <= 1'b0; hi_drive <= 1'b0; gb_data_drive <= 1'b0;
            ad_val <= 16'h0; hi_val <= 8'h0; cnt <= 16'h0;
        end else begin
            if (!cart_power) mode <= 2'd0;
            if (mode_we && st == IDLE) begin
                // only off -> GB, off -> GBA, or anything -> off
                if (mode_req == 2'd0 || mode == 2'd0) mode <= cart_power ? mode_req : 2'd0;
            end
            if (cnt != 0) cnt <= cnt - 1;
            case (st)
            IDLE: begin
                phi <= 1'b1; wr_n <= 1'b1; rd_n <= 1'b1; cs_n <= 1'b1; cs2_n <= 1'b1;
                gb_data_drive <= 1'b0;
                if (mode != 2'd2) begin ad_drive <= 1'b0; hi_drive <= 1'b0; end
                if (cmd_start) begin
                    op <= cmd; a <= addr; wd <= wdata;
                    refused <= 1'b0;
                    if (mode == 2'd1 && (cmd == 3'd1 || cmd == 3'd2)) begin
                        ad_val <= addr[15:0]; ad_drive <= 1'b1; phi <= 1'b0;
                        cnt <= GB_SETUP[15:0]; st <= GB_ADDR;
                    end else if (mode == 2'd2 && cmd >= 3'd3 && cmd <= 3'd5) begin
                        ad_drive <= 1'b1;
                        if (cmd == 3'd3) begin
                            ad_val <= addr[15:0]; hi_val <= addr[23:16]; hi_drive <= 1'b1;
                        end else begin
                            ad_val <= addr[15:0]; hi_val <= wdata; hi_drive <= (cmd == 3'd5);
                        end
                        cnt <= A_SETUP[15:0]; st <= A_ADDR;
                    end else refused <= 1'b1;
                end
            end
            // ---------------- Game Boy: flat address, /CS for A000-BFFF
            GB_ADDR: if (cnt == 0) begin
                phi <= 1'b1;
                cs_n <= !(a[15:13] == 3'b101);
                if (op == 3'd2) begin wr_n <= 1'b0; gb_data_drive <= 1'b1; end
                else rd_n <= 1'b0;
                cnt <= GB_PULSE[15:0]; st <= GB_STROBE;
            end
            GB_STROBE: if (cnt == 0) begin
                if (op == 3'd1) rdata <= {8'h00, b1_in};
                rd_n <= 1'b1; wr_n <= 1'b1;   // the cart latches writes on this edge
                cnt <= GB_HOLD[15:0]; st <= GB_END;
            end
            GB_END: if (cnt == 0) begin
                cs_n <= 1'b1; gb_data_drive <= 1'b0; phi <= 1'b1; st <= IDLE;
            end
            // ---------------- GBA: latch on CS fall, then RD or WR
            A_ADDR: if (cnt == 0) begin
                if (op == 3'd3) cs_n <= 1'b0; else cs2_n <= 1'b0;
                cnt <= A_LATCH[15:0]; st <= A_CS;
            end
            A_CS: if (cnt == 0) begin
                if (op == 3'd5) begin wr_n <= 1'b0; cnt <= A_WRITE[15:0]; st <= A_WR; end
                else begin cnt <= A_TURN[15:0]; st <= A_TURNAROUND; end
            end
            A_TURNAROUND: if (cnt == 0) begin
                rd_n <= 1'b0;
                if (op == 3'd3) ad_drive <= 1'b0;      // ROM data comes back on AD
                else hi_drive <= 1'b0;                 // save data comes back on A16-23
                cnt <= A_READ[15:0]; st <= A_RD;
            end
            A_RD: if (cnt == 0) begin
                rdata <= (op == 3'd3) ? {b2_in, b3_in} : {8'h00, b1_in};
                rd_n <= 1'b1;
                cnt <= A_HOLD[15:0]; st <= A_END;
            end
            A_WR: if (cnt == 0) begin
                wr_n <= 1'b1;
                cnt <= A_HOLD[15:0]; st <= A_END;
            end
            A_END: if (cnt == 0) begin
                cs_n <= 1'b1; cs2_n <= 1'b1; hi_drive <= 1'b0; ad_drive <= 1'b0; st <= IDLE;
            end
            default: st <= IDLE;
            endcase
        end
    end

    // pins
    always_comb begin
        // template idle
        b3_out = 8'h00; b3_dir = 1'b0;
        b2_out = 8'h00; b2_dir = 1'b0;
        b1_out = 8'h00; b1_dir = 1'b0;
        b0_out = 4'hF;
        pin30_out = 1'b0; pin30_dir = 1'b0; pin30_release = 1'b0;
        if (mode == 2'd1) begin
            b3_out = ad_val[7:0];  b3_dir = ad_drive;
            b2_out = ad_val[15:8]; b2_dir = ad_drive;
            b1_out = wd;           b1_dir = gb_data_drive;
            b0_out = {phi, wr_n, rd_n, cs_n};
            // /RES driven high with the clamp released (as CartTools, verified on a Pocket)
            pin30_out = 1'b1; pin30_dir = 1'b1; pin30_release = 1'b1;
        end else if (mode == 2'd2) begin
            b3_out = ad_val[7:0];  b3_dir = ad_drive;
            b2_out = ad_val[15:8]; b2_dir = ad_drive;
            b1_out = hi_val;       b1_dir = hi_drive;
            b0_out = {1'b0, wr_n, rd_n, cs_n};
            pin30_out = cs2_n; pin30_dir = 1'b1; pin30_release = 1'b1;
        end
    end
endmodule
