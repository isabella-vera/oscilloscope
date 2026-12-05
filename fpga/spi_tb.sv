`timescale 1ns/1ps

/////////////////////////////////////////////
// testbench for spi.sv
// models the MCU side: SPI mode 0, MSB first, 16-bit words
/////////////////////////////////////////////

module spi_tb();
  logic        clk, reset;
  logic        sck, cs, mosi;
  logic        wr_en, msg_done;
  logic [13:0] wr_addr;
  logic [15:0] wr_data;

  localparam int  FRAME_WORDS = 365;
  localparam real SCK_PERIOD  = 1000.0;   // ns -> 1 MHz SCK

  int errors = 0;

  spi dut(.clk(clk), .reset(reset), .sck(sck), .cs(cs), .mosi(mosi),
          .wr_en(wr_en), .msg_done(msg_done), .wr_addr(wr_addr), .wr_data(wr_data));

  // 24 MHz FPGA clock (HSOSC 48 MHz / 2)
  always begin
    clk = 1'b0; #20.833;
    clk = 1'b1; #20.833;
  end

  initial begin
    #50_000_000;
    $fatal(1, "Timeout at %0t", $time);
  end

  // ---------------- monitor: log every word the DUT writes ----------------
  logic [15:0] got_data [0:1023];
  logic [13:0] got_addr [0:1023];
  int n_writes       = 0;
  int msg_done_count = 0;
  int msg_done_bad   = 0;   // msg_done that wasn't on the last word of a frame

  always @(posedge clk) begin
    if (wr_en) begin
      if (n_writes < 1024) begin
        got_data[n_writes] = wr_data;
        got_addr[n_writes] = wr_addr;
      end
      n_writes++;
    end
    if (msg_done) begin
      msg_done_count++;
      if (!(wr_en && wr_addr == FRAME_WORDS-1)) msg_done_bad++;
    end
  end

  // ---------------- helpers ----------------

  // distinct data per frame and per address
  function automatic logic [15:0] pattern(input int frame, input int i);
    return {frame[3:0], i[11:0]};
  endfunction

  // uses !== so X counts as a failure
  task automatic check(input logic cond, input string msg);
    if (cond !== 1'b1) begin
      errors++;
      $error("FAILED: %s at %0t", msg, $time);
    end
    else $display("PASSED: %s", msg);
  endtask

  task automatic clear_log();
    n_writes = 0; msg_done_count = 0; msg_done_bad = 0;
  endtask

  task automatic do_reset();
    reset = 1'b1;
    repeat (3) @(posedge clk);
    @(negedge clk) reset = 1'b0;
    repeat (3) @(posedge clk);
    clear_log();
  endtask

  // shift out the top nbits of w, MSB first, mode 0:
  // MOSI changes while SCK is low, FPGA samples on the rising edge
  task automatic spi_bits(input logic [15:0] w, input int nbits);
    for (int i = 15; i > 15 - nbits; i--) begin
      mosi = w[i];
      #(SCK_PERIOD/2) sck = 1'b1;
      #(SCK_PERIOD/2) sck = 1'b0;
    end
  endtask

  task automatic cs_low();
    cs = 1'b0;
    #1000;            // CS setup before first SCK edge
  endtask

  task automatic cs_high();
    #1000;            // CS hold after last SCK edge
    cs = 1'b1;
    #1000;            // CS high time
  endtask

  // one word with its own CS pulse
  task automatic send_word(input logic [15:0] w);
    cs_low();
    spi_bits(w, 16);
    cs_high();
  endtask

  // a whole frame with CS held low throughout (what the MCU should do)
  task automatic send_frame(input int frame);
    cs_low();
    for (int i = 0; i < FRAME_WORDS; i++) spi_bits(pattern(frame, i), 16);
    cs_high();
  endtask

  // check that the log holds exactly one full frame, in address order
  task automatic check_frame_log(input int frame, input string label);
    int bad = 0;
    check(n_writes == FRAME_WORDS, $sformatf("%s: %0d words written (exp %0d)", label, n_writes, FRAME_WORDS));
    for (int i = 0; i < FRAME_WORDS && i < n_writes; i++) begin
      if (got_addr[i] !== i || got_data[i] !== pattern(frame, i)) begin
        if (bad < 5)
          $error("%s: word %0d got addr %0d data %h, exp addr %0d data %h",
                 label, i, got_addr[i], got_data[i], i, pattern(frame, i));
        bad++;
      end
    end
    check(bad == 0,            $sformatf("%s: all addresses and data correct (%0d bad)", label, bad));
    check(msg_done_count == 1, $sformatf("%s: msg_done pulsed once (got %0d)", label, msg_done_count));
    check(msg_done_bad == 0,   $sformatf("%s: msg_done lined up with word 364", label));
    check(wr_addr == 0,        $sformatf("%s: address wrapped back to 0", label));
  endtask

  // ---------------- tests ----------------

  initial begin
    sck = 1'b0; cs = 1'b1; mosi = 1'b0;
    do_reset();

    // T1: idle after reset
    check(wr_en === 1'b0,    "T1: wr_en = 0 after reset");
    check(msg_done === 1'b0, "T1: msg_done = 0 after reset");
    check(wr_addr === 14'd0, "T1: wr_addr = 0 after reset");

    // T2: two words in one CS-low period, MSB first
    //     (bit-reversed values would be C3A5 / 2C48)
    cs_low();
    spi_bits(16'hA5C3, 16);
    spi_bits(16'h1234, 16);
    cs_high();
    check(n_writes == 2,                 "T2: two words written");
    check(got_data[0] === 16'hA5C3,      $sformatf("T2: word 0 = A5C3 (got %h)", got_data[0]));
    check(got_addr[0] === 14'd0,         "T2: word 0 at addr 0");
    check(got_data[1] === 16'h1234,      $sformatf("T2: word 1 = 1234 (got %h)", got_data[1]));
    check(got_addr[1] === 14'd1,         "T2: word 1 at addr 1");
    check(msg_done_count == 0,           "T2: no msg_done mid-frame");

    // T3: SCK toggling while CS is high must be ignored
    clear_log();
    spi_bits(16'hFFFF, 16);
    #2000;
    check(n_writes == 0, "T3: no writes while CS high");

    // T4: partial word (CS rises after 7 bits) is thrown away;
    //     the next message starts clean at address 0
    clear_log();
    cs_low();
    spi_bits(16'hFFFF, 7);
    cs_high();
    check(n_writes == 0, "T4: partial word not written");
    send_word(16'h00F0);
    check(n_writes == 1,            "T4: next full word written");
    check(got_data[0] === 16'h00F0, $sformatf("T4: no leftover bits (got %h)", got_data[0]));
    check(got_addr[0] === 14'd0,    $sformatf("T4: new message starts at addr 0 (got %0d)", got_addr[0]));

    // T4b: CS going high resets the address, so each CS-low period is
    //      its own message
    clear_log();
    cs_low();
    spi_bits(16'h1111, 16);
    spi_bits(16'h2222, 16);
    spi_bits(16'h3333, 16);
    cs_high();
    send_word(16'h4444);
    check(n_writes == 4,            "T4b: four words written");
    check(got_addr[2] === 14'd2,    $sformatf("T4b: third word at addr 2 (got %0d)", got_addr[2]));
    check(got_addr[3] === 14'd0,    $sformatf("T4b: word after CS high back at addr 0 (got %0d)", got_addr[3]));

    // T5: full frame with CS held low
    do_reset();
    send_frame(1);
    check_frame_log(1, "T5");

    // T6: second frame back-to-back, address wraps and msg_done fires again
    clear_log();
    send_frame(2);
    check_frame_log(2, "T6");

    // T7: aborted message (CS rises after 100 words) must not fire
    //     msg_done, and the next full message is still aligned
    clear_log();
    cs_low();
    for (int i = 0; i < 100; i++) spi_bits(pattern(9, i), 16);
    cs_high();
    check(n_writes == 100,     "T7: 100 words of aborted message written");
    check(msg_done_count == 0, "T7: no msg_done for aborted message");
    clear_log();
    send_frame(3);
    check_frame_log(3, "T7");

    $display("--------------------------------");
    if (errors == 0) $display("ALL TESTS PASSED");
    else             $display("%0d ERRORS", errors);
    $finish;
  end

endmodule