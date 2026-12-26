`timescale 1ns / 1ps

// Black-box AXI4-Lite test. Drive at falling edges, sample handshakes at rising edges.
module axi_tb;
    localparam [5:0] ENABLE = 6'h00, RW = 6'h04, ADDRESS = 6'h08,
                     REG_ADDR = 6'h0c, TX = 6'h10, STATUS = 6'h14, RX = 6'h28;
    reg clk = 0, reset_n = 0;
    always #4 clk = ~clk; // 125 MHz

    reg [5:0] awaddr, araddr;
    reg [31:0] wdata;
    reg [3:0] wstrb;
    reg awvalid = 0, wvalid = 0, bready = 0, arvalid = 0, rready = 0;
    wire awready, wready, bvalid, arready, rvalid;
    wire [1:0] bresp, rresp;
    wire [31:0] rdata;
    tri1 scl, sda;
    reg pull_data = 0;
    assign sda = pull_data ? 1'b0 : 1'bz;
    `include "target.svh"

    i2c_wyf_v1_0 dut (
        .scl(scl), .sda(sda), .state(), .data_rd(),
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

    task automatic send_aw(input [5:0] addr);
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

    task automatic send_ar(input [5:0] addr);
        araddr = addr;
        arvalid = 1;
        do @(posedge clk); while (arready !== 1'b1);
        @(negedge clk);
        arvalid = 0;
        araddr = 'x;
    endtask

    task automatic check_b(input integer stall);
        while (bvalid !== 1'b1) @(negedge clk);
        for (integer i = 0; i <= stall; i = i + 1) begin
            bready = (i == stall);
            @(posedge clk);
            if (bvalid !== 1'b1 || bresp !== 2'b00)
                $fatal(1, "Write response missing or unstable");
            @(negedge clk);
        end
        bready = 0;
    endtask

    task automatic check_r(input [31:0] expected, input integer stall);
        while (rvalid !== 1'b1) @(negedge clk);
        for (integer i = 0; i <= stall; i = i + 1) begin
            rready = (i == stall);
            @(posedge clk);
            if (rvalid !== 1'b1 || rresp !== 2'b00 || rdata !== expected)
                $fatal(1, "Read response invalid: got %h, expected %h", rdata, expected);
            @(negedge clk);
        end
        rready = 0;
    endtask

    task automatic write_reg(input [5:0] addr, input [31:0] value);
        fork
            send_aw(addr);
            send_w(value, 4'hf);
        join
        check_b(0);
    endtask

    integer starts = 0, stops = 0;
    always @(negedge sda) if (reset_n && scl) starts = starts + 1;
    always @(posedge sda) if (reset_n && scl) stops = stops + 1;

    initial #1000000 $fatal(1, "AXI test timed out");

    initial begin
        repeat (5) @(negedge clk);
        reset_n = 1;
        send_ar(STATUS);
        check_r(0, 0);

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
        $display("PASS axi_tb: split channels, strobes, backpressure, NACK, MODEL_ID read");
        $finish;
    end
endmodule
