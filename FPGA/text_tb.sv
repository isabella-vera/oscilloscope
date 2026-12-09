`timescale 1ns/1ps

/////////////////////////////////////////////
// testbench for text.sv
// sweeps x/y over the text box and compares every pixel of text_on and
// text_box against the expected strings, drawn with font.sv
// (font.sv has its own testbench, so it's trusted here)
//
// 5 lines: Min, Max, Trigger, Frequency, time/div (chosen by hscale)
//
// needs: text.sv, font.sv
/////////////////////////////////////////////

module text_tb();
  logic        clk;
  logic [9:0]  x, y;
  logic        min_neg, max_neg, trig_neg;
  logic [11:0] min_bcd, max_bcd, trig_bcd;
  logic [19:0] freq_bcd;
  logic [15:0] hscale;
  logic        text_on, text_box;

  localparam int X0 = 16, Y0 = 16;           // text.sv defaults
  localparam int N_LINES = 5;                // text.sv LINES
  localparam int BOX_W = 19 * 16, BOX_H = N_LINES * 16;

  int errors = 0;

  text dut(.clk(clk), .x(x), .y(y),
           .min_neg(min_neg),   .min_bcd(min_bcd),
           .max_neg(max_neg),   .max_bcd(max_bcd),
           .trig_neg(trig_neg), .trig_bcd(trig_bcd),
           .freq_bcd(freq_bcd), .hscale(hscale),
           .text_on(text_on), .text_box(text_box));

  // reference font to draw the expected glyphs
  logic [7:0] ref_ch;
  logic [2:0] ref_row;
  logic [4:0] ref_bits;
  font ref_font(.ch(ref_ch), .row(ref_row), .bits(ref_bits));

  always begin
    clk = 1'b0; #5;
    clk = 1'b1; #5;
  end

  initial begin
    #20_000_000;
    $fatal(1, "Timeout at %0t", $time);
  end

  task automatic check(input logic cond, input string msg);
    if (cond !== 1'b1) begin
      errors++;
      $error("FAILED: %s at %0t", msg, $time);
    end
    else $display("PASSED: %s", msg);
  endtask

  // expected text, one string per line (padded with spaces past the end)
  string lines [0:N_LINES-1];

  function automatic logic [7:0] char_at(input int line, input int col);
    string s;
    s = lines[line];                 // copy first: some simulators mis-index lines[line][col]
    if (col < s.len()) return s[col];
    return " ";
  endfunction

  // sweep a region slightly bigger than the box; text.sv has a 1-cycle
  // pipeline, so outputs at each negedge belong to the previous x/y
  task automatic sweep(input string label);
    int bad_on, bad_box, n_on;
    int rx, ry;
    logic exp_box, exp_on;
    bad_on = 0; bad_box = 0; n_on = 0;

    for (int yy = Y0 - 4; yy < Y0 + BOX_H + 4; yy++)
      for (int xx = X0 - 4; xx < X0 + BOX_W + 4; xx++) begin
        @(negedge clk);
        x = xx; y = yy;
        @(negedge clk);   // after one posedge, outputs show this x/y
        rx = xx - X0; ry = yy - Y0;
        exp_box = (rx >= 0) && (rx < BOX_W) && (ry >= 0) && (ry < BOX_H);
        exp_on  = 1'b0;
        if (exp_box && (rx % 16) / 2 < 5) begin
          ref_ch  = char_at(ry / 16, rx / 16);
          ref_row = (ry % 16) / 2;
          #1;
          exp_on = ref_bits[4 - (rx % 16) / 2];
        end
        if (exp_on) n_on++;
        if (text_box !== exp_box) begin
          if (bad_box < 3) $error("%s: text_box at (%0d,%0d) = %b exp %b", label, xx, yy, text_box, exp_box);
          bad_box++;
        end
        if (text_on !== exp_on) begin
          if (bad_on < 5)
            $error("%s: text_on at (%0d,%0d) = %b exp %b (line %0d char '%c')",
                   label, xx, yy, text_on, exp_on, ry / 16, char_at(ry / 16, rx / 16));
          bad_on++;
        end
      end

    check(bad_box == 0, $sformatf("%s: text_box correct (%0d bad)", label, bad_box));
    check(bad_on == 0,  $sformatf("%s: text_on correct, %0d lit pixels (%0d bad)", label, n_on, bad_on));
  endtask

  initial begin
    x = '0; y = '0;

    // T1: negative and positive voltages, 4-digit frequency, 75 us/div
    min_neg  = 1; min_bcd  = 12'h250;   // -2.50
    max_neg  = 0; max_bcd  = 12'h480;   // +4.80
    trig_neg = 1; trig_bcd = 12'h123;   // -1.23
    freq_bcd = 20'h01000;               //  1000 Hz
    hscale   = 16'h0001;
    lines[0] = "Min: -2.50";
    lines[1] = "Max: +4.80";
    lines[2] = "Trigger: -1.23";
    lines[3] = "Frequency:  1000 Hz";
    lines[4] = "75 us/div";
    sweep("T1");

    // T2: zeros, a 1-digit frequency (4 leading blanks), 300 us/div
    min_neg  = 0; min_bcd  = 12'h000;
    max_neg  = 0; max_bcd  = 12'h005;
    trig_neg = 1; trig_bcd = 12'h500;
    freq_bcd = 20'h00007;
    hscale   = 16'h0002;
    lines[0] = "Min: +0.00";
    lines[1] = "Max: +0.05";
    lines[2] = "Trigger: -5.00";
    lines[3] = "Frequency:     7 Hz";
    lines[4] = "300 us/div";
    sweep("T2");

    // T3: 5-digit frequency (no blanks) and a zero in the middle digit, 3 ms/div
    min_neg  = 1; min_bcd  = 12'h909;
    max_neg  = 0; max_bcd  = 12'h999;
    trig_neg = 0; trig_bcd = 12'h060;
    freq_bcd = 20'h10000;
    hscale   = 16'h0004;
    lines[0] = "Min: -9.09";
    lines[1] = "Max: +9.99";
    lines[2] = "Trigger: +0.60";
    lines[3] = "Frequency: 10000 Hz";
    lines[4] = "3 ms/div";
    sweep("T3");

    // T4: 30 ms/div (lines 0-3 unchanged from T3)
    hscale   = 16'h0008;
    lines[4] = "30 ms/div";
    sweep("T4");

    // T5: invalid hscale (two bits set) -> time/div line is blank
    hscale   = 16'h0003;
    lines[4] = "";
    sweep("T5 invalid hscale 0003");

    // T6: invalid hscale (no bits set) -> time/div line is blank
    hscale   = 16'h0000;
    lines[4] = "";
    sweep("T6 invalid hscale 0000");

    $display("--------------------------------");
    if (errors == 0) $display("ALL TESTS PASSED");
    else             $display("%0d ERRORS", errors);
    $finish;
  end

endmodule