// pocket_files.sv - the Lab's file mailbox (lab_soc file_*) on the Pocket's APF bridge.
//
// The firmware's commands are the APF target commands, by the firmware's slot ids:
//   0x0190 path of a slot -> WORK      0x0192 open a file (path in WORK; file_len = flags,
//   0x0180 read slot -> WORK                   bit 0 create, bit 1 set size; file_offset = size)
//   0x0184 write WORK -> slot
// Data never goes straight between APF and WORK: APF reads and writes an 8 KiB
// staging RAM at bridge address 0x0000_0000, at the bridge's own pace, and this
// module copies between it and WORK, 8 KiB at a time (APF's read of the staging
// RAM has no wait states; WORK, in PSRAM, has).
//
// Byte order: a bridge word carries the byte at the lowest address in bits 31:24
// (bridge_endian_little = 0; MIRLO64 measured the open-file struct's words this
// way). WORK is little-endian (PicoRV32), so words are byte-swapped in the copy.
// The open-file struct is 256 bytes of path, then the flags and the size as words.
//
// Slots: the firmware's ids map to data.json's (whose ids are their places, as
// APF's file size table is indexed by place):
//   10 Cartridge A -> 0-3 (GB, GBC, GBA, DS ROM pickers: the last one picked)
//   11 Cartridge B -> 4-7      20 Save A -> 8   21 Save B -> 9
//   30 Backup -> 10            2 Box bank -> 11    3 Gen 1-2 Box -> 12
module pocket_files (
    input  logic        clk,                 // the SoC's clock
    input  logic        resetn,

    input  logic        file_start,
    input  logic [15:0] file_cmd,
    input  logic [15:0] file_slot,
    input  logic [31:0] file_addr,
    input  logic [31:0] file_len,
    input  logic [31:0] file_offset,
    output logic        file_done,           // one cycle
    output logic [7:0]  file_result,
    output logic [31:0] file_size,
    output logic [31:0] slots_loaded,
    output logic        own_work,            // this module is using WORK

    output logic        m_req, m_we,
    output logic [3:0]  m_be,
    output logic [18:0] m_addr,
    output logic [31:0] m_wdata,
    input  logic [31:0] m_rdata,
    input  logic        m_ack,

    // APF side, clk_74a
    input  logic        clk_74a,
    input  logic [31:0] bridge_addr,
    input  logic        bridge_wr,
    input  logic        bridge_rd,
    input  logic [31:0] bridge_wr_data,
    output logic [31:0] stage_rd_data,       // for bridge reads of 0x0000_0000-0x0000_1FFF

    output logic        target_dataslot_read, target_dataslot_write,
    output logic        target_dataslot_getfile, target_dataslot_openfile,
    output logic [15:0] target_dataslot_id,
    output logic [31:0] target_dataslot_slotoffset,
    output logic [31:0] target_dataslot_bridgeaddr,
    output logic [31:0] target_dataslot_length,
    input  logic        target_dataslot_done,
    input  logic [2:0]  target_dataslot_err,

    output logic [9:0]  datatable_addr,
    input  logic [31:0] datatable_q,
    input  logic        dataslot_update,
    input  logic [15:0] dataslot_update_id,
    input  logic [31:0] dataslot_update_size
);
    localparam int CHUNK = 8192;

    function automatic logic [31:0] swap(input logic [31:0] w);
        return {w[7:0], w[15:8], w[23:16], w[31:24]};
    endfunction

    // ================================================================ staging RAM
    logic [10:0] sb_addr;
    logic [31:0] sb_wdata, sb_q;
    logic        sb_we;
    wire         bsel = bridge_addr[31:13] == 19'h0;
    logic [31:0] stage_q_a;                  // the word at bridge_addr
    // The Pocket's reads are pipelined like the template's command registers: the
    // word given for a read is the one latched at the read before (bridge_rd comes
    // after the bridge takes the data). So the word is latched on bridge_rd.
    always_ff @(posedge clk_74a) if (bridge_rd && bsel) stage_rd_data <= stage_q_a;
`ifdef VERILATOR
    logic [31:0] stage [0:2047];
    always_ff @(posedge clk_74a) begin
        if (bridge_wr && bsel) stage[bridge_addr[12:2]] <= bridge_wr_data;
        stage_q_a <= stage[bridge_addr[12:2]];
    end
    always_ff @(posedge clk) begin
        if (sb_we) stage[sb_addr] <= sb_wdata;
        sb_q <= stage[sb_addr];
    end
`else
    // two clocks, a read and write port on each: given to Quartus directly, as the
    // template's mf_datatable is (inference refuses this shape)
    altsyncram #(
        .operation_mode("BIDIR_DUAL_PORT"),
        .width_a(32), .widthad_a(11), .numwords_a(2048),
        .width_b(32), .widthad_b(11), .numwords_b(2048),
        .outdata_reg_a("UNREGISTERED"), .outdata_reg_b("UNREGISTERED"),
        .address_reg_b("CLOCK1"), .indata_reg_b("CLOCK1"), .wrcontrol_wraddress_reg_b("CLOCK1"),
        .clock_enable_input_a("BYPASS"), .clock_enable_input_b("BYPASS"),
        .clock_enable_output_a("BYPASS"), .clock_enable_output_b("BYPASS"),
        .outdata_aclr_a("NONE"), .outdata_aclr_b("NONE"),
        .read_during_write_mode_port_a("NEW_DATA_NO_NBE_READ"),
        .read_during_write_mode_port_b("NEW_DATA_NO_NBE_READ"),
        .width_byteena_a(1), .width_byteena_b(1),
        .power_up_uninitialized("FALSE"),
        .intended_device_family("Cyclone V"), .lpm_type("altsyncram")
    ) stage_ram (
        .clock0(clk_74a), .address_a(bridge_addr[12:2]), .data_a(bridge_wr_data),
        .wren_a(bridge_wr && bsel), .q_a(stage_q_a),
        .clock1(clk), .address_b(sb_addr), .data_b(sb_wdata), .wren_b(sb_we), .q_b(sb_q),
        .aclr0(1'b0), .aclr1(1'b0), .addressstall_a(1'b0), .addressstall_b(1'b0),
        .byteena_a(1'b1), .byteena_b(1'b1), .clocken0(1'b1), .clocken1(1'b1),
        .clocken2(1'b1), .clocken3(1'b1), .rden_a(1'b1), .rden_b(1'b1), .eccstatus());
`endif

    // ================================================================ request crossing
    // sys -> 74a: fields held still, then req_t toggles; 74a -> sys: resp, then done_t
    logic [1:0]  rq_kind;                    // 0 read, 1 write, 2 getfile, 3 openfile
    logic [15:0] rq_id;
    logic [31:0] rq_off, rq_len;
    logic        req_t, done_t;
    logic [2:0]  rs_err;
    logic [31:0] rs_size, rs_watch;

    // ================================================================ APF side (clk_74a)
    logic [2:0]  req_s;
    (* ramstyle = "logic" *) logic [31:0] sizes [0:15];
    logic [1:0]  a_sel, b_sel;
    logic [3:0]  scan_i;
    logic [1:0]  scan_ph;
    logic [7:0]  scan_passes;
    logic [7:0]  pass_mark;
    typedef enum logic [2:0] { T_IDLE, T_START, T_WAIT, T_SIZE } tst_t;
    tst_t        tst;
    logic [30:0] tcnt;
    logic [15:0] hrd_cnt, hrd_last;          // the Pocket's reads of the staging RAM during a request
    logic        hrd_rd1;
    (* ramstyle = "logic" *) logic [31:0] cap [0:15];   // the first 16 words the Pocket read of the open-file struct

    always_ff @(posedge clk_74a) begin
        req_s <= {req_s[1:0], req_t};
        hrd_rd1 <= bridge_rd && bsel;
        if (bridge_rd && bsel && bridge_addr[12:6] == 7'b1000000) cap[bridge_addr[5:2]] <= stage_q_a;
        if (bridge_rd && bsel && !hrd_rd1) begin
            if (hrd_cnt != 16'hFFFF) hrd_cnt <= hrd_cnt + 1'b1;
            hrd_last <= bridge_addr[15:0];
        end

        // the file size table, read round and round (APF fills it)
        datatable_addr <= {5'd0, scan_i, 1'b1};          // place * 2 + 1: size
        scan_ph <= scan_ph + 1'b1;
        if (scan_ph == 2'd3) begin
            sizes[scan_i] <= datatable_q;
            scan_i <= scan_i + 1'b1;
            if (scan_i == 4'd15) begin
                scan_passes <= scan_passes + 1'b1;
                // a picker group whose chosen slot is empty takes its first filled one
                if (sizes[{2'b00, a_sel}] == 0)
                    a_sel <= sizes[0] != 0 ? 2'd0 : sizes[1] != 0 ? 2'd1 : sizes[2] != 0 ? 2'd2 : sizes[3] != 0 ? 2'd3 : a_sel;
                if (sizes[{2'b01, b_sel}] == 0)
                    b_sel <= sizes[4] != 0 ? 2'd0 : sizes[5] != 0 ? 2'd1 : sizes[6] != 0 ? 2'd2 : sizes[7] != 0 ? 2'd3 : b_sel;
            end
        end
        // a file picked in the menu: the last one picked is the group's
        if (dataslot_update && dataslot_update_size != 0) begin
            if (dataslot_update_id < 16'd4) a_sel <= dataslot_update_id[1:0];
            else if (dataslot_update_id < 16'd8) b_sel <= dataslot_update_id[1:0];
        end

        case (tst)
        T_IDLE: if (req_s[2] != req_s[1]) begin
            hrd_cnt <= 16'd0; hrd_last <= 16'hFFFF;
            for (int i = 0; i < 16; i++) cap[i] <= 32'h0;
            target_dataslot_id         <= rq_id;
            target_dataslot_slotoffset <= rq_off;
            target_dataslot_bridgeaddr <= 32'h0;
            target_dataslot_length     <= rq_len;
            target_dataslot_read       <= rq_kind == 2'd0;
            target_dataslot_write      <= rq_kind == 2'd1;
            target_dataslot_getfile    <= rq_kind == 2'd2;
            target_dataslot_openfile   <= rq_kind == 2'd3;
            tcnt <= 31'd32;
            tst <= T_START;
        end
        T_START: if (tcnt == 0) begin            // the old "done" is cleared by now
            {target_dataslot_read, target_dataslot_write, target_dataslot_getfile, target_dataslot_openfile} <= 4'b0;
            tcnt <= 31'h4000_0000;               // ~14 s: APF is silent while it makes a save state
            tst <= T_WAIT;
        end else tcnt <= tcnt - 1'b1;
        T_WAIT: if (target_dataslot_done) begin
            rs_err <= target_dataslot_err;
            pass_mark <= scan_passes + 8'd2;     // let the size table be read again
            tst <= T_SIZE;
        end else if (tcnt == 0) begin
            rs_err <= 3'd7; pass_mark <= scan_passes + 8'd2; tst <= T_SIZE;
        end else tcnt <= tcnt - 1'b1;
        T_SIZE: if (scan_passes == pass_mark) begin
            rs_size <= sizes[rq_id[3:0]];
            rs_watch <= {hrd_cnt, hrd_last};
            done_t <= ~done_t;
            tst <= T_IDLE;
        end
        default: tst <= T_IDLE;
        endcase
    end

    initial begin
        for (int i = 0; i < 16; i++) cap[i] = 32'h0;
        hrd_cnt = 16'd0; hrd_last = 16'hFFFF; hrd_rd1 = 1'b0; rs_watch = 32'd0;
        tst = T_IDLE; done_t = 1'b0; req_s = 3'b0; scan_i = 4'd0; scan_ph = 2'd0;
        scan_passes = 8'd0; a_sel = 2'd0; b_sel = 2'd0;
        target_dataslot_read = 1'b0; target_dataslot_write = 1'b0;
        target_dataslot_getfile = 1'b0; target_dataslot_openfile = 1'b0;
        for (int i = 0; i < 16; i++) sizes[i] = 32'd0;
    end

    // ================================================================ SoC side
    logic [2:0]  done_s;
    (* ramstyle = "logic" *) logic [31:0] sz_s [0:1][0:15];   // two-flop copies of the size table
    logic [1:0]  a_s [0:1], b_s [0:1];
    always_ff @(posedge clk) begin
        done_s <= {done_s[1:0], done_t};
        for (int i = 0; i < 16; i++) begin sz_s[0][i] <= sizes[i]; sz_s[1][i] <= sz_s[0][i]; end
        a_s[0] <= a_sel; a_s[1] <= a_s[0];
        b_s[0] <= b_sel; b_s[1] <= b_s[0];
    end
    wire [31:0] sz [0:15];
    genvar gi;
    generate for (gi = 0; gi < 16; gi++) begin : g_sz assign sz[gi] = sz_s[1][gi]; end endgenerate

    always_comb begin
        slots_loaded = 32'h0;
        slots_loaded[10] = sz[0] != 0 || sz[1] != 0 || sz[2] != 0 || sz[3] != 0;
        slots_loaded[11] = sz[4] != 0 || sz[5] != 0 || sz[6] != 0 || sz[7] != 0;
        slots_loaded[20] = sz[8] != 0;
        slots_loaded[21] = sz[9] != 0;
        slots_loaded[30] = sz[10] != 0;
        slots_loaded[2]  = sz[11] != 0;
        slots_loaded[3]  = sz[12] != 0;
    end

    typedef enum logic [3:0] {
        E_IDLE, E_ASK, E_WAIT, E_AFTER,
        E_S2W_ADDR, E_S2W_Q, E_S2W_WR,           // staging -> WORK
        E_W2S_RD, E_W2S_WR,                      // WORK -> staging
        E_STRUCT, E_FINISH, E_CAP
    } est_t;
    est_t        est;
    logic [15:0] cmd;
    logic [15:0] id;
    logic        id_ok;
    logic [18:0] waddr;                          // WORK word address of the current chunk
    logic [31:0] pos, total, off, n;             // bytes done, bytes asked, file offset, this chunk
    logic [11:0] wi, wcnt;                       // word in chunk, words in chunk (up to 2048)
    logic [31:0] flags, size_param;
    logic [10:0] sbase;
    logic [4:0]  ci;
    logic        alt;                            // 0x8192: open-file with the path's words not byte-swapped (a test)                             // word of the capture being copied                          // staging word where WORK copies start
    est_t        after_copy;

    always_comb begin
        id_ok = 1'b1;
        case (file_slot)
        16'd10:  id = {14'd0, a_s[1]};
        16'd11:  id = {14'd1, b_s[1]};
        16'd20:  id = 16'd8;
        16'd21:  id = 16'd9;
        16'd30:  id = 16'd10;
        16'd2:   id = 16'd11;
        16'd3:   id = 16'd12;
        16'd4:   id = 16'd13;
        default: begin id = 16'd0; id_ok = 1'b0; end
        endcase
    end

    wire [31:0] left = total - pos;
    wire [31:0] this_chunk = left > CHUNK ? CHUNK : left;

    always_ff @(posedge clk) begin
        file_done <= 1'b0;
        sb_we <= 1'b0;
        if (!resetn) begin
            est <= E_IDLE; m_req <= 1'b0; own_work <= 1'b0; file_result <= 8'd0;
            file_size <= 32'd0;
        end else case (est)
        E_IDLE: if (file_start) begin
            cmd <= file_cmd == 16'h8192 ? 16'h0192 : file_cmd;
            alt <= file_cmd == 16'h8192;
            rq_id <= id;
            waddr <= file_addr[20:2];
            total <= file_len; off <= file_offset; pos <= 32'd0;
            flags <= file_len; size_param <= file_offset; sbase <= 11'd0;
            if (!id_ok) begin file_result <= 8'd2; file_done <= 1'b1; end
            else begin
                own_work <= 1'b1;
                case (file_cmd == 16'h8192 ? 16'h0192 : file_cmd)
                16'h0190: begin rq_kind <= 2'd2; rq_off <= 0; rq_len <= 0; est <= E_ASK; end
                16'h0192: begin                      // the path from WORK, then the two words
                    rq_kind <= 2'd3; rq_off <= 0; rq_len <= 0;
                    wi <= 0; wcnt <= 12'd64; sbase <= 11'd1024; after_copy <= E_STRUCT; est <= E_W2S_RD;
                end
                16'h0180: begin rq_kind <= 2'd0; est <= E_AFTER; end
                16'h0184: begin rq_kind <= 2'd1; est <= E_AFTER; end
                default:  begin own_work <= 1'b0; file_result <= 8'd1; file_done <= 1'b1; end
                endcase
            end
        end
        // ---------------------------------------------------------- read/write chunk loop
        E_AFTER: begin                              // the next chunk, or the end
            if (left == 0) begin file_result <= 8'd0; file_size <= rs_size; est <= E_FINISH; end
            else begin
                n <= this_chunk;
                rq_off <= off + pos; rq_len <= this_chunk;
                wi <= 0; wcnt <= 12'((this_chunk + 3) >> 2);
                sb_addr <= 0;
                if (cmd == 16'h0184) begin after_copy <= E_ASK; est <= E_W2S_RD; end
                else est <= E_ASK;
            end
        end
        E_STRUCT: begin                             // flags and size, as words
            if (wi == 12'd64) begin
                sb_we <= 1'b1; sb_addr <= 11'd1088; sb_wdata <= flags; wi <= wi + 1'b1;
            end else if (wi == 12'd65) begin
                sb_we <= 1'b1; sb_addr <= 11'd1089; sb_wdata <= size_param; wi <= wi + 1'b1;
            end else est <= E_ASK;
        end
        E_ASK: begin req_t <= ~req_t; est <= E_WAIT; end
        E_WAIT: if (done_s[2] != done_s[1]) begin
            // open-file: 1 is "created", not a failure
            if (rs_err != 0 && !(cmd == 16'h0192 && rs_err == 3'd1)) begin
                file_result <= {5'd0, rs_err}; file_size <= cmd == 16'h0192 ? rs_watch : rs_size;
                ci <= 5'd0; est <= cmd == 16'h0192 ? E_CAP : E_FINISH;
            end else case (cmd)
                16'h0190: begin wi <= 0; wcnt <= 12'd64; sb_addr <= 0; n <= 32'd256; after_copy <= E_FINISH; est <= E_S2W_ADDR;
                                file_result <= 8'd0; file_size <= rs_size; end
                16'h0192: begin file_result <= 8'd0; file_size <= rs_size; est <= E_FINISH; end
                16'h0180: begin after_copy <= E_AFTER; est <= E_S2W_ADDR; end
                default:  begin pos <= pos + n; waddr <= waddr + 19'(n >> 2); est <= E_AFTER; end
            endcase
        end
        // ---------------------------------------------------------- staging -> WORK
        E_S2W_ADDR: begin sb_addr <= wi[10:0]; est <= E_S2W_Q; end
        E_S2W_Q: est <= E_S2W_WR;                   // sb_q is the word next cycle
        E_S2W_WR: begin
            if (!m_req) begin
                m_req <= 1'b1; m_we <= 1'b1; m_addr <= waddr + 19'(wi);
                m_wdata <= swap(sb_q);
                // the last word of a read may be partly past the end
                if (cmd == 16'h0180 && wi == wcnt - 1'b1 && n[1:0] != 2'd0)
                    m_be <= n[1:0] == 2'd1 ? 4'b0001 : n[1:0] == 2'd2 ? 4'b0011 : 4'b0111;
                else m_be <= 4'b1111;
            end else if (m_ack) begin
                m_req <= 1'b0;
                if (wi + 1'b1 == wcnt) begin
                    if (cmd == 16'h0180) begin pos <= pos + n; waddr <= waddr + 19'(n >> 2); end
                    est <= after_copy;
                end else begin wi <= wi + 1'b1; est <= E_S2W_ADDR; end
            end
        end
        // ---------------------------------------------------------- WORK -> staging
        E_W2S_RD: begin
            if (!m_req) begin
                m_req <= 1'b1; m_we <= 1'b0; m_be <= 4'b1111; m_addr <= waddr + 19'(wi);
            end else if (m_ack) begin
                m_req <= 1'b0;
                sb_we <= 1'b1; sb_addr <= sbase + wi[10:0]; sb_wdata <= alt ? m_rdata : swap(m_rdata);
                est <= E_W2S_WR;
            end
        end
        E_W2S_WR: begin
            if (wi + 1'b1 == wcnt) begin wi <= wcnt; est <= after_copy; end
            else begin wi <= wi + 1'b1; est <= E_W2S_RD; end
        end
        // a failed open: what the Pocket read, as it got it, to WORK at the path + 0x300
        E_CAP: begin
            if (ci == 5'd16) est <= E_FINISH;
            else if (!m_req) begin
                m_req <= 1'b1; m_we <= 1'b1; m_be <= 4'b1111; m_addr <= waddr + 19'd192 + 19'(ci); m_wdata <= cap[ci[3:0]];
            end else if (m_ack) begin m_req <= 1'b0; ci <= ci + 1'b1; end
        end
        E_FINISH: begin own_work <= 1'b0; file_done <= 1'b1; est <= E_IDLE; end
        default: est <= E_IDLE;
        endcase
    end

    initial begin req_t = 1'b0; done_s = 3'b0; end
endmodule
