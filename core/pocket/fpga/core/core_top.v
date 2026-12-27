//
// Pokemon Transfer Lab - core top level (from Analogue's openFPGA core template)
//
// Instantiated by the real top-level: apf_top
//

`default_nettype none

module core_top (

//
// physical connections
//

///////////////////////////////////////////////////
// clock inputs 74.25mhz. not phase aligned, so treat these domains as asynchronous

input   wire            clk_74a, // mainclk1
input   wire            clk_74b, // mainclk1 

///////////////////////////////////////////////////
// cartridge interface
// switches between 3.3v and 5v mechanically
// output enable for multibit translators controlled by pic32

// GBA AD[15:8]
inout   wire    [7:0]   cart_tran_bank2,
output  wire            cart_tran_bank2_dir,

// GBA AD[7:0]
inout   wire    [7:0]   cart_tran_bank3,
output  wire            cart_tran_bank3_dir,

// GBA A[23:16]
inout   wire    [7:0]   cart_tran_bank1,
output  wire            cart_tran_bank1_dir,

// GBA [7] PHI#
// GBA [6] WR#
// GBA [5] RD#
// GBA [4] CS1#/CS#
//     [3:0] unwired
inout   wire    [7:4]   cart_tran_bank0,
output  wire            cart_tran_bank0_dir,

// GBA CS2#/RES#
inout   wire            cart_tran_pin30,
output  wire            cart_tran_pin30_dir,
// when GBC cart is inserted, this signal when low or weak will pull GBC /RES low with a special circuit
// the goal is that when unconfigured, the FPGA weak pullups won't interfere.
// thus, if GBC cart is inserted, FPGA must drive this high in order to let the level translators
// and general IO drive this pin.
output  wire            cart_pin30_pwroff_reset,

// GBA IRQ/DRQ
inout   wire            cart_tran_pin31,
output  wire            cart_tran_pin31_dir,

// infrared
input   wire            port_ir_rx,
output  wire            port_ir_tx,
output  wire            port_ir_rx_disable, 

// GBA link port
inout   wire            port_tran_si,
output  wire            port_tran_si_dir,
inout   wire            port_tran_so,
output  wire            port_tran_so_dir,
inout   wire            port_tran_sck,
output  wire            port_tran_sck_dir,
inout   wire            port_tran_sd,
output  wire            port_tran_sd_dir,
 
///////////////////////////////////////////////////
// cellular psram 0 and 1, two chips (64mbit x2 dual die per chip)

output  wire    [21:16] cram0_a,
inout   wire    [15:0]  cram0_dq,
input   wire            cram0_wait,
output  wire            cram0_clk,
output  wire            cram0_adv_n,
output  wire            cram0_cre,
output  wire            cram0_ce0_n,
output  wire            cram0_ce1_n,
output  wire            cram0_oe_n,
output  wire            cram0_we_n,
output  wire            cram0_ub_n,
output  wire            cram0_lb_n,

output  wire    [21:16] cram1_a,
inout   wire    [15:0]  cram1_dq,
input   wire            cram1_wait,
output  wire            cram1_clk,
output  wire            cram1_adv_n,
output  wire            cram1_cre,
output  wire            cram1_ce0_n,
output  wire            cram1_ce1_n,
output  wire            cram1_oe_n,
output  wire            cram1_we_n,
output  wire            cram1_ub_n,
output  wire            cram1_lb_n,

///////////////////////////////////////////////////
// sdram, 512mbit 16bit

output  wire    [12:0]  dram_a,
output  wire    [1:0]   dram_ba,
inout   wire    [15:0]  dram_dq,
output  wire    [1:0]   dram_dqm,
output  wire            dram_clk,
output  wire            dram_cke,
output  wire            dram_ras_n,
output  wire            dram_cas_n,
output  wire            dram_we_n,

///////////////////////////////////////////////////
// sram, 1mbit 16bit

output  wire    [16:0]  sram_a,
inout   wire    [15:0]  sram_dq,
output  wire            sram_oe_n,
output  wire            sram_we_n,
output  wire            sram_ub_n,
output  wire            sram_lb_n,

///////////////////////////////////////////////////
// vblank driven by dock for sync in a certain mode

input   wire            vblank,

///////////////////////////////////////////////////
// i/o to 6515D breakout usb uart

output  wire            dbg_tx,
input   wire            dbg_rx,

///////////////////////////////////////////////////
// i/o pads near jtag connector user can solder to

output  wire            user1,
input   wire            user2,

///////////////////////////////////////////////////
// RFU internal i2c bus 

inout   wire            aux_sda,
output  wire            aux_scl,

///////////////////////////////////////////////////
// RFU, do not use
output  wire            vpll_feed,


//
// logical connections
//

///////////////////////////////////////////////////
// video, audio output to scaler
output  wire    [23:0]  video_rgb,
output  wire            video_rgb_clock,
output  wire            video_rgb_clock_90,
output  wire            video_de,
output  wire            video_skip,
output  wire            video_vs,
output  wire            video_hs,
    
output  wire            audio_mclk,
input   wire            audio_adc,
output  wire            audio_dac,
output  wire            audio_lrck,

///////////////////////////////////////////////////
// bridge bus connection
// synchronous to clk_74a
output  wire            bridge_endian_little,
input   wire    [31:0]  bridge_addr,
input   wire            bridge_rd,
output  reg     [31:0]  bridge_rd_data,
input   wire            bridge_wr,
input   wire    [31:0]  bridge_wr_data,

///////////////////////////////////////////////////
// controller data
// 
// key bitmap:
//   [0]    dpad_up
//   [1]    dpad_down
//   [2]    dpad_left
//   [3]    dpad_right
//   [4]    face_a
//   [5]    face_b
//   [6]    face_x
//   [7]    face_y
//   [8]    trig_l1
//   [9]    trig_r1
//   [10]   trig_l2
//   [11]   trig_r2
//   [12]   trig_l3
//   [13]   trig_r3
//   [14]   face_select
//   [15]   face_start
//   [31:28] type
// joy values - unsigned
//   [ 7: 0] lstick_x
//   [15: 8] lstick_y
//   [23:16] rstick_x
//   [31:24] rstick_y
// trigger values - unsigned
//   [ 7: 0] ltrig
//   [15: 8] rtrig
//
input   wire    [31:0]  cont1_key,
input   wire    [31:0]  cont2_key,
input   wire    [31:0]  cont3_key,
input   wire    [31:0]  cont4_key,
input   wire    [31:0]  cont1_joy,
input   wire    [31:0]  cont2_joy,
input   wire    [31:0]  cont3_joy,
input   wire    [31:0]  cont4_joy,
input   wire    [15:0]  cont1_trig,
input   wire    [15:0]  cont2_trig,
input   wire    [15:0]  cont3_trig,
input   wire    [15:0]  cont4_trig
    
);

// ============================================================================
// Pokemon Transfer Lab
//
//   clk_sys  29.7 MHz  SoC (lab_soc), WORK in PSRAM, cartridge bus
//   clk_vid  7.425 MHz video out: 400 x 300 per frame (320 x 288 seen), ~62 Hz
//   clk_74a            APF bridge, target commands, file staging RAM
//
// Bridge map: 0x0000_0000-0x0000_1FFF file staging RAM (pocket_files),
//             0xF800_0000 APF command registers (core_bridge_cmd).
// ============================================================================

// ---------------------------------------------------------------- unused I/O (as the template)
assign port_ir_tx = 0;
assign port_ir_rx_disable = 1;
assign bridge_endian_little = 0;

assign port_tran_so = 1'bz;
assign port_tran_so_dir = 1'b0;
assign port_tran_si = 1'bz;
assign port_tran_si_dir = 1'b0;
assign port_tran_sck = 1'bz;
assign port_tran_sck_dir = 1'b0;
assign port_tran_sd = 1'bz;
assign port_tran_sd_dir = 1'b0;

assign dram_a = 'h0;
assign dram_ba = 'h0;
assign dram_dq = {16{1'bZ}};
assign dram_dqm = 'h0;
assign dram_clk = 'h0;
assign dram_cke = 'h0;
assign dram_ras_n = 'h1;
assign dram_cas_n = 'h1;
assign dram_we_n = 'h1;

assign sram_a = 'h0;
assign sram_dq = {16{1'bZ}};
assign sram_oe_n  = 1;
assign sram_we_n  = 1;
assign sram_ub_n  = 1;
assign sram_lb_n  = 1;

assign dbg_tx = 1'bZ;
assign user1 = 1'bZ;
assign aux_scl = 1'bZ;
assign vpll_feed = 1'bZ;

// ---------------------------------------------------------------- clocks and reset
wire clk_vid, clk_vid90, clk_sys;
wire pll_core_locked, pll_core_locked_s;
synch_3 s01(pll_core_locked, pll_core_locked_s, clk_74a);

mf_pllbase mp1 (
    .refclk         ( clk_74a ),
    .rst            ( 0 ),
    .outclk_0       ( clk_vid ),
    .outclk_1       ( clk_vid90 ),
    .outclk_2       ( clk_sys ),
    .outclk_3       ( ),
    .outclk_4       ( ),
    .locked         ( pll_core_locked )
);

wire reset_n;                       // from APF's reset enter / exit commands
reg [2:0] sys_rst_s = 3'b000;
always @(posedge clk_sys) sys_rst_s <= {sys_rst_s[1:0], reset_n & pll_core_locked};
wire sys_resetn = sys_rst_s[2];

// ---------------------------------------------------------------- APF commands
wire    [31:0]  cmd_bridge_rd_data;
wire    [31:0]  stage_rd_data;

always @(*) begin
    casex(bridge_addr)
    32'b0000_0000_0000_0000_000x_xxxx_xxxx_xxxx: bridge_rd_data <= stage_rd_data;
    32'hF8xxxxxx: bridge_rd_data <= cmd_bridge_rd_data;
    default: bridge_rd_data <= 0;
    endcase
end

wire            status_boot_done  = pll_core_locked_s;
wire            status_setup_done = pll_core_locked_s;   // nothing for APF to load first
wire            status_running    = reset_n;

wire            dataslot_requestread;
wire    [15:0]  dataslot_requestread_id;
wire            dataslot_requestread_ack = 1;
wire            dataslot_requestread_ok = 1;
wire            dataslot_requestwrite;
wire    [15:0]  dataslot_requestwrite_id;
wire    [31:0]  dataslot_requestwrite_size;
wire            dataslot_requestwrite_ack = 1;
wire            dataslot_requestwrite_ok = 1;
wire            dataslot_update;
wire    [15:0]  dataslot_update_id;
wire    [31:0]  dataslot_update_size;
wire            dataslot_allcomplete;

wire    [31:0]  rtc_epoch_seconds;
wire    [31:0]  rtc_date_bcd;
wire    [31:0]  rtc_time_bcd;
wire            rtc_valid;

wire            savestate_supported = 0;
wire    [31:0]  savestate_addr = 0;
wire    [31:0]  savestate_size = 0;
wire    [31:0]  savestate_maxloadsize = 0;
wire            savestate_start;
wire            savestate_start_ack = 0;
wire            savestate_start_busy = 0;
wire            savestate_start_ok = 0;
wire            savestate_start_err = 0;
wire            savestate_load;
wire            savestate_load_ack = 0;
wire            savestate_load_busy = 0;
wire            savestate_load_ok = 0;
wire            savestate_load_err = 0;
wire            osnotify_inmenu;

wire            target_dataslot_read;
wire            target_dataslot_write;
wire            target_dataslot_getfile;
wire            target_dataslot_openfile;
wire            target_dataslot_ack;
wire            target_dataslot_done;
wire    [2:0]   target_dataslot_err;
wire    [15:0]  target_dataslot_id;
wire    [31:0]  target_dataslot_slotoffset;
wire    [31:0]  target_dataslot_bridgeaddr;
wire    [31:0]  target_dataslot_length;
// the open-file struct and the get-filename answer both sit in the staging RAM
wire    [31:0]  target_buffer_param_struct = 32'h1000;   // open-file struct: staging 0x1000
wire    [31:0]  target_buffer_resp_struct  = 32'h0;

wire    [9:0]   datatable_addr;
wire            datatable_wren = 1'b0;
wire    [31:0]  datatable_data = 32'h0;
wire    [31:0]  datatable_q;

wire            cart_power_apf;

core_bridge_cmd icb (
    .clk                ( clk_74a ),
    .reset_n            ( reset_n ),
    .bridge_endian_little   ( bridge_endian_little ),
    .bridge_addr            ( bridge_addr ),
    .bridge_rd              ( bridge_rd ),
    .bridge_rd_data         ( cmd_bridge_rd_data ),
    .bridge_wr              ( bridge_wr ),
    .bridge_wr_data         ( bridge_wr_data ),
    .status_boot_done       ( status_boot_done ),
    .status_setup_done      ( status_setup_done ),
    .status_running         ( status_running ),
    .dataslot_requestread       ( dataslot_requestread ),
    .dataslot_requestread_id    ( dataslot_requestread_id ),
    .dataslot_requestread_ack   ( dataslot_requestread_ack ),
    .dataslot_requestread_ok    ( dataslot_requestread_ok ),
    .dataslot_requestwrite      ( dataslot_requestwrite ),
    .dataslot_requestwrite_id   ( dataslot_requestwrite_id ),
    .dataslot_requestwrite_size ( dataslot_requestwrite_size ),
    .dataslot_requestwrite_ack  ( dataslot_requestwrite_ack ),
    .dataslot_requestwrite_ok   ( dataslot_requestwrite_ok ),
    .dataslot_update            ( dataslot_update ),
    .dataslot_update_id         ( dataslot_update_id ),
    .dataslot_update_size       ( dataslot_update_size ),
    .dataslot_allcomplete   ( dataslot_allcomplete ),
    .rtc_epoch_seconds      ( rtc_epoch_seconds ),
    .rtc_date_bcd           ( rtc_date_bcd ),
    .rtc_time_bcd           ( rtc_time_bcd ),
    .rtc_valid              ( rtc_valid ),
    .savestate_supported    ( savestate_supported ),
    .savestate_addr         ( savestate_addr ),
    .savestate_size         ( savestate_size ),
    .savestate_maxloadsize  ( savestate_maxloadsize ),
    .savestate_start        ( savestate_start ),
    .savestate_start_ack    ( savestate_start_ack ),
    .savestate_start_busy   ( savestate_start_busy ),
    .savestate_start_ok     ( savestate_start_ok ),
    .savestate_start_err    ( savestate_start_err ),
    .savestate_load         ( savestate_load ),
    .savestate_load_ack     ( savestate_load_ack ),
    .savestate_load_busy    ( savestate_load_busy ),
    .savestate_load_ok      ( savestate_load_ok ),
    .savestate_load_err     ( savestate_load_err ),
    .osnotify_inmenu        ( osnotify_inmenu ),
    .cart_power             ( cart_power_apf ),
    .target_dataslot_read       ( target_dataslot_read ),
    .target_dataslot_write      ( target_dataslot_write ),
    .target_dataslot_getfile    ( target_dataslot_getfile ),
    .target_dataslot_openfile   ( target_dataslot_openfile ),
    .target_dataslot_ack        ( target_dataslot_ack ),
    .target_dataslot_done       ( target_dataslot_done ),
    .target_dataslot_err        ( target_dataslot_err ),
    .target_dataslot_id         ( target_dataslot_id ),
    .target_dataslot_slotoffset ( target_dataslot_slotoffset ),
    .target_dataslot_bridgeaddr ( target_dataslot_bridgeaddr ),
    .target_dataslot_length     ( target_dataslot_length ),
    .target_buffer_param_struct ( target_buffer_param_struct ),
    .target_buffer_resp_struct  ( target_buffer_resp_struct ),
    .datatable_addr         ( datatable_addr ),
    .datatable_wren         ( datatable_wren ),
    .datatable_data         ( datatable_data ),
    .datatable_q            ( datatable_q )
);

// ---------------------------------------------------------------- buttons and date into clk_sys
reg [15:0] key_s0, key_s1;
always @(posedge clk_sys) begin key_s0 <= cont1_key[15:0]; key_s1 <= key_s0; end
// lab_soc: 0 up 1 down 2 left 3 right 4 A 5 B 6 X 7 Y 8 L 9 R 10 select 11 start
wire [15:0] buttons = {4'b0000, key_s1[15], key_s1[14], key_s1[9], key_s1[8], key_s1[7:0]};

reg [31:0] date_bcd_74 = 32'h20261227;
always @(posedge clk_74a) if (rtc_valid) date_bcd_74 <= rtc_date_bcd;
reg [31:0] date_s0, date_s1;
always @(posedge clk_sys) begin date_s0 <= date_bcd_74; date_s1 <= date_s0; end
function [7:0] bcd2;  input [7:0] b;  bcd2 = b[7:4] * 4'd10 + b[3:0]; endfunction
wire [15:0] year_bin = date_s1[31:28] * 16'd1000 + date_s1[27:24] * 16'd100 + date_s1[23:20] * 16'd10 + date_s1[19:16];
wire [31:0] rtc_date = {year_bin, bcd2(date_s1[15:8]), bcd2(date_s1[7:0])};

// ---------------------------------------------------------------- the SoC
wire        work_req, work_we;
wire [3:0]  work_be;
wire [20:0] work_addr;
wire [31:0] work_wdata, work_rdata;
wire        work_ack;
wire        file_start, file_done;
wire [15:0] file_cmd, file_slot;
wire [31:0] file_addr, file_len, file_offset, slots_loaded, file_size;
wire [7:0]  file_result;
wire [7:0]  cb3_out, cb2_out, cb1_out;
wire        cb3_dir, cb2_dir, cb1_dir;
wire [3:0]  cb0_out;
wire        cp30_out, cp30_dir, cp30_rel;
wire [7:0]  vga_r, vga_g, vga_b;
wire        vga_hs, vga_vs, vga_de;

reg [1:0] pix_div = 2'd0;
always @(posedge clk_sys) pix_div <= pix_div + 1'b1;
wire pix_ce = pix_div == 2'd0;

lab_soc #(.FIRMWARE("firmware.hex"), .CLK_MHZ(30)) soc (
    .clk(clk_sys), .resetn(sys_resetn),
    .work_req(work_req), .work_we(work_we), .work_be(work_be), .work_addr(work_addr),
    .work_wdata(work_wdata), .work_rdata(work_rdata), .work_ack(work_ack),
    .buttons(buttons),
    .file_start(file_start), .file_cmd(file_cmd), .file_slot(file_slot), .file_addr(file_addr),
    .file_len(file_len), .file_offset(file_offset), .file_done(file_done), .file_result(file_result),
    .slots_loaded(slots_loaded), .file_size(file_size), .rtc_date(rtc_date),
    .cart_power(1'b1),                       // core.json: cartridge power always on
    .cart_b3_out(cb3_out), .cart_b3_dir(cb3_dir), .cart_b3_in(cart_tran_bank3),
    .cart_b2_out(cb2_out), .cart_b2_dir(cb2_dir), .cart_b2_in(cart_tran_bank2),
    .cart_b1_out(cb1_out), .cart_b1_dir(cb1_dir), .cart_b1_in(cart_tran_bank1),
    .cart_b0_out(cb0_out),
    .cart_pin30_out(cp30_out), .cart_pin30_dir(cp30_dir), .cart_pin30_release(cp30_rel),
    .pix_ce(pix_ce), .vga_r(vga_r), .vga_g(vga_g), .vga_b(vga_b),
    .vga_hs(vga_hs), .vga_vs(vga_vs), .vga_de(vga_de),
    .dbg_valid(), .dbg_byte()
);

// ---------------------------------------------------------------- WORK: PSRAM, shared by the CPU and the file engine
wire        m_req, m_we, own_work;
wire [3:0]  m_be;
wire [18:0] m_addr;
wire [31:0] m_wdata;
wire        ps_ack;
wire [31:0] ps_rdata;
wire [21:16] ps_a_hi;
wire [15:0] ps_dq0_out, ps_dq1_out;
wire        ps_dq_oe, ps_ce_n, ps_adv_n, ps_oe_n, ps_we_n;
wire [1:0]  ps_lb_n, ps_ub_n;

psram32 work (
    .clk(clk_sys), .resetn(sys_resetn),
    .req(own_work ? m_req : work_req), .we(own_work ? m_we : work_we),
    .be(own_work ? m_be : work_be), .addr(own_work ? m_addr : work_addr[18:0]),
    .wdata(own_work ? m_wdata : work_wdata), .rdata(ps_rdata), .ack(ps_ack),
    .a_hi(ps_a_hi), .dq0_out(ps_dq0_out), .dq1_out(ps_dq1_out), .dq_oe(ps_dq_oe),
    .dq0_in(cram0_dq), .dq1_in(cram1_dq),
    .ce_n(ps_ce_n), .adv_n(ps_adv_n), .oe_n(ps_oe_n), .we_n(ps_we_n), .lb_n(ps_lb_n), .ub_n(ps_ub_n)
);
assign work_rdata = ps_rdata;
assign work_ack   = ps_ack & ~own_work;

assign cram0_a     = ps_a_hi;
assign cram0_dq    = ps_dq_oe ? ps_dq0_out : {16{1'bZ}};
assign cram0_clk   = 1'b0;
assign cram0_adv_n = ps_adv_n;
assign cram0_cre   = 1'b0;
assign cram0_ce0_n = ps_ce_n;
assign cram0_ce1_n = 1'b1;
assign cram0_oe_n  = ps_oe_n;
assign cram0_we_n  = ps_we_n;
assign cram0_lb_n  = ps_lb_n[0];
assign cram0_ub_n  = ps_ub_n[0];

assign cram1_a     = ps_a_hi;
assign cram1_dq    = ps_dq_oe ? ps_dq1_out : {16{1'bZ}};
assign cram1_clk   = 1'b0;
assign cram1_adv_n = ps_adv_n;
assign cram1_cre   = 1'b0;
assign cram1_ce0_n = ps_ce_n;
assign cram1_ce1_n = 1'b1;
assign cram1_oe_n  = ps_oe_n;
assign cram1_we_n  = ps_we_n;
assign cram1_lb_n  = ps_lb_n[1];
assign cram1_ub_n  = ps_ub_n[1];

// ---------------------------------------------------------------- files
pocket_files files (
    .clk(clk_sys), .resetn(sys_resetn),
    .file_start(file_start), .file_cmd(file_cmd), .file_slot(file_slot), .file_addr(file_addr),
    .file_len(file_len), .file_offset(file_offset), .file_done(file_done), .file_result(file_result),
    .file_size(file_size), .slots_loaded(slots_loaded), .own_work(own_work),
    .m_req(m_req), .m_we(m_we), .m_be(m_be), .m_addr(m_addr), .m_wdata(m_wdata),
    .m_rdata(ps_rdata), .m_ack(ps_ack & own_work),
    .clk_74a(clk_74a), .bridge_addr(bridge_addr), .bridge_wr(bridge_wr), .bridge_rd(bridge_rd), .bridge_wr_data(bridge_wr_data),
    .stage_rd_data(stage_rd_data),
    .target_dataslot_read(target_dataslot_read), .target_dataslot_write(target_dataslot_write),
    .target_dataslot_getfile(target_dataslot_getfile), .target_dataslot_openfile(target_dataslot_openfile),
    .target_dataslot_id(target_dataslot_id), .target_dataslot_slotoffset(target_dataslot_slotoffset),
    .target_dataslot_bridgeaddr(target_dataslot_bridgeaddr), .target_dataslot_length(target_dataslot_length),
    .target_dataslot_done(target_dataslot_done), .target_dataslot_err(target_dataslot_err),
    .datatable_addr(datatable_addr), .datatable_q(datatable_q),
    .dataslot_update(dataslot_update), .dataslot_update_id(dataslot_update_id),
    .dataslot_update_size(dataslot_update_size)
);

// ---------------------------------------------------------------- cartridge connector
// cp30_rel is high only while lab_soc has a cartridge mode set; otherwise every
// pin is in the template's idle state.
assign cart_tran_bank3     = cb3_dir ? cb3_out : 8'hzz;
assign cart_tran_bank3_dir = cb3_dir;
assign cart_tran_bank2     = cb2_dir ? cb2_out : 8'hzz;
assign cart_tran_bank2_dir = cb2_dir;
assign cart_tran_bank1     = cb1_dir ? cb1_out : 8'hzz;
assign cart_tran_bank1_dir = cb1_dir;
assign cart_tran_bank0     = cb0_out;            // strobes always driven (high when idle)
assign cart_tran_bank0_dir = 1'b1;
assign cart_tran_pin30     = cp30_rel ? (cp30_dir ? cp30_out : 1'bz) : 1'b0;
assign cart_tran_pin30_dir = cp30_rel ? cp30_dir : 1'bz;
assign cart_pin30_pwroff_reset = cp30_rel;
assign cart_tran_pin31     = 1'bz;
assign cart_tran_pin31_dir = 1'b0;

// ---------------------------------------------------------------- video out
// lab_soc's levels move once per 4 clk_sys; clk_vid comes from the same PLL
// (one edge per 4 clk_sys), so each pixel is taken once. HS and VS become
// one-cycle pulses, as the Pocket's scaler wants.
reg [23:0] vid_rgb;
reg        vid_de, vid_hs, vid_vs, hs_l, vs_l;
always @(posedge clk_vid) begin
    hs_l    <= vga_hs;
    vs_l    <= vga_vs;
    vid_hs  <= vga_hs & ~hs_l;
    vid_vs  <= vga_vs & ~vs_l;
    vid_de  <= vga_de;
    vid_rgb <= vga_de ? {vga_r, vga_g, vga_b} : 24'h0;
end
assign video_rgb_clock    = clk_vid;
assign video_rgb_clock_90 = clk_vid90;
assign video_rgb  = vid_rgb;
assign video_de   = vid_de;
assign video_skip = 1'b0;
assign video_vs   = vid_vs;
assign video_hs   = vid_hs;

// ---------------------------------------------------------------- audio: silence (the template's I2S generator)
assign audio_mclk = audgen_mclk;
assign audio_dac  = audgen_dac;
assign audio_lrck = audgen_lrck;

reg  [21:0] audgen_accum = 0;
reg         audgen_mclk = 0;
parameter   [20:0] CYCLE_48KHZ = 21'd122880 * 2;
always @(posedge clk_74a) begin
    audgen_accum <= audgen_accum + CYCLE_48KHZ;
    if (audgen_accum >= 21'd742500) begin
        audgen_mclk <= ~audgen_mclk;
        audgen_accum <= audgen_accum - 21'd742500 + CYCLE_48KHZ;
    end
end
reg [1:0] aud_mclk_divider = 0;
wire      audgen_sclk = aud_mclk_divider[1] /* synthesis keep*/;
always @(posedge audgen_mclk) aud_mclk_divider <= aud_mclk_divider + 1'b1;
reg [4:0] audgen_lrck_cnt = 0;
reg       audgen_lrck = 0;
reg       audgen_dac = 0;
always @(negedge audgen_sclk) begin
    audgen_dac <= 1'b0;
    audgen_lrck_cnt <= audgen_lrck_cnt + 1'b1;
    if (audgen_lrck_cnt == 31) audgen_lrck <= ~audgen_lrck;
end

endmodule
