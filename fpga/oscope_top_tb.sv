`timescale 1ns/1ps

/////////////////////////////////////////////
// testbench for oscope_top.sv
// acts as the MCU: waits for ready (MISO) = 0, sends a 365-word frame,
// checks ready goes high, repeats. Meanwhile it checks every word the
// VGA driver reads against the frame that should be on screen.
//
// needs: spi.sv, counter.sv, ping_pong_buffer.sv, vga_driver.sv,
//        plus SP256K and HSOSC models (Lattice iCE40UP library,
//        or sim_SP256K.sv + sim_HSOSC.sv)
/////////////////////////////////////////////

module oscope_top_tb();
  logic reset, sck, cs, mosi;
  logic miso, vga_h_sync, vga_v_sync, R, G, B;

  localparam int  FRAME_WORDS = 365;
  localparam int  N_FRAMES    = 2;           // two messages, so the second goes through a used buffer
  localparam real SCK_PERIOD  = 400.0;         // ns -> 2.5 MHz SCK (under the 3 MHz limit), keeps the sim short
  localparam real READY_TIMEOUT = 40_000_000;  // ns, > 2 VGA frames
  localparam bit  FAST_VGA    = 1;   // jump the VGA line counter to 478 after each message so
                                     // frame_start comes in ~2 lines instead of up to 17.5 ms
  localparam bit  LIMIT_DUMP  = 1;   // waveform only for the last message's swap and load

  int errors = 0;

  oscope_top dut(.reset(reset), .sck(sck), .cs(cs), .mosi(mosi), .miso(miso),
                 .vga_h_sync(vga_h_sync), .vga_v_sync(vga_v_sync),
                 .R(R), .G(G), .B(B));

  // no clock generated here: oscope_top makes its own with HSOSC
  logic clk;
  assign clk = dut.clk;

  initial begin
    #300_000_000;
    $fatal(1, "Timeout at %0t", $time);
  end

  // ---------------- helpers ----------------

  function automatic logic [15:0] pattern(input int frame, input int i);
    return {frame[3:0], i[11:0]};
  endfunction

  task automatic check(input logic cond, input string msg);
    if (cond !== 1'b1) begin
      errors++;
      $error("FAILED: %s at %0t", msg, $time);
    end
    else $display("PASSED: %s", msg);
  endtask

  // ---------------- read checker ----------------
  // SPRAM has a 1-cycle read: the data visible after posedge k belongs to the
  // address that was on rd_addr just before posedge k.
  int          last_sent     = -1;  // frame most recently sent by the "MCU"
  int          shown_frame   = -1;  // frame in the display buffer (-1 = none yet)
  int          n_swaps       = 0;
  int          reads_checked = 0;
  int          reads_since_swap = 0;
  int          read_errors   = 0;
  int          skip          = 0;
  logic        prev_block;
  logic [13:0] addr_q;

  always @(posedge clk) addr_q <= dut.read_address;

  always @(negedge clk) begin
    if (dut.pingpong.block !== prev_block && prev_block !== 1'bx) begin
      // buffers just swapped: the frame we last sent is now on screen
      shown_frame      = last_sent;
      n_swaps++;
      reads_since_swap = 0;
      skip             = 2;   // ignore the cycles right around the swap
      $display("        swap %0d at %0t: frame %0d now displayed", n_swaps, $time, shown_frame);
    end
    prev_block = dut.pingpong.block;

    if (skip > 0) skip--;
    else if (shown_frame >= 0 && addr_q < FRAME_WORDS) begin
      reads_checked++;
      reads_since_swap++;
      if (dut.read_data !== pattern(shown_frame, addr_q)) begin
        if (read_errors < 5)
          $error("VGA read addr %0d got %h exp %h (frame %0d) at %0t",
                 addr_q, dut.read_data, pattern(shown_frame, addr_q), shown_frame, $time);
        read_errors++;
      end
    end
  end

  // ---------------- MCU model ----------------

  task automatic spi_word(input logic [15:0] w);
    for (int i = 15; i >= 0; i--) begin
      mosi = w[i];
      #(SCK_PERIOD/2) sck = 1'b1;
      #(SCK_PERIOD/2) sck = 1'b0;
    end
  endtask

  // same sequence as the MCU send loop in the interface doc
  task automatic send_frame(input int frame);
    last_sent = frame;     // any swap from here on shows this frame
    cs = 1'b0;
    #1000;                 // CS setup
    for (int i = 0; i < FRAME_WORDS; i++) spi_word(pattern(frame, i));
    #1000;                 // CS hold
    cs = 1'b1;
    #1000;                 // let the FPGA raise ready
  endtask

  task automatic wait_ready_low(input string label);
    realtime t0;
    t0 = $realtime;
    while (miso !== 1'b0 && ($realtime - t0) < READY_TIMEOUT) @(posedge clk);
    check(miso === 1'b0, $sformatf("%s: ready (MISO) went low", label));
  endtask

  // ---------------- tests ----------------

  initial begin
    reset = 1'b1; cs = 1'b1; sck = 1'b0; mosi = 1'b0;
    #2000;
    reset = 1'b0;
    #2000;

    // T1: after reset the write buffer is free
    check(miso === 1'b0, "T1: ready = 0 after reset");

    if (LIMIT_DUMP) $dumpoff;

    // T2..: the MCU loop: wait for ready low, send a message, check ready
    // goes high, let the VGA swap buffers and load it, check what it loaded
    for (int f = 1; f <= N_FRAMES; f++) begin
      wait_ready_low($sformatf("T%0d", f + 1));
      send_frame(f);
      check(miso === 1'b1, $sformatf("T%0d: ready = 1 after sending frame %0d", f + 1, f));

      if (LIMIT_DUMP && f == N_FRAMES) $dumpon;

      // skip ahead to the end of the visible area so frame_start comes soon
      if (FAST_VGA) begin
        @(negedge clk) force dut.vga.v_cnt.out = 10'd478;
        @(negedge clk) release dut.vga.v_cnt.out;
      end

      // frame_start swaps the buffers, then the unpacker reads the message
      begin
        realtime t0;
        t0 = $realtime;
        while (dut.vga.load_done !== 1'b1 && ($realtime - t0) < READY_TIMEOUT) @(posedge clk);
      end
      check(dut.vga.load_done === 1'b1, $sformatf("T%0d: VGA loaded frame %0d", f + 1, f));
      check(n_swaps == f,               $sformatf("T%0d: %0d buffer swaps (exp %0d)", f + 1, n_swaps, f));
      check(miso === 1'b0,              $sformatf("T%0d: ready cleared by the swap", f + 1));

      // the header words should have made it all the way from MOSI to the VGA
      @(negedge clk);
      check(dut.vga.trig   === pattern(f, 0) && dut.vga.vmax === pattern(f, 1) &&
            dut.vga.vmin   === pattern(f, 2) && dut.vga.freq === pattern(f, 3) &&
            dut.vga.hscale === pattern(f, 4),
            $sformatf("T%0d: VGA header = words 0-4 of frame %0d", f + 1, f));
    end

    check(shown_frame == N_FRAMES,     $sformatf("END: frame %0d on screen (exp %0d)", shown_frame, N_FRAMES));
    check(reads_checked >= FRAME_WORDS * N_FRAMES,
                                       $sformatf("END: VGA read the buffer (%0d reads checked)", reads_checked));
    check(read_errors == 0,            $sformatf("END: every buffer read matched the frame on screen (%0d bad)", read_errors));

    $display("--------------------------------");
    if (errors == 0) $display("ALL TESTS PASSED");
    else             $display("%0d ERRORS", errors);
    $finish;
  end

endmodule