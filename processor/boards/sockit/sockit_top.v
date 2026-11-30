`timescale 1ns / 1ps
// ---------------------------------------------------------------------------
// Retro RISC Machine — envoltorio de placa para la Arrow SoCKit
// (Cyclone V SX 5CSXFC6D6F31).
//
// Solo adapta pines y relojes: toda la máquina está en ../../top.v, con los
// mismos parámetros que usa el simulador Verilator y la DE1-SoC. Compáralo con
// ../de1soc/de1soc_top.v: la lógica es idéntica, cambian los nombres de los
// pines y el número de LEDs/interruptores.
//
//   OSC_50_B3B ──/2──▶ clk25 ──▶ SoC ──▶ hsync/vsync/rgb444 ──▶ ADV7123 ──▶ VGA
//
// Los nombres de los puertos son los del manual de usuario de la SoCKit
// (OSC_50_B3B, LED, VGA_BLANK_n, ...), para que se puedan buscar tal cual en
// sus tablas de pines.
//
// Reloj: el barrido VGA 640x480@60 pide 25.175 MHz. Aquí se generan 25.000 MHz
// dividiendo el oscilador de 50 MHz entre 2 con un biestable, sin PLL: el error
// es del 0.7%, dentro de la tolerancia de cualquier monitor VGA, y evita tener
// que generar IP de Quartus para compilar el proyecto tal cual.
//
// Color: el SoC produce RGB444 y el DAC de la placa toma 8 bits por canal, así
// que cada nibble se replica ({n,n}) para estirarlo a 0..255 conservando el
// blanco (0xF -> 0xFF).
// ---------------------------------------------------------------------------
module sockit_top (
    input  wire        OSC_50_B3B,  // oscilador de 50 MHz (banco 3B)

    input  wire [3:0]  KEY,         // pulsadores, activos en BAJO (con antirrebote)
    input  wire [3:0]  SW,          // interruptores, sin usar por ahora
    output wire [3:0]  LED,         // LEDs, activos en ALTO

    // VGA (DAC ADV7123)
    output wire [7:0]  VGA_R,
    output wire [7:0]  VGA_G,
    output wire [7:0]  VGA_B,
    output wire        VGA_HS,
    output wire        VGA_VS,
    output wire        VGA_BLANK_n,
    output wire        VGA_SYNC_n,
    output wire        VGA_CLK
);

    // ----------------------------------------------------------------------
    // Reloj de píxel: 50 MHz / 2 = 25 MHz. Todo el SoC vive en este dominio.
    // ----------------------------------------------------------------------
    reg clk25 = 1'b0;
    always @(posedge OSC_50_B3B)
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
    // El SoC — mismos parámetros que la DE1-SoC y que el simulador.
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
    assign VGA_BLANK_n = video_on;      // el DAC pone negro cuando está en bajo
    assign VGA_SYNC_n  = 1'b0;          // sync-on-green desactivado

    // Reloj del DAC invertido: así su flanco de muestreo cae en mitad del píxel
    // en lugar de justo sobre la transición de los datos.
    assign VGA_CLK = ~clk25;

    // ----------------------------------------------------------------------
    // LEDs de diagnóstico para el bring-up (la SoCKit solo tiene 4):
    //   LED[0] = parpadea ~1 vez/s  -> el barrido VGA está corriendo
    //   LED[1] = reset activo
    //   LED[2] = zona visible (queda encendido a media luz si hay vídeo)
    //   LED[3] = parpadea a la mitad de ritmo que LED[0]
    // Si LED[0] parpadea pero el monitor está en negro, el problema está en el
    // cable/monitor o en el programa, no en el barrido.
    // ----------------------------------------------------------------------
    reg [6:0] frames = 7'd0;
    reg       vsync_d = 1'b1;

    always @(posedge clk25) begin
        vsync_d <= vsync;
        if (vsync_d && !vsync) frames <= frames + 7'd1;   // flanco de bajada = frame nuevo
    end

    assign LED = {frames[6], video_on, reset, frames[5]};

endmodule
