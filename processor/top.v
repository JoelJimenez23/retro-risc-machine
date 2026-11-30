`timescale 1ns / 1ps
// ---------------------------------------------------------------------------
// Retro RISC Machine — SoC (CPU RV32I/M + FIFO + GPU + VRAM + VGA).
//
// Parametrizado para poder sintetizarse en FPGA pequeña. La configuración por
// defecto es la de la DE1-SoC (Cyclone V 5CSEMA5F31C6, 397 M10K = 3.97 Mbit):
//
//   VRAM   320x240x12 = 921,600 b  ->  ~90 M10K
//   imem     4096x32  = 131,072 b  ->  ~13 M10K
//   dmem     1024x32  =  32,768 b  ->  MLAB
//   FIFO       64x64  =   4,096 b  ->   1 M10K
//                                      ~104 M10K (26%)
//
// El framebuffer es de SCREEN_W x SCREEN_H y se escala por PIX_SCALE al
// barrido VGA (320x240 x2 = 640x480@60), así que el monitor siempre ve una
// señal VGA estándar. El simulador Verilator usa exactamente estos mismos
// parámetros: lo que se ve en la ventana SDL es lo que sale por el DAC.
// ---------------------------------------------------------------------------
module top #(
	parameter integer SCREEN_W   = 320,          // ancho del framebuffer
	parameter integer SCREEN_H   = 240,          // alto del framebuffer
	parameter integer PIX_SCALE  = 2,            // 1 px de VRAM = PIX_SCALE^2 px de VGA
	parameter integer IMEM_WORDS = 4096,         // memoria de instrucciones (palabras)
	parameter integer DMEM_WORDS = 1024,         // memoria de datos (palabras)
	parameter integer FIFO_DEPTH = 64,           // comandos de GPU en vuelo
	parameter integer VGA_DIV    = 1,            // clk / VGA_DIV = pixel clock (25 MHz)
	parameter PROG_FILE = "memfile.dat"          // imagen del programa (solo simulación)
)(
	input  wire        clk,        // reloj del sistema = pixel clock * VGA_DIV
	input  wire        reset,      // reset síncrono/asíncrono, activo en alto
	output wire        hsync,
	output wire        vsync,
	output wire        video_on,   // zona visible (-> VGA_BLANK_N en la DE1-SoC)
	output wire [11:0] rgb
	);

	// risc , imem , dmem
	wire [31:0] WriteData;
	wire [31:0] DataAdr;
	wire MemWrite;
	wire [31:0] ReadData;
	wire [31:0] PC;
	wire [31:0] PCNext;
	wire [31:0] Instr;
	wire g_MemWrite;
	wire stall;

	// fifo , gpu
	wire w_fifo_full;
	wire w_gpu_read_en;
	wire [63:0] w_gpu_instruction;
	wire w_fifo_empty;

  // gpu , vram
  wire [31:0] w_gpu_vram_addr;
  wire [31:0] w_gpu_vram_data;
  wire w_gpu_vram_we;

  // vram , vga
  wire w_video_on;
  wire w_hsync;
  wire w_vsync;
  wire [9:0] w_pixel_x;
  wire [9:0] w_pixel_y;

  wire [11:0] w_rgb_from_vram;

  wire is_video_cmd = g_MemWrite;
  wire [63:0] g_instr;
  wire fifo_wr_en = is_video_cmd && !w_fifo_full;

  // La CPU se congela mientras la FIFO esté llena: antes el comando `color` se
  // perdía en silencio (fifo_wr_en ya venía con `&& !full`). Con el stall la
  // instrucción se reintenta el ciclo siguiente y no se pierde ningún dibujo,
  // que es lo que permite bajar la FIFO de 16384 a 64 entradas.
  wire ext_stall = is_video_cmd && w_fifo_full;

	risc risc(
		.clk(clk),
		.reset(reset),
		.ext_stall(ext_stall),
		.stall(stall),
		.PC(PC),
		.PCNext(PCNext),
		.Instr(Instr),
		.MemWrite(MemWrite),
		.g_MemWrite(g_MemWrite),
		.ALUResult(DataAdr),
		.WriteData(WriteData),
		.ReadData(ReadData),
		.g_instr(g_instr)
	);

	// Fetch síncrono: la M10K de la FPGA no tiene lectura asíncrona, así que se
	// direcciona con PCNext y se lee en el flanco. `Instr` queda válido en el
	// mismo ciclo en que PC toma ese valor, o sea que la CPU sigue siendo
	// monociclo (no hay etapa de pipeline nueva). Durante el reset se lee la
	// posición 0 para que PC=0 e Instr=RAM[0] arranquen coherentes.
	wire [31:0] imem_addr = reset ? 32'd0 : PCNext;
	wire        imem_en   = reset | ~stall;

	imem #(
		.WORDS(IMEM_WORDS),
		.PROG_FILE(PROG_FILE)
	) imem (
		.clk(clk),
		.en(imem_en),
		.a(imem_addr),
		.rd(Instr)
	);

	// --- Memoria de datos + periférico de video mapeado en memoria ---
	// Una lectura (lw) de la dirección 0x00010000 devuelve el bit de vsync del
	// VGA en el bit 0; cualquier otra dirección va a la RAM de datos normal.
	// Así la CPU puede "esperar el frame" (ver wait_vsync en el compilador).
	wire [31:0] dmem_rd;
	wire        sel_vsync = (DataAdr == 32'h0001_0000);

	dmem #(.WORDS(DMEM_WORDS)) dmem(
		.clk(clk),
		.we(MemWrite & ~sel_vsync),   // no escribir la RAM en accesos al periférico
		.a(DataAdr),
		.wd(WriteData),
		.rd(dmem_rd)
	);

	assign ReadData = sel_vsync ? {31'b0, w_vsync} : dmem_rd;

  instruction_fifo #(.DEPTH(FIFO_DEPTH)) my_fifo (
    .clk(clk),
    .reset(reset),
    .wr_en(fifo_wr_en),
    .din(g_instr),
    .full(w_fifo_full),
    .rd_en(w_gpu_read_en),
    .dout(w_gpu_instruction),
    .empty(w_fifo_empty)
  );

  gpu #(
    .SCREEN_W(SCREEN_W),
    .SCREEN_H(SCREEN_H)
  ) my_gpu(
    .clk(clk),
    .reset(reset),
    .cmd_in(w_gpu_instruction),
    .fifo_empty(w_fifo_empty),
    .fifo_rd_en(w_gpu_read_en),
    .vram_addr_out(w_gpu_vram_addr),
    .vram_data_out(w_gpu_vram_data),
    .vram_we_out(w_gpu_vram_we),
    .busy()
  );

  vga_memory_interface #(
    .SCREEN_W(SCREEN_W),
    .SCREEN_H(SCREEN_H),
    .PIX_SCALE(PIX_SCALE)
  ) my_vram(
    .clk(clk),
    .reset(reset),
    .vram_addr(w_gpu_vram_addr),
    .vram_data(w_gpu_vram_data),
    .vram_we(w_gpu_vram_we),
    .pixel_x(w_pixel_x),
    .pixel_y(w_pixel_y),
    .video_on(w_video_on),
    .rgb_out(w_rgb_from_vram)
  );

  vga_controller #(
    .HD(SCREEN_W * PIX_SCALE),
    .VD(SCREEN_H * PIX_SCALE),
    .CLK_DIV(VGA_DIV)
  ) my_vga(
    .clk(clk),
    .reset(reset),
    .video_on(w_video_on),
    .hsync(w_hsync),
    .vsync(w_vsync),
    .p_tick(),
    .x(w_pixel_x),
    .y(w_pixel_y)
  );

  // La lectura de la VRAM está registrada (obligatorio para que Quartus infiera
  // M10K), así que el color sale un ciclo después de sus coordenadas. Se retrasa
  // igual hsync/vsync/video_on para que el DAC reciba todo alineado.
  reg r_hsync, r_vsync, r_video_on;
  always @(posedge clk or posedge reset) begin
    if (reset) begin
      r_hsync    <= 1'b1;   // syncs activos en bajo: en reposo valen 1
      r_vsync    <= 1'b1;
      r_video_on <= 1'b0;
    end else begin
      r_hsync    <= w_hsync;
      r_vsync    <= w_vsync;
      r_video_on <= w_video_on;
    end
  end

  assign hsync    = r_hsync;
  assign vsync    = r_vsync;
  assign video_on = r_video_on;
  assign rgb      = w_rgb_from_vram;

endmodule

module risc(
	clk,
	reset,
	ext_stall,
	stall,
	PC,
	PCNext,
	Instr,
	MemWrite,
	g_MemWrite,
	ALUResult,
	WriteData,
	ReadData,
	g_instr
);

	input wire clk;
	input wire reset;
	input wire ext_stall;          // el SoC pide congelar (FIFO de GPU llena)
	output wire stall;             // congelado por cualquier motivo
	output wire [31:0] PC;
	output wire [31:0] PCNext;     // dirección de fetch para la imem síncrona
	input wire [31:0] Instr;
	output wire MemWrite;
	output wire g_MemWrite;
	output wire [31:0] ALUResult;
	output wire [31:0] WriteData;
	input wire [31:0] ReadData;
    output wire [63:0] g_instr;

	wire MemWriteRaw;
	wire mstall;                   // mul/div multiciclo en curso

	// Un stall congela PC, la escritura del banco de registros y la de dmem.
	// `g_MemWrite` sale SIN puerta porque el SoC lo necesita para decidir el
	// propio ext_stall (y para escribir la FIFO cuando no está llena).
	assign stall    = mstall | ext_stall;
	assign MemWrite = MemWriteRaw & ~stall;

	wire Zero;
	wire [1:0] ResultSrc;
	wire [2:0] ALUControl;
	wire [2:0] ImmSrc;
	wire RegWrite;
	wire Up;
	wire Sub;
    wire PCSrc;
    wire ALUSrc;

	controller cl(
		.clk(clk),
		.reset(reset),
		.Funct7(Instr[31:25]),
		.Funct3(Instr[14:12]),
		.OPcode(Instr[6:0]),
		.PCSrc(PCSrc),
		.ResultSrc(ResultSrc),
		.MemWrite(MemWriteRaw),
		.g_MemWrite(g_MemWrite),
		.ALUControl(ALUControl),
		.ALUSrc(ALUSrc),
		.ImmSrc(ImmSrc),
		.RegWrite(RegWrite),
		.Zero(Zero),
		.Up(Up),
		.Sub(Sub)
	);


	datapath dp(
		.clk(clk),
		.reset(reset),
		.stall(stall),
		.mstall(mstall),
		.PC(PC),
		.PCNext(PCNext),
		.Instr(Instr),
		.PCSrc(PCSrc),
		.ResultSrc(ResultSrc),
		.ALUControl(ALUControl),
		.ALUSrc(ALUSrc),
		.ImmSrc(ImmSrc),
		.RegWrite(RegWrite),
		.ALUResult(ALUResult),
		.WriteData(WriteData),
		.ReadData(ReadData),
		.Zero(Zero),
		.Up(Up),
		.Sub(Sub),
		.g_instr(g_instr)
	);

endmodule


module controller(
	clk,
	reset,
	Funct7,
	Funct3,
	OPcode,
	PCSrc,
	ResultSrc,
	MemWrite,
	g_MemWrite,
	ALUControl,
	ALUSrc,
	ImmSrc,
	RegWrite,
	Up,
	Zero,
	Sub
);

	input wire clk;
	input wire reset;
	input wire [6:0] Funct7;
	input wire [2:0] Funct3;
	input wire [6:0] OPcode;
	input wire Zero;

	output wire PCSrc;
	output wire [1:0] ResultSrc;
	output wire MemWrite;
	output wire g_MemWrite;
	output reg [2:0] ALUControl;
	output wire ALUSrc;
	output wire [2:0] ImmSrc;
	output wire RegWrite;
	output wire Up;
	output wire Sub;

	wire Branch;
	wire [1:0] ALUOp;
	wire Jump;
	reg [11:0] controls;
	reg gpu_instr;

	always @(*) begin
		casex (OPcode)
			7'b0000011 : begin
				controls = 12'b100010010000; //lw
				gpu_instr = 0;
			end
			7'b0100011 : begin
				controls = 12'b000111xx0000; //sw
				gpu_instr = 0;
			end
			7'b0110011 : begin
				controls = 12'b1xxx00000100; //r-type
				gpu_instr = 0;
			end
			7'b1100011 : begin
				controls = 12'b001000xx1010; //b-type
				gpu_instr = 0;
			end
			7'b0010011 : begin
				controls = 12'b100010000100; //i-type
				gpu_instr = 0;
			end
			7'b1101111 : begin
				controls = 12'b1100x0100xx1; //j-type
				gpu_instr = 0;
			end
			7'b0110111 : begin
				controls = 12'b101110000xx0; //u-type
				gpu_instr = 0;
			end
			7'b0000111 : begin
			    controls = 12'b000000000000;
			    gpu_instr = 1;
			end
			// Opcode desconocido -> NOP explícito. Antes era 12'bxxxx…, que en
			// simulación no molesta pero en la FPGA deja que la síntesis elija
			// RegWrite/MemWrite y una palabra basura podría escribir memoria.
			default : begin
				controls = 12'b000000000000;
				gpu_instr = 0;
			end
		endcase
	end

	assign {RegWrite,ImmSrc,ALUSrc,MemWrite,ResultSrc,Branch,ALUOp,Jump} = controls;
	// `lui`: decodificado desde el opcode, no desde ImmSrc. La versión anterior
	// usaba `===`, que no es sintetizable (era necesario porque algunas filas de
	// `controls` dejan ImmSrc en x).
	assign Up = (OPcode == 7'b0110111);
    assign g_MemWrite = gpu_instr;

	always @(*) begin
		casex (ALUOp)
			2'b00 : begin
				ALUControl = 3'b000;
			end
			2'b01 : begin
				ALUControl = 3'b000; // branch compare: rs1 - rs2 (Sub forced below)
			end
			2'b10 : begin
				casex (Funct3)
					3'b000 : begin
						ALUControl = 3'b000; //add & sub
					end
					3'b001 : begin //sll
						ALUControl = 3'b001;
					end
					3'b010 : begin //slt
						ALUControl = 3'b010;
					end
					3'b011 : begin //sltu
						ALUControl = 3'b011;
					end
					3'b100 : begin //xor
						ALUControl = 3'b100;
					end
					3'b101 : begin //srl
						ALUControl = 3'b101;
					end
					3'b110 : begin //or
						ALUControl = 3'b110;
					end
					3'b111 : begin //and
						ALUControl = 3'b111;
					end
					default : begin
						ALUControl = 3'b000;
					end
				endcase
			end
			default : begin
				ALUControl = 3'b000;
			end
		endcase
	end

	// Subtract for R-type sub, and for every branch so the Zero flag reflects
	// (rs1 - rs2) == 0.
	assign Sub = ((Funct3 == 3'b000 && OPcode[5] && Funct7[5]) ||
	              (OPcode == 7'b1100011)) ? 1 : 0;

	// Branch taken: Funct3-aware so beq (==) and bne (!=) both work.
	wire BranchTaken = Branch & ((Funct3 == 3'b000 &  Zero) |   // beq
	                             (Funct3 == 3'b001 & ~Zero));    // bne
	assign PCSrc = (BranchTaken || Jump);

endmodule


module datapath(
	clk,
	reset,
	stall,
	mstall,
	PC,
	PCNext,
	Instr,
	PCSrc,
	ResultSrc,
	ALUControl,
	ALUSrc,
	ImmSrc,
	RegWrite,
	ALUResult,
	WriteData,
	ReadData,
	Zero,
	Up,
	Sub,
	g_instr
);

	input wire clk;
	input wire reset;
	input wire stall;
	output wire mstall;
	output wire [31:0] PC;
	output wire [31:0] PCNext;
	input wire [31:0] Instr;
	input wire PCSrc;
	input wire [1:0] ResultSrc;
	input wire [2:0] ALUControl;
	input wire ALUSrc;
	input wire [2:0] ImmSrc;
	input wire RegWrite;
	output wire [31:0] ALUResult;
	output wire [31:0] WriteData;
	input wire [31:0] ReadData;
	output wire Zero;
	input wire Up;
	input wire Sub;
	output reg [63:0] g_instr;

	wire [31:0] PCPlus4;
	wire [31:0] PCTarget;
	wire [31:0] Result;
	wire [31:0] preSrcA;
	wire [31:0] SrcA;
	wire [31:0] preSrcB;
	wire [31:0] ImmExt;
	wire [31:0] SrcB;
	
	wire [31:0] g_x;
	wire [31:0] g_y;
	wire [31:0] g_w;
	wire [31:0] g_h;
  wire [31:0] g_c;
    
	mux #(32) pcmux(
		.d0(PCPlus4),
		.d1(PCTarget),
		.s(PCSrc),
		.y(PCNext)
	);


	flopr #(32) pcreg(
		.clk(clk),
		.reset(reset),
		.en(~stall),
		.d(PCNext),
		.q(PC)
	);


	adder #(32) adder_pcplus(
		.a(PC),
		.b(32'b100),
		.y(PCPlus4)
	);


	regfile rf(
		.clk(clk),
		.reset(reset),
		.we3(RegWrite & ~stall),   // el resultado solo se commitea al salir del stall
		.ra1(Instr[19:15]),
		.ra2(Instr[24:20]),
		.ra3(Instr[11:7]),
		.ga1(Instr[11:7]),
		.ga2(Instr[16:12]),
		.ga3(Instr[21:17]),
		.ga4(Instr[26:22]),
		.ga5(Instr[31:27]),
		.gd1(g_x),
		.gd2(g_y),
		.gd3(g_w),
		.gd4(g_h),
		.gd5(g_c),
		.wd3(Result),
		.rd1(preSrcA),
		.rd2(preSrcB)
	);

	assign WriteData = preSrcB;
    // 64-bit GPU command: full 640x480 coordinates + 12-bit color.
    //   x[9:0] y[18:10] w[28:19] h[38:29] c[50:39]
    always @(*) begin
        g_instr = { g_c[11:0], g_h[9:0], g_w[9:0], g_y[8:0], g_x[9:0] };
    end
    
	extend ex(
		.Instr(Instr),
		.ImmSrc(ImmSrc),
		.ExtImm(ImmExt)
	);


	mux #(32) SrcBmux(
		.d0(preSrcB),
		.d1(ImmExt),
		.s(ALUSrc),
		.y(SrcB)
	);

	mux #(32) UPmux(
		.d0(32'b0),
		.d1(preSrcA),
		.s(~Up),
		.y(SrcA)
	);

	// shift-right aritmético: funct3=101 y funct7[5]/imm[10] (Instr[30]) = 1
	wire Sra = (Instr[14:12] == 3'b101) && Instr[30];

	alu al(
		.preSrcA(SrcA),
		.preSrcB(SrcB),
		.ALUControl(ALUControl),
		.ALUResult(ALUResult),
		.Zero(Zero),
		.Sub(Sub),
		.Sra(Sra)
	);

	// --- Extensión RV32M (opcode 0110011, funct7 0000001) ---
	// Multiplicar y dividir en módulos SEPARADOS. funct3[2] separa los grupos:
	//   funct3 0..3 -> multiplier   ·   funct3 4..7 -> divider
	//
	// Ambos son MULTICICLO y congelan la CPU con `mstall`: el divisor
	// combinacional anterior (a/b en una sola pasada) hundía el Fmax a un dígito
	// de MHz en la FPGA, y el multiplicador combinacional colgaba un DSP de 66
	// bits en el camino crítico. mul cuesta 1 ciclo extra, div 33.
	wire is_mext = (Instr[6:0] == 7'b0110011) && (Instr[31:25] == 7'b0000001);
	wire is_mul  = is_mext && ~Instr[14];
	wire is_div  = is_mext &&  Instr[14];
	wire [31:0] MulResult;
	wire [31:0] DivResult;
	wire mul_busy;
	wire div_busy;

	assign mstall = mul_busy | div_busy;

	multiplier mul_unit(
		.clk(clk), .reset(reset), .start(is_mul),
		.a(preSrcA), .b(preSrcB), .funct3(Instr[14:12]),
		.result(MulResult), .busy(mul_busy)
	);
	divider div_unit(
		.clk(clk), .reset(reset), .start(is_div),
		.a(preSrcA), .b(preSrcB), .funct3(Instr[14:12]),
		.result(DivResult), .busy(div_busy)
	);

	// Resultado de ejecución: ALU normal, o mul, o div.
	wire [31:0] ExecResult = is_mul ? MulResult : (is_div ? DivResult : ALUResult);


	adder #(32) adder_pctarget(
		.a(PC),
		.b(ImmExt),
		.y(PCTarget)
	);


	mux3 #(32) Resultmux(
		.d0(ExecResult),
		.d1(ReadData),
		.d2(PCPlus4),
		.s(ResultSrc),
		.y(Result)
	);



endmodule


module adder (
	a,
	b,
	y
);
	parameter WIDTH = 8;
	input wire [WIDTH - 1:0] a;
	input wire [WIDTH - 1:0] b;
	output wire [WIDTH - 1:0] y;
	assign y = a + b;
endmodule


// ---------------------------------------------------------------------------
// RV32M — multiplicador (grupo MUL, funct3 0..3)
//   000 mul     -> 32 bits bajos
//   001 mulh    -> 32 altos, signed x signed
//   010 mulhsu  -> 32 altos, signed x unsigned
//   011 mulhu   -> 32 altos, unsigned x unsigned
// ---------------------------------------------------------------------------
// Un SOLO producto 33x33 con signo (antes eran tres de 64 bits: ss, uu y su),
// con el resultado registrado. Los bits de signo de cada operando salen de
// funct3, así que las cuatro variantes comparten el mismo DSP.
//
// Protocolo: `start` se mantiene alto mientras la instrucción esté en la CPU.
// busy=1 el primer ciclo (se captura el producto), busy=0 el segundo (result
// válido, la CPU commitea y avanza el PC).
module multiplier (
	input  wire        clk,
	input  wire        reset,
	input  wire        start,
	input  wire [31:0] a,
	input  wire [31:0] b,
	input  wire [2:0]  funct3,
	output wire [31:0] result,
	output wire        busy
);
	localparam IDLE = 1'b0, DONE = 1'b1;

	wire a_signed = (funct3 != 3'b011);                              // mulhu: a sin signo
	wire b_signed = (funct3 == 3'b000) || (funct3 == 3'b001);        // solo mul/mulh
	wire signed [32:0] sa = {a_signed & a[31], a};
	wire signed [32:0] sb = {b_signed & b[31], b};
	wire signed [65:0] p  = sa * sb;

	reg        state;
	reg [63:0] prod;
	reg [2:0]  f3;

	always @(posedge clk or posedge reset) begin
		if (reset) begin
			state <= IDLE;
			prod  <= 64'd0;
			f3    <= 3'd0;
		end else begin
			case (state)
				IDLE: if (start) begin
					prod  <= p[63:0];
					f3    <= funct3;
					state <= DONE;
				end
				DONE: state <= IDLE;
			endcase
		end
	end

	assign result = (f3 == 3'b000) ? prod[31:0] : prod[63:32];
	assign busy   = start && (state != DONE);
endmodule


// ---------------------------------------------------------------------------
// RV32M — divisor (grupo DIV/REM, funct3 4..7)
//   100 div   (signed)      101 divu (unsigned)
//   110 rem   (signed)      111 remu (unsigned)
// Casos especiales según la spec RISC-V: división por cero y overflow.
// ---------------------------------------------------------------------------
// Divisor SECUENCIAL de resta y desplazamiento: 32 iteraciones sobre las
// magnitudes, con corrección de signo al final. Sustituye al `a / b`
// combinacional, que en FPGA se expandía a 32 niveles encadenados de
// resta+mux y dejaba el camino crítico en cientos de nanosegundos.
//
// Mismo protocolo que el multiplicador: busy=1 mientras trabaja (la CPU queda
// congelada, así que a/b/funct3 se mantienen estables), busy=0 en el ciclo
// final con `result` válido. Coste: 33 ciclos por div/rem.
module divider (
	input  wire        clk,
	input  wire        reset,
	input  wire        start,
	input  wire [31:0] a,
	input  wire [31:0] b,
	input  wire [2:0]  funct3,
	output wire [31:0] result,
	output wire        busy
);
	localparam IDLE = 2'd0, RUN = 2'd1, DONE = 2'd2;

	// funct3: 100 div · 101 divu · 110 rem · 111 remu
	//   bit0 = 1 -> sin signo   ·   bit1 = 1 -> resto
	wire is_signed = ~funct3[0];
	wire sign_a = is_signed & a[31];
	wire sign_b = is_signed & b[31];
	wire [31:0] mag_a = sign_a ? (~a + 32'd1) : a;
	wire [31:0] mag_b = sign_b ? (~b + 32'd1) : b;

	reg [1:0]  state;
	reg [5:0]  iter;
	reg [31:0] quo, rem, den, num_orig;
	reg        neg_q, neg_r, by_zero, ovf;
	reg [2:0]  f3;

	// Iteración: entra el bit alto del dividendo por abajo del resto parcial.
	wire [31:0] rem_sh = {rem[30:0], quo[31]};
	wire        ge     = (rem_sh >= den);

	always @(posedge clk or posedge reset) begin
		if (reset) begin
			state <= IDLE; iter <= 6'd0;
			quo <= 32'd0; rem <= 32'd0; den <= 32'd0; num_orig <= 32'd0;
			neg_q <= 1'b0; neg_r <= 1'b0; by_zero <= 1'b0; ovf <= 1'b0;
			f3 <= 3'd0;
		end else begin
			case (state)
				IDLE: if (start) begin
					quo      <= mag_a;
					rem      <= 32'd0;
					den      <= mag_b;
					num_orig <= a;
					neg_q    <= sign_a ^ sign_b;
					neg_r    <= sign_a;
					by_zero  <= (b == 32'd0);
					ovf      <= is_signed && (a == 32'h8000_0000) && (b == 32'hFFFF_FFFF);
					f3       <= funct3;
					iter     <= 6'd0;
					state    <= RUN;
				end
				RUN: begin
					if (ge) begin
						rem <= rem_sh - den;
						quo <= {quo[30:0], 1'b1};
					end else begin
						rem <= rem_sh;
						quo <= {quo[30:0], 1'b0};
					end
					if (iter == 6'd31) state <= DONE;
					iter <= iter + 6'd1;
				end
				DONE: state <= IDLE;
				default: state <= IDLE;
			endcase
		end
	end

	wire [31:0] q_fix = neg_q ? (~quo + 32'd1) : quo;
	wire [31:0] r_fix = neg_r ? (~rem + 32'd1) : rem;

	// Casos especiales de la spec RISC-V (división por cero y overflow).
	assign result = by_zero ? (f3[1] ? num_orig     : 32'hFFFFFFFF)
	              : ovf     ? (f3[1] ? 32'd0        : 32'h80000000)
	              :           (f3[1] ? r_fix        : q_fix);
	assign busy   = start && (state != DONE);
endmodule


module alu(
    preSrcA,
    preSrcB,
    ALUControl,
    ALUResult,
    Zero,
    Sub,
    Sra
);
    input wire [31:0] preSrcA;
    input wire [31:0] preSrcB;
    input wire [2:0] ALUControl;
    output reg [31:0] ALUResult;
    output wire Zero;
    input wire Sub;
    input wire Sra;   // 1 => shift-right aritmético (sra/srai) en vez de srl

    wire [31:0] condinvb;
    wire [31:0] sum; // Ya no necesitas 33 bits si no usas el carry out
    wire [31:0] SrcA, SrcB;

    assign SrcA = preSrcA;
    assign SrcB = preSrcB;

    // 1. Invertir bits si Sub es 1
    assign condinvb = Sub ? ~SrcB : SrcB;

    // 2. LA CORRECCIÓN: Sumar el bit de Sub para completar el complemento a 2
    assign sum = SrcA + condinvb + Sub;

    // shift-right aritmético en su propio contexto con signo (si se mezcla con el
    // srl sin signo dentro del ?: , Verilog degrada el >>> a lógico).
    wire signed [31:0] sra_res = $signed(SrcA) >>> SrcB[4:0];

    assign Zero = (ALUResult == 32'b0);

    always @(*) begin
        case (ALUControl[2:0])
            3'b000:  ALUResult = sum;            // add / sub
            3'b001:  ALUResult = SrcA << SrcB[4:0]; // sll (solo usa 5 bits para el shift)
            3'b010:  ALUResult = ($signed(SrcA) < $signed(SrcB)) ? 1 : 0; // slt (con signo)
            3'b011:  ALUResult = (SrcA < SrcB) ? 1 : 0;                   // sltu (sin signo)
            3'b100:  ALUResult = SrcA ^ SrcB;    // xor
            3'b101:  ALUResult = Sra ? sra_res : (SrcA >> SrcB[4:0]);  // sra / srl
            3'b110:  ALUResult = SrcA | SrcB;    // OR bitwise (CORREGIDO)
            3'b111:  ALUResult = SrcA & SrcB;    // AND bitwise (CORREGIDO)
            default: ALUResult = sum;
        endcase
    end
endmodule


module extend (
    input  wire [31:0]  Instr,  // He ajustado el rango para mayor claridad
    input  wire [2:0]   ImmSrc, // Aumentado a 3 bits para cubrir más tipos
    output reg  [31:0]  ExtImm
);

    always @(*)
        case (ImmSrc)
            // I-type: Inmediatos de 12 bits (ej. addi, lw)
            3'b000: ExtImm = {{20{Instr[31]}}, Instr[31:20]};

            // S-type: Inmediatos de 12 bits para stores (sw, sb)
            3'b001: ExtImm = {{20{Instr[31]}}, Instr[31:25], Instr[11:7]};

            // B-type: Saltos condicionales (beq, bne).
            // El bit 0 es siempre 0. El bit 11 y 12 están movidos.
            3'b010: ExtImm = {{20{Instr[31]}}, Instr[7], Instr[30:25], Instr[11:8], 1'b0};

            // U-type: Cargas en la parte alta (lui, auipc)
            // Los bits 31:12 se ponen directamente, los 12 bajos en 0.
            3'b011: ExtImm = {Instr[31:12], 12'b0};

            // J-type: Saltos incondicionales (jal)
            // El bit 0 es siempre 0. El orden es muy específico: 20 | 10:1 | 11 | 19:12
            3'b100: ExtImm = {{12{Instr[31]}}, Instr[19:12], Instr[20], Instr[30:21], 1'b0};

            default: ExtImm = 32'h00000000;
        endcase
endmodule


module flopr (
	clk,
	reset,
	en,
	d,
	q
);
	parameter WIDTH = 8;
	input wire clk;
	input wire reset;
	input wire en;                 // 0 = congela (stall)
	input wire [WIDTH - 1:0] d;
	output reg [WIDTH - 1:0] q;
	always @(posedge clk or posedge reset)
		if (reset)
			q <= 0;
		else if (en)
			q <= d;
endmodule


module mux(
	d0,
	d1,
	s,
	y
);

	parameter WIDTH = 8;
	input wire [WIDTH - 1:0] d0;
	input wire [WIDTH - 1:0] d1;
	input wire s;
	output wire [WIDTH - 1:0] y;
	assign y = (s ? d1 : d0);
endmodule


module mux3 (
	d0,
	d1,
	d2,
	s,
	y
);
	parameter WIDTH = 8;
	input wire [WIDTH - 1:0] d0;
	input wire [WIDTH - 1:0] d1;
	input wire [WIDTH - 1:0] d2;
	input wire [1:0] s;
	output wire [WIDTH - 1:0] y;
	assign y = (s[1] ? d2 : (s[0] ? d1 : d0));
endmodule


module regfile (
	clk,
	reset,
	we3,
	ra1,
	ra2,
	ra3,
	ga1,
	ga2,
	ga3,
	ga4,
	ga5,
	gd1,
	gd2,
	gd3,
	gd4,
	gd5,
	wd3,
	rd1,
	rd2
);
	input wire clk;
	input wire reset;
	input wire we3;
	input wire [4:0] ra1;
	input wire [4:0] ra2;
	input wire [4:0] ra3;
	input wire [31:0] wd3;
	output wire [31:0] rd1;
	output wire [31:0] rd2;

    input wire [4:0] ga1;
    input wire [4:0] ga2;
    input wire [4:0] ga3;
    input wire [4:0] ga4;
    input wire [4:0] ga5;

    output wire [31:0] gd1;
    output wire [31:0] gd2;
    output wire [31:0] gd3;
    output wire [31:0] gd4;
    output wire [31:0] gd5;
    

	reg [31:0] rf [31:0];

	wire [31:0] r0;
	wire [31:0] r1;
	wire [31:0] r2;
	wire [31:0] r3;
	wire [31:0] r4;
	wire [31:0] r5;
	wire [31:0] r6;
	wire [31:0] r7;
	wire [31:0] r8;
	wire [31:0] r9;
	wire [31:0] r10;
	wire [31:0] r11;
	wire [31:0] r12;
	wire [31:0] r13;
	wire [31:0] r14;
	wire [31:0] r15;
	wire [31:0] r16;
	wire [31:0] r17;
	wire [31:0] r18;
	wire [31:0] r19;
	wire [31:0] r20;
	wire [31:0] r21;
	wire [31:0] r22;
	wire [31:0] r23;
	wire [31:0] r24;
	wire [31:0] r25;
	wire [31:0] r26;
	wire [31:0] r27;
	wire [31:0] r28;
	wire [31:0] r29;
	wire [31:0] r30;
	wire [31:0] r31;
	wire [31:0] r32;
	
	integer i;
    // --- CAMBIO CLAVE: Reset Síncrono (Solo 'posedge clk') ---
    // Esto fuerza físicamente a que haya un solo conductor (Driver)
    always @(posedge clk) begin
        if (reset) begin
            // Lógica de Reset
            for (i = 0; i < 32; i = i + 1) begin
                if(i==2) 
                    rf[i] <= 32'h00000040; // Stack Pointer
                else
                    rf[i] <= 0;
            end
        end 
        else begin
            // Lógica Normal
            // Nota: No escribimos en rf[0] aquí, lo manejamos en la lectura
            if (we3 && ra3 != 0) begin
                rf[ra3] <= wd3;
            end
        end
    end

    // Lecturas (Combinacionales)
    // El registro 0 siempre devuelve 0 hardcodeado
    assign rd1 = (ra1 == 0) ? 32'b0 : rf[ra1];
    assign rd2 = (ra2 == 0) ? 32'b0 : rf[ra2];

    assign gd1 = (ga1 == 0) ? 32'b0 : rf[ga1];
    assign gd2 = (ga2 == 0) ? 32'b0 : rf[ga2];
    assign gd3 = (ga3 == 0) ? 32'b0 : rf[ga3];
    assign gd4 = (ga4 == 0) ? 32'b0 : rf[ga4];
    assign gd5 = (ga5 == 0) ? 32'b0 : rf[ga5];

	assign r0 = rf[0];
	assign r1 = rf[1];
	assign r2 = rf[2];
	assign r3 = rf[3];
	assign r4 = rf[4];
	assign r5 = rf[5];
	assign r6 = rf[6];
	assign r7 = rf[7];
	assign r8 = rf[8];
	assign r9 = rf[9];
	assign r10 = rf[10];
	assign r11 = rf[11];
	assign r12 = rf[12];
	assign r13 = rf[13];
	assign r14 = rf[14];
	assign r15 = rf[15];
	assign r16 = rf[16];
	assign r17 = rf[17];
	assign r18 = rf[18];
	assign r19 = rf[19];
	assign r20 = rf[20];
	assign r21 = rf[21];
	assign r22 = rf[22];
	assign r23 = rf[23];
	assign r24 = rf[24];
	assign r25 = rf[25];
	assign r26 = rf[26];
	assign r27 = rf[27];
	assign r28 = rf[28];
	assign r29 = rf[29];
	assign r30 = rf[30];
	assign r31 = rf[31];
	
endmodule

module instruction_fifo #(
    parameter integer DEPTH  = 20000,                 // potencia de 2 recomendado
    parameter integer ADDR_W = $clog2(DEPTH)
) (
    input  wire        clk,
    input  wire        reset,

    input  wire        wr_en,
    input  wire [63:0] din,
    output wire        full,

    input  wire        rd_en,
    output wire [63:0] dout,
    output wire        empty
);
    // `ramstyle` es el atributo de Quartus (el `ram_style` de Vivado que había
    // aquí lo ignora). Con DEPTH pequeño Quartus elegirá MLAB igualmente.
    (* ramstyle = "no_rw_check" *) reg [63:0] mem [0:DEPTH-1];

    reg [ADDR_W-1:0] head, tail;
    reg [ADDR_W:0]   count;

    wire do_wr = wr_en && !full;
    wire do_rd = rd_en && !empty;

    assign full  = (count == DEPTH);
    assign empty = (count == 0);

    // First-word fall-through: the oldest queued word is visible combinationally.
    // (A registered output lagged one command behind the read request, so the
    // GPU consumed each command one cycle late and dropped the very last one.)
    assign dout = mem[tail];

    always @(posedge clk) begin
        if (reset) begin
            head  <= {ADDR_W{1'b0}};
            tail  <= {ADDR_W{1'b0}};
            count <= {(ADDR_W+1){1'b0}};
        end else begin
            // WRITE
            if (do_wr) begin
                mem[head] <= din;
                head <= head + 1'b1;
            end

            // READ (advance the tail; dout is combinational above)
            if (do_rd) begin
                tail <= tail + 1'b1;
            end

            // COUNT
            case ({do_wr, do_rd})
                2'b10: count <= count + 1'b1;
                2'b01: count <= count - 1'b1;
                default: count <= count;
            endcase
        end
    end
endmodule


module gpu #(
    parameter integer SCREEN_W = 320,
    parameter integer SCREEN_H = 240
) (
    input  wire        clk,
    input  wire        reset,

    input  wire [63:0] cmd_in,
    input  wire        fifo_empty,
    output reg         fifo_rd_en,

    output reg  [31:0] vram_addr_out,
    output reg  [31:0] vram_data_out,
    output reg         vram_we_out,
    output reg         busy
);

    // Decodificación directa del cmd_in de 64 bits (válido en el tail del FIFO).
    //   x[9:0] y[18:10] w[28:19] h[38:29] c[50:39]
    wire [9:0]  raw_x = cmd_in[9:0];
    wire [8:0]  raw_y = cmd_in[18:10];
    wire [9:0]  raw_w = cmd_in[28:19];
    wire [9:0]  raw_h = cmd_in[38:29];
    wire [11:0] raw_c = cmd_in[50:39];

    // Captura de comando (latched)
    reg [9:0]  saved_x;
    reg [8:0]  saved_y;
    reg [9:0]  saved_w;
    reg [9:0]  saved_h;
    reg [11:0] saved_c;

    // El color ya es RGB444 de 12 bits: se usa directamente.
    wire [11:0] color_expanded = saved_c;

    reg [9:0] curr_w;
    reg [9:0] curr_h;

    // abs_x/abs_y combinacionales (sin asignación bloqueante dentro de always)
    wire [11:0] abs_x = saved_x + curr_w;
    wire [11:0] abs_y = saved_y + curr_h;

    localparam IDLE  = 2'd0;
    localparam SETUP = 2'd1;
    localparam PAINT = 2'd2;

    reg [1:0] state;

    // helpers
    wire in_bounds = (abs_x < SCREEN_W) && (abs_y < SCREEN_H);
    wire [31:0] addr_calc = (abs_y * SCREEN_W) + abs_x;
    wire last_pixel = (curr_w == saved_w) && (curr_h == saved_h);

    always @(posedge clk or posedge reset) begin
        if (reset) begin
            state        <= IDLE;
            fifo_rd_en   <= 1'b0;
            vram_we_out  <= 1'b0;
            busy         <= 1'b0;
            curr_w       <= 10'd0;
            curr_h       <= 10'd0;

            saved_x      <= 10'd0;
            saved_y      <= 9'd0;
            saved_w      <= 10'd0;
            saved_h      <= 10'd0;
            saved_c      <= 12'd0;

            vram_addr_out <= 32'd0;
            vram_data_out <= 32'd0;
        end else begin
            // defaults (evita que señales queden pegadas)
            fifo_rd_en  <= 1'b0;

            case (state)
                IDLE: begin
                    vram_we_out <= 1'b0;
                    busy        <= 1'b0;

                    if (!fifo_empty) begin
                        // Captura el comando actual (tail) y pide avanzar FIFO
                        saved_x    <= raw_x;
                        saved_y    <= raw_y;
                        saved_w    <= raw_w;
                        saved_h    <= raw_h;
                        saved_c    <= raw_c;

                        curr_w     <= 10'd0;
                        curr_h     <= 10'd0;

                        fifo_rd_en <= 1'b1;  // consumimos el cmd (tail++ en FIFO)
                        busy       <= 1'b1;
                        state      <= SETUP;
                    end
                end

                SETUP: begin
                    // Primer ciclo tras capturar: empezamos a pintar (pixel 0,0 del rect)
                    busy <= 1'b1;

                    if (in_bounds) begin
                        vram_addr_out <= addr_calc;
                        vram_data_out <= {20'b0, color_expanded};
                        vram_we_out   <= 1'b1;
                    end else begin
                        vram_we_out   <= 1'b0;
                    end

                    state <= PAINT;
                end

                PAINT: begin
                    busy <= 1'b1;

                    // Pintar pixel actual (curr_w,curr_h)
                    if (in_bounds) begin
                        vram_addr_out <= addr_calc;
                        vram_data_out <= {20'b0, color_expanded};
                        vram_we_out   <= 1'b1;
                    end else begin
                        vram_we_out   <= 1'b0;
                    end

                    // Avanzar o terminar (IMPORTANTE: terminamos DESPUÉS de emitir el último pixel)
                    if (!last_pixel) begin
                        if (curr_w == saved_w) begin
                            curr_w <= 10'd0;
                            curr_h <= curr_h + 1'b1;
                        end else begin
                            curr_w <= curr_w + 1'b1;
                        end
                    end else begin
                        // Este ciclo ya escribió el último pixel (si estaba in_bounds).
                        // Ahora sí, terminamos.
                        state <= IDLE;
                        // vram_we_out se apagará en IDLE el próximo ciclo.
                    end
                end

                default: begin
                    state <= IDLE;
                end
            endcase
        end
    end

endmodule


module vga_memory_interface #(
    parameter integer SCREEN_W  = 320,
    parameter integer SCREEN_H  = 240,
    parameter integer PIX_SCALE = 2
) (
    input wire clk,
    input wire reset,

    // --- Interfaz con tu RISC-V ---
    input wire [31:0] vram_addr,
    input wire [31:0] vram_data,
    input wire vram_we,

    // --- Interfaz con VGA Controller ---
    input wire [9:0] pixel_x,      // Entra 0-799
    input wire [9:0] pixel_y,      // Entra 0-524
    input wire video_on,           // Señal vital

    // --- Salida al monitor ---
    output reg [11:0] rgb_out
);

    localparam integer VGA_W     = SCREEN_W * PIX_SCALE;   // 640
    localparam integer VGA_H     = SCREEN_H * PIX_SCALE;   // 480
    localparam integer PIX_SHIFT = (PIX_SCALE <= 1) ? 0 : $clog2(PIX_SCALE);
    localparam integer PIXELS    = SCREEN_W * SCREEN_H;

    // Limitar coordenadas al área visible: en zona de blanking forzamos 0 para
    // que el cálculo de dirección no se desborde.
    wire [9:0] safe_x = (pixel_x < VGA_W) ? pixel_x : 10'd0;
    wire [9:0] safe_y = (pixel_y < VGA_H) ? pixel_y : 10'd0;

    // Pixel doubling: PIX_SCALE es potencia de 2, así que esto es un shift.
    wire [9:0] logic_x = safe_x >> PIX_SHIFT;
    wire [9:0] logic_y = safe_y >> PIX_SHIFT;

    // Framebuffer: SCREEN_W x SCREEN_H x 12 bit (RGB444).
    // Escritura y lectura en bloques `always` separados = simple dual port,
    // que es el patrón que Quartus mapea a M10K.
    (* ramstyle = "M10K" *) reg [11:0] vram [0:PIXELS-1];

    // --- PUERTO A: Escritura de la GPU ---
    wire we_vram = vram_we && (vram_addr < PIXELS);

    always @(posedge clk) begin
        if (we_vram) begin
            vram[vram_addr] <= vram_data[11:0];
        end
    end

    // --- PUERTO B: Lectura del VGA ---
    // Registrada (obligatorio para M10K). El `top` compensa el ciclo de latencia
    // retrasando hsync/vsync/video_on lo mismo.
    reg [11:0] data_read;
    reg        video_on_d;
    wire [18:0] read_addr = (logic_y * SCREEN_W) + logic_x;

    always @(posedge clk) begin
        data_read  <= vram[read_addr];
        video_on_d <= video_on;
    end

    // Salida de color, apagada fuera de la zona visible.
    always @* begin
        if (video_on_d)
            rgb_out = data_read;
        else
            rgb_out = 12'h000;
    end

endmodule

module vga_controller #(
    parameter integer HD      = 640,   // horizontal display
    parameter integer VD      = 480,   // vertical display
    parameter integer CLK_DIV = 1      // clk / CLK_DIV = pixel clock
) (
    input  wire       clk,
    input  wire       reset,
    output wire       hsync,
    output wire       vsync,
    output wire       video_on,
    output wire       p_tick,
    output wire [9:0] x,
    output wire [9:0] y
);

    // 640x480 @ 60 Hz con pixel clock de 25 MHz
    localparam HF = 16;   // horizontal front porch
    localparam HB = 48;   // horizontal back porch
    localparam HR = 96;   // horizontal retrace
    localparam HMAX = HD + HF + HB + HR - 1;  // 799

    localparam VF = 10;   // vertical front porch
    localparam VB = 33;   // vertical back porch
    localparam VR = 2;    // vertical retrace
    localparam VMAX = VD + VF + VB + VR - 1;  // 524

    // Divisor de pixel clock. En la DE1-SoC el sistema ya corre a 25 MHz
    // (CLOCK_50/2), así que CLK_DIV=1 y p_tick vale 1 siempre.
    localparam integer DIVW = (CLK_DIV <= 1) ? 1 : $clog2(CLK_DIV);
    reg [DIVW-1:0] div_reg;

    reg [9:0] h_count_reg, h_count_next;
    reg [9:0] v_count_reg, v_count_next;

    assign p_tick = (CLK_DIV <= 1) ? 1'b1 : (div_reg == CLK_DIV[DIVW-1:0] - 1'b1);

    // registros
    always @(posedge clk or posedge reset) begin
        if (reset) begin
            div_reg     <= {DIVW{1'b0}};
            h_count_reg <= 10'd0;
            v_count_reg <= 10'd0;
        end else begin
            div_reg <= p_tick ? {DIVW{1'b0}} : div_reg + 1'b1;

            if (p_tick) begin
                h_count_reg <= h_count_next;
                v_count_reg <= v_count_next;
            end
        end
    end

    // siguiente estado horizontal
    always @(*) begin
        if (h_count_reg == HMAX)
            h_count_next = 10'd0;
        else
            h_count_next = h_count_reg + 10'd1;
    end

    // siguiente estado vertical
    always @(*) begin
        v_count_next = v_count_reg;

        if (h_count_reg == HMAX) begin
            if (v_count_reg == VMAX)
                v_count_next = 10'd0;
            else
                v_count_next = v_count_reg + 10'd1;
        end
    end

    // syncs activos en bajo
    assign hsync = ~((h_count_reg >= (HD + HB)) &&
                     (h_count_reg <  (HD + HB + HR)));

    assign vsync = ~((v_count_reg >= (VD + VB)) &&
                     (v_count_reg <  (VD + VB + VR)));

    // video visible
    assign video_on = (h_count_reg < HD) && (v_count_reg < VD);

    // coordenadas actuales
    assign x = h_count_reg;
    assign y = v_count_reg;

endmodule


// Memoria de datos. Lectura ASÍNCRONA (la CPU es monociclo: el dato tiene que
// llegar en el mismo ciclo que la dirección de la ALU), así que en la FPGA
// esto va a MLAB, no a M10K. Por eso WORDS se mantiene chico.
module dmem #(
	parameter integer WORDS = 1024
) (
	input  wire        clk,
	input  wire        we,
	input  wire [31:0] a,
	input  wire [31:0] wd,
	output wire [31:0] rd
);
	localparam integer AW = $clog2(WORDS);
	(* ramstyle = "MLAB, no_rw_check" *) reg [31:0] RAM [0:WORDS-1];

	assign rd = RAM[a[AW+1:2]];

	always @(posedge clk)
		if (we)
			RAM[a[AW+1:2]] <= wd;
endmodule


// Memoria de instrucciones. Lectura SÍNCRONA para que Quartus la infiera como
// M10K (la lectura asíncrona que había antes no se puede mapear a bloque de RAM
// y acababa como lógica combinacional: miles de LE y un Fmax ridículo).
//
// Se direcciona con PCNext, no con PC, de modo que `rd` queda válido en el mismo
// ciclo en que el PC toma ese valor: la CPU sigue siendo monociclo.
module imem #(
	parameter integer WORDS = 4096,
	parameter PROG_FILE = "memfile.dat"
) (
	input  wire        clk,
	input  wire        en,      // 0 = congelado (stall): mantiene la instrucción
	input  wire [31:0] a,
	output reg  [31:0] rd
);
	localparam integer AW = $clog2(WORDS);

	// La imagen del programa se carga por DOS caminos distintos, porque cada
	// herramienta acepta un formato:
	//
	//   - Simulación (Verilator / ModelSim): $readmemb sobre memfile.dat, que
	//     es texto binario, 32 caracteres '0'/'1' por línea.
	//   - Síntesis (Quartus): el atributo `ram_init_file` con un .mif. Quartus
	//     NO sabe leer el formato de $readmemb — solo MIF o Intel-HEX — y si se
	//     lo das suelta "Error (113025): Missing syntax END in the Memory
	//     Initialization File", que es lo que parece: cree que es un MIF roto.
	//
	// El .mif se genera desde el mismo binario:
	//     rrmasm prog.s memfile.dat && dat2mif memfile.dat memfile.mif 4096
	//
	// Su DEPTH tiene que coincidir con WORDS, o Quartus rechaza la inicialización.
	(* ram_init_file = "memfile.mif" *) reg [31:0] RAM [0:WORDS-1];

`ifdef RRM_SIM_INIT
	initial $readmemb(PROG_FILE, RAM);
`endif

	always @(posedge clk)
		if (en)
			rd <= RAM[a[AW+1:2]];
endmodule





