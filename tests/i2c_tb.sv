`timescale 1ns / 1ps

// Model the target using only bus edges. No access to internal DUT signals.
module i2c_tb #(
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
);
    // Round up at the simulator's 1 ps precision, not to integer ns.
    localparam realtime HALF_CLK_NS = $ceil(500000000000.0 / CLK_HZ) / 1000.0;
    localparam integer MIN_PERIOD_NS = 1000000000 / I2C_HZ;
    localparam integer HALF_BUS_NS = MIN_PERIOD_NS / 2;
    localparam bit FAST = I2C_HZ > 100000;
    localparam integer MIN_LOW_NS = FAST ? 1300 : 4700;
    localparam integer MIN_HIGH_NS = FAST ? 600 : 4000;
    reg clk = 0, rst_n = 0, en = 0, wr_rd = 0;
    reg [6:0] slave_addr;
    reg [7:0] reg_addr, data_wr;
    wire [7:0] data_rd, state;
    wire [3:0] status;
    tri1 scl, sda;
    reg stretch = 0, pull_data = 0;
    assign scl = stretch   ? 1'b0 : 1'bz;
    assign sda = pull_data ? 1'b0 : 1'bz;
    always #HALF_CLK_NS clk = ~clk;

    top #(.CLK_HZ(CLK_HZ), .I2C_HZ(I2C_HZ)) dut (.*);

    // Check timing on pins and reject spurious START/STOP conditions.
    time last_rise, last_fall, last_start, last_change, last_stop;
    integer starts, stops, pulses, trace = 0;
    reg check_bus = 0;
    always @(sda or scl) begin
        if (trace) $fdisplay(trace, "%0d %b %b", $time, scl, sda);
        if (check_bus && (^{sda,scl} === 1'bx))
            $fatal(1, "Bus contention or floating pin");
    end
    always @(sda) if (check_bus) begin
        last_change = $time;
        if (scl && !sda) begin
            if (starts > stops && $time - last_rise < (FAST ? 600 : 4700))
                $fatal(1, "tSU;STA");
            if (last_stop && $time - last_stop < MIN_LOW_NS)
                $fatal(1, "tBUF");
            starts = starts + 1;
            last_start = $time;
        end
        if (scl && sda) begin
            if ($time - last_rise < MIN_HIGH_NS) $fatal(1, "tSU;STO");
            stops = stops + 1;
            last_stop = $time;
        end
    end
    always @(posedge scl) if (check_bus) begin
        if ($time - last_fall < MIN_LOW_NS) $fatal(1, "tLOW");
        if ($time - last_change < (FAST ? 100 : 250)) $fatal(1, "tSU;DAT");
        if (last_rise && $time - last_rise < MIN_PERIOD_NS)
            $fatal(1, "SCL faster than configured");
        last_rise = $time;
        pulses = pulses + 1;
    end
    always @(negedge scl) if (check_bus) begin
        if (last_rise && $time - last_rise < MIN_HIGH_NS)
            $fatal(1, "tHIGH");
        if ($time - last_start < MIN_HIGH_NS) $fatal(1, "tHD;STA");
        last_fall = $time;
    end

    task automatic launch(input bit rd, input [7:0] idx, input [7:0] tx);
        @(negedge clk);
        en = 0;
        wr_rd = rd;
        slave_addr = 7'h29;
        reg_addr = idx;
        data_wr = tx;
        @(negedge clk);
        en = 1;
        @(negedge clk);
        if (status !== 4'h1) $fatal(1, "Command did not clear previous status");
        // Poison configuration after launch. Do not disturb the active command.
        wr_rd = !rd;
        slave_addr = 7'h7f;
        reg_addr = ~idx;
        data_wr = ~tx;
    endtask

    `include "target.svh"

    task automatic transaction(input bit rd, input [7:0] idx, input [7:0] value,
                               input integer reject, input bit delay_clock);
        integer expected_pulses, expected_starts;
        reg [7:0] old_data;
        old_data = data_rd;
        starts = 0;
        stops = 0;
        pulses = 0;
        last_rise = 0;
        check_bus = 1;
        launch(rd, idx, value);
        @(negedge sda);
        if (!scl) $fatal(1, "Missing START");
        @(negedge scl);
        if (delay_clock) begin
            #500 stretch = 1;
            #(HALF_BUS_NS + 15000);
            if (scl !== 0 || !status[0]) $fatal(1, "Clock stretching ignored");
            stretch = 0;
        end
        expect_byte(8'h52, reject != 1);
        if (reject != 1) begin
            expect_byte(idx, reject != 2);
            if (reject != 2) begin
                if (rd) begin
                    @(posedge scl);
                    if (sda !== 1) $fatal(1, "SDA not released before Sr");
                    @(negedge sda);
                    if (!scl) $fatal(1, "Missing repeated START");
                    @(negedge scl);
                    expect_byte(8'h53, reject != 3);
                    if (!reject) reply(value);
                end else
                    expect_byte(value, reject != 3);
            end
        end
        @(posedge scl);
        if (sda !== 0) $fatal(1, "SDA not low before STOP");
        @(posedge sda);
        if (!scl || data_rd !== old_data) $fatal(1, "Bad STOP or premature RX");
        wait (status[1]);
        // EN is still high. A level-sensitive implementation would start again.
        #(3 * HALF_BUS_NS);
        expected_starts = (rd && (reject == 0 || reject == 3)) ? 2 : 1;
        // Each Sr and the final STOP use one additional SCL rising edge.
        expected_pulses = 9 * (reject ? reject : (rd ? 4 : 3)) + expected_starts;
        if (pulses != expected_pulses || starts != expected_starts || stops != 1)
            $fatal(1, "Unexpected edges: S=%d P=%d clocks=%d", starts, stops, pulses);
        if (status !== (reject ? 4'h6 : 4'h2) || {scl,sda} !== 2'b11)
            $fatal(1, "Wrong status or idle levels: %h", status);
        if (data_rd !== ((rd && !reject) ? value : old_data))
            $fatal(1, "Incorrect receive register: %h", data_rd);
        check_bus = 0;
    endtask

    task automatic capture(input string filename);
        trace = $fopen(filename, "w");
        if (!trace) $fatal(1, "Cannot create pin trace");
        $fdisplay(trace, "%0d %b %b", $time, scl, sda);
    endtask

    task automatic end_capture;
        $fdisplay(trace, "%0d %b %b", $time, scl, sda);
        $fclose(trace);
        trace = 0;
    endtask

    initial #1000000000 $fatal(1, "I2C watchdog expired");

    initial begin
        if ($test$plusargs("vcd")) begin
            $dumpfile("build/i2c.vcd");
            $dumpvars(1, i2c_tb);
        end
        repeat (5) @(negedge clk);
        rst_n = 1;
        repeat (5) @(negedge clk);
        if ({status, data_rd, scl, sda} !== {4'h0, 8'h00, 2'b11})
            $fatal(1, "Reset failed");
        if ($test$plusargs("trace")) capture("build/write.trace");
        transaction(0, 8'h00, 8'h01, 0, 0);
        if (trace) end_capture();
        if ($test$plusargs("trace")) capture("build/read.trace");
        transaction(1, 8'hc0, 8'hee, 0, 0);
        if (trace) end_capture();
        transaction(1, 8'h1e, 8'ha5, 0, 1);
        transaction(0, 8'h5e, 8'he1, 1, 0);
        transaction(1, 8'hc0, 0, 2, 0);
        transaction(0, 8'h5e, 8'he1, 3, 0);
        transaction(1, 8'hc0, 0, 3, 0);

        // Bus held before START, then an indefinitely stretched clock mid-byte.
        pull_data = 1;
        launch(1, 0, 0);
        wait (status[1]);
        if (status !== 4'ha || data_rd !== 8'ha5) $fatal(1, "SDA timeout");
        pull_data = 0;
        launch(1, 0, 0);
        @(negedge scl);
        stretch = 1;
        wait (status[1]);
        if (status !== 4'ha || data_rd !== 8'ha5 || sda !== 1) $fatal(1, "SCL timeout");
        stretch = 0;
        repeat (5) @(negedge clk); // release belongs to the fault, not the next transfer
        transaction(1, 8'h1f, 8'h00, 0, 0);

        // Reset during transfer must release the lines and clear sticky status.
        launch(0, 0, 0);
        @(negedge scl);
        #100 rst_n = 0;
        en = 1; // Reset masks BUSY even when en is high.
        #100;
        if ({status,data_rd,scl,sda} !== {4'h0,8'h00,2'b11}) $fatal(1, "Abort failed");
        $display("PASS i2c_tb: CLK=%0d I2C=%0d, write/read/Sr/NACK/stretch/timeout/reset",
                 CLK_HZ, I2C_HZ);
        $finish;
    end
endmodule
