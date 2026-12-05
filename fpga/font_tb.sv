`timescale 1ns/1ps

module font_tb();
  logic [7:0] ch;
  logic [2:0] row;
  logic [4:0] bits;

  font dut (ch, row, bits);


  initial begin
      #1_000_000;
      $fatal(1, "Timeout at %0t", $time);
  end

  // apply one input, pulse start, wait, check
  task automatic run_test(input [7:0] ch_in, input [2:0] row_in, input [4:0] expected, input int num);
      #5;
      ch = ch_in;
      row  = row_in;
      #20;
      assert (bits == expected)
          $display("PASSED! TEST %0d: character %d, row %d -> %b at %0t", num, ch_in, row_in, bits, $time);
      else begin
          $error("FAILED! TEST %0d: character %d, row %d at %0t", num, ch_in, row_in, $time);
          $display("got: %b", bits);
          $display("exp: %b", expected);
      end
  endtask

  initial begin
      #3;
      // test 'M'
      run_test(8'b01001101, 3'b000, 5'b10001, 1);
      run_test(8'b01001101, 3'b001, 5'b11011, 2);
      run_test(8'b01001101, 3'b010, 5'b10101, 3);
      run_test(8'b01001101, 3'b011, 5'b10101, 4);
      run_test(8'b01001101, 3'b100, 5'b10001, 5);
      run_test(8'b01001101, 3'b101, 5'b10001, 6);
      run_test(8'b01001101, 3'b110, 5'b10001, 7);
      run_test(8'b01001101, 3'b111, 5'b00000, 8);

      // test ':'
      run_test(8'b00111010, 3'b000, 5'b00000, 9);
      run_test(8'b00111010, 3'b001, 5'b01100, 10);
      run_test(8'b00111010, 3'b010, 5'b01100, 11);
      run_test(8'b00111010, 3'b011, 5'b00000, 12);
      run_test(8'b00111010, 3'b100, 5'b01100, 13);
      run_test(8'b00111010, 3'b101, 5'b01100, 14);
      run_test(8'b00111010, 3'b110, 5'b00000, 15);
      run_test(8'b00111010, 3'b111, 5'b00000, 16);
       
      $display("Done.");
      $finish;
  end

endmodule
