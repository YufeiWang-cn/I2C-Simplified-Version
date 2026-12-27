`timescale 1ns / 1ps

// Black-box AXI4-Lite test. Drive at falling edges, sample handshakes at rising edges.
module axi_tb;
    localparam [11:0] ENABLE = 'h00, RW = 'h04, ADDRESS = 'h08, REG_ADDR = 'h0c,
                      TX = 'h10, STATUS = 'h14, LENGTH = 'h18, IRQ_ENABLE = 'h1c,
                      IRQ_PENDING = 'h20, RECOVER = 'h24, RX = 'h28, VERSION = 'h2c,
                      TX0 = 'h40, RX0 = 'h50;
    localparam [1:0] SLVERR = 2'b10;
    reg clk = 0, reset_n = 0;
    always #4 clk = ~clk; // 125 MHz

    reg [11:0] awaddr, araddr;
    reg [31:0] wdata;
    reg [3:0] wstrb;
    reg awvalid = 0, wvalid = 0, bready = 0, arvalid = 0, rready = 0;
    wire awready, wready, bvalid, arready, rvalid, irq;
    wire [1:0] bresp, rresp;
    wire [31:0] rdata;
    tri1 scl, sda;
    reg pull_data = 0;
    assign sda = pull_data ? 1'b0 : 1'bz;
    `include "target.svh"

    i2c_wyf_v2_0 dut (
        .scl(scl), .sda(sda), .state(), .data_rd(), .irq(irq),
        .s00_axi_aclk(clk), .s00_axi_aresetn(reset_n),
        .s00_axi_awaddr(awaddr), .s00_axi_awprot(3'b0),
        .s00_axi_awvalid(awvalid), .s00_axi_awready(awready),
        .s00_axi_wdata(wdata), .s00_axi_wstrb(wstrb),
        .s00_axi_wvalid(wvalid), .s00_axi_wready(wready),
        .s00_axi_bresp(bresp), .s00_axi_bvalid(bvalid), .s00_axi_bready(bready),
        .s00_axi_araddr(araddr), .s00_axi_arprot(3'b0),
        .s00_axi_arvalid(arvalid), .s00_axi_arready(arready),
        .s00_axi_rdata(rdata), .s00_axi_rresp(rresp),
        .s00_axi_rvalid(rvalid), .s00_axi_rready(rready)
    );

    task automatic send_aw(input [11:0] addr);
        awaddr = addr;
        awvalid = 1;
        do @(posedge clk); while (awready !== 1'b1);
        @(negedge clk);
        awvalid = 0;
        awaddr = 'x;
    endtask

    task automatic send_w(input [31:0] value, input [3:0] lanes);
        wdata = value;
        wstrb = lanes;
        wvalid = 1;
        do @(posedge clk); while (wready !== 1'b1);
        @(negedge clk);
        wvalid = 0;
        wdata = 'x;
        wstrb = 'x;
    endtask

    task automatic send_ar(input [11:0] addr);
        araddr = addr;
        arvalid = 1;
        do @(posedge clk); while (arready !== 1'b1);
        @(negedge clk);
        arvalid = 0;
        araddr = 'x;
    endtask

    task automatic check_b(input integer stall, input [1:0] resp = 0);
        while (bvalid !== 1'b1) @(negedge clk);
        for (integer i = 0; i <= stall; i = i + 1) begin
            bready = (i == stall);
            @(posedge clk);
            if (bvalid !== 1'b1 || bresp !== resp)
                $fatal(1, "Write response invalid: got %h, expected %h", bresp, resp);
            @(negedge clk);
        end
        bready = 0;
    endtask

    task automatic check_r(input [31:0] expected, input integer stall,
                           input [1:0] resp = 0);
        while (rvalid !== 1'b1) @(negedge clk);
        for (integer i = 0; i <= stall; i = i + 1) begin
            rready = (i == stall);
            @(posedge clk);
            if (rvalid !== 1'b1 || rresp !== resp || rdata !== expected)
                $fatal(1, "Read response invalid: got %h, expected %h", rdata, expected);
            @(negedge clk);
        end
        rready = 0;
    endtask

    task automatic write_reg(input [11:0] addr, input [31:0] value,
                             input [3:0] lanes = 4'hf, input [1:0] resp = 0);
        fork
            send_aw(addr);
            send_w(value, lanes);
        join
        check_b(resp ? 3 : 0, resp);
    endtask

    task automatic read_reg(input [11:0] addr, input [31:0] expected,
                            input [1:0] resp = 0);
        send_ar(addr);
        check_r(expected, resp ? 3 : 0, resp);
    endtask

    integer starts = 0, stops = 0;
    always @(negedge sda) if (reset_n && scl) starts = starts + 1;
    always @(posedge sda) if (reset_n && scl) stops = stops + 1;

    // Sample the bus twice before any pattern write. Use the actual AXI
    // responses for restoration, with a separate check against the payload.
    task automatic check_tx_restore;
        reg [31:0] saved [0:3];
        reg [31:0] pattern;
        for (integer i = 0; i < 4; i++) begin
            send_ar(TX0 + 4*i);
            while (rvalid !== 1'b1) @(negedge clk);
            saved[i] = rdata;
            check_r(32'h83828180 + i * 32'h04040404, i);
        end
        for (integer i = 0; i < 4; i++) begin
            send_ar(TX0 + 4*i);
            check_r(saved[i], 3-i);
        end
        // JTAG tests both polarities and distinguishes all 32 bit positions.
        // Stall both responses and verify the TX alias and untouched words.
        for (integer pass = 0; pass < 9; pass++) begin
            case (pass)
                0: pattern = 32'habcd1234;
                1: pattern = 32'h5432edcb;
                2: pattern = 32'haaaaaaaa;
                3: pattern = 32'hcccccccc;
                4: pattern = 32'hf0f0f0f0;
                5: pattern = 32'hff00ff00;
                6: pattern = 32'hffff0000;
                7: pattern = saved[0] == 0 ? 32'hffffffff : 32'h00000000;
                default: pattern = saved[0];
            endcase
            fork
                send_aw(TX0);
                send_w(pattern, 4'hf);
            join
            check_b(1 + pass % 3);
            send_ar(TX0);
            check_r(pattern, 3 - pass % 3);
            read_reg(TX, pattern);
        end
        for (integer i = 0; i < 4; i++)
            read_reg(TX0 + 4*i, saved[i]);
        // The BSP tests all four words while IRQ is pending. The next
        // 16-byte transfer must send the original bytes.
        for (integer pass = 0; pass < 2; pass++) begin
            pattern = pass ? 32'h5aa55aa5 : 32'ha55aa55a;
            for (integer i = 0; i < 4; i++)
                write_reg(TX0 + 4*i, pattern ^ (4*i));
            for (integer i = 0; i < 4; i++)
                read_reg(TX0 + 4*i, pattern ^ (4*i));
        end
        for (integer i = 0; i < 4; i++)
            write_reg(TX0 + 4*i, saved[i]);
        for (integer i = 0; i < 4; i++)
            read_reg(TX0 + 4*i, saved[i]);
        read_reg(RX0, 32'hee);
        read_reg(STATUS, 2);
        read_reg(IRQ_PENDING, 1);
        if (irq !== 1 || starts != 3 || stops != 2)
            $fatal(1, "TX self-test disturbed the bus or pending completion");
    endtask

    initial #6000000 $fatal(1, "AXI test timed out");

    initial begin
        repeat (5) @(negedge clk);
        reset_n = 1;
        read_reg(STATUS, 0);
        read_reg(VERSION, 32'h00020000);
        read_reg(LENGTH, 1);
        read_reg(IRQ_ENABLE, 0);
        read_reg(IRQ_PENDING, 0);
        write_reg(12'h800, 1, 4'hf, SLVERR); // Would previously alias ENABLE.
        read_reg(12'h800, 0, SLVERR);
        read_reg(12'hfff, 0, SLVERR);
        write_reg(12'h001, 1, 4'hf, SLVERR);
        read_reg(ENABLE, 0);
        write_reg(LENGTH, 0, 4'hf, SLVERR);
        write_reg(LENGTH, 17, 4'hf, SLVERR);
        write_reg(LENGTH, 257, 4'b0010, SLVERR);
        write_reg(LENGTH, 17, 4'b0000);
        read_reg(LENGTH, 1);
        write_reg(REG_ADDR, 'hff);
        write_reg(LENGTH, 2);
        write_reg(ENABLE, 1, 4'hf, SLVERR);
        read_reg(ENABLE, 0);
        write_reg(LENGTH, 1);

        // Poison each payload after its own handshake to catch late sampling.
        send_aw(TX);
        repeat (3) @(negedge clk);
        send_w(32'h11223344, 4'hf);
        check_b(0);
        send_w(32'haabbccdd, 4'b0101);
        repeat (3) @(negedge clk);
        send_aw(TX);

        // Offer another transfer during backpressure. Buffering and stalling
        // are both legal, but exactly two ordered responses must arrive.
        while (bvalid !== 1'b1) @(negedge clk);
        fork
            send_aw(ADDRESS);
            send_w(32'h29, 4'hf);
            check_b(8);
        join
        check_b(0);
        send_ar(TX);
        while (rvalid !== 1'b1) @(negedge clk);
        fork
            send_ar(ADDRESS);
            check_r(32'h11bb33dd, 8);
        join
        check_r(32'h29, 0);

        write_reg(STATUS, 32'hffffffff);
        write_reg(RX, 32'hffffffff);
        send_ar(STATUS);
        check_r(0, 0);
        write_reg(ENABLE, 1);
        send_ar(STATUS);
        check_r(1, 0); // BUSY
        wait (stops == 1);
        repeat (6000) @(negedge clk); // Keep ENABLE high beyond STOP.
        send_ar(STATUS);
        check_r(6, 0); // DONE | NACK
        if (irq !== 0) $fatal(1, "Masked interrupt asserted");
        read_reg(IRQ_PENDING, 1);
        write_reg(IRQ_ENABLE, 1);
        write_reg(IRQ_PENDING, 1, 4'b1110); // W1C ignores unrelated lanes.
        write_reg(IRQ_PENDING, 0);
        if (irq !== 1) $fatal(1, "Lost pending interrupt");
        write_reg(IRQ_PENDING, 1);
        if (irq !== 0) $fatal(1, "IRQ acknowledge failed");
        read_reg(IRQ_PENDING, 0);
        read_reg(STATUS, 6);
        send_ar(RX);
        check_r(0, 0);
        if (starts != 1 || stops != 1 || scl !== 1'b1 || sda !== 1'b1)
            $fatal(1, "Expected exactly one transaction followed by idle");
        // Read MODEL_ID immediately after a failed command. Sample STATUS
        // as early as the write response to catch a stale DONE indication.
        write_reg(ENABLE, 0);
        write_reg(RW, 1);
        write_reg(REG_ADDR, 32'hc0);
        fork
            send_aw(ENABLE);
            send_w(1, 4'hf);
        join
        while (!bvalid) @(negedge clk);
        fork
            check_b(0);
            send_ar(STATUS);
        join
        check_r(1, 0);
        @(negedge scl);
        expect_byte(8'h52, 1);
        expect_byte(8'hc0, 1);
        @(negedge sda); // Sr
        @(negedge scl);
        expect_byte(8'h53, 1);
        reply(8'hee);
        @(negedge clk);
        send_ar(STATUS);
        check_r(1, 3000); // Keep the BUSY snapshot through the end of STOP.
        send_ar(STATUS);
        check_r(2, 0);
        send_ar(RX);
        check_r(32'hee, 0);
        if (starts != 3 || stops != 2) $fatal(1, "Bad combined transfer");
        if (irq !== 1) $fatal(1, "Success did not interrupt");

        // A whole 16-byte request is latched at launch. Overwrite the last
        // TX word and LENGTH while BUSY without changing the wire payload.
        write_reg(ENABLE, 0);
        write_reg(RW, 0);
        write_reg(REG_ADDR, 'hf0);
        write_reg(LENGTH, 16);
        for (integer i = 0; i < 16; i += 4)
            write_reg(TX0 + i, 32'h83828180 + i * 32'h01010101);
        check_tx_restore();
        read_reg(TX, 32'h83828180);
        write_reg(ENABLE, 1);
        if (irq !== 0) $fatal(1, "New command did not drop IRQ");
        read_reg(IRQ_PENDING, 0);
        write_reg(RECOVER, 1, 4'hf, SLVERR);
        write_reg(LENGTH, 1);
        write_reg(TX0 + 12, 32'hffeeddcc, 4'b1010);
        read_reg(TX0 + 12, 32'hff8edd8c);
        @(negedge scl);
        expect_byte(8'h52, 1);
        expect_byte(8'hf0, 1);
        for (integer i = 0; i < 16; i++) expect_byte(8'h80 + i, 1);
        @(posedge irq);
        @(negedge clk);
        read_reg(STATUS, 2);

        write_reg(ENABLE, 0);
        write_reg(RW, 1);
        write_reg(LENGTH, 16);
        write_reg(ENABLE, 1);
        @(negedge scl);
        expect_byte(8'h52, 1);
        expect_byte(8'hf0, 1);
        @(negedge sda);
        @(negedge scl);
        expect_byte(8'h53, 1);
        for (integer i = 0; i < 16; i++) reply_byte(8'ha0 + i, i != 15);
        @(negedge clk);
        read_reg(RX0, 32'hee); // Previous result until STOP completes.
        @(posedge irq);
        @(negedge clk);
        read_reg(STATUS, 2);
        read_reg(RX, 32'ha0);
        for (integer i = 0; i < 16; i += 4) begin
            write_reg(RX0 + i, 0);
            read_reg(RX0 + i, 32'ha3a2a1a0 + i * 32'h01010101);
        end

        // Keep ENABLE high during explicit recovery. A wedged SDA yields a
        // line error. Once released, another RECOVER command must succeed.
        write_reg(IRQ_PENDING, 1);
        write_reg(RECOVER, 1, 4'b1110);
        read_reg(STATUS, 2);
        read_reg(IRQ_PENDING, 0);
        pull_data = 1;
        write_reg(RECOVER, 1);
        read_reg(STATUS, 1);
        repeat (9) @(posedge scl);
        @(posedge irq);
        @(negedge clk);
        read_reg(STATUS, 'h12);
        pull_data = 0;
        write_reg(RECOVER, 1);
        read_reg(STATUS, 1);
        @(posedge irq);
        @(negedge clk);
        read_reg(STATUS, 2);
        read_reg(RX0, 32'ha3a2a1a0);
        write_reg(IRQ_ENABLE, 0);
        if (irq !== 0) $fatal(1, "Interrupt mask failed");
        read_reg(IRQ_PENDING, 1);
        $display("PASS axi_tb: split channels, strobes, stalls, bounds, TX snapshot and restore, IRQ, bursts, recovery");
        $finish;
    end
endmodule
