`timescale 1ns / 1ps

// Pin-level tests of the packed byte order, atomic RX and explicit bus clear.
module burst_tb #(
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
);
    localparam realtime HALF_CLK_NS = $ceil(500000000000.0 / CLK_HZ) / 1000.0;
    localparam integer MIN_HIGH_NS = (I2C_HZ > 100000) ? 600 : 4000;
    localparam integer MIN_LOW_NS = (I2C_HZ > 100000) ? 1300 : 4700;
    localparam [4:0] DONE = 5'h02, NACK = 5'h06, TIMEOUT = 5'h0a, LINE_ERROR = 5'h12;
    localparam [127:0] PATTERN = 128'h5aff000196ba23014567cdef89a5ff00;
    // Register 0x14 first, range bytes 0x01 0x2c last.
    localparam [127:0] BLOCK = 128'h00000000_2c018000_34120000_00010058;

    reg clk = 0, rst_n = 0, en = 0, wr_rd = 0, recover = 0;
    reg [6:0] slave_addr;
    reg [7:0] reg_addr;
    reg [4:0] length;
    reg [127:0] data_wr;
    wire [127:0] data_rd;
    wire [7:0] state;
    wire [4:0] status;
    tri1 scl, sda;
    reg pull_data = 0, stretch = 0, fault = 0;
    assign scl = stretch ? 1'b0 : 1'bz;
    assign sda = (pull_data || fault) ? 1'b0 : 1'bz;
    always #HALF_CLK_NS clk = ~clk;
    i2c_burst_top #(.CLK_HZ(CLK_HZ), .I2C_HZ(I2C_HZ)) dut (.*);
    `include "target.svh"

    integer rises, falls, starts, stops, trace = 0;
    time rose, fell, stopped;
    reg [127:0] old_rx;
    always @(sda or scl) begin
        if (trace) $fdisplay(trace, "%0d %b %b", $time, scl, sda);
        if (rst_n && (^{sda,scl} === 1'bx)) $fatal(1, "Invalid bus level");
    end
    always @(negedge sda) if (scl) starts = starts + 1;
    always @(posedge sda) if (scl) begin
        stops = stops + 1;
        stopped = $time;
    end
    always @(posedge scl) begin
        if (rst_n && falls && $time - fell < MIN_LOW_NS) $fatal(1, "Short low");
        rose = $time;
        rises = rises + 1;
    end
    always @(negedge scl) begin
        if (rst_n && rises && $time - rose < MIN_HIGH_NS) $fatal(1, "Short high");
        fell = $time;
        falls = falls + 1;
    end
    always @(negedge clk)
        if (rst_n && status[0] && data_rd !== old_rx) $fatal(1, "Partial RX published");

    task automatic capture(input string name);
        if ($test$plusargs("trace")) begin
            trace = $fopen(name, "w");
            if (!trace) $fatal(1, "Cannot open trace");
            $fdisplay(trace, "%0d %b %b", $time, scl, sda);
        end
    endtask
    task automatic end_capture;
        if (trace) begin
            $fdisplay(trace, "%0d %b %b", $time, scl, sda);
            $fclose(trace);
            trace = 0;
        end
    endtask

    task automatic launch(input bit rd, input [4:0] n, input bit clear,
                          input [7:0] first = 8'h14);
        @(negedge clk);
        starts = 0;
        stops = 0;
        rises = 0;
        falls = 0;
        old_rx = data_rd;
        en = 1;
        recover = clear;
        wr_rd = rd;
        slave_addr = 7'h29;
        reg_addr = first;
        data_wr = PATTERN;
        length = n;
        @(negedge clk);
        en = 0;
        recover = !clear;
        wr_rd = !rd;
        slave_addr = 'x;
        reg_addr = 'x;
        data_wr = 'x;
        length = 'x;
        if (clear || (n >= 1 && n <= 16 && n <= 256 - first)) begin
            if (status !== 1) $fatal(1, "Missing BUSY");
        end else if (status !== LINE_ERROR || state !== 0)
            $fatal(1, "Invalid command not rejected at launch: rd=%b reg=%h len=%0d status=%h",
                   rd, first, n, status);
    endtask

    task automatic finish_check(input [4:0] result, input [127:0] value);
        wait(status[1]);
        @(negedge clk);
        if (status !== result || data_rd !== value)
            $fatal(1, "Expected %h/%h, got %h/%h", result, value, status, data_rd);
    endtask

    task automatic check_frame(input integer bytes, input integer start_count);
        if (starts != start_count || stops != 1 || rises != bytes*9 + start_count)
            $fatal(1, "Bad frame: starts=%0d stops=%0d rises=%0d", starts, stops, rises);
        if ({scl,sda} !== 2'b11 || $time - stopped < MIN_LOW_NS) $fatal(1, "tBUF");
    endtask

    task automatic header(input bit rd, input [4:0] n, input [7:0] first = 8'h14);
        launch(rd, n, 0, first);
        @(negedge sda);
        if (!scl) $fatal(1, "Missing START");
        @(negedge scl);
        expect_byte(8'h52, 1);
        expect_byte(first, 1);
        if (rd) begin
            @(posedge scl);
            if (!sda) $fatal(1, "SDA not released before Sr");
            @(negedge sda);
            if (!scl) $fatal(1, "Missing Sr");
            @(negedge scl);
            expect_byte(8'h53, 1);
        end
    endtask

    task automatic write_block(input integer n, input integer fail_at, input [7:0] first = 8'h14);
        header(0, n, first);
        for (integer b = 0; b < (fail_at ? fail_at : n); b = b + 1)
            expect_byte(PATTERN[8*b +: 8], b+1 != fail_at);
        finish_check(fail_at ? NACK : DONE, old_rx);
        check_frame(2 + (fail_at ? fail_at : n), 1);
    endtask

    task automatic read_block(input integer n, input [127:0] payload, input [7:0] first = 8'h14);
        header(1, n, first);
        for (integer b = 0; b < n; b = b + 1)
            reply_byte(payload[8*b +: 8], b+1 < n);
        finish_check(DONE, payload);
        check_frame(3 + n, 2);
    endtask

    task automatic check_clear;
        // The tenth rising edge prepares STOP; it is not a recovery bit.
        @(posedge scl);
        if (sda !== 0) $fatal(1, "Missing low before recovery STOP");
        finish_check(DONE, old_rx);
        if (rises != 10 || falls != 10 || starts || stops != 1 ||
            {scl, sda} !== 2'b11 || $time - stopped < MIN_LOW_NS)
            $fatal(1, "Expected nine recovery clocks, STOP and tBUF");
    endtask

    // Reset only the controller during a low data bit. The target is still
    // sending the original byte until all remaining bits and NACK are clocked.
    task automatic interrupted_read(input [7:0] value, input integer reset_bit,
                                    input bit record_trace);
        header(1, 1);
        for (integer b = 7; b > reset_bit; b = b - 1) begin
            pull_data = !value[b];
            @(negedge scl);
            #500;
        end
        pull_data = !value[reset_bit];
        @(posedge scl);
        #300 rst_n = 0;
        en = 1;
        #300;
        if (status !== 0 || data_rd !== 0 || !scl || sda) $fatal(1, "Reset");
        @(negedge clk);
        en = 0;
        rst_n = 1;
        repeat (5) @(negedge clk);
        if (record_trace) capture("build/clear.trace");
        launch(1, 0, 1); // Recovery takes priority over an invalid length.
        for (integer pulse = 1; pulse <= 9; pulse = pulse + 1) begin
            @(negedge scl);
            #500;
            pull_data = pulse <= reset_bit ? !value[reset_bit-pulse] : 0;
            @(posedge scl);
            if (sda !== !pull_data || dut.sda_low !== 0 || status !== 1)
                $fatal(1, "Early STOP or contention on pulse %d of %h", pulse, value);
        end
        check_clear();
        if (record_trace) end_capture();
    endtask

    initial begin
        repeat (3) #1000000000;
        $fatal(1, "Burst watchdog expired");
    end

    initial begin
        repeat (5) @(negedge clk);
        rst_n = 1;
        repeat (5) @(negedge clk);
        capture("build/burst.trace");
        read_block(12, BLOCK);
        end_capture();
        write_block(16, 0);
        write_block(16, 7);
        write_block(2, 0);

        // Stretch SCL during the first master ACK and try to queue a spurious
        // clear command. The rest of the 16-byte command must be unaffected.
        fork
            read_block(16, PATTERN);
            begin
                @(negedge sda);
                repeat (1+9+9+1+9+8) @(negedge scl);
                stretch = 1;
                @(negedge clk);
                en = 1;
                recover = 1;
                @(negedge clk);
                en = 0;
                #17000;
                if (scl || sda || !status[0]) $fatal(1, "Stretched ACK lost");
                stretch = 0;
            end
        join
        read_block(2, 16'h41ab); // Unused high bytes must be zero.

        for (integer n = 0; n <= 31; n = n + 1) begin
            if (n == 0 || n > 16) begin
                launch(1, n, 0);
                finish_check(LINE_ERROR, old_rx);
                if (starts || falls) $fatal(1, "Invalid length accessed bus");
            end
        end

        // Pull a transmitted 1 low during address bit 6. Do not ACK.
        launch(0, 1, 0);
        @(negedge sda);
        repeat (2) @(negedge scl);
        #700 fault = 1;
        @(negedge scl);
        #800 fault = 0;
        finish_check(LINE_ERROR, old_rx);
        if (rises != 3 || stops != 1) $fatal(1, "TX mismatch not stopped");

        // A late SDA release in the SCL-high interval before Sr creates
        // an unintended STOP. Sampling only at the end would miss it.
        launch(1, 2, 0);
        @(negedge sda);
        @(negedge scl);
        expect_byte(8'h52, 1);
        expect_byte(8'h14, 1);
        fault = 1;
        @(posedge scl);
        #400 fault = 0;
        finish_check(LINE_ERROR, old_rx);
        if (starts != 1) $fatal(1, "Repeated START after line fault");

        // A low line during the final master NACK invalidates the entire RX.
        header(1, 2);
        reply_byte(8'hff, 1);
        repeat (8) @(negedge scl);
        #700 fault = 1;
        @(negedge scl);
        #800 fault = 0;
        finish_check(LINE_ERROR, old_rx);

        // The first recovery bit of 0x40 is high; the next six are low.
        // Treating that first high as a release used to wedge STOP.
        interrupted_read(8'h40, 7, 1);
        interrupted_read(8'h20, 7, 0);
        interrupted_read(8'h01, 7, 0);
        interrupted_read(8'h00, 7, 0);
        interrupted_read(8'h1f, 7, 0);
        interrupted_read(8'haa, 6, 0);
        interrupted_read(8'hfe, 0, 0);
        // The last byte may be 0xff. Reject all wrapping address/length
        // combinations for reads and writes without changing the last good RX.
        read_block(1, 8'hee, 8'hff);
        write_block(1, 0, 8'hff);
        read_block(16, PATTERN, 8'hf0);
        write_block(16, 0, 8'hf0);
        for (integer n = 2; n <= 16; n = n + 1) begin
            for (integer first = 257 - n; first <= 255; first = first + 1) begin
                for (integer rd = 0; rd <= 1; rd = rd + 1) begin
                    launch(rd, n, 0, first);
                    finish_check(LINE_ERROR, PATTERN);
                    if (starts || stops || rises || falls || {scl, sda} !== 2'b11)
                        $fatal(1, "Wrapping command accessed bus");
                end
            end
        end

        launch(1, 0, 1);
        finish_check(DONE, old_rx);
        if (falls || starts || stops) $fatal(1, "Clear on idle bus made edges");

        // A stretched recovery clock counts only when the line really rises.
        pull_data = 1;
        launch(0, 2, 1, 8'hff); // Bus clear ignores a wrapping address.
        repeat (5) @(negedge scl);
        stretch = 1;
        #17000;
        if (rises != 4 || status !== 1) $fatal(1, "Stretch during recovery");
        stretch = 0;
        repeat (4) @(negedge scl);
        #500 pull_data = 0;
        @(posedge scl);
        check_clear();

        // SDA can be released at clock nine yet get stuck again during STOP.
        pull_data = 1;
        launch(0, 1, 1);
        repeat (9) @(negedge scl);
        #500 pull_data = 0;
        @(negedge scl);
        #500 pull_data = 1;
        finish_check(TIMEOUT, old_rx);
        if (stops || rises != 10) $fatal(1, "Failed STOP accepted");

        pull_data = 1;
        launch(0, 1, 1);
        finish_check(LINE_ERROR, old_rx);
        if (rises != 9 || falls != 9 || stops || !scl) $fatal(1, "Clear limit");
        pull_data = 0;
        repeat (5) @(negedge clk);
        stretch = 1;
        launch(0, 1, 1);
        finish_check(TIMEOUT, old_rx);
        if (rises || falls || !sda) $fatal(1, "Clear with SCL stuck");
        stretch = 0;
        $display("PASS burst_tb: CLK=%0d I2C=%0d burst, bounds, atomicity, faults, clear",
                 CLK_HZ, I2C_HZ);
        $finish;
    end
endmodule
