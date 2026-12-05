// Isabella Vera and Esteban Gonzalez
// November 2026
// ivera@g.hmc.edu
// estgonzalez@g.hmc.edu

// converts binary to binary coded decimal
// (each digit in binary)

// Using Double Dabble / Shift-and-Add-3
// 1. Set up BCD digit columns (initialized to 0) next to your n-bit binary number.
// 2. Before each left shift, check every 4-bit BCD group: if a group is 5 or greater (>= 0101), add 3 (0011) to it.
// 3. Shift the entire register left by 1 bit.
// 4. Repeat for n shifts (for an n-bit binary input)

`timescale 1ns/1ps

module btobcd(
  input  logic clk,
  input  logic reset,
  input  logic start, 
  input  logic [15:0] binary, // for the min, max, trigger, frequency 2 byte values
  output logic [19:0] bcd     // 4 bits for ones, ten, hundreds, thousands, ten thousands = 20 bits
);

  logic [15:0] sh;
  logic [19:0] acc, adj;
  logic [3:0]  cnt;
  logic        busy;

  // add 3 to any digit >= 5
  always_comb begin
    for (int i = 0; i < 5; i++)
      adj[4*i +: 4] = (acc[4*i +: 4] >= 4'd5) ? acc[4*i +: 4] + 4'd3 : acc[4*i +: 4];
  end

  always_ff @(posedge clk) begin
    if (reset) begin
      busy <= 0;
      bcd  <= '0;
    end else if (start) begin
      sh   <= binary;
      acc  <= '0;
      cnt  <= '0;
      busy <= 1;
    end else if (busy) begin
      acc <= {adj[18:0], sh[15]};
      sh  <= {sh[14:0], 1'b0};
      cnt <= cnt +1;
      if (cnt == 4'd15) begin
        bcd  <= {adj[18:0], sh[15]};
        busy <= 0;
      end
    end
  end

endmodule
