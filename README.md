# Fall 2026 E155 Final Project: Oscilloscope
**Authors:** Isabella Vera and Esteban Gonzalez, December 2026
A digital oscilloscope built for the microPs Final Project. The STM32 MCU samples the input signal using it's built in ADC peripheral, aligns signal frames to the trigger level, and works out the signal measurements (min & max voltage and frequency). It sends each frame to the iCE40 UltraPlus FPGA over SPI, and the FPGA draws the waveform, gridlines, trigger level and a text readout on a standard VGA monitor.

---

## Features
- Functioning trigger controlled by a potentiometer
- Signal scaling implemented with an analog circuit front end
- 640 × 480 VGA output 
- Yellow waveform trace, magenta trigger-level line
- Accurate signal measurements displayed on the display

---

## System overview

```
              SPI (mode 0, ~1 MHz)                     VGA
  ┌───────┐   SCK, CS, MOSI  ──────────►  ┌─────────┐  ──────►  ┌─────────┐
  │  MCU  │                               │  FPGA   │  HSYNC,   │ Monitor │
  │       │   MISO = ready   ◄──────────  │ iCE40UP │  VSYNC,   │         │
  └───────┘                               └─────────┘  R, G, B  └─────────┘
```
