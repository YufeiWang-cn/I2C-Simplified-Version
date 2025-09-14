`timescale 1ns / 1ps
`define SYS_CLK 156.25

module i2c_master_tb();

reg        clk;
reg        rst_n;
reg        en;

reg        wr_rd;
reg  [6:0] slave_addr;
reg  [7:0] reg_addr;
reg  [7:0] data_wr;
wire [7:0] data_rd;
wire [7:0] state;

wire       scl;
wire       sda;

reg        sda_reg;
reg        read;

pullup(scl);
pulldown(sda);

i2c_master i2c_master_u
(
	.clk(clk),
	.rst_n(rst_n),
	.en(en),
	.wr_rd(wr_rd),
	.slave_addr(slave_addr),
	.reg_addr(reg_addr),
	.data_wr(data_wr),
	.data_rd(data_rd),
	.state(state),
	.scl(scl),
	.sda(sda)
);

// clk
initial
begin
	clk = 1'b0;
	forever
	begin
		#(`SYS_CLK / 2);
		clk = ~clk;
	end
end

initial
begin
	rst_n = 1'b0;
	#500;
	rst_n = 1'b1;
end

// write
initial
begin
	en         = 1'b0;
	wr_rd      = 1'b0;
	slave_addr = 7'd0;
	reg_addr   = 8'd0;
	data_wr    = 8'd0;
	
	while(rst_n != 1'b1) #0.01;
	#100;
	en         = 1'b1;
	@(posedge clk)
	begin
		wr_rd      <= 1'b0;
		slave_addr <= 7'h29;
		reg_addr   <= 8'h5E;
		data_wr    <= 8'b11100001;
	end
	#100;
	// en         = 1'b0;
end

/*
// read
initial
begin
	en         = 1'b0;
	wr_rd      = 1'b0;
	slave_addr = 7'd0;
	reg_addr   = 8'd0;
	data_wr    = 8'd0;
	read       = 1'b0;
	
	while(rst != 1'b0) #0.01;
	#100;
	en = 1'b1;
	sda_reg = 1'b0;
	@(posedge clk)
	begin
		wr_rd      <= 1'b1;
		slave_addr <= 7'h52;
		reg_addr   <= 8'h5E;
		data_wr    <= 8'd0;
	end
	#100;
	en = 1'b0;
	// #12034.375
	#5712.5;
	read    = 1'b1;
	sda_reg = 1'b0;  // ack
	// 1101_1000
	#625;
	sda_reg = 1'b1;
	#625;
	sda_reg = 1'b1;
	#625;
	sda_reg = 1'b0;
	#625;
	sda_reg = 1'b1;
	#625;
	sda_reg = 1'b1;
	#625;
	sda_reg = 1'b0;
	#625;
	sda_reg = 1'b0;
	#625;
	sda_reg = 1'b0;
	#625;
	read    = 1'b0;
end

assign sda = read ? sda_reg : 1'bz;
*/

endmodule
