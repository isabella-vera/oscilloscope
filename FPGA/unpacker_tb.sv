`timescale 1ns/1ps

/////////////////////////////////////////////
// testbench for unpacker.sv
// plays the ping-pong buffer (1-cycle read like the SPRAM), sends two
// different messages, and checks the header values and all 640 samples
/////////////////////////////////////////////

module unpacker_tb();
  logic        clk, reset, start;
  logic [15:0] rd_data;
  logic [13:0] rd_addr;
  logic [15:0] trig, vmax, vmin, freq, hscale, trow;
  logic        samp_we;
  logic [9:0]  samp_waddr;
  logic [8:0]  samp_wdata;
  logic        done;

  localparam int MSG_WORDS = 366;
  int errors = 0;

  unpacker dut(.clk(clk), .reset(reset), .start(start),
               .rd_data(rd_data), .rd_addr(rd_addr),
               .trig(trig), .vmax(vmax), .vmin(vmin), .freq(freq), .hscale(hscale), .trow(trow),
               .samp_we(samp_we), .samp_waddr(samp_waddr), .samp_wdata(samp_wdata),
               .done(done));

  always begin
    clk = 1'b0; #5;
    clk = 1'b1; #5;
  end

  initial begin
    #1_000_000;
    $fatal(1, "Timeout at %0t", $time);
  end

  task automatic check(input logic cond, input string msg);
    if (cond !== 1'b1) begin
      errors++;
      $error("FAILED: %s at %0t", msg, $time);
    end
    else $display("PASSED: %s", msg);
  endtask

  // ---------------- message + buffer model ----------------
  logic [15:0] msg     [0:MSG_WORDS-1];
  logic [8:0]  samples [0:639];

  // creates a sample message like what we'd get from the MCU
  // header + 640 9-bit samples
  task automatic build_msg(input int seed, input logic [15:0] h0, h1, h2, h3, h4, h5);
    msg[0] = h0; // trigger voltage
    msg[1] = h1; // max voltage
    msg[2] = h2; // min voltage
    msg[3] = h3; // frequency
    msg[4] = h4; // hscale
    msg[5] = h5; // trigger row
    for (int i = 0; i < 640; i++) samples[i] = (i * seed + 3) % 512;   // makes 640 samples 
    samples[0] = 9'h1FF;                                               // first sample all ones
    samples[639] = 9'h000;                                             // second sample all zeros
    for (int w = 6; w < MSG_WORDS; w++) msg[w] = '0;                   // clear samples in msg
    for (int b = 0; b < 640 * 9; b++)                                  // runs through each bit of the samples (skips header)
      msg[6 + b / 16][15 - (b % 16)] = samples[b / 9][8 - (b % 9)];    // writes 9-bit samples from samples into 16-bit words in msg
  endtask

  always @(posedge clk)
    rd_data <= (rd_addr < MSG_WORDS) ? msg[rd_addr] : 16'hxxxx;

  // ---------------- sample RAM model ----------------
  logic [8:0] got [0:639];
  int n_writes = 0, n_done = 0, order_bad = 0;

  always @(posedge clk) begin
    if (samp_we) begin
      if (samp_waddr !== n_writes) order_bad++;     // addresses must go 0, 1, 2, ...
      if (samp_waddr < 640) got[samp_waddr] = samp_wdata;
      n_writes++;
    end
    if (done) n_done++;
  end

  // ---------------- one load ----------------
  task automatic run_load(input string label, input logic [15:0] h0, h1, h2, h3, h4, h5);
    int cycles, bad;
    n_writes = 0; 
    n_done = 0; 
    order_bad = 0;

    @(negedge clk) start = 1'b1;
    @(negedge clk) start = 1'b0;

    cycles = 0;
    while (n_done == 0 && cycles < 10_000) begin @(posedge clk); cycles++; end
    check(n_done == 1, $sformatf("%s: done after %0d cycles", label, cycles));

    @(negedge clk);
    check(trig   === h0, $sformatf("%s: trig   = %h (exp %h)", label, trig,   h0));
    check(vmax   === h1, $sformatf("%s: vmax   = %h (exp %h)", label, vmax,   h1));
    check(vmin   === h2, $sformatf("%s: vmin   = %h (exp %h)", label, vmin,   h2));
    check(freq   === h3, $sformatf("%s: freq   = %h (exp %h)", label, freq,   h3));
    check(hscale === h4, $sformatf("%s: hscale = %h (exp %h)", label, hscale, h4));

    check(n_writes == 640, $sformatf("%s: 640 sample writes (got %0d)", label, n_writes));
    check(order_bad == 0,  $sformatf("%s: sample addresses in order 0..639", label));

    bad = 0;
    for (int i = 0; i < 640; i++)
      if (got[i] !== samples[i]) begin
        if (bad < 5) $error("%s: sample %0d = %h (exp %h)", label, i, got[i], samples[i]);
        bad++;
      end
    check(bad == 0, $sformatf("%s: all 640 samples correct (%0d bad)", label, bad));

    // nothing more should happen until the next start
    repeat (200) @(posedge clk);
    check(n_writes == 640 && n_done == 1, $sformatf("%s: idle after done", label));
  endtask

  // ---------------- tests ----------------
  initial begin
    start = 1'b0;
    reset = 1'b1;
    repeat (3) @(posedge clk);
    @(negedge clk) reset = 1'b0;

    // T1: no activity without start
    repeat (50) @(posedge clk);
    check(samp_we === 1'b0 && done === 1'b0, "T1: idle after reset");

    // T2: first message
    build_msg(7, 16'hFF85, 16'd480, 16'hFF06, 16'd1000, 16'h0004, 16'h0001);
    run_load("T2", 16'hFF85, 16'd480, 16'hFF06, 16'd1000, 16'h0004, 16'h0001);

    // T3: second, different message, to make sure no state carries over
    build_msg(13, 16'd250, 16'hFE0C, 16'd0, 16'd10000, 16'h0010, 16'h0002);
    run_load("T3", 16'd250, 16'hFE0C, 16'd0, 16'd10000, 16'h0010, 16'h0002);

    $display("--------------------------------");
    if (errors == 0) $display("ALL TESTS PASSED");
    else             $display("%0d ERRORS", errors);
    $finish;
  end

endmodule