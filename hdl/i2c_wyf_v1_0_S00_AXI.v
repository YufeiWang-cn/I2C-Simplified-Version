`timescale 1ns / 1ps

// AXI4-Lite register bank. One outstanding request per direction.
module i2c_wyf_v1_0_S00_AXI #(
    parameter integer C_S_AXI_DATA_WIDTH = 32,
    parameter integer C_S_AXI_ADDR_WIDTH = 6,
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
) (
    output wire [7:0] data_rd,
    output wire [7:0] state,
    inout  wire       scl,
    inout  wire       sda,

    input  wire S_AXI_ACLK,
    input  wire S_AXI_ARESETN,

    input  wire [C_S_AXI_ADDR_WIDTH-1:0] S_AXI_AWADDR,
    input  wire [2:0] S_AXI_AWPROT,
    input  wire       S_AXI_AWVALID,
    output wire       S_AXI_AWREADY,

    input  wire [C_S_AXI_DATA_WIDTH-1:0] S_AXI_WDATA,
    input  wire [C_S_AXI_DATA_WIDTH/8-1:0] S_AXI_WSTRB,
    input  wire       S_AXI_WVALID,
    output wire       S_AXI_WREADY,

    output wire [1:0] S_AXI_BRESP,
    output reg        S_AXI_BVALID,
    input  wire       S_AXI_BREADY,

    input  wire [C_S_AXI_ADDR_WIDTH-1:0] S_AXI_ARADDR,
    input  wire [2:0] S_AXI_ARPROT,
    input  wire       S_AXI_ARVALID,
    output wire       S_AXI_ARREADY,

    output reg  [C_S_AXI_DATA_WIDTH-1:0] S_AXI_RDATA,
    output wire [1:0] S_AXI_RRESP,
    output reg        S_AXI_RVALID,
    input  wire       S_AXI_RREADY
);

    // The packaged bus is 32 bits wide, with 16 words at offsets 0x00..0x3c.
    localparam [3:0] REG_ENABLE = 4'h0,
                     REG_READ   = 4'h1,
                     REG_SLAVE  = 4'h2,
                     REG_ADDR   = 4'h3,
                     REG_TX     = 4'h4,
                     REG_STATUS = 4'h5,
                     REG_RX     = 4'ha;

    reg [C_S_AXI_DATA_WIDTH-1:0] registers [0:15];
    wire [3:0] status;

    // AW and W can arrive in either order. Hold each payload until both
    // have arrived, and wait for BREADY before accepting another write.
    reg aw_pending, w_pending;
    reg [3:0] write_index;
    reg [C_S_AXI_DATA_WIDTH-1:0] write_data;
    reg [C_S_AXI_DATA_WIDTH/8-1:0] write_strobes;
    integer word_index, lane;

    assign S_AXI_AWREADY = S_AXI_ARESETN && !aw_pending && !S_AXI_BVALID;
    assign S_AXI_WREADY  = S_AXI_ARESETN && !w_pending  && !S_AXI_BVALID;
    assign S_AXI_BRESP   = 2'b00;

    always @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            aw_pending    <= 1'b0;
            w_pending     <= 1'b0;
            S_AXI_BVALID  <= 1'b0;
            write_index   <= 0;
            write_data    <= 0;
            write_strobes <= 0;
            for (word_index = 0; word_index < 16; word_index = word_index + 1)
                registers[word_index] <= 0;
        end else begin
            if (S_AXI_AWVALID && S_AXI_AWREADY) begin
                write_index <= S_AXI_AWADDR[5:2];
                aw_pending  <= 1'b1;
            end
            if (S_AXI_WVALID && S_AXI_WREADY) begin
                write_data    <= S_AXI_WDATA;
                write_strobes <= S_AXI_WSTRB;
                w_pending     <= 1'b1;
            end
            if (aw_pending && w_pending) begin
                aw_pending   <= 1'b0;
                w_pending    <= 1'b0;
                S_AXI_BVALID <= 1'b1;
                // Writes to read-only words are acknowledged and ignored.
                if (write_index != REG_STATUS && write_index != REG_RX) begin
                    for (lane = 0; lane < C_S_AXI_DATA_WIDTH/8; lane = lane + 1)
                        if (write_strobes[lane])
                            registers[write_index][8*lane +: 8] <= write_data[8*lane +: 8];
                end
            end else if (S_AXI_BVALID && S_AXI_BREADY) begin
                S_AXI_BVALID <= 1'b0;
            end
        end
    end

    // Snapshot the selected value on AR handshake, including live status.
    // The response must remain stable even if a transfer completes meanwhile.
    wire [3:0] read_index = S_AXI_ARADDR[5:2];
    assign S_AXI_ARREADY = S_AXI_ARESETN && !S_AXI_RVALID;
    assign S_AXI_RRESP   = 2'b00;

    always @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            S_AXI_RVALID <= 1'b0;
            S_AXI_RDATA  <= 0;
        end else if (S_AXI_ARVALID && S_AXI_ARREADY) begin
            S_AXI_RVALID <= 1'b1;
            case (read_index)
                REG_STATUS: S_AXI_RDATA <= {28'b0, status};
                REG_RX:     S_AXI_RDATA <= {24'b0, data_rd};
                default:    S_AXI_RDATA <= registers[read_index];
            endcase
        end else if (S_AXI_RVALID && S_AXI_RREADY) begin
            S_AXI_RVALID <= 1'b0;
        end
    end

    top #(
        .CLK_HZ(CLK_HZ),
        .I2C_HZ(I2C_HZ)
    ) top_u (
        .clk(S_AXI_ACLK),
        .rst_n(S_AXI_ARESETN),
        .en(registers[REG_ENABLE][0]),
        .wr_rd(registers[REG_READ][0]),
        .slave_addr(registers[REG_SLAVE][6:0]),
        .reg_addr(registers[REG_ADDR][7:0]),
        .data_wr(registers[REG_TX][7:0]),
        .data_rd(data_rd),
        .state(state),
        .status(status),
        .scl(scl),
        .sda(sda)
    );

endmodule
