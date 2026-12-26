    // Enter and leave on falling SCL. Target drives only low or releases.
    task automatic expect_byte(input [7:0] expected, input bit ack);
        reg [7:0] got;
        for (integer b = 7; b >= 0; b = b - 1) begin
            @(posedge scl);
            got[b] = sda;
            @(negedge scl);
        end
        if (got !== expected) $fatal(1, "Expected %h, got %h", expected, got);
        #500 pull_data = ack;
        @(posedge scl);
        if (sda !== !ack) $fatal(1, "Target ACK/NACK mismatch");
        @(negedge scl);
        #1000 pull_data = 0;
    endtask

    task automatic reply(input [7:0] value);
        for (integer b = 7; b >= 0; b = b - 1) begin
            pull_data = !value[b];
            @(posedge scl);
            if (sda !== value[b]) $fatal(1, "Read data contention");
            @(negedge scl);
            #500;
        end
        pull_data = 0;
        @(posedge scl);
        if (sda !== 1) $fatal(1, "Missing final master NACK");
        @(negedge scl);
    endtask
