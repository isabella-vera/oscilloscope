`timescale 1ns/1ps
module vga_driver_tb();
  logic        clk, reset;
  logic [15:0] rd_data;
  logic        frame_start;
  logic [13:0] rd_addr;
  logic        h_sync, v_sync, R, G, B;

  localparam int H_TOTAL = 800, V_TOTAL = 525;
  localparam int H_VIS   = 640, V_VIS   = 480;
  localparam int FRAME_CLKS = H_TOTAL * V_TOTAL;   // 420,000
  localparam int MSG_WORDS  = 365;
  localparam bit FAST_START = 1;                   // skip the blank lines the test doesn't need (~3x faster)
  localparam int CHECK_LINES = 48;                 // pixel-check the top N lines (text, trace, grid all
                                                   // appear there); up to 480 if your runner has time
  localparam bit LIMIT_DUMP = 1;                   // pause waveform dumping during the dead time before the load

  localparam logic [2:0] BLACK = 3'b000, WHITE = 3'b111, YELLOW = 3'b110;

  // header values sent in the test message
  localparam logic [15:0] TRIG   = 16'hFF85;  // -1.23 V
  localparam logic [15:0] VMAX   = 16'd480;   //  4.80 V
  localparam logic [15:0] VMIN   = 16'hFF06;  // -2.50 V
  localparam logic [15:0] FREQ   = 16'd1000;  //  1000 Hz
  localparam logic [15:0] HSCALE = 16'h0004;  //  80 px gridline spacing
  localparam int          SPACING = 80;       //  must match HSCALE in vga_driver's case

  int errors = 0;

  vga_driver dut(.clk(clk), .reset(reset), .rd_data(rd_data), .frame_start(frame_start),
                 .rd_addr(rd_addr), .h_sync(h_sync), .v_sync(v_sync), .R(R), .G(G), .B(B));

  // 24 MHz pixel clock
  always begin
    clk = 1'b0; #20.833;
    clk = 1'b1; #20.833;
  end

  initial begin
    #60_000_000;
    $fatal(1, "Timeout at %0t", $time);
  end

  // clock counter for timing measurements
  int unsigned clk_count = 0;
  always @(posedge clk) clk_count++;

  task automatic check(input logic cond, input string msg);
    if (cond !== 1'b1) begin
      errors++;
      $error("FAILED: %s at %0t", msg, $time);
    end
    else $display("PASSED: %s", msg);
  endtask

  // ---------------- test message ----------------
  logic [8:0]  samples [0:639];
  logic [15:0] msg     [0:MSG_WORDS-1];

  // sine wave on the left half, square wave on the right half
  // (the square wave's vertical edges test the connected-line logic)
  task automatic make_samples();
    for (int i = 0; i < 640; i++)
      if (i < 320) samples[i] = 240 + $rtoi(200.0 * $sin(2.0 * 3.14159265 * i / 160.0));
      else         samples[i] = ((i / 40) % 2) ? 9'd380 : 9'd30;   // low level inside the checked lines
  endtask

  task automatic pack_samples();
    for (int w = 5; w < MSG_WORDS; w++) msg[w] = '0;
    for (int b = 0; b < 640 * 9; b++)
      msg[5 + b / 16][15 - (b % 16)] = samples[b / 9][8 - (b % 9)];
  endtask

  initial begin
    make_samples();
    msg[0] = TRIG; msg[1] = VMAX; msg[2] = VMIN; msg[3] = FREQ; msg[4] = HSCALE;
    pack_samples();
  end

  // ---------------- buffer model: 1-cycle read like SPRAM ----------------
  always @(posedge clk)
    rd_data <= (rd_addr < MSG_WORDS) ? msg[rd_addr] : 16'hDEAD;

  // which addresses got read during the load
  bit read_seen [0:MSG_WORDS-1];
  bit loading = 0;
  always @(posedge clk)
    if (loading && rd_addr < MSG_WORDS) read_seen[rd_addr] = 1;

  // ---------------- sync timing monitors (T2) ----------------
  logic hs_prev = 1'b1, vs_prev = 1'b1;
  int unsigned hs_fall = 0, vs_fall = 0;
  int hs_periods = 0, hs_period_bad = 0, hs_width_bad = 0;
  int vs_periods = 0, vs_period_bad = 0, vs_width_bad = 0, vs_pulses = 0;

  always @(posedge clk) begin
    if (hs_prev === 1'b1 && h_sync === 1'b0) begin
      if (hs_fall != 0) begin hs_periods++; if (clk_count - hs_fall != H_TOTAL) hs_period_bad++; end
      hs_fall = clk_count;
    end
    if (hs_prev === 1'b0 && h_sync === 1'b1 && hs_fall != 0)
      if (clk_count - hs_fall != 96) hs_width_bad++;
    hs_prev = h_sync;

    if (vs_prev === 1'b1 && v_sync === 1'b0) begin
      vs_periods++;
      if (dut.y !== 10'd490) vs_period_bad++;      // v_sync must start at line 490
      vs_fall = clk_count;
    end
    if (vs_prev === 1'b0 && v_sync === 1'b1 && vs_fall != 0) begin
      vs_pulses++;
      if (clk_count - vs_fall != 2 * H_TOTAL) vs_width_bad++;
    end
    vs_prev = v_sync;
  end

  // line counter must wrap 524 -> 0 (frame = 525 lines)
  logic [9:0] y_prev;
  int y_wraps = 0, y_wrap_bad = 0;
  always @(posedge clk) begin
    if (dut.y === 10'd0 && y_prev !== 10'd0 && y_prev !== 10'bx) begin
      y_wraps++;
      if (y_prev !== 10'd524) y_wrap_bad++;
    end
    y_prev = dut.y;
  end

  // ---------------- frame_start monitor (T3) ----------------
  int unsigned fs_last = 0;
  int fs_count = 0, fs_spacing_bad = 0, fs_pos_bad = 0;

  always @(posedge clk)
    if (frame_start === 1'b1) begin
      fs_count++;
      if (dut.x !== 10'd0 || dut.y !== 10'd480) fs_pos_bad++;
      if (fs_last != 0 && clk_count - fs_last != FRAME_CLKS) fs_spacing_bad++;
      fs_last = clk_count;
    end

  // ---------------- pixel checker (T7) ----------------
  // {R,G,B} is registered from the x1/y1 stage, so sample that stage's
  // values at each posedge and compare against {R,G,B} at the next negedge.
  logic [9:0] cx, cy;
  logic       cvis, ctext_on, ctext_box;
  always @(posedge clk) begin
    cx        <= dut.x1;
    cy        <= dut.y1;
    cvis      <= dut.vis1;
    ctext_on  <= dut.text_on;
    ctext_box <= dut.text_box;
  end

  // which kind of pixel this should be (the design's intent, not its code):
  // 0 blanking, 1 text, 2 trace, 3 grid, 4 background
  function automatic int pixel_kind(input logic [9:0] px, py,
                                    input logic vis, t_on, t_box);
    logic [8:0] s, a, lo, hi;
    if (!vis) return 0;
    if (t_on) return 1;
    s  = samples[px];
    a  = (px == 0) ? s : samples[px - 1];   // previous column, so steep edges connect
    lo = (a < s) ? a : s;
    hi = (a < s) ? s : a;
    if (!t_box && py >= lo && py <= hi) return 2;
    if (!t_box && ((px % SPACING) == 0 || px == 639) && py[1] == 1'b0) return 3;
    return 4;
  endfunction

  function automatic logic [2:0] kind_color(input int kind);
    case (kind)
      1:       return WHITE;    // text
      2:       return YELLOW;   // trace
      3:       return WHITE;    // grid
      default: return BLACK;    // blanking, background
    endcase
  endfunction

  function automatic string kind_name(input int kind);
    case (kind)
      0: return "blanking";
      1: return "text";
      2: return "trace";
      3: return "grid";
      default: return "background";
    endcase
  endfunction

  int    bad_kind  [0:4];   // ints start at 0
  int    n_kind    [0:4];
  int    pixels_checked = 0;
  bit    armed = 0, checking = 0, frame_done = 0;

  always @(negedge clk) begin
    logic [2:0] exp_rgb;
    int k;
    if (armed && !checking && cx == 10'd0 && cy == 10'd0) checking = 1;
    if (checking && cy == CHECK_LINES) begin checking = 0; armed = 0; frame_done = 1; end
    if (checking) begin
      k       = pixel_kind(cx, cy, cvis, ctext_on, ctext_box);
      exp_rgb = kind_color(k);
      pixels_checked++;
      n_kind[k]++;
      if ({R, G, B} !== exp_rgb) begin
        if (bad_kind[k] < 3)
          $error("pixel (%0d,%0d) %s: got %b exp %b", cx, cy, kind_name(k), {R, G, B}, exp_rgb);
        bad_kind[k]++;
      end
    end
  end


  // ---------------- test sequence ----------------
  initial begin
    int unsigned t0;
    int missing;

    reset = 1'b1;
    repeat (5) @(posedge clk);
    @(negedge clk) reset = 1'b0;
    repeat (10) @(posedge clk);

    // T1: counters must leave X, or nothing else can work
    if ((^dut.x === 1'bx) || (^dut.y === 1'bx))
      $fatal(1, "T1 FAILED: x/y are X after reset. The h_cnt/v_cnt counters have reset tied to 1'b0, so in simulation they never initialize. Connect them to reset.");
    $display("PASSED: T1: x/y counters initialized");

    // skip most of the first (empty) frame: nothing is loaded until the
    // first frame_start at line 480. Assumes counter's output variable is
    // named 'out' (as in your spi.sv instances); set FAST_START = 0 if not.
    if (LIMIT_DUMP) $dumpoff;

    if (FAST_START) begin
      @(negedge clk) force dut.v_cnt.out = 10'd478;
      @(negedge clk) release dut.v_cnt.out;
    end

    // T4: first frame_start (y = 480, ~16 ms in): unpacker loads the message
    wait (frame_start === 1'b1);
    if (LIMIT_DUMP) $dumpon;
    loading = 1;
    t0 = clk_count;
    while (dut.load_done !== 1'b1 && clk_count - t0 < 100_000) @(posedge clk);
    loading = 0;
    check(dut.load_done === 1'b1, $sformatf("T4: load_done after %0d clocks", clk_count - t0));

    missing = 0;
    for (int i = 0; i < MSG_WORDS; i++) if (!read_seen[i]) missing++;
    check(missing == 0, $sformatf("T4: unpacker read all 365 words (%0d never read)", missing));

    @(negedge clk);
    check(dut.trig   === TRIG,   $sformatf("T4: trig   = %h (exp %h)", dut.trig,   TRIG));
    check(dut.vmax   === VMAX,   $sformatf("T4: vmax   = %h (exp %h)", dut.vmax,   VMAX));
    check(dut.vmin   === VMIN,   $sformatf("T4: vmin   = %h (exp %h)", dut.vmin,   VMIN));
    check(dut.freq   === FREQ,   $sformatf("T4: freq   = %h (exp %h)", dut.freq,   FREQ));
    check(dut.hscale === HSCALE, $sformatf("T4: hscale = %h (exp %h)", dut.hscale, HSCALE));

    // T5: samples in sample_mem
    begin
      int bad;
      bad = 0;
      for (int i = 0; i < 640; i++)
        if (dut.sample_mem[i] !== samples[i]) begin
          if (bad < 5) $error("T5: sample_mem[%0d] = %0d (exp %0d)", i, dut.sample_mem[i], samples[i]);
          bad++;
        end
      check(bad == 0, $sformatf("T5: all 640 samples correct (%0d bad)", bad));
    end

    // skip the rest of vertical blanking, stopping only for the v_sync
    // pulse (lines 490-491) so T2 can still check it
    if (FAST_START) begin
      if (dut.y < 10'd488) begin
        @(negedge clk) force dut.v_cnt.out = 10'd488;
        @(negedge clk) release dut.v_cnt.out;
      end
      t0 = vs_pulses;
      while (vs_pulses == t0) @(posedge clk);
      @(negedge clk) force dut.v_cnt.out = 10'd524;
      @(negedge clk) release dut.v_cnt.out;
    end

    // T7 setup: check the next frame (BCD conversions finish long before it)
    armed = 1;
    wait (dut.x == 10'd0 && dut.y == 10'd0);

    // T6: BCD values the text overlay uses (sign is shown separately from bit 15)
    check(dut.trigBCD[11:0] === 12'h123,  $sformatf("T6: trig BCD = %h (exp 123 for -1.23)", dut.trigBCD[11:0]));
    check(dut.vmaxBCD[11:0] === 12'h480,  $sformatf("T6: max  BCD = %h (exp 480 for 4.80)",  dut.vmaxBCD[11:0]));
    check(dut.vminBCD[11:0] === 12'h250,  $sformatf("T6: min  BCD = %h (exp 250 for -2.50)", dut.vminBCD[11:0]));
    check(dut.freqBCD       === 20'h01000,$sformatf("T6: freq BCD = %h (exp 01000)",         dut.freqBCD));

    // T7: wait for the checked frame to finish, then one more v_sync pulse
    //     so T2 has two full frame periods
    wait (frame_done);

    check(pixels_checked > 0, $sformatf("T7: %0d pixels checked", pixels_checked));
    for (int k = 0; k < 5; k++)
      check(bad_kind[k] == 0, $sformatf("T7: %s pixels correct (%0d of %0d bad)",
                                        kind_name(k), bad_kind[k], n_kind[k]));

    // T2: sync timing
    check(hs_periods > 50 && hs_period_bad == 0, $sformatf("T2: h_sync period = 800 clocks (%0d of %0d bad)", hs_period_bad, hs_periods));
    check(hs_width_bad == 0,                       $sformatf("T2: h_sync pulse = 96 clocks (%0d bad)", hs_width_bad));
    check(vs_periods >= 1 && vs_period_bad == 0,   $sformatf("T2: v_sync starts at line 490 (%0d of %0d bad)", vs_period_bad, vs_periods));
    check(y_wraps >= 1 && y_wrap_bad == 0,         $sformatf("T2: line counter wraps 524 -> 0, 525 lines/frame (%0d of %0d bad)", y_wrap_bad, y_wraps));
    check(vs_width_bad == 0,                       $sformatf("T2: v_sync pulse = 2 lines (%0d bad)", vs_width_bad));

    // T3: frame_start
    check(fs_count == 1,       $sformatf("T3: frame_start pulsed once (%0d pulses)", fs_count));
    check(fs_pos_bad == 0,     "T3: frame_start at x = 0, y = 480");

    $display("--------------------------------");
    if (errors == 0) $display("ALL TESTS PASSED");
    else             $display("%0d ERRORS", errors);
    $finish;
  end

endmodule