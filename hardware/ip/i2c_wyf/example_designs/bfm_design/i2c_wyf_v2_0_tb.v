`timescale 1ns / 1ps

// Self-contained AXI4-Lite bus functional model. No vendor BFM or generated
// address header is needed. The four TX words are safe to write while idle.
module i2c_wyf_v2_0_tb;
    localparam integer CLK_HZ = 100000000;
    reg clk = 0, reset_n = 0;
    always #(500000000.0 / CLK_HZ) clk = !clk;

    reg [11:0] addr;
    reg [31:0] wdata;
    reg awvalid = 0, wvalid = 0, arvalid = 0;
    wire awready, wready, arready, bvalid, rvalid;
    wire [1:0] bresp, rresp;
    wire [31:0] rdata;
    tri1 scl, sda;

    i2c_wyf_v2_0 #(.CLK_HZ(CLK_HZ)) dut (
        .s00_axi_aclk(clk), .s00_axi_aresetn(reset_n),
        .s00_axi_awaddr(addr), .s00_axi_awprot(3'b0),
        .s00_axi_awvalid(awvalid), .s00_axi_awready(awready),
        .s00_axi_wdata(wdata), .s00_axi_wstrb(4'hf),
        .s00_axi_wvalid(wvalid), .s00_axi_wready(wready),
        .s00_axi_bresp(bresp), .s00_axi_bvalid(bvalid), .s00_axi_bready(1'b1),
        .s00_axi_araddr(addr), .s00_axi_arprot(3'b0),
        .s00_axi_arvalid(arvalid), .s00_axi_arready(arready),
        .s00_axi_rdata(rdata), .s00_axi_rresp(rresp),
        .s00_axi_rvalid(rvalid), .s00_axi_rready(1'b1),
        .scl(scl), .sda(sda), .irq(), .state(), .data_rd()
    );

    task automatic check_word(input [11:0] offset, input [31:0] value);
        reg [31:0] observed;
        begin
            @(negedge clk);
            addr = offset;
            wdata = value;
            awvalid = 1;
            wvalid = 1;
            // Each channel stays valid until its own handshake.
            fork
                begin
                    @(posedge clk);
                    while (awready !== 1) @(posedge clk);
                    @(negedge clk);
                    awvalid = 0;
                end
                begin
                    @(posedge clk);
                    while (wready !== 1) @(posedge clk);
                    @(negedge clk);
                    wvalid = 0;
                end
            join
            @(posedge clk);
            while (bvalid !== 1) @(posedge clk);
            if (bresp !== 2'b00) $fatal(1, "AXI write error at %h", offset);

            @(negedge clk);
            arvalid = 1;
            @(posedge clk);
            while (arready !== 1) @(posedge clk);
            @(negedge clk);
            arvalid = 0;
            @(posedge clk);
            while (rvalid !== 1) @(posedge clk);
            if (rresp !== 2'b00) $fatal(1, "AXI read error at %h", offset);
            observed = rdata;
            // Negative regression: a single unknown bit must fail the test.
            if ($test$plusargs("inject_x")) observed[5] = 1'bx;
            if (observed !== value)
                $fatal(1, "AXI readback mismatch at %h: expected %h, got %h",
                       offset, value, observed);
        end
    endtask

    initial #10000 $fatal(1, "AXI handshake timeout");

    initial begin
        repeat (8) @(negedge clk);
        reset_n = 1;
        check_word(12'h040, 32'h0101fffe);
        check_word(12'h044, 32'habcd0001);
        check_word(12'h048, 32'hdead0011);
        check_word(12'h04c, 32'hbeef0011);
        $display("PASS i2c_wyf_v2_0_tb: four AXI TX words at 100 MHz");
        $finish;
    end
endmodule
