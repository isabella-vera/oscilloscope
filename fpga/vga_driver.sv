// Isabella Vera and Esteban Gonzalez
// November 2026
// ivera@g.hmc.edu
// estgonzalez@g.hmc.edu

// top module for all things vga display

`timescale 1ns/1ps

module vga_driver(
  input logic clk, reset,
  input logic [15:0] rd_data,
  output logic frame_start,
  output logic [13:0] rd_addr, 
  output logic h_sync, v_sync, R, G, B
);

  // colors  {RGB}
  // black   3'b000
  // white   3'b111
  // yellow  3'b110
  // blue    3'b001
  // magenta 3'b101

  localparam logic [2:0] traceColor = 3'b110; // yellow
  localparam logic [2:0] gridColor  = 3'b111; // white
  localparam logic [2:0] textColor  = 3'b111; // white
  localparam logic [2:0] backColor  = 3'b000; // black
  localparam logic [2:0] trigColor  = 3'b101; // magenta


  // ------------------------ VGA TIMING ------------------------
  // 640x480 timing
  localparam int H_VISIBLE = 640;
  localparam int H_FRONT = 16;
  localparam int H_SYNC = 96;
  localparam int H_BACK = 48;
  localparam int H_TOTAL   = H_VISIBLE + H_FRONT + H_SYNC + H_BACK;   // 800
  localparam int V_VISIBLE = 480, V_FRONT = 10, V_SYNC = 2,  V_BACK = 33;
  localparam int V_TOTAL   = V_VISIBLE + V_FRONT + V_SYNC + V_BACK;   // 525

  logic [9:0] x, y;
  logic hs0, vs0;
  logic line_done;
  assign line_done = (x == H_TOTAL - 1);

  counter #(.width(10), .max(H_TOTAL)) h_cnt (clk, reset, 1'b1,      x);
  counter #(.width(10), .max(V_TOTAL)) v_cnt (clk, reset, line_done, y);

  logic visible, border;
  assign visible = (x < H_VISIBLE) && (y < V_VISIBLE);
  assign border  = (x == 0) || (x == H_VISIBLE-1) || (y == 0) || (y == V_VISIBLE-1);
  assign frame_start = (x == 0) && (y == V_VISIBLE);
  assign hs0 = ~((x >= H_VISIBLE + H_FRONT) && (x < H_VISIBLE + H_FRONT + H_SYNC));
  assign vs0 = ~((y >= V_VISIBLE + V_FRONT) && (y < V_VISIBLE + V_FRONT + V_SYNC));
  // -------------------------------------------------------------


  // ------------------------ LOAD FRAME ------------------------
  logic [15:0] trig, vmax, vmin, freq, hscale, trow;
  logic        samp_we, load_done;
  logic [9:0]  samp_waddr;
  logic [8:0]  samp_wdata;

  unpacker loadFrame (
    .clk(clk), .reset(reset), .start(frame_start),
    .rd_addr(rd_addr), .rd_data(rd_data),
    .trig(trig), .vmax(vmax), .vmin(vmin), .freq(freq), .hscale(hscale), .trow(trow),
    .samp_we(samp_we), .samp_waddr(samp_waddr), .samp_wdata(samp_wdata),
    .done(load_done)
  );
  // ------------------------------------------------------------


  // -------------- Binary to Binary Coded Decimal --------------
  logic [19:0] trigBCD, vmaxBCD, vminBCD, freqBCD;

  btobcd bcd_trig(.clk(clk), .reset(reset), .start(load_done), .binary(trig[15] ? -trig : trig), .bcd(trigBCD));
  btobcd bcd_vmax(.clk(clk), .reset(reset), .start(load_done), .binary(vmax[15] ? -vmax : vmax), .bcd(vmaxBCD));
  btobcd bcd_vmin(.clk(clk), .reset(reset), .start(load_done), .binary(vmin[15] ? -vmin : vmin), .bcd(vminBCD));
  btobcd bcd_freq(.clk(clk), .reset(reset), .start(load_done), .binary(freq), .bcd(freqBCD));
  // ------------------------------------------------------------


  // -------------------- Enable Sample RAM ---------------------
  // 640 x 9 bits
  logic [8:0] sample_mem [0:639];
  logic [8:0] sample_q;
  logic [9:0] samp_raddr;

  assign samp_raddr = (x < 10'd640) ? x : 10'd0;

  always_ff @(posedge clk) begin
    if (samp_we) sample_mem[samp_waddr] <= samp_wdata;
    sample_q <= sample_mem[samp_raddr];
  end
  // ------------------------------------------------------------


  // ---------------------- Map Display -------------------------
  logic [9:0] x1, y1;
  logic       vis1, hs1, vs1;
  logic [8:0] prev_sample; 

  always_ff @(posedge clk) begin
    x1          <= x;
    y1          <= y;
    vis1        <= visible;
    hs1         <= hs0;
    vs1         <= vs0;
    prev_sample <= sample_q;
  end

  // every row between this column's sample and the previous samples column
  // makes sure everything is a connected line even if its a steep edge
  logic [8:0] a, lo, hi;
  logic       trace_on;

  assign a  = (x1 == 10'd0)  ? sample_q : prev_sample;
  assign lo = (a < sample_q) ? a : sample_q;
  assign hi = (a < sample_q) ? sample_q : a;

  assign trace_on = (y1 >= {1'b0, lo}) && (y1 <= {1'b0, hi});

  // gridlines
  // 16-bit one-hot encoding
  // CURRENTLY PLACEHOLDER VALUES, CHANGE WHEN ZOOM FINALIZED
  // spacing = (pixels per second on screen) * (time per division)
  // creates dashed vertical lines
  logic [9:0] spacing, grid_cnt;
  logic grid_on;

  always_comb begin 
    case(hscale)
      16'h0001: spacing = 10'd32;
      16'h0002: spacing = 10'd64;
      16'h0004: spacing = 10'd80;
      16'h0008: spacing = 10'd128;
      16'h0010: spacing = 10'd160;
      default:  spacing = 10'd64;
    endcase
  end

  always_ff @(posedge clk) begin
    if (x == 10'd0)                     grid_cnt <= 0;
    else if (grid_cnt == spacing-1)     grid_cnt <= 0;
    else                                grid_cnt <= grid_cnt + 1;
  end

  // create the dashed line (2 px on, 2px off down the line)
  assign grid_on = ((grid_cnt == 0) || (x1 == 10'd639)) && (y1[1] == 1'b0);

  // place trigger level on the screen
  assign trig_line_on = (y1 == trow[9:0]);   // solid line

  // for a lil triangle on the left edge pointing at the trigger
  localparam int TRI_W = 4;          // triangle is TRI_W wide, 2*TRI_W-1 tall
  logic [9:0] dy;
  logic       trig_mark_on;

  // vertical distance from the trigger row
  assign dy = (y1 >= trow[9:0]) ? (y1 - trow[9:0]) : (trow[9:0] - y1);

  // filled ">" against the left edge, tip at x = TRI_W-1 on the trigger row
  assign trig_mark_on = (x1 < TRI_W) && ((x1 + dy) < TRI_W);

  // get the text for the measurement values
  logic text_on, text_box;

  text text (
    .clk(clk),
    .x(x), .y(y),
    .min_neg(vmin[15]),  .min_bcd(vminBCD[11:0]),
    .max_neg(vmax[15]),  .max_bcd(vmaxBCD[11:0]),
    .trig_neg(trig[15]), .trig_bcd(trigBCD[11:0]),
    .freq_bcd(freqBCD),
    .text_on(text_on),
    .text_box(text_box)
  );
  // ------------------------------------------------------------


  // --------------------- Register Outputs ---------------------
  always_ff @(posedge clk) begin
    h_sync <= hs1;
    v_sync <= vs1;

    if (!vis1)                          {R,G,B} <= backColor;
    else if (text_on)                   {R,G,B} <= textColor;
    else if (trace_on && !text_box)     {R,G,B} <= traceColor;
    else if (trig_line_on && !text_box) {R,G,B} <= trigColor;
    else if (grid_on && !text_box)      {R,G,B} <= textColor;
    else                                {R,G,B} <= backColor;
  end
  // ------------------------------------------------------------

endmodule
