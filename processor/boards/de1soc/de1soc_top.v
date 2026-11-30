`timescale 1ns / 1ps
// ---------------------------------------------------------------------------
// Retro RISC Machine — envoltorio de placa para la Terasic DE1-SoC
// (Cyclone V 5CSEMA5F31C6).
//
// Solo adapta pines y relojes: toda la máquina está en ../top.v, con los mismos
// parámetros que usa el simulador Verilator.
//
//   CLOCK_50 ──/2──▶ clk25 ──▶ SoC ──▶ hsync/vsync/rgb444 ──▶ ADV7123 ──▶ VGA
//
// Reloj: el barrido VGA 640x480@60 pide 25.175 MHz. Aquí se genera 25.000 MHz
// dividiendo CLOCK_50 entre 2 con un biestable, sin PLL: el error es del 0.7%,
// dentro de la tolerancia de cualquier monitor VGA, y evita tener que generar
// IP de Quartus para poder compilar el proyecto tal cual. Si prefieres exactitud
// puedes sustituir clk25 por la salida de un ALTPLL a 25.175 MHz sin tocar nada
// más (el SoC solo necesita que su reloj sea el pixel clock, VGA_DIV=1).
//
// Color: el SoC produce RGB444 y el DAC de la placa toma 8 bits por canal, así
// que cada nibble se replica ({n,n}) para estirarlo a 0..255 conservando el
// blanco (0xF -> 0xFF).
// ---------------------------------------------------------------------------
module de1soc_top (
    input  wire        CLOCK_50,

    input  wire [3:0]  KEY,        // pulsadores, activos en BAJO
    input  wire [9:0]  SW,         // sin usar por ahora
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
    // Reloj de píxel: 50 MHz / 2 = 25 MHz. Todo el SoC vive en este dominio.
    // ----------------------------------------------------------------------
    reg clk25 = 1'b0;
    always @(posedge CLOCK_50)
        clk25 <= ~clk25;

    // ----------------------------------------------------------------------
    // Reset: KEY[0] (activo en bajo) sincronizado, más un reset de arranque de
    // 256 ciclos para que las memorias y la FSM de la GPU partan limpias.
    // ----------------------------------------------------------------------
    reg [1:0] key0_sync = 2'b00;
    reg [7:0] por       = 8'hFF;

    always @(posedge clk25) begin
        key0_sync <= {key0_sync[0], ~KEY[0]};
        if (por != 8'd0) por <= por - 8'd1;
    end

    wire reset = key0_sync[1] | (por != 8'd0);

    // ----------------------------------------------------------------------
    // El SoC
    // ----------------------------------------------------------------------
    wire        hsync;
    wire        vsync;
    wire        video_on;
    wire [11:0] rgb;

    top #(
        .SCREEN_W   (320),
        .SCREEN_H   (240),
        .PIX_SCALE  (2),        // 320x240 -> barrido 640x480
        .IMEM_WORDS (4096),
        .DMEM_WORDS (1024),
        .FIFO_DEPTH (64),
        .VGA_DIV    (1),        // el reloj del sistema YA es el pixel clock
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
    // Salida al DAC de vídeo
    // ----------------------------------------------------------------------
    wire [3:0] r4 = rgb[11:8];
    wire [3:0] g4 = rgb[7:4];
    wire [3:0] b4 = rgb[3:0];

    assign VGA_R = {r4, r4};
    assign VGA_G = {g4, g4};
    assign VGA_B = {b4, b4};

    assign VGA_HS      = hsync;
    assign VGA_VS      = vsync;
    assign VGA_BLANK_N = video_on;      // el DAC pone negro cuando está en bajo
    assign VGA_SYNC_N  = 1'b0;          // sync-on-green desactivado

    // Reloj del DAC invertido: así su flanco de muestreo cae en mitad del píxel
    // en lugar de justo sobre la transición de los datos.
    assign VGA_CLK = ~clk25;

    // ----------------------------------------------------------------------
    // LEDs de diagnóstico para el bring-up:
    //   LEDR[7:0] = contador de frames  -> si parpadean, el barrido VGA corre
    //   LEDR[8]   = reset activo
    //   LEDR[9]   = zona visible (queda encendido a media luz si hay vídeo)
    // ----------------------------------------------------------------------
    reg [7:0] frames = 8'd0;
    reg       vsync_d = 1'b1;

    always @(posedge clk25) begin
        vsync_d <= vsync;
        if (vsync_d && !vsync) frames <= frames + 8'd1;   // flanco de bajada = frame nuevo
    end

    assign LEDR = {video_on, reset, frames};

endmodule
