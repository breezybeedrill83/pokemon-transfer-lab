// files_top.sv - pocket_files + psram32, for tb_files.cpp
module files_top (
    input  logic        clk, resetn, clk_74a,
    input  logic        file_start,
    input  logic [15:0] file_cmd, file_slot,
    input  logic [31:0] file_addr, file_len, file_offset,
    output logic        file_done,
    output logic [7:0]  file_result,
    output logic [31:0] file_size, slots_loaded,

    input  logic [31:0] bridge_addr,
    input  logic        bridge_wr, bridge_rd,
    input  logic [31:0] bridge_wr_data,
    output logic [31:0] stage_rd_data,
    output logic        t_read, t_write, t_getfile, t_openfile,
    output logic [15:0] t_id,
    output logic [31:0] t_off, t_baddr, t_len,
    input  logic        t_done,
    input  logic [2:0]  t_err,
    output logic [9:0]  datatable_addr,
    input  logic [31:0] datatable_q,
    input  logic        dataslot_update,
    input  logic [15:0] dataslot_update_id,
    input  logic [31:0] dataslot_update_size,

    output logic [21:16] a_hi,
    output logic [15:0] dq0_out, dq1_out,
    output logic        dq_oe,
    input  logic [15:0] dq0_in, dq1_in,
    output logic        ce_n, adv_n, oe_n, we_n,
    output logic [1:0]  lb_n, ub_n
);
    logic        m_req, m_we, m_ack, own;
    logic [3:0]  m_be;
    logic [18:0] m_addr;
    logic [31:0] m_wdata, m_rdata;
    pocket_files files (
        .clk, .resetn, .file_start, .file_cmd, .file_slot, .file_addr, .file_len, .file_offset,
        .file_done, .file_result, .file_size, .slots_loaded, .own_work(own),
        .m_req, .m_we, .m_be, .m_addr, .m_wdata, .m_rdata, .m_ack,
        .clk_74a, .bridge_addr, .bridge_wr, .bridge_rd, .bridge_wr_data, .stage_rd_data,
        .target_dataslot_read(t_read), .target_dataslot_write(t_write),
        .target_dataslot_getfile(t_getfile), .target_dataslot_openfile(t_openfile),
        .target_dataslot_id(t_id), .target_dataslot_slotoffset(t_off),
        .target_dataslot_bridgeaddr(t_baddr), .target_dataslot_length(t_len),
        .target_dataslot_done(t_done), .target_dataslot_err(t_err),
        .datatable_addr, .datatable_q, .dataslot_update, .dataslot_update_id, .dataslot_update_size);
    psram32 ram (
        .clk, .resetn, .req(m_req), .we(m_we), .be(m_be), .addr(m_addr), .wdata(m_wdata),
        .rdata(m_rdata), .ack(m_ack),
        .a_hi, .dq0_out, .dq1_out, .dq_oe, .dq0_in, .dq1_in, .ce_n, .adv_n, .oe_n, .we_n, .lb_n, .ub_n);
endmodule
