`timescale 1ns / 1ps

// One clock domain. Restart the half-period timer while a released line
// is still low, so clock stretching never shortens the high period.
module divider #(
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
) (
    input  wire clk,
    input  wire rst_n,
    input  wire run,
    output wire data_tick,
    output wire half_tick
);
    localparam integer HALF = (CLK_HZ + 2*I2C_HZ - 1) / (2*I2C_HZ);
    // Change SDA about 500 ns after SCL falls, even at low bus speeds.
    localparam integer HOLD = (CLK_HZ + 1999999) / 2000000;
    reg [$clog2(HALF)-1:0] count;

    assign data_tick = run && (count == HOLD - 1);
    assign half_tick = run && (count == HALF - 1);

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n)
            count <= 0;
        else if (!run || half_tick)
            count <= 0;
        else
            count <= count + 1'b1;
    end
endmodule
