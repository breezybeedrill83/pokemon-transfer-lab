// bram.sv - block RAMs written as Quartus's byte-enable RAM templates (so they
// become M10K blocks, not flip-flops) and Verilator still simulates them.

// one port: read and byte-enabled write, read data the cycle after
module bram_sp_be #(
    parameter int WORDS = 65536,
    parameter     INIT  = "firmware.hex"
) (
    input  logic                     clk,
    input  logic [$clog2(WORDS)-1:0] addr,
    input  logic                     we,
    input  logic [3:0]               be,
    input  logic [31:0]              wdata,
    output logic [31:0]              q
);
    logic [3:0][7:0] mem [0:WORDS-1];
    initial $readmemh(INIT, mem);
    always_ff @(posedge clk) begin
        if (we) begin
            if (be[0]) mem[addr][0] <= wdata[7:0];
            if (be[1]) mem[addr][1] <= wdata[15:8];
            if (be[2]) mem[addr][2] <= wdata[23:16];
            if (be[3]) mem[addr][3] <= wdata[31:24];
        end
        q <= mem[addr];
    end
endmodule

// simple dual port: byte-enabled writes on one address, reads on another
module bram_sdp_be #(
    parameter int WORDS = 1024
) (
    input  logic                     clk,
    input  logic [$clog2(WORDS)-1:0] waddr,
    input  logic                     we,
    input  logic [3:0]               be,
    input  logic [31:0]              wdata,
    input  logic [$clog2(WORDS)-1:0] raddr,
    output logic [31:0]              q
);
    logic [3:0][7:0] mem [0:WORDS-1];
    always_ff @(posedge clk) begin
        if (we) begin
            if (be[0]) mem[waddr][0] <= wdata[7:0];
            if (be[1]) mem[waddr][1] <= wdata[15:8];
            if (be[2]) mem[waddr][2] <= wdata[23:16];
            if (be[3]) mem[waddr][3] <= wdata[31:24];
        end
        q <= mem[raddr];
    end
endmodule
