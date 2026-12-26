`timescale 1ns / 1ps

// Standalone interface. Connect both bidirectional pins to external pull-ups.
module top #(
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
) (
    input  wire       clk,
    input  wire       rst_n,
    input  wire       en,
    input  wire       wr_rd,
    input  wire [6:0] slave_addr,
    input  wire [7:0] reg_addr,
    input  wire [7:0] data_wr,
    output wire [7:0] data_rd,
    output wire [7:0] state,
    inout  wire       scl,
    inout  wire       sda,
    output wire [3:0] status
);
    wire scl_low, sda_low;
    assign scl = scl_low ? 1'b0 : 1'bz;
    assign sda = sda_low ? 1'b0 : 1'bz;

    (* ASYNC_REG = "TRUE" *) reg [1:0] scl_sync, sda_sync;
    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            scl_sync <= 0;
            sda_sync <= 0;
        end else begin
            scl_sync <= {scl_sync[0], scl};
            sda_sync <= {sda_sync[0], sda};
        end
    end

    i2c_master #(.CLK_HZ(CLK_HZ), .I2C_HZ(I2C_HZ)) i2c_master_u (
        .clk(clk), .rst_n(rst_n), .en(en), .wr_rd(wr_rd),
        .slave_addr(slave_addr), .reg_addr(reg_addr), .data_wr(data_wr),
        .data_rd(data_rd), .state(state), .status(status),
        .scl_in(scl_sync[1]), .sda_in(sda_sync[1]),
        .scl_low(scl_low), .sda_low(sda_low)
    );
endmodule
