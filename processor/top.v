`timescale 1ns / 1ps
// ---------------------------------------------------------------------------
// Retro RISC Machine — SoC (CPU RV32I/M + FIFO + GPU + VRAM + VGA).
//
// Parameterized so it can be synthesized on a small FPGA. The default
// configuration is the DE1-SoC's (Cyclone V 5CSEMA5F31C6, 397 M10K = 3.97 Mbit):
//
//   VRAM   320x240x12 = 921,600 b  ->  ~90 M10K
//   imem     4096x32  = 131,072 b  ->  ~13 M10K
//   dmem     1024x32  =  32,768 b  ->  MLAB
//   FIFO       64x64  =   4,096 b  ->   1 M10K
//                                      ~104 M10K (26%)
//
// The framebuffer is SCREEN_W x SCREEN_H and is scaled by PIX_SCALE for the
// VGA scan (320x240 x2 = 640x480@60), so the monitor always sees a standard
// VGA signal. The Verilator simulator uses exactly these same parameters:
// what you see in the SDL window is what comes out of the DAC.
// ---------------------------------------------------------------------------
module top #(
	parameter integer SCREEN_W   = 320,          // framebuffer width
	parameter integer SCREEN_H   = 240,          // framebuffer height
	parameter integer PIX_SCALE  = 2,            // 1 VRAM px = PIX_SCALE^2 VGA px
	parameter integer IMEM_WORDS = 4096,         // instruction memory (words)
	parameter integer DMEM_WORDS = 1024,         // data memory (words)
	parameter integer FIFO_DEPTH = 64,           // GPU commands in flight
	parameter integer VGA_DIV    = 1,            // clk / VGA_DIV = pixel clock (25 MHz)
	parameter PROG_FILE = "memfile.dat"          // program image (simulation only)
)(
	input  wire        clk,        // system clock = pixel clock * VGA_DIV
	input  wire        reset,      // active-high reset
	output wire        hsync,
	output wire        vsync,
	output wire        video_on,   // visible area (-> VGA_BLANK_N on the board)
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

  // The CPU freezes while the FIFO is full: previously the `color` command was
  // silently lost (fifo_wr_en already came with `&& !full`). With the stall the
  // instruction is retried the next cycle and no drawing is lost, which is
  // what allows shrinking the FIFO from 16384 to 64 entries.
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

	// Synchronous fetch: the FPGA's M10K has no asynchronous read, so it is
	// addressed with PCNext and read on the clock edge. `Instr` becomes valid in
	// the same cycle the PC takes that value, i.e. the CPU is still single-cycle
	// (no new pipeline stage). During reset address 0 is read so that PC=0 and
	// Instr=RAM[0] start out consistent.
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

	// --- Data memory + memory-mapped video peripheral ---
	// A read (lw) from address 0x00010000 returns the VGA's vsync bit in bit 0;
	// any other address goes to the normal data RAM.
	// That's how the CPU can "wait for the frame" (see wait_vsync in the compiler).
	wire [31:0] dmem_rd;
	wire        sel_vsync = (DataAdr == 32'h0001_0000);

	dmem #(.WORDS(DMEM_WORDS)) dmem(
		.clk(clk),
		.we(MemWrite & ~sel_vsync),   // don't write the RAM on peripheral accesses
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

  // The VRAM read is registered (required for Quartus to infer M10K), so the
  // color comes out one cycle after its coordinates. hsync/vsync/video_on are
  // delayed by the same amount so the DAC receives everything aligned.
  reg r_hsync, r_vsync, r_video_on;
  always @(posedge clk or posedge reset) begin
    if (reset) begin
      r_hsync    <= 1'b1;   // syncs are active low: they idle at 1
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
	input wire ext_stall;          // the SoC asks to freeze (GPU FIFO full)
	output wire stall;             // frozen for any reason
	output wire [31:0] PC;
	output wire [31:0] PCNext;     // fetch address for the synchronous imem
	input wire [31:0] Instr;
	output wire MemWrite;
	output wire g_MemWrite;
	output wire [31:0] ALUResult;
	output wire [31:0] WriteData;
	input wire [31:0] ReadData;
    output wire [63:0] g_instr;

	wire MemWriteRaw;
	wire mstall;                   // multi-cycle mul/div in progress

	// A stall freezes the PC, the register-file write and the dmem write.
	// `g_MemWrite` comes out UNGATED because the SoC needs it to decide
	// ext_stall itself (and to write the FIFO when it isn't full).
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
			// Unknown opcode -> explicit NOP. It used to be 12'bxxxx..., which is
			// harmless in simulation, but on the FPGA it lets synthesis pick
			// RegWrite/MemWrite and a garbage word could write memory.
			default : begin
				controls = 12'b000000000000;
				gpu_instr = 0;
			end
		endcase
	end

	assign {RegWrite,ImmSrc,ALUSrc,MemWrite,ResultSrc,Branch,ALUOp,Jump} = controls;
	// `lui`: decoded from the opcode, not from ImmSrc. The previous version
	// used `===`, which is not synthesizable (it was needed because some rows of
	// `controls` leave ImmSrc as x).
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
		.we3(RegWrite & ~stall),   // the result is only committed when leaving the stall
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
    // 64-bit GPU command: 10/9-bit coordinates (valid range 320x240) + 12-bit color.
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

	// arithmetic shift-right: funct3=101 and funct7[5]/imm[10] (Instr[30]) = 1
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

	// --- RV32M extension (opcode 0110011, funct7 0000001) ---
	// Multiply and divide in SEPARATE modules. funct3[2] splits the groups:
	//   funct3 0..3 -> multiplier   ·   funct3 4..7 -> divider
	//
	// Both are MULTI-CYCLE and freeze the CPU with `mstall`: the previous
	// combinational divider (a/b in a single pass) sank Fmax to single-digit
	// MHz on the FPGA, and the combinational multiplier hung a 66-bit DSP on
	// the critical path. mul costs 1 extra cycle, div 33.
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

	// Execution result: plain ALU, or mul, or div.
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
// RV32M — multiplier (MUL group, funct3 0..3)
//   000 mul     -> low 32 bits
//   001 mulh    -> high 32, signed x signed
//   010 mulhsu  -> high 32, signed x unsigned
//   011 mulhu   -> high 32, unsigned x unsigned
// ---------------------------------------------------------------------------
// ONE signed 33x33 product (it used to be three 64-bit ones: ss, uu and su),
// with a registered result. Each operand's sign bit comes from funct3, so
// all four variants share the same DSP.
//
// Protocol: `start` stays high while the instruction is in the CPU.
// busy=1 the first cycle (the product is captured), busy=0 the second (result
// valid, the CPU commits and advances the PC).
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

	wire a_signed = (funct3 != 3'b011);                              // mulhu: a unsigned
	wire b_signed = (funct3 == 3'b000) || (funct3 == 3'b001);        // only mul/mulh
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
// RV32M — divider (DIV/REM group, funct3 4..7)
//   100 div   (signed)      101 divu (unsigned)
//   110 rem   (signed)      111 remu (unsigned)
// Special cases per the RISC-V spec: division by zero and overflow.
// ---------------------------------------------------------------------------
// SEQUENTIAL shift-and-subtract divider: 32 iterations over the magnitudes,
// with sign correction at the end. Replaces the combinational `a / b`,
// which on an FPGA expanded into 32 chained levels of subtract+mux and left
// the critical path at hundreds of nanoseconds.
//
// Same protocol as the multiplier: busy=1 while working (the CPU is frozen,
// so a/b/funct3 stay stable), busy=0 on the final cycle with `result`
// valid. Cost: 33 cycles per div/rem.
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
	//   bit0 = 1 -> unsigned   ·   bit1 = 1 -> remainder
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

	// Iteration: the dividend's top bit enters the partial remainder from below.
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

	// Special cases from the RISC-V spec (division by zero and overflow).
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
    input wire Sra;   // 1 => arithmetic shift-right (sra/srai) instead of srl

    wire [31:0] condinvb;
    wire [31:0] sum; // 32 bits are enough since the carry out is not used
    wire [31:0] SrcA, SrcB;

    assign SrcA = preSrcA;
    assign SrcB = preSrcB;

    // 1. Invert the bits if Sub is 1
    assign condinvb = Sub ? ~SrcB : SrcB;

    // 2. THE FIX: add the Sub bit to complete the two's complement
    assign sum = SrcA + condinvb + Sub;

    // arithmetic shift-right in its own signed context (if it's mixed with the
    // unsigned srl inside the ?: , Verilog degrades >>> to a logical shift).
    wire signed [31:0] sra_res = $signed(SrcA) >>> SrcB[4:0];

    assign Zero = (ALUResult == 32'b0);

    always @(*) begin
        case (ALUControl[2:0])
            3'b000:  ALUResult = sum;            // add / sub
            3'b001:  ALUResult = SrcA << SrcB[4:0]; // sll (only uses 5 bits for the shift amount)
            3'b010:  ALUResult = ($signed(SrcA) < $signed(SrcB)) ? 1 : 0; // slt (signed)
            3'b011:  ALUResult = (SrcA < SrcB) ? 1 : 0;                   // sltu (unsigned)
            3'b100:  ALUResult = SrcA ^ SrcB;    // xor
            3'b101:  ALUResult = Sra ? sra_res : (SrcA >> SrcB[4:0]);  // sra / srl
            3'b110:  ALUResult = SrcA | SrcB;    // bitwise OR (FIXED)
            3'b111:  ALUResult = SrcA & SrcB;    // bitwise AND (FIXED)
            default: ALUResult = sum;
        endcase
    end
endmodule


module extend (
    input  wire [31:0]  Instr,  // instruction word
    input  wire [2:0]   ImmSrc, // widened to 3 bits to cover more formats
    output reg  [31:0]  ExtImm
);

    always @(*)
        case (ImmSrc)
            // I-type: 12-bit immediates (e.g. addi, lw)
            3'b000: ExtImm = {{20{Instr[31]}}, Instr[31:20]};

            // S-type: 12-bit immediates for stores (sw, sb)
            3'b001: ExtImm = {{20{Instr[31]}}, Instr[31:25], Instr[11:7]};

            // B-type: conditional branches (beq, bne).
            // Bit 0 is always 0. Bits 11 and 12 are moved around.
            3'b010: ExtImm = {{20{Instr[31]}}, Instr[7], Instr[30:25], Instr[11:8], 1'b0};

            // U-type: upper-immediate loads (lui, auipc)
            // Bits 31:12 are placed directly, the low 12 are 0.
            3'b011: ExtImm = {Instr[31:12], 12'b0};

            // J-type: unconditional jumps (jal)
            // Bit 0 is always 0. The order is very specific: 20 | 10:1 | 11 | 19:12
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
	input wire en;                 // 0 = freeze (stall)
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
    // --- KEY CHANGE: synchronous reset (only 'posedge clk') ---
    // This physically forces there to be a single driver
    always @(posedge clk) begin
        if (reset) begin
            // Reset logic
            for (i = 0; i < 32; i = i + 1) begin
                if(i==2) 
                    rf[i] <= 32'h00000040; // Stack Pointer
                else
                    rf[i] <= 0;
            end
        end 
        else begin
            // Normal logic
            // Note: we never write rf[0] here; it's handled on the read side
            if (we3 && ra3 != 0) begin
                rf[ra3] <= wd3;
            end
        end
    end

    // Reads (combinational)
    // Register 0 always returns a hard-wired 0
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
    parameter integer DEPTH  = 20000,                 // power of 2 recommended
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
    // `ramstyle` is Quartus's attribute (it ignores the Vivado `ram_style` that
    // used to be here). With a small DEPTH Quartus will pick MLAB anyway.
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

    // Direct decode of the 64-bit cmd_in (valid at the FIFO tail).
    //   x[9:0] y[18:10] w[28:19] h[38:29] c[50:39]
    wire [9:0]  raw_x = cmd_in[9:0];
    wire [8:0]  raw_y = cmd_in[18:10];
    wire [9:0]  raw_w = cmd_in[28:19];
    wire [9:0]  raw_h = cmd_in[38:29];
    wire [11:0] raw_c = cmd_in[50:39];

    // Command capture (latched)
    reg [9:0]  saved_x;
    reg [8:0]  saved_y;
    reg [9:0]  saved_w;
    reg [9:0]  saved_h;
    reg [11:0] saved_c;

    // The color is already 12-bit RGB444: used as is.
    wire [11:0] color_expanded = saved_c;

    reg [9:0] curr_w;
    reg [9:0] curr_h;

    // combinational abs_x/abs_y (no blocking assignment inside always)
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
            // defaults (keeps signals from getting stuck)
            fifo_rd_en  <= 1'b0;

            case (state)
                IDLE: begin
                    vram_we_out <= 1'b0;
                    busy        <= 1'b0;

                    if (!fifo_empty) begin
                        // Capture the current command (tail) and ask the FIFO to advance
                        saved_x    <= raw_x;
                        saved_y    <= raw_y;
                        saved_w    <= raw_w;
                        saved_h    <= raw_h;
                        saved_c    <= raw_c;

                        curr_w     <= 10'd0;
                        curr_h     <= 10'd0;

                        fifo_rd_en <= 1'b1;  // we consume the cmd (tail++ in the FIFO)
                        busy       <= 1'b1;
                        state      <= SETUP;
                    end
                end

                SETUP: begin
                    // First cycle after the capture: start painting (pixel 0,0 of the rect)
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

                    // Paint the current pixel (curr_w,curr_h)
                    if (in_bounds) begin
                        vram_addr_out <= addr_calc;
                        vram_data_out <= {20'b0, color_expanded};
                        vram_we_out   <= 1'b1;
                    end else begin
                        vram_we_out   <= 1'b0;
                    end

                    // Advance or finish (IMPORTANT: we finish AFTER emitting the last pixel)
                    if (!last_pixel) begin
                        if (curr_w == saved_w) begin
                            curr_w <= 10'd0;
                            curr_h <= curr_h + 1'b1;
                        end else begin
                            curr_w <= curr_w + 1'b1;
                        end
                    end else begin
                        // This cycle already wrote the last pixel (if it was in_bounds).
                        // Now we're done.
                        state <= IDLE;
                        // vram_we_out turns off in IDLE on the next cycle.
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

    // --- Interface with the RISC-V side (GPU) ---
    input wire [31:0] vram_addr,
    input wire [31:0] vram_data,
    input wire vram_we,

    // --- Interface with the VGA controller ---
    input wire [9:0] pixel_x,      // 0-799
    input wire [9:0] pixel_y,      // 0-524
    input wire video_on,           // visible area

    // --- Output to the monitor ---
    output reg [11:0] rgb_out
);

    localparam integer VGA_W     = SCREEN_W * PIX_SCALE;   // 640
    localparam integer VGA_H     = SCREEN_H * PIX_SCALE;   // 480
    localparam integer PIX_SHIFT = (PIX_SCALE <= 1) ? 0 : $clog2(PIX_SCALE);
    localparam integer PIXELS    = SCREEN_W * SCREEN_H;

    // Clamp coordinates to the visible area: in the blanking zone we force 0 so
    // the address computation doesn't overflow.
    wire [9:0] safe_x = (pixel_x < VGA_W) ? pixel_x : 10'd0;
    wire [9:0] safe_y = (pixel_y < VGA_H) ? pixel_y : 10'd0;

    // Pixel doubling: PIX_SCALE is a power of 2, so this is a shift.
    wire [9:0] logic_x = safe_x >> PIX_SHIFT;
    wire [9:0] logic_y = safe_y >> PIX_SHIFT;

    // Framebuffer: SCREEN_W x SCREEN_H x 12 bit (RGB444).
    // Write and read in separate `always` blocks = simple dual port,
    // which is the pattern Quartus maps to M10K.
    (* ramstyle = "M10K" *) reg [11:0] vram [0:PIXELS-1];

    // --- PORT A: GPU write ---
    wire we_vram = vram_we && (vram_addr < PIXELS);

    always @(posedge clk) begin
        if (we_vram) begin
            vram[vram_addr] <= vram_data[11:0];
        end
    end

    // --- PORT B: VGA read ---
    // Registered (required for M10K). `top` compensates for the cycle of latency
    // by delaying hsync/vsync/video_on by the same amount.
    reg [11:0] data_read;
    reg        video_on_d;
    wire [18:0] read_addr = (logic_y * SCREEN_W) + logic_x;

    always @(posedge clk) begin
        data_read  <= vram[read_addr];
        video_on_d <= video_on;
    end

    // Color output, forced to black outside the visible area.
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

    // 640x480 @ 60 Hz with a 25 MHz pixel clock
    localparam HF = 16;   // horizontal front porch
    localparam HB = 48;   // horizontal back porch
    localparam HR = 96;   // horizontal retrace
    localparam HMAX = HD + HF + HB + HR - 1;  // 799

    localparam VF = 10;   // vertical front porch
    localparam VB = 33;   // vertical back porch
    localparam VR = 2;    // vertical retrace
    localparam VMAX = VD + VF + VB + VR - 1;  // 524

    // Pixel-clock divider. On the boards the system already runs at 25 MHz
    // (50 MHz / 2), so CLK_DIV=1 and p_tick is always 1.
    localparam integer DIVW = (CLK_DIV <= 1) ? 1 : $clog2(CLK_DIV);
    reg [DIVW-1:0] div_reg;

    reg [9:0] h_count_reg, h_count_next;
    reg [9:0] v_count_reg, v_count_next;

    assign p_tick = (CLK_DIV <= 1) ? 1'b1 : (div_reg == CLK_DIV[DIVW-1:0] - 1'b1);

    // registers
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

    // next horizontal state
    always @(*) begin
        if (h_count_reg == HMAX)
            h_count_next = 10'd0;
        else
            h_count_next = h_count_reg + 10'd1;
    end

    // next vertical state
    always @(*) begin
        v_count_next = v_count_reg;

        if (h_count_reg == HMAX) begin
            if (v_count_reg == VMAX)
                v_count_next = 10'd0;
            else
                v_count_next = v_count_reg + 10'd1;
        end
    end

    // syncs are active low
    assign hsync = ~((h_count_reg >= (HD + HB)) &&
                     (h_count_reg <  (HD + HB + HR)));

    assign vsync = ~((v_count_reg >= (VD + VB)) &&
                     (v_count_reg <  (VD + VB + VR)));

    // visible video
    assign video_on = (h_count_reg < HD) && (v_count_reg < VD);

    // current coordinates
    assign x = h_count_reg;
    assign y = v_count_reg;

endmodule


// Data memory. ASYNCHRONOUS read (the CPU is single-cycle: the data must
// arrive in the same cycle as the ALU address), so on the FPGA this goes
// to MLAB, not M10K. That's why WORDS is kept small.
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


// Instruction memory. SYNCHRONOUS read so Quartus infers it as M10K (the
// asynchronous read it had before can't be mapped to block RAM and ended up
// as combinational logic: thousands of LEs and a ridiculous Fmax).
//
// It's addressed with PCNext, not PC, so `rd` becomes valid in the same
// cycle the PC takes that value: the CPU is still single-cycle.
module imem #(
	parameter integer WORDS = 4096,
	parameter PROG_FILE = "memfile.dat"
) (
	input  wire        clk,
	input  wire        en,      // 0 = frozen (stall): holds the instruction
	input  wire [31:0] a,
	output reg  [31:0] rd
);
	localparam integer AW = $clog2(WORDS);

	// The program image is loaded through TWO different paths, because each
	// tool accepts a different format:
	//
	//   - Simulation (Verilator / ModelSim): $readmemb on memfile.dat, which
	//     is binary text, 32 '0'/'1' characters per line.
	//   - Synthesis (Quartus): the `ram_init_file` attribute with a .mif. Quartus
	//     CAN'T read the $readmemb format — only MIF or Intel-HEX — and if you
	//     give it one it says "Error (113025): Missing syntax END in the Memory
	//     Initialization File", which is what it looks like: it thinks it's a broken MIF.
	//
	// The .mif is generated from the same binary:
	//     rrmasm prog.s memfile.dat && dat2mif memfile.dat memfile.mif 4096
	//
	// Its DEPTH must match WORDS, or Quartus rejects the initialization.
	(* ram_init_file = "memfile.mif" *) reg [31:0] RAM [0:WORDS-1];

`ifdef RRM_SIM_INIT
	initial $readmemb(PROG_FILE, RAM);
`endif

	always @(posedge clk)
		if (en)
			rd <= RAM[a[AW+1:2]];
endmodule





