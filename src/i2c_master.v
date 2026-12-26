`timescale 1ns / 1ps

// Single-controller, 7-bit addressing, one register byte and one data byte.
// All inputs except the synchronized bus levels are local to clk.
module i2c_master #(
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
    output reg  [7:0] data_rd,
    output reg  [7:0] state,
    output wire [3:0] status,
    input  wire       scl_in,
    input  wire       sda_in,
    output reg        scl_low,
    output reg        sda_low
);
    localparam [7:0] IDLE = 0, START_HOLD = 1, ACK = 3, RX = 6, NACK = 7,
                     STOP = 8, TX = 9, BUS_FREE = 10, RESTART = 11, FINISH = 12;
    localparam [1:0] ADDR_W = 0, REG_INDEX = 1, WRITE_DATA = 2, ADDR_R = 3;
    localparam integer TIMEOUT = CLK_HZ / 100;  // 10 ms per half-cycle

    reg previous_en, done, nack_error, bus_timeout;
    reg read_cmd;
    reg [6:0] address;
    reg [7:0] index_byte, write_byte, shift;
    reg [1:0] stage;
    reg [2:0] bit_index;
    reg [$clog2(TIMEOUT)-1:0] elapsed;

    wire busy = (state != IDLE);
    // AXI can sample STATUS on the very edge that accepts a new command.
    // Hide the previous DONE as soon as the enable write has committed.
    wire launch = !busy && en && !previous_en;
    assign status = launch ? 4'b0001 : {bus_timeout, nack_error, done, busy};

    // scl_low selects the low half. When released, count only the time
    // actually observed high. Require SDA high before S/Sr and after P.
    wire need_free = state == BUS_FREE || state == RESTART || state == FINISH;
    wire run = busy && (scl_low || (scl_in && (!need_free || sda_in)));
    wire data_tick, half_tick;
    divider #(.CLK_HZ(CLK_HZ), .I2C_HZ(I2C_HZ)) timer (
        .clk(clk), .rst_n(rst_n), .run(run),
        .data_tick(data_tick), .half_tick(half_tick)
    );

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            state       <= IDLE;
            previous_en <= 0;
            done        <= 0;
            nack_error  <= 0;
            bus_timeout <= 0;
            elapsed     <= 0;
            scl_low     <= 0;
            sda_low     <= 0;
            data_rd     <= 0;
            shift       <= 0;
            bit_index   <= 0;
            stage       <= ADDR_W;
            read_cmd    <= 0;
            address     <= 0;
            index_byte  <= 0;
            write_byte  <= 0;
        end else begin
            previous_en <= en;
            if (!busy || half_tick)
                elapsed <= 0;
            else
                elapsed <= elapsed + 1'b1;

            if (!busy) begin
                // Ignore starts while busy. Snapshot the entire command once.
                if (launch) begin
                    state       <= BUS_FREE;
                    done        <= 0;
                    nack_error  <= 0;
                    bus_timeout <= 0;
                    read_cmd    <= wr_rd;
                    address     <= slave_addr;
                    index_byte  <= reg_addr;
                    write_byte  <= data_wr;
                    stage       <= ADDR_W;
                    shift       <= {slave_addr, 1'b0};
                    bit_index   <= 7;
                end
            end else if (elapsed == TIMEOUT - 1) begin
                // A stuck line can make a legal STOP impossible. Release both.
                scl_low     <= 0;
                sda_low     <= 0;
                state       <= IDLE;
                bus_timeout <= 1;
                done        <= 1;
            end else if (scl_low) begin
                if (data_tick) begin
                    case (state)
                        TX:      sda_low <= !shift[bit_index];
                        STOP:    sda_low <= 1;
                        default: sda_low <= 0; // ACK input, RX, NACK or Sr
                    endcase
                end
                if (half_tick)
                    scl_low <= 0;
            end else if (half_tick) begin
                // End of a high half. Only S, Sr and P may change SDA here.
                case (state)
                    BUS_FREE, RESTART: begin
                        sda_low <= 1;
                        state   <= START_HOLD;
                    end
                    START_HOLD: begin
                        scl_low <= 1;
                        state   <= TX;
                    end
                    TX: begin
                        scl_low <= 1;
                        if (bit_index == 0) begin
                            state     <= ACK;
                            bit_index <= 7;
                        end else
                            bit_index <= bit_index - 1'b1;
                    end
                    ACK: begin
                        scl_low <= 1;
                        if (sda_in) begin
                            nack_error <= 1;
                            state      <= STOP;
                        end else begin
                            case (stage)
                                ADDR_W: begin
                                    shift <= index_byte;
                                    stage <= REG_INDEX;
                                    state <= TX;
                                end
                                REG_INDEX: begin
                                    if (read_cmd) begin
                                        shift <= {address, 1'b1};
                                        stage <= ADDR_R;
                                        state <= RESTART;
                                    end else begin
                                        shift <= write_byte;
                                        stage <= WRITE_DATA;
                                        state <= TX;
                                    end
                                end
                                WRITE_DATA: state <= STOP;
                                ADDR_R:     state <= RX;
                            endcase
                        end
                    end
                    RX: begin
                        scl_low <= 1;
                        shift[bit_index] <= sda_in;
                        if (bit_index == 0)
                            state <= NACK; // master ends a one-byte read
                        else
                            bit_index <= bit_index - 1'b1;
                    end
                    NACK: begin
                        scl_low <= 1;
                        state   <= STOP;
                    end
                    STOP: begin
                        sda_low <= 0;
                        state   <= FINISH;
                    end
                    FINISH: begin
                        if (read_cmd && !nack_error)
                            data_rd <= shift;
                        done  <= 1;
                        state <= IDLE;
                    end
                    default: begin
                        scl_low     <= 0;
                        sda_low     <= 0;
                        bus_timeout <= 1;
                        done        <= 1;
                        state       <= IDLE;
                    end
                endcase
            end
        end
    end
endmodule
