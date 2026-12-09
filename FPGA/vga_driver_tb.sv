`timescale 1ns/1ps

// testbench for vga_driver
// a small memory stands in for the ping-pong buffer. The test checks:
//   1. frame_start happens at x = 0, y = 480
//   2. the unpacker loads the header and the 640 samples
//   3. the BCD values for the text are right
//   4. a few known pixels on screen have the right color
//   5. h_sync and v_sync have the right timing
//
// needs: vga_driver.sv, counter.sv, unpacker.sv, btobcd.sv, text.sv, font.sv

module vga_driver_tb();
    logic        clk, reset;
    logic [15:0] rd_data;
    logic [13:0] rd_addr;
    logic        frame_start, h_sync, v_sync, R, G, B;

    vga_driver dut(.clk(clk), .reset(reset), .rd_data(rd_data), .frame_start(frame_start),
                   .rd_addr(rd_addr), .h_sync(h_sync), .v_sync(v_sync), .R(R), .G(G), .B(B));

    // 24 MHz pixel clock, same as HSOSC / 2
    always begin
        clk = 1'b0; #20.833;
        clk = 1'b1; #20.833;
    end

    initial begin
        #80_000_000;
        $fatal(1, "Timeout at %0t", $time);
    end

    // waveform: this sim runs ~51 ms, so dumping every signal makes a file
    // over 100 MB and the run stops. Only dump the outputs
    initial begin
        $dumpfile("vga_driver_tb.vcd");
        $dumpvars(0, reset, clk, frame_start, h_sync, v_sync, R, G, B, rd_addr);
    end

    // count clocks so timing can be checked in clock cycles
    int clk_count = 0;
    always @(posedge clk) clk_count++;

    // ---------------- the message in the "buffer" ----------------
    localparam int TRACE_ROW = 200;          // flat trace across the whole screen
    localparam int TRIG_ROW  = 10;           // trigger line

    logic [15:0] msg [0:365];

    initial begin
        msg[0] = 16'hFF85;    // trig   = -1.23 V
        msg[1] = 16'd480;     // vmax   = +4.80 V
        msg[2] = 16'hFF06;    // vmin   = -2.50 V
        msg[3] = 16'd1000;    // freq   =  1000 Hz
        msg[4] = 16'h0004;    // hscale =  3 ms/div
        msg[5] = TRIG_ROW;    // trow

        // samples: every 9-bit sample = TRACE_ROW, packed back to back
        // starting at word 6. Bit b of the sample stream goes to
        // word 6 + b/16, MSB first.
        for (int w = 6; w < 366; w++) msg[w] = '0;
        for (int b = 0; b < 640 * 9; b++)
            msg[6 + b / 16][15 - (b % 16)] = TRACE_ROW[8 - (b % 9)];
    end

    // the buffer: rd_data shows up one clock after rd_addr, like the SPRAM
    always @(posedge clk) rd_data <= msg[rd_addr];

    // ---------------- helpers ----------------
    task automatic check(input logic cond, input string name, input int num);
        assert (cond === 1'b1)
            $display("PASSED! TEST %0d: %s at %0t", num, name, $time);
        else
            $error("FAILED! TEST %0d: %s at %0t", num, name, $time);
    endtask

    // check the color of one pixel on screen.
    // R, G, B come out 2 clocks after x/y (stage 1 register + output register),
    // so pixel (px, py) is on the pins while dut.x == px + 2. Sample on the
    // falling edge so nothing is changing.
    task automatic check_pixel(input int px, input int py, input logic [2:0] expected,
                               input string name, input int num);
        do @(negedge clk); while (!(dut.x == px + 2 && dut.y == py));
        check({R, G, B} == expected,
              $sformatf("%s at (%0d,%0d): got %b exp %b", name, px, py, {R, G, B}, expected), num);
    endtask

    // ---------------- tests ----------------
    localparam logic [2:0] BLACK = 3'b000, WHITE = 3'b111, YELLOW = 3'b110, MAGENTA = 3'b101;

    int t1, t2, t3;

    initial begin
        reset = 1'b1;
        repeat (5) @(posedge clk);
        @(negedge clk) reset = 1'b0;

        // TEST 1: frame_start comes at the end of the visible area
        wait (frame_start == 1'b1);
        check(dut.x == 0 && dut.y == 480, "frame_start at x = 0, y = 480", 1);

        // TEST 2: the unpacker loads the message
        wait (dut.load_done == 1'b1);
        @(negedge clk);
        check(dut.trig   == msg[0], "trig loaded",   2);
        check(dut.vmax   == msg[1], "vmax loaded",   2);
        check(dut.vmin   == msg[2], "vmin loaded",   2);
        check(dut.freq   == msg[3], "freq loaded",   2);
        check(dut.hscale == msg[4], "hscale loaded", 2);
        check(dut.trow   == msg[5], "trow loaded",   2);
        check(dut.sample_mem[0]   == TRACE_ROW, "first sample loaded", 2);
        check(dut.sample_mem[321] == TRACE_ROW, "middle sample loaded", 2);
        check(dut.sample_mem[639] == TRACE_ROW, "last sample loaded", 2);

        // TEST 3: BCD for the text (the sign comes from bit 15, not the BCD)
        repeat (20) @(posedge clk);          // conversion takes 16 clocks
        check(dut.trigBCD[11:0] == 12'h123,   "trig BCD = 123 (-1.23)", 3);
        check(dut.vmaxBCD[11:0] == 12'h480,   "vmax BCD = 480 (+4.80)", 3);
        check(dut.vminBCD[11:0] == 12'h250,   "vmin BCD = 250 (-2.50)", 3);
        check(dut.freqBCD       == 20'h01000, "freq BCD = 01000",       3);

        // TEST 4: pixels in the next frame (checked in screen order)
        check_pixel(410, TRIG_ROW,  MAGENTA, "trigger line",              4);
        check_pixel(16,  16,        WHITE,   "top-left of the 'M'",       4);
        check_pixel(80,  48,        BLACK,   "text box hides gridline",   4);
        check_pixel(400, 100,       WHITE,   "gridline",                  4);
        check_pixel(410, 100,       BLACK,   "background",                4);
        check_pixel(650, 100,       BLACK,   "horizontal blanking",       4);
        check_pixel(400, 102,       BLACK,   "gap in dashed gridline",    4);
        check_pixel(410, TRACE_ROW, YELLOW,  "trace",                     4);

        // TEST 5: sync timing, counted in clocks
        @(negedge h_sync) t1 = clk_count;
        @(posedge h_sync) t2 = clk_count;
        @(negedge h_sync) t3 = clk_count;
        check(t2 - t1 == 96,  $sformatf("h_sync low for 96 clocks (got %0d)", t2 - t1), 5);
        check(t3 - t1 == 800, $sformatf("h_sync period 800 clocks (got %0d)", t3 - t1), 5);

        @(negedge v_sync) t1 = clk_count;
        @(posedge v_sync) t2 = clk_count;
        @(negedge v_sync) t3 = clk_count;
        check(t2 - t1 == 2 * 800,   $sformatf("v_sync low for 2 lines (got %0d clocks)", t2 - t1), 5);
        check(t3 - t1 == 525 * 800, $sformatf("v_sync period 525 lines (got %0d clocks)", t3 - t1), 5);

        $display("Done.");
        $finish;
    end
endmodule