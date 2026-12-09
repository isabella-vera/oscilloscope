`timescale 1ns/1ps

module btobcd_tb();
    logic clk, reset, start;
    logic [15:0] binary;
    logic [19:0] bcd;

    btobcd dut(clk, reset, start, binary, bcd);

    always begin
        clk = 1'b0; #1;
        clk = 1'b1; #1;
    end

    initial begin
        #1_000_000;
        $fatal(1, "Timeout at %0t", $time);
    end

    // apply one input, pulse start, wait, check
    task automatic run_test(input [15:0] bin_in, input [19:0] expected, input int num);
        @(negedge clk);
        binary = bin_in;
        start  = 1'b1;
        @(negedge clk);
        start  = 1'b0;
        repeat (20) @(posedge clk);   // or: wait (done);
        #0.1;
        assert (bcd == expected)
            $display("PASSED! TEST %0d: binary %0d -> bcd %h at %0t", num, bin_in, bcd, $time);
        else begin
            $error("FAILED! TEST %0d: binary %0d at %0t", num, bin_in, $time);
            $display("got: %b (%h)", bcd, bcd);
            $display("exp: %b (%h)", expected, expected);
        end
    endtask

    initial begin
        start  = 1'b0;
        binary = '0;
        reset  = 1'b1;
        #3;
        reset = 1'b0;

        run_test(16'd10000, 20'h10000, 1);
        run_test(16'd500,   20'h00500, 2);
        run_test(16'd499,   20'h00499, 3);
        run_test(16'd01234, 20'h01234, 4);
        run_test(16'd54321, 20'h54321, 5);


        $display("Done.");
        $finish;
    end
endmodule