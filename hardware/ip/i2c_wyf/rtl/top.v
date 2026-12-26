`timescale 1ns / 1ps

// Legacy one-byte interface. Bit 3 summarizes timeout and line errors.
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
    wire [127:0] rx;
    wire [4:0] result;
    assign data_rd = rx[7:0];
    assign status = {|result[4:3], result[2:0]};

    i2c_burst_top #(.CLK_HZ(CLK_HZ), .I2C_HZ(I2C_HZ)) bus (
        .clk(clk), .rst_n(rst_n), .en(en), .wr_rd(wr_rd),
        .slave_addr(slave_addr), .reg_addr(reg_addr),
        .data_wr({120'b0, data_wr}), .length(5'd1), .recover(1'b0),
        .data_rd(rx), .state(state), .status(result), .scl(scl), .sda(sda)
    );
endmodule
