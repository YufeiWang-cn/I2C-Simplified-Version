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

// Both pins require external pull-ups. Byte zero is in bits [7:0].
// Deassert rst_n synchronously. All command inputs are sampled on en's rise.
module i2c_burst_top #(
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
) (
    input  wire         clk,
    input  wire         rst_n,
    input  wire         en,
    input  wire         wr_rd,
    input  wire [6:0]   slave_addr,
    input  wire [7:0]   reg_addr,
    input  wire [127:0] data_wr,
    input  wire [4:0]   length,
    input  wire         recover,
    output wire [127:0] data_rd,
    output wire [7:0]   state,
    inout  wire         scl,
    inout  wire         sda,
    output wire [4:0]   status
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
        .length(length), .recover(recover),
        .data_rd(data_rd), .state(state), .status(status),
        .scl_in(scl_sync[1]), .sda_in(sda_sync[1]),
        .scl_low(scl_low), .sda_low(sda_low)
    );
endmodule
