`timescale 1ns / 1ps

// One clock domain. Restart timing while a released line is still low.
// CLK_HZ: 10..250 MHz. I2C_HZ: 1..100 kHz Standard, >100..400 kHz Fast.
module divider #(
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
) (
    input  wire clk,
    input  wire rst_n,
    input  wire run,
    input  wire long_phase,
    output wire data_tick,
    output wire half_tick
);
    localparam integer HALF = (CLK_HZ + 2*I2C_HZ - 1) / (2*I2C_HZ);
    localparam integer PERIOD = (CLK_HZ + I2C_HZ - 1) / I2C_HZ;
    // Leave margin for pin transitions at 400 kHz. At 100 MHz this
    // allocates 160 clocks low and 90 high, plus the input synchronizer.
    localparam integer MIN_LOW = (CLK_HZ + 624999) / 625000; // 1.6 us
    localparam integer MIN_HIGH = (64'd9*CLK_HZ + 9999999) / 10000000; // 0.9 us
    localparam integer LOW = (HALF > MIN_LOW) ? HALF : MIN_LOW;
    localparam integer HIGH = (I2C_HZ <= 100000) ? HALF :
                              ((PERIOD-LOW > MIN_HIGH) ? PERIOD-LOW : MIN_HIGH);
    // Change SDA about 500 ns after SCL falls, even at low bus speeds.
    localparam integer HOLD = (CLK_HZ + 1999999) / 2000000;
    reg [$clog2(LOW)-1:0] count;

    assign data_tick = run && (count == HOLD - 1);
    assign half_tick = run && (count == (long_phase ? LOW - 1 : HIGH - 1));

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n)
            count <= 0;
        else if (!run || half_tick)
            count <= 0;
        else
            count <= count + 1'b1;
    end
endmodule
