`timescale 1ns / 1ps
`define SYS_CLK 156.25

module divider_tb();

reg  clk;
reg  rst_n;

wire clk_div;

divider divider_u
(
	.clk(clk),
	.rst_n(rst_n),
	.clk_div(clk_div)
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

endmodule
