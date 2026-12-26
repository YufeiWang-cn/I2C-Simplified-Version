`timescale 1ns / 1ps

// Single controller, 7-bit target, one register index and 1..16 payload bytes.
// Drive SDA only in low phases except for START, repeated START and STOP.
module i2c_master #(
    parameter integer CLK_HZ = 125000000,
    parameter integer I2C_HZ = 100000
) (
    input  wire         clk,
    input  wire         rst_n,
    input  wire         en,
    input  wire         wr_rd,
    input  wire [6:0]   slave_addr,
    input  wire [7:0]   reg_addr,
    input  wire [127:0] data_wr,
    input  wire [4:0]   length,
    input  wire         recover,
    output reg  [127:0] data_rd,
    output reg  [7:0]   state,
    output wire [4:0]   status,
    input  wire         scl_in,
    input  wire         sda_in,
    output reg          scl_low,
    output reg          sda_low
);
    localparam [7:0] IDLE = 0, START_HOLD = 1, ACK = 3, RX = 6, RX_REPLY = 7,
                     STOP = 8, TX = 9, BUS_FREE = 10, RESTART = 11, FINISH = 12,
                     CLEAR_CHECK = 13, CLEAR_CLOCK = 14;
    localparam [1:0] ADDR_W = 0, REG_INDEX = 1, WRITE_DATA = 2, ADDR_R = 3;
    localparam integer TIMEOUT = CLK_HZ / 100;  // 10 ms per phase

    reg previous_en, done, nack_error, bus_timeout, line_error;
    reg read_cmd;
    reg [6:0] address;
    reg [7:0] index_byte, shift;
    reg [127:0] tx_buffer, rx_buffer;
    reg [4:0] remaining;
    reg [3:0] rx_index, clear_count;
    reg [1:0] stage;
    reg [2:0] bit_index;
    reg [$clog2(TIMEOUT)-1:0] elapsed;

    wire busy = (state != IDLE);
    // The standalone interface bypasses the AXI register-window guard.
    // A transfer ending at 0xff is valid. Keep the carry when adding length.
    wire wraps = ({1'b0, reg_addr} + length) > 9'd256;
    // Hide the previous DONE as soon as the AXI enable write has committed.
    wire launch = !busy && en && !previous_en;
    assign status = !rst_n ? 5'b0 : launch ? 5'b00001 :
                    {line_error, bus_timeout, nack_error, done, busy};

    // Count only time actually observed high when the controller releases SCL.
    // Use the longer interval for tBUF before START and after STOP.
    wire need_free = state == BUS_FREE || state == FINISH;
    wire run = busy && (scl_low || (scl_in && (!need_free || sda_in)));
    // TX bits, the master's ACK/NACK, and released SDA before Sr must
    // match the intended level throughout the synchronized high phase.
    // Otherwise a late SDA release can masquerade as STOP before Sr.
    wire check_line = state == TX || state == RX_REPLY || state == RESTART;
    // STOP also needs an observed low before SDA can rise. A failed
    // STOP is reported after FINISH, never retried in an unbounded loop.
    wire mismatch = (check_line || state == STOP) && !scl_low && scl_in &&
                    (sda_in == sda_low);
    wire data_tick, half_tick;
    divider #(.CLK_HZ(CLK_HZ), .I2C_HZ(I2C_HZ)) timer (
        .clk(clk), .rst_n(rst_n), .run(run),
        .long_phase(scl_low || need_free || state == CLEAR_CHECK),
        .data_tick(data_tick), .half_tick(half_tick)
    );

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            state       <= IDLE;
            previous_en <= 0;
            done        <= 0;
            nack_error  <= 0;
            bus_timeout <= 0;
            line_error  <= 0;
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
            tx_buffer   <= 0;
            rx_buffer   <= 0;
            remaining   <= 0;
            rx_index    <= 0;
            clear_count <= 0;
        end else begin
            previous_en <= en;
            if (mismatch)
                line_error <= 1;
            if (!busy || half_tick)
                elapsed <= 0;
            else
                elapsed <= elapsed + 1'b1;

            if (!busy) begin
                // Always sample en, even while busy. No implicit command queue.
                if (launch) begin
                    done        <= 0;
                    nack_error  <= 0;
                    bus_timeout <= 0;
                    line_error  <= 0;
                    read_cmd    <= wr_rd && !recover;
                    if (recover) begin
                        state       <= CLEAR_CHECK;
                        clear_count <= 0;
                    end else if (length == 0 || length > 16 || wraps) begin
                        line_error <= 1;
                        done       <= 1;
                    end else begin
                        state      <= BUS_FREE;
                        address    <= slave_addr;
                        index_byte <= reg_addr;
                        tx_buffer  <= data_wr;
                        rx_buffer  <= 0;
                        remaining  <= length;
                        rx_index   <= 0;
                        stage      <= ADDR_W;
                        shift      <= {slave_addr, 1'b0};
                        bit_index  <= 7;
                    end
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
                        TX:       sda_low <= !shift[bit_index];
                        RX_REPLY: sda_low <= (remaining > 1); // NACK the last byte
                        STOP:     sda_low <= 1;
                        default:  sda_low <= 0;
                    endcase
                end
                if (half_tick)
                    scl_low <= 0;
            end else if (half_tick && check_line && (mismatch || line_error)) begin
                // Abort only after a full high time. Single-controller bus:
                // attempt STOP before returning the line fault to software.
                scl_low <= 1;
                state   <= STOP;
            end else if (half_tick) begin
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
                                        shift     <= tx_buffer[7:0];
                                        tx_buffer <= {8'b0, tx_buffer[127:8]};
                                        stage     <= WRITE_DATA;
                                        state     <= TX;
                                    end
                                end
                                WRITE_DATA: begin
                                    if (remaining == 1) begin
                                        state <= STOP;
                                    end else begin
                                        shift     <= tx_buffer[7:0];
                                        tx_buffer <= {8'b0, tx_buffer[127:8]};
                                        remaining <= remaining - 1'b1;
                                        state     <= TX;
                                    end
                                end
                                ADDR_R: state <= RX;
                            endcase
                        end
                    end
                    RX: begin
                        scl_low <= 1;
                        shift[bit_index] <= sda_in;
                        if (bit_index == 0)
                            state <= RX_REPLY;
                        else
                            bit_index <= bit_index - 1'b1;
                    end
                    RX_REPLY: begin
                        scl_low <= 1;
                        rx_buffer[rx_index*8 +: 8] <= shift;
                        if (remaining == 1) begin
                            state <= STOP;
                        end else begin
                            remaining <= remaining - 1'b1;
                            rx_index  <= rx_index + 1'b1;
                            bit_index <= 7;
                            state     <= RX;
                        end
                    end
                    STOP: begin
                        sda_low <= 0;
                        state   <= FINISH;
                    end
                    FINISH: begin
                        // Commit all payload bytes together, only after STOP.
                        if (read_cmd && !nack_error && !line_error)
                            data_rd <= rx_buffer;
                        done  <= 1;
                        state <= IDLE;
                    end
                    CLEAR_CHECK: begin
                        // Explicit recovery never runs as part of a transfer.
                        if (sda_in) begin
                            done  <= 1;
                            state <= IDLE;
                        end else begin
                            scl_low     <= 1;
                            clear_count <= 1;
                            state       <= CLEAR_CLOCK;
                        end
                    end
                    CLEAR_CLOCK: begin
                        // A high bit can be part of an interrupted read.
                        // Keep SDA released for all nine clocks so the target
                        // sees NACK even when it still has data left to send.
                        if (clear_count < 9) begin
                            scl_low     <= 1;
                            clear_count <= clear_count + 1'b1;
                        end else if (sda_in) begin
                            // STOP uses a separate SCL rise.
                            scl_low <= 1;
                            state   <= STOP;
                        end else begin
                            line_error <= 1;
                            done       <= 1;
                            state      <= IDLE;
                        end
                    end
                    default: begin
                        scl_low    <= 0;
                        sda_low    <= 0;
                        line_error <= 1;
                        done       <= 1;
                        state      <= IDLE;
                    end
                endcase
            end
        end
    end
endmodule
