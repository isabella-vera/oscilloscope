// Isabella Vera and Esteban Gonzalez
// November 2026
// ivera@g.hmc.edu
// estgonzalez@g.hmc.edu

// Reads frame out of the buffer, saves the header, unpacks the samples

`timescale 1ns/1ps

module unpacker #(
  parameter int N_HEADER  = 6,
  parameter int N_SAMPLES = 640
)(
  input  logic        clk,
  input  logic        reset,
  input  logic        start,          // pulse: begin loading (use frame_start)

  // ping-pong buffer read side
  input  logic [15:0] rd_data,
  output logic [13:0] rd_addr,

  // header values
  output logic [15:0] trig, vmax, vmin, freq, hscale, trow,

  // sample RAM write port
  output logic        samp_we,
  output logic [9:0]  samp_waddr,
  output logic [8:0]  samp_wdata,

  output logic        done            // pulse: header + samples all loaded
);

  typedef enum logic [1:0] {WAIT, REQ, GRAB, DONE} state_t;
  state_t state;

  logic [8:0]  word_idx;   // 0..364
  logic [23:0] bitbuf;     // unconsumed bits live in the low bitcnt bits
  logic [4:0]  bitcnt;     // 0..24

  assign rd_addr = {5'b0, word_idx}; // addresses are 14 bits 

  // get the oldest 9 unconsumed bits
  logic [23:0] shifted;
  assign shifted = bitbuf >> (bitcnt - 5'd9); // shift

  always_ff @(posedge clk) begin
    samp_we <= 0;
    done    <= 0;

    if (reset) begin
      state <= WAIT;
    end else begin
      case (state)
        WAIT: if (start) begin
          word_idx   <= 0;
          samp_waddr <= 0;
          bitcnt     <= 0;
          state      <= REQ;
        end

        REQ: state <= GRAB;              // address is on rd_addr this cycle

        GRAB: begin
          if (word_idx < N_HEADER) begin
            case (word_idx)
              0: trig    <= rd_data;
              1: vmax    <= rd_data;
              2: vmin    <= rd_data;
              3: freq    <= rd_data;
              4: hscale  <= rd_data;
              5: trow    <= rd_data;
              default: ;
            endcase
            word_idx <= word_idx + 1;
            state    <= REQ;
          end else begin
            // bitcnt <= 8 here, so all leftover bits are in bitbuf[7:0]
            bitbuf <= {bitbuf[7:0], rd_data};
            bitcnt <= bitcnt + 5'd16;
            state  <= DONE;
          end
        end

        DONE: begin
          if (bitcnt >= 5'd9) begin       // a full sample is available
            samp_wdata <= shifted[8:0];
            samp_we    <= 1;
            bitcnt     <= bitcnt - 5'd9;
          end else begin                  // need another word
            word_idx <= word_idx + 1;
            state    <= REQ;
          end
        end
      endcase

      // the RAM writes at samp_waddr in the cycle samp_we is high,
      // so advance the address afterwards
      if (samp_we) begin
        samp_waddr <= samp_waddr + 1;
        if (samp_waddr == N_SAMPLES - 1) begin
          done  <= 1;
          state <= WAIT;
        end
      end
    end
  end
endmodule
