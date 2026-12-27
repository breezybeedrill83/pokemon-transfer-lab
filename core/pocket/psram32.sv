// psram32.sv - WORK memory in the Pocket's two cellular PSRAM chips.
//
// Both chips get the same address and are used side by side: chip 0 holds bits
// 15:0 of each word, chip 1 bits 31:16, so one access moves 32 bits. Only die 0
// of each chip (CE0#) and the first 2 MiB are used.
//
// The chips are run in their power-up state: asynchronous, address/data
// multiplexed (the address is latched on ADV# rising), clock held low, CRE low.
// At ~30 MHz (33.7 ns a cycle):
//   read : CE#+ADV# low with the address | ADV# high | address held | release DQ | OE# low x3 |
//          sample, CE# high  (OE# low 101 ns before the sample: tAA 70 ns, tOE 20 ns)
//   write: CE#+ADV# low with the address | ADV# high | address held | data, WE# low x2 |
//          WE# high | CE# high
//          (WE# low 67 ns, tWP 46 ns; data set up 67 ns before WE# rises, tDW 23 ns)
// Each step is one cycle; between accesses CE# is high for at least one cycle.
module psram32 (
    input  logic        clk,
    input  logic        resetn,

    input  logic        req,          // held until ack
    input  logic        we,
    input  logic [3:0]  be,
    input  logic [18:0] addr,         // word address (2 MiB)
    input  logic [31:0] wdata,
    output logic [31:0] rdata,
    output logic        ack,          // one cycle

    // to the pins (the top level joins dq_out/dq_oe into the tri-state DQ)
    output logic [21:16] a_hi,
    output logic [15:0] dq0_out, dq1_out,
    output logic        dq_oe,
    input  logic [15:0] dq0_in, dq1_in,
    output logic        ce_n, adv_n, oe_n, we_n,
    output logic [1:0]  lb_n, ub_n    // [0] chip 0, [1] chip 1
);
    typedef enum logic [2:0] { S_IDLE, S_LATCH, S_HOLD, S_TURN, S_RD, S_WR, S_DONE } st_t;
    st_t st;
    logic [1:0] n;
    logic       w;

    // power-up values: the chips deselected before the first reset clock
    initial begin
        st = S_IDLE; ce_n = 1'b1; adv_n = 1'b1; oe_n = 1'b1; we_n = 1'b1; dq_oe = 1'b0;
        lb_n = 2'b11; ub_n = 2'b11; ack = 1'b0;
    end

    always_ff @(posedge clk) begin
        ack <= 1'b0;
        if (!resetn) begin
            st <= S_IDLE; ce_n <= 1'b1; adv_n <= 1'b1; oe_n <= 1'b1; we_n <= 1'b1;
            dq_oe <= 1'b0; lb_n <= 2'b11; ub_n <= 2'b11; a_hi <= '0;
            dq0_out <= '0; dq1_out <= '0; rdata <= '0;
        end else case (st)
        S_IDLE: if (req && !ack) begin
            w <= we;
            ce_n <= 1'b0; adv_n <= 1'b0;
            a_hi <= {3'b000, addr[18:16]};
            dq0_out <= addr[15:0]; dq1_out <= addr[15:0]; dq_oe <= 1'b1;
            lb_n <= we ? {~be[2], ~be[0]} : 2'b00;
            ub_n <= we ? {~be[3], ~be[1]} : 2'b00;
            st <= S_LATCH;
        end
        S_LATCH: begin
            adv_n <= 1'b1;                      // the address is latched on this edge
            st <= S_HOLD;
        end
        S_HOLD: begin                           // address held a cycle past ADV# (tAVH)
            if (w) begin
                dq0_out <= wdata[15:0]; dq1_out <= wdata[31:16];
                we_n <= 1'b0; n <= 2'd1; st <= S_WR;
            end else begin
                dq_oe <= 1'b0; st <= S_TURN;    // let go of DQ before OE# goes low
            end
        end
        S_TURN: begin oe_n <= 1'b0; n <= 2'd2; st <= S_RD; end
        S_RD: if (n == 0) begin
            rdata <= {dq1_in, dq0_in};
            oe_n <= 1'b1; ce_n <= 1'b1; ack <= 1'b1; st <= S_DONE;
        end else n <= n - 1'b1;
        S_WR: if (n == 0) begin
            we_n <= 1'b1; st <= S_DONE;         // data held one more cycle below
        end else n <= n - 1'b1;
        S_DONE: begin
            if (w) ack <= 1'b1;
            ce_n <= 1'b1; dq_oe <= 1'b0; lb_n <= 2'b11; ub_n <= 2'b11;
            st <= S_IDLE;
        end
        default: st <= S_IDLE;
        endcase
    end
endmodule
