`timescale 1ns/1ps

// testbench for oscope_top
// acts like the MCU: sends a message over SPI, then checks that
//   1. ready (MISO) goes high when the message is in
//   2. the ping-pong buffers swap at the next frame and ready goes low
//   3. the VGA side loaded the header words we sent
// 
// to run make sure sim_SPRAM.sv is uncommented

module oscope_top_tb();
    logic reset, sck, cs, mosi;
    logic miso, vga_h_sync, vga_v_sync, R, G, B;
    
    logic clk;

    oscope_top dut(.reset(reset), .sck(sck), .cs(cs), .mosi(mosi), .miso(miso),
                   .vga_h_sync(vga_h_sync), .vga_v_sync(vga_v_sync), .R(R), .G(G), .B(B));

    // clk comes from HSOSC inside oscope_top
    assign clk = dut.clk;

    initial begin
        #100_000_000;
        $fatal(1, "Timeout at %0t", $time);
    end

    localparam int WORDS = 366;        // 6 header words + 360 sample words
    logic [15:0] msg [0:WORDS-1];      // the message the "MCU" sends

    // send one 16-bit word, MSB first, SPI mode 0, SCK = 2.5 MHz
    task automatic send_word(input [15:0] w);
        for (int i = 15; i >= 0; i--) begin
            mosi = w[i];               // change MOSI while SCK is low
            #200 sck = 1'b1;           // FPGA samples on this rising edge
            #200 sck = 1'b0;
        end
    endtask

    // fill msg with an easy-to-recognize pattern and send all of it
    // word i of message n = 16'hn000 + i  (e.g. message 2, word 5 = 16'h2005)
    task automatic send_message(input int n);
        for (int i = 0; i < WORDS; i++) msg[i] = (n << 12) + i;
        cs = 1'b0;
        #1000;
        for (int i = 0; i < WORDS; i++) send_word(msg[i]);
        #1000;
        cs = 1'b1;
        #1000;
    endtask

    // the swap only happens at frame_start (line 480), which can be up to
    // 17.5 ms away. To keep the sim short, jump the line counter to 479;
    // frame_start then comes within one line (800 clocks).
    task automatic skip_to_end_of_frame();
        @(negedge clk) force dut.vga.v_cnt.out = 10'd479;
        @(negedge clk) release dut.vga.v_cnt.out;
    endtask

    task automatic check(input logic cond, input string name, input int num);
        assert (cond === 1'b1)
            $display("PASSED! TEST %0d: %s at %0t", num, name, $time);
        else
            $error("FAILED! TEST %0d: %s at %0t", num, name, $time);
    endtask

    // send message n, let the VGA pick it up, check everything along the way
    task automatic run_test(input int n, input int num);
        logic block_before;

        send_message(n);
        check(miso == 1'b1, $sformatf("ready = 1 after sending message %0d", n), num);

        block_before = dut.pingpong.block;
        skip_to_end_of_frame();
        wait (dut.vga.load_done == 1'b1);    // unpacker finished reading the buffer
        @(negedge clk);

        check(dut.pingpong.block != block_before, "buffers swapped", num); // check that buffer pings/pongs
        check(miso == 1'b0, "ready = 0 after the swap", num);
        check(dut.vga.trig   == msg[0], $sformatf("trig   = %h", dut.vga.trig),   num); // check that the vga got the write values
        check(dut.vga.vmax   == msg[1], $sformatf("vmax   = %h", dut.vga.vmax),   num); // doesn't check that they're displayed properly
        check(dut.vga.vmin   == msg[2], $sformatf("vmin   = %h", dut.vga.vmin),   num); // but display is tested thouroughly in vga_driver_tb
        check(dut.vga.freq   == msg[3], $sformatf("freq   = %h", dut.vga.freq),   num);
        check(dut.vga.hscale == msg[4], $sformatf("hscale = %h", dut.vga.hscale), num);
        check(dut.vga.trow   == msg[5], $sformatf("trow   = %h", dut.vga.trow),   num);
    endtask

    initial begin
        cs = 1'b1; sck = 1'b0; mosi = 1'b0;

        // reset is active-low (button to GND): 0 = reset, 1 = run
        reset = 1'b0;
        #2000;
        reset = 1'b1;
        #2000;

        check(miso == 1'b0, "ready = 0 after reset", 1);

        run_test(1, 2);     // first message
        run_test(2, 3);     // second message goes into the other buffer
        run_test(3, 4); 

        $display("Done.");
        $finish;
    end
endmodule