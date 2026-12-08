`timescale 1ns/1ps

module ping_pong_buffer_tb();
  logic        clk, rst;
  logic        wr_en, msg_done;
  logic [13:0] wr_addr;
  logic [15:0] wr_data;
  logic        frame_start;
  logic [13:0] rd_addr;
  logic [15:0] rd_data;
  logic        ready;

  localparam int N = 64;   // words per test frame (keep small for speed)
  int errors = 0;

  ping_pong_buffer dut(clk, rst, wr_en, msg_done, wr_addr, wr_data, frame_start, rd_addr, rd_data, ready);

  always begin
    clk = 1'b0; #5;
    clk = 1'b1; #5;
  end

  initial begin
    #1_000_000;
    $fatal(1, "Timeout at %0t", $time);
  end

  // ---------------- helpers ----------------

  // create distinct data per frame, so we can tell which buffer we're reading
  function automatic logic [15:0] pattern(input int frame, input int addr);
    return {frame[3:0], addr[11:0]};
  endfunction

  
  task automatic check(input logic cond, input string msg);
    if (cond !== 1'b1) begin // uses !== so X counts as a failure instead of silently passing
      errors++;
      $error("FAILED: %s at %0t", msg, $time);
    end
    else $display("PASSED: %s", msg);
  endtask

  task automatic write_frame(input int frame);
    for (int i = 0; i < N; i++) begin
      @(negedge clk);
      wr_en   = 1'b1;
      wr_addr = i;
      wr_data = pattern(frame, i);
    end
    @(negedge clk) wr_en = 1'b0;
  endtask

  // 1-cycle read latency: set address, data is valid after the next posedge
  task automatic check_frame(input int frame, input string label);
    int bad = 0;
    for (int i = 0; i < N; i++) begin
      @(negedge clk) rd_addr = i;
      @(negedge clk);
      if (rd_data !== pattern(frame, i)) begin
        if (bad < 5)
          $error("%s: addr %0d got %h exp %h at %0t", label, i, rd_data, pattern(frame, i), $time);
        bad++;
      end
    end
    if (bad) errors += bad;
    $display("%s: read back frame %0d, %0d mismatches", label, frame, bad);
  endtask

  task automatic pulse_msg_done();
    @(negedge clk) msg_done = 1'b1;
    @(negedge clk) msg_done = 1'b0;
  endtask

  task automatic pulse_frame_start();
    @(negedge clk) frame_start = 1'b1;
    @(negedge clk) frame_start = 1'b0;
  endtask

  // ---------------- tests ----------------

  initial begin
    wr_en = 0; msg_done = 0; frame_start = 0;
    wr_addr = '0; wr_data = '0; rd_addr = '0;

    rst = 1'b1;
    repeat (3) @(posedge clk);
    @(negedge clk) rst = 1'b0;

    // T1: reset state
    check(ready === 1'b0,     "T1: ready = 0 after reset");
    check(dut.block === 1'b0, "T1: block = 0 after reset");

    // T2: frame_start with nothing ready must NOT swap
    pulse_frame_start();
    check(dut.block === 1'b0, "T2: no swap when not ready");

    // T3: write frame 1 (goes into B), ready only after msg_done
    write_frame(1);
    check(ready === 1'b0, "T3: ready still 0 before msg_done");
    pulse_msg_done();
    check(ready === 1'b1, "T3: ready = 1 after msg_done");

    // T4: frame_start swaps buffers and clears ready
    pulse_frame_start();
    check(dut.block === 1'b1, "T4: block swapped to 1");
    check(ready === 1'b0,     "T4: ready cleared on swap");

    // T5: read frame 1 from B while writing frame 2 into A at the same time
    fork
      write_frame(2);
      check_frame(1, "T5");
    join

    // T6: swap again, frame 2 should now be readable
    pulse_msg_done();
    pulse_frame_start();
    check(dut.block === 1'b0, "T6: block swapped back to 0");
    check_frame(2, "T6");

    // T7: msg_done + frame_start in same cycle while ready = 0
    //     -> no swap this cycle, ready goes to 1
    @(negedge clk) begin msg_done = 1; frame_start = 1; end
    @(negedge clk) begin msg_done = 0; frame_start = 0; end
    check(dut.block === 1'b0, "T7: no swap (ready was 0)");
    check(ready === 1'b1,     "T7: ready set");

    // T8: msg_done + frame_start in same cycle while ready = 1
    //     -> swap happens, ready ends at 0 (clear wins, it's assigned last)
    @(negedge clk) begin msg_done = 1; frame_start = 1; end
    @(negedge clk) begin msg_done = 0; frame_start = 0; end
    check(dut.block === 1'b1, "T8: swap happened");
    check(ready === 1'b0,     "T8: ready cleared");

    if (errors == 0) $display("ALL TESTS PASSED");
    else             $display("%0d ERRORS", errors);
    $finish;
  end
endmodule
