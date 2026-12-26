`timescale 1ns / 1ps

// AXI4-Lite register bank. One outstanding request per direction.
module i2c_wyf_v2_0_S00_AXI #(
    parameter integer C_S_AXI_DATA_WIDTH = 32,
    parameter integer C_S_AXI_ADDR_WIDTH = 12,
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
) (
    output wire [7:0] data_rd,
    output wire [7:0] state,
    output wire       irq,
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

    output reg  [1:0] S_AXI_BRESP,
    output reg        S_AXI_BVALID,
    input  wire       S_AXI_BREADY,

    input  wire [C_S_AXI_ADDR_WIDTH-1:0] S_AXI_ARADDR,
    input  wire [2:0] S_AXI_ARPROT,
    input  wire       S_AXI_ARVALID,
    output wire       S_AXI_ARREADY,

    output reg  [C_S_AXI_DATA_WIDTH-1:0] S_AXI_RDATA,
    output reg  [1:0] S_AXI_RRESP,
    output reg        S_AXI_RVALID,
    input  wire       S_AXI_RREADY
);

    // Decode the entire 4 KiB aperture. Unaligned and unmapped accesses
    // return SLVERR rather than aliasing a command register.
    localparam [11:0] ENABLE = 12'h000, RW = 12'h004, ADDRESS = 12'h008,
                      REG_ADDR = 12'h00c, TX = 12'h010, STATUS = 12'h014,
                      LENGTH = 12'h018, IRQ_ENABLE = 12'h01c, IRQ_PENDING = 12'h020,
                      RECOVER = 12'h024, RX = 12'h028, VERSION = 12'h02c,
                      TX0 = 12'h040, TX1 = 12'h044, TX2 = 12'h048, TX3 = 12'h04c,
                      RX0 = 12'h050, RX1 = 12'h054, RX2 = 12'h058, RX3 = 12'h05c;
    localparam [1:0] OKAY = 2'b00, SLVERR = 2'b10;

    reg [31:0] enable, direction, address, reg_addr;
    reg [4:0] length;
    reg [127:0] tx_data;
    wire [127:0] rx_data;
    wire [4:0] status;
    reg start, recover;
    reg irq_enabled, irq_acked;

    // DONE stays set until the next command. Acknowledging the interrupt
    // must not erase the result before software has collected it.
    wire irq_pending = status[1] && !irq_acked;
    assign irq = irq_enabled && irq_pending;
    assign data_rd = rx_data[7:0];

    // AW and W can arrive in either order. Hold each payload until both
    // have arrived, and wait for BREADY before accepting another write.
    reg aw_pending, w_pending;
    reg [C_S_AXI_ADDR_WIDTH-1:0] write_addr;
    reg [31:0] write_data;
    reg [3:0] write_strobes;
    wire [31:0] mask = {{8{write_strobes[3]}}, {8{write_strobes[2]}},
                        {8{write_strobes[1]}}, {8{write_strobes[0]}}};
    wire [31:0] masked_data = write_data & mask;

    function [31:0] merge_bytes(input [31:0] old_value);
        merge_bytes = (old_value & ~mask) | masked_data;
    endfunction

    wire [31:0] new_length = ({27'b0, length} & ~mask) | masked_data;
    wire request = masked_data[0] && !enable[0] && !status[0];
    wire wraps = ({1'b0, reg_addr[7:0]} + length) > 9'd256;

    assign S_AXI_AWREADY = S_AXI_ARESETN && !aw_pending && !S_AXI_BVALID;
    assign S_AXI_WREADY  = S_AXI_ARESETN && !w_pending  && !S_AXI_BVALID;

    always @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            aw_pending   <= 0;
            w_pending    <= 0;
            S_AXI_BVALID <= 0;
            S_AXI_BRESP  <= OKAY;
            write_addr   <= 0;
            write_data   <= 0;
            write_strobes <= 0;
            enable       <= 0;
            direction    <= 0;
            address      <= 0;
            reg_addr     <= 0;
            length       <= 1;
            tx_data      <= 0;
            start        <= 0;
            recover      <= 0;
            irq_enabled  <= 0;
            irq_acked    <= 0;
        end else begin
            // Both ordinary commands and bus clear use a one-cycle start.
            // RECOVER therefore works even with the legacy ENABLE still high.
            start   <= 0;
            recover <= 0;
            if (!status[1])
                irq_acked <= 0;

            if (S_AXI_AWVALID && S_AXI_AWREADY) begin
                write_addr <= S_AXI_AWADDR;
                aw_pending <= 1;
            end
            if (S_AXI_WVALID && S_AXI_WREADY) begin
                write_data    <= S_AXI_WDATA;
                write_strobes <= S_AXI_WSTRB;
                w_pending     <= 1;
            end
            if (aw_pending && w_pending) begin
                aw_pending   <= 0;
                w_pending    <= 0;
                S_AXI_BVALID <= 1;
                S_AXI_BRESP  <= OKAY;
                case (write_addr)
                    ENABLE: begin
                        if (request && wraps)
                            S_AXI_BRESP <= SLVERR;
                        else begin
                            enable <= merge_bytes(enable);
                            start  <= request;
                        end
                    end
                    RW:       direction <= merge_bytes(direction);
                    ADDRESS:  address   <= merge_bytes(address);
                    REG_ADDR: reg_addr  <= merge_bytes(reg_addr);
                    TX, TX0:  tx_data[31:0]   <= merge_bytes(tx_data[31:0]);
                    TX1:      tx_data[63:32]  <= merge_bytes(tx_data[63:32]);
                    TX2:      tx_data[95:64]  <= merge_bytes(tx_data[95:64]);
                    TX3:      tx_data[127:96] <= merge_bytes(tx_data[127:96]);
                    LENGTH: begin
                        if (new_length == 0 || new_length > 16)
                            S_AXI_BRESP <= SLVERR;
                        else
                            length <= new_length[4:0];
                    end
                    IRQ_ENABLE: if (write_strobes[0]) irq_enabled <= write_data[0];
                    IRQ_PENDING: if (masked_data[0] && status[1]) irq_acked <= 1;
                    RECOVER: if (masked_data[0]) begin
                        if (status[0])
                            S_AXI_BRESP <= SLVERR;
                        else begin
                            start   <= 1;
                            recover <= 1;
                        end
                    end
                    // Acknowledge and ignore writes to read-only words.
                    STATUS, RX, VERSION, RX0, RX1, RX2, RX3: ;
                    default: S_AXI_BRESP <= SLVERR;
                endcase
            end else if (S_AXI_BVALID && S_AXI_BREADY)
                S_AXI_BVALID <= 0;
        end
    end

    // Snapshot live status and data at AR handshake. Keep the response
    // unchanged under backpressure, even across a completion interrupt.
    assign S_AXI_ARREADY = S_AXI_ARESETN && !S_AXI_RVALID;
    always @(posedge S_AXI_ACLK) begin
        if (!S_AXI_ARESETN) begin
            S_AXI_RVALID <= 0;
            S_AXI_RDATA  <= 0;
            S_AXI_RRESP  <= OKAY;
        end else if (S_AXI_ARVALID && S_AXI_ARREADY) begin
            S_AXI_RVALID <= 1;
            S_AXI_RRESP  <= OKAY;
            case (S_AXI_ARADDR)
                ENABLE:      S_AXI_RDATA <= enable;
                RW:          S_AXI_RDATA <= direction;
                ADDRESS:     S_AXI_RDATA <= address;
                REG_ADDR:    S_AXI_RDATA <= reg_addr;
                TX, TX0:     S_AXI_RDATA <= tx_data[31:0];
                TX1:         S_AXI_RDATA <= tx_data[63:32];
                TX2:         S_AXI_RDATA <= tx_data[95:64];
                TX3:         S_AXI_RDATA <= tx_data[127:96];
                STATUS:      S_AXI_RDATA <= {27'b0, status};
                LENGTH:      S_AXI_RDATA <= {27'b0, length};
                IRQ_ENABLE:  S_AXI_RDATA <= {31'b0, irq_enabled};
                IRQ_PENDING: S_AXI_RDATA <= {31'b0, irq_pending};
                RECOVER:     S_AXI_RDATA <= 0;
                RX:          S_AXI_RDATA <= {24'b0, data_rd};
                VERSION:     S_AXI_RDATA <= 32'h00020000;
                RX0:         S_AXI_RDATA <= rx_data[31:0];
                RX1:         S_AXI_RDATA <= rx_data[63:32];
                RX2:         S_AXI_RDATA <= rx_data[95:64];
                RX3:         S_AXI_RDATA <= rx_data[127:96];
                default: begin
                    S_AXI_RRESP <= SLVERR;
                    S_AXI_RDATA <= 0;
                end
            endcase
        end else if (S_AXI_RVALID && S_AXI_RREADY)
            S_AXI_RVALID <= 0;
    end

    i2c_burst_top #(.CLK_HZ(CLK_HZ), .I2C_HZ(I2C_HZ)) top_u (
        .clk(S_AXI_ACLK), .rst_n(S_AXI_ARESETN),
        .en(start), .recover(recover), .wr_rd(direction[0]),
        .slave_addr(address[6:0]), .reg_addr(reg_addr[7:0]),
        .length(length), .data_wr(tx_data), .data_rd(rx_data),
        .state(state), .status(status), .scl(scl), .sda(sda)
    );
endmodule
