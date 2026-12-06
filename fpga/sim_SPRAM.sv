// // Isabella Vera and Esteban Gonzalez
// // November 2026
// // ivera@g.hmc.edu
// // estgonzalez@g.hmc.edu

// // FOR SIMULATION ONLY
// // Model of SPRAM IP for simulation
// // workaround error: Unknown module type: SB_SPRAM256KA

// module SP256K(
//   input  logic [15:0] DI,
//   input  logic [13:0] AD,
//   input  logic [3:0]  MASKWE,
//   input  logic        WE, CS, CK, STDBY, SLEEP, PWROFF_N,
//   output logic [15:0] DO
// );
//   logic [15:0] mem [0:16383];

//   always_ff @(posedge CK)
//     if (CS && !STDBY && !SLEEP && PWROFF_N) begin
//       if (WE) begin
//         for (int i = 0; i < 4; i++)
//           if (MASKWE[i]) mem[AD][4*i +: 4] <= DI[4*i +: 4];
//       end
//       else DO <= mem[AD];
//     end
// endmodule