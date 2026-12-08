// Isabella Vera and Esteban Gonzalez
// November 2026
// ivera@g.hmc.edu
// estgonzalez@g.hmc.edu

// decides whether pixel (x,y) is part of the text/textbox

// want to display: 
// Min: (+/-)X.XX V
// Max: (+/-)X.XX V
// Trigger: (+/-)X.XX
// Frequency: XXXXX Hz

`timescale 1ns/1ps

module text #(
  parameter int X0 = 16,
  parameter int Y0 = 16
)(
  input logic clk,
  input logic [9:0] x, y,
  input logic min_neg, 
  input logic [11:0] min_bcd,   // ones, tenths, hundreths
  input logic max_neg, 
  input logic [11:0] max_bcd,   // ones, tenths, hundreths
  input logic trig_neg, 
  input logic [11:0] trig_bcd,  // ones, tenths, hundreths
  input logic [19:0] freq_bcd,  // 5 digits
  input logic [15:0] hscale,    // one-hot time/div select

  output logic text_on,
  output logic text_box
);

  localparam int CHARS = 19; // most characters in a line
  localparam int LINES = 5; 

  localparam logic [8*5-1:0]  L_MIN  = "Min: ";
  localparam logic [8*5-1:0]  L_MAX  = "Max: ";
  localparam logic [8*9-1:0]  L_TRIG = "Trigger: ";
  localparam logic [8*11-1:0] L_FREQ = "Frequency: ";

  // time/div strings, all padded to 10 characters
  localparam logic [8*10-1:0] TD_75US  = "75 us/div ";
  localparam logic [8*10-1:0] TD_300US = "300 us/div";
  localparam logic [8*10-1:0] TD_3MS   = "3 ms/div  ";
  localparam logic [8*10-1:0] TD_30MS  = "30 ms/div ";
  localparam logic [8*10-1:0] TD_NONE  = "          ";

  logic [8*10-1:0] tdiv_str;
  always_comb begin
    case (hscale)
      16'h0001: tdiv_str = TD_75US;
      16'h0002: tdiv_str = TD_300US;
      16'h0004: tdiv_str = TD_3MS;
      16'h0008: tdiv_str = TD_30MS;
      default:  tdiv_str = TD_NONE;
    endcase
  end

  // track what part of the textbox we're in
  logic [9:0] rx, ry;
  assign rx = x - X0;
  assign ry = y - Y0;

  logic in_box;
  assign in_box = (x >= X0) && (rx < CHARS * 16) && (y >= Y0) && (ry < LINES * 16);

  logic [2:0] line;     // which text line (0..4)
  logic [4:0] col;      // which character in the line
  logic [2:0] fr, fc;   // row / column inside the 8x8 font cell
  assign line = ry[6:4];
  assign col  = rx[8:4];
  assign fr   = ry[3:1];   // [3:1] instead of [2:0] = 2x scale
  assign fc   = rx[3:1];

  // find which character goes in the current spot
  function automatic logic [7:0] digit(input logic [3:0] d);
    digit = 8'h30 + {4'h0, d};  // adds 8'h30 (ASCII zero) to get ASCII code for necessary character
  endfunction

  // characters of a "+x.xx" field, i = 0..4
  function automatic logic [7:0] volt_char(input logic [4:0] i, input logic neg, input logic [11:0] bcd);
    case (i)
      5'd0:    volt_char = neg ? "-" : "+";
      5'd1:    volt_char = digit(bcd[11:8]);
      5'd2:    volt_char = ".";
      5'd3:    volt_char = digit(bcd[7:4]);
      5'd4:    volt_char = digit(bcd[3:0]);
      //5'd5:    volt_char = " ";
      //5'd6:    volt_char = "V";
      default: volt_char = " ";
    endcase
  endfunction

  logic [3:0] f4, f3, f2, f1, f0;
  assign {f4, f3, f2, f1, f0} = freq_bcd;

  logic [7:0] ch;

  always_comb begin
    ch = " ";
    case (line)
      3'd0: ch = (col < 5) ? L_MIN[8*(4 - col) +: 8]  : volt_char(col - 5'd5, min_neg,  min_bcd);
      3'd1: ch = (col < 5) ? L_MAX[8*(4 - col) +: 8]  : volt_char(col - 5'd5, max_neg,  max_bcd);
      3'd2: ch = (col < 9) ? L_TRIG[8*(8 - col) +: 8] : volt_char(col - 5'd9, trig_neg, trig_bcd);
      3'd3: begin
        if (col < 11) ch = L_FREQ[8*(10 - col) +: 8];
        else case (col)
          // leading zeros shown as spaces
          5'd11: ch = (f4 != 0)              ? digit(f4) : " ";
          5'd12: ch = (|{f4, f3})            ? digit(f3) : " ";
          5'd13: ch = (|{f4, f3, f2})        ? digit(f2) : " ";
          5'd14: ch = (|{f4, f3, f2, f1})    ? digit(f1) : " ";
          5'd15: ch = digit(f0);
          5'd17: ch = "H";
          5'd18: ch = "z";
          default: ch = " ";
        endcase
      end
      3'd4: ch = (col < 10) ? tdiv_str[8*(9 - col) +: 8] : " ";
      default: ch = " ";
    endcase
  end

  // figuring out the character (subtract, compare, string select, volt_char) and 
  // then looking it up in the font is too much logic for one clock cycle
  // need pipeline register between the two steps
  logic [7:0] ch_q;
  logic [2:0] fr_q, fc_q;
  logic       in_box_q;

  always_ff @(posedge clk) begin
    ch_q     <= ch;
    fr_q     <= fr;
    fc_q     <= fc;
    in_box_q <= in_box;
  end

  // get pixel in the font
  logic [4:0] bits;
  font font (.ch(ch_q), .row(fr_q), .bits(bits));

  assign text_on  = in_box_q && (fc_q < 3'd5) && bits[3'd4 - fc_q];
  assign text_box = in_box_q;


endmodule