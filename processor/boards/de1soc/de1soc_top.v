`timescale 1ns / 1ps
// ---------------------------------------------------------------------------
// Retro RISC Machine — board wrapper for the Terasic DE1-SoC
// (Cyclone V 5CSEMA5F31C6).
//
// It only adapts pins and clocks: the whole machine is in ../../top.v, with the
// same parameters the Verilator simulator uses.
//
//   CLOCK_50 ──/2──▶ clk25 ──▶ SoC ──▶ hsync/vsync/rgb444 ──▶ ADV7123 ──▶ VGA
//
// Clock: the 640x480@60 VGA scan asks for 25.175 MHz. Here 25.000 MHz are made
// by dividing CLOCK_50 by 2 with a flip-flop, no PLL: the error is 0.7%,
// within any VGA monitor's tolerance, and it avoids having to generate
// Quartus IP to compile the project as is. If you want exactness you can
// replace clk25 with the output of an ALTPLL at 25.175 MHz without touching
// anything else (the SoC only needs its clock to be the pixel clock, VGA_DIV=1).
//
// Color: the SoC produces RGB444 and the board's DAC takes 8 bits per channel,
// so each nibble is replicated ({n,n}) to stretch it to 0..255 while keeping
// white white (0xF -> 0xFF).
// ---------------------------------------------------------------------------
module de1soc_top (
    input  wire        CLOCK_50,

    input  wire [3:0]  KEY,        // push-buttons, active LOW
    input  wire [9:0]  SW,         // unused for now
    output wire [9:0]  LEDR,

    // VGA (DAC ADV7123)
    output wire [7:0]  VGA_R,
    output wire [7:0]  VGA_G,
    output wire [7:0]  VGA_B,
    output wire        VGA_HS,
    output wire        VGA_VS,
    output wire        VGA_BLANK_N,
    output wire        VGA_SYNC_N,
    output wire        VGA_CLK
);

    // ----------------------------------------------------------------------
    // Pixel clock: 50 MHz / 2 = 25 MHz. The whole SoC lives in this domain.
    // ----------------------------------------------------------------------
    reg clk25 = 1'b0;
    always @(posedge CLOCK_50)
        clk25 <= ~clk25;

    // ----------------------------------------------------------------------
    // Reset: KEY[0] (active low) synchronized, plus a 256-cycle power-on reset
    // so the memories and the GPU FSM start clean.
    // ----------------------------------------------------------------------
    reg [1:0] key0_sync = 2'b00;
    reg [7:0] por       = 8'hFF;

    always @(posedge clk25) begin
        key0_sync <= {key0_sync[0], ~KEY[0]};
        if (por != 8'd0) por <= por - 8'd1;
    end

    wire reset = key0_sync[1] | (por != 8'd0);

    // ----------------------------------------------------------------------
    // The SoC
    // ----------------------------------------------------------------------
    wire        hsync;
    wire        vsync;
    wire        video_on;
    wire [11:0] rgb;

    top #(
        .SCREEN_W   (320),
        .SCREEN_H   (240),
        .PIX_SCALE  (2),        // 320x240 -> 640x480 scan
        .IMEM_WORDS (4096),
        .DMEM_WORDS (1024),
        .FIFO_DEPTH (64),
        .VGA_DIV    (1),        // the system clock ALREADY is the pixel clock
        .PROG_FILE  ("memfile.dat")
    ) soc (
        .clk      (clk25),
        .reset    (reset),
        .hsync    (hsync),
        .vsync    (vsync),
        .video_on (video_on),
        .rgb      (rgb)
    );

    // ----------------------------------------------------------------------
    // Output to the video DAC
    // ----------------------------------------------------------------------
    wire [3:0] r4 = rgb[11:8];
    wire [3:0] g4 = rgb[7:4];
    wire [3:0] b4 = rgb[3:0];

    assign VGA_R = {r4, r4};
    assign VGA_G = {g4, g4};
    assign VGA_B = {b4, b4};

    assign VGA_HS      = hsync;
    assign VGA_VS      = vsync;
    assign VGA_BLANK_N = video_on;      // the DAC outputs black while this is low
    assign VGA_SYNC_N  = 1'b0;          // sync-on-green disabled

    // Inverted DAC clock: this way its sampling edge falls in the middle of the
    // pixel instead of right on the data transition.
    assign VGA_CLK = ~clk25;

    // ----------------------------------------------------------------------
    // Diagnostic LEDs for bring-up:
    //   LEDR[7:0] = frame counter  -> if they blink, the VGA scan is running
    //   LEDR[8]   = reset active
    //   LEDR[9]   = visible area (stays on at half brightness if there's video)
    // ----------------------------------------------------------------------
    reg [7:0] frames = 8'd0;
    reg       vsync_d = 1'b1;

    always @(posedge clk25) begin
        vsync_d <= vsync;
        if (vsync_d && !vsync) frames <= frames + 8'd1;   // falling edge = new frame
    end

    assign LEDR = {video_on, reset, frames};

endmodule
