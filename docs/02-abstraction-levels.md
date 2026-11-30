# 2. Abstraction levels: from one line of C to one pixel

This document follows **one concrete program** through every layer of the
machine. Everything shown here is real output from the repository's tools: you
can (and should) reproduce every step with `./rrm`.

The program is [`examples/rect.c`](../compiler-c-risc/examples/rect.c):

```c
void main(void) {
    int x = 50;
    int y = 50;
    int c = 333;
    draw_rect(x, y, 0, 0, c);
}
```

It paints **one** pixel at (50, 50) with color 333 = `0x14D` (R=1, G=4, B=13: a
blue). It looks trivial, and that's the point: it fits whole on every level.

```
 C ──ccrisc──▶ assembly ──rrmasm──▶ machine code ──▶ CPU ──▶ FIFO ──▶ GPU ──▶ VRAM ──▶ VGA ──▶ pins ──▶ monitor
 §1            §2                   §3                §4                                         §5       §6
```

---

## §1 C level: what the programmer writes

At this level there are no registers, no addresses and no cycles. There are
variables, functions and a **library**: `draw_rect` is not compiler magic, it is
plain C in [`lib/rrm.c`](../compiler-c-risc/lib/rrm.c):

```c
void draw_rect(int x, int y, int w, int h, int c) {
    color(x, y, w, h, c);
}
```

The only things the compiler knows about specially are three **intrinsics**,
the three things that can't be written in C because they touch hardware:
`color(...)`, `wait_vsync()` and `halt()`.

> **Question:** why are `w` and `h` "size − 1"? (Hint: look at how many bits
> each field of the GPU command has in §4, and at the smallest rectangle it makes
> sense to paint.)

---

## §2 Assembly level: what the compiler generates

```bash
./rrm asm rect
```

```asm
    addi s1, zero, 50       // int x = 50;   -> x lives in register s1
    addi a5, zero, 50       // int y = 50;   -> y in a5
    addi a6, zero, 333      // int c = 333;  -> c in a6
    addi t0, zero, 0        // the literals 0, 0 of the call
    addi t1, zero, 0
    addi a7, s1, 0          // draw_rect(...): copy arguments into its parameters
    addi s2, a5, 0
    addi s3, t0, 0
    addi s4, t1, 0
    addi s5, a6, 0
    addi a0, a7, 0          // color(...): copy into the intrinsic's registers
    addi a1, s2, 0
    addi a2, s3, 0
    addi a3, s4, 0
    addi a4, s5, 0
    color a0, a1, a2, a3, a4
L1:
L0:
    j L0                    // end of main: infinite loop (the CPU doesn't "power off")
```

What to notice:

- **Variables are registers.** `ccrisc` assigns every `int` to a fixed register
  ([`symbols.c`](../compiler-c-risc/src/symbols.c)); arrays go to data memory.
- **Functions are not "called": they are copied.** There is no `call`/`ret`. The
  CPU does not implement `jalr`, so it can't return from a function: the
  compiler *inlines* `draw_rect` and then `color`, and each level of inlining
  copies the arguments into fresh registers. Hence the 10 `addi rX, rY, 0`
  instructions (copies). It's correct but naive code: a real compiler would
  remove them.
- **There is no `halt`.** When `main` ends, the program jumps onto itself
  forever.

A more interesting example is how `wait_vsync()` is lowered (from
[`playground/template.c`](../playground/template.c), `./rrm asm template`):

```asm
    lui t0, 16              // t0 = 16 << 12 = 0x10000  (address of the vsync peripheral)
L4: lw  t1, 0(t0)           // read vsync
    bne t1, zero, L4        // while it's 1, wait...
L5: lw  t1, 0(t0)
    beq t1, zero, L5        // ...then while it's 0: we leave on the rising edge
```

A plain `lw`, to a special address. **That's how software talks to hardware**
(memory-mapped I/O): there are no I/O instructions, only addresses.

---

## §3 Machine-code level: what the CPU reads

`rrmasm` translates each line into 32 bits in two passes (first it records the
address of every label, then it encodes). The result, `memfile.dat`, is text:
one instruction per line, 32 `0`/`1` characters. That format is what Verilog's
`$readmemb` reads.

```bash
./rrm bin rect
```

```
0x0000  03200493  I     addi s1, zero, 50
                      000000110010|00000|000|01001|0010011   imm=50 rs1=0 f3=000 rd=9
...
0x003c  7358b507  COLOR color a0, a1, a2, a3, a4
                      01110|01101|01100|01011|01010|0000111   c=14 h=13 w=12 y=11 x=10
0x0040  0000006f  J     j 0x0040
                      00000000000000000000|00000|1101111   imm=0 rd=0
```

[`tools/rrmdis.py`](../tools/rrmdis.py) does the reverse of the assembler: it
splits every word into the **fields** the CPU separates with wires.

```
 I-type (addi):   [31:20] imm  │ [19:15] rs1 │ [14:12] funct3 │ [11:7] rd │ [6:0] opcode
 color (custom):  [31:27] c    │ [26:22] h   │ [21:17] w │ [16:12] y │ [11:7] x │ [6:0] opcode
```

- `0010011` is RISC-V's opcode for operations with an immediate;
  `rd = 01001` = 9 = `s1`; `imm = 000000110010` = 50.
- `0000111` is an opcode **specific** to this machine: the `color` instruction
  does not exist in RISC-V. Its five 5-bit fields are **register numbers**
  (10 = `a0` … 14 = `a4`), not values: the values are read from the register
  file at run time.
- `j 0x0040` jumps to itself: offset `imm = 0`. Jumps are **PC-relative**.

> **Exercise:** encode `addi a0, zero, -1` by hand and check it by writing it in
> a `.s` file (`./rrm bin my.s`). What happens to the sign in a 12-bit field?

---

## §4 Microarchitecture level: what the hardware does

The whole SoC is in a single file, [`processor/top.v`](../processor/top.v).
Per-block diagrams in
[`processor/docs/architecture/`](../processor/docs/architecture/README.md).

### 4.1 Fetch: `imem`

The instruction memory (`module imem`) holds `memfile.dat`. The CPU is
**single-cycle**: each instruction is fetched, decoded, executed and written
back in **one** clock cycle. (Fine print: FPGA memory can only be read
synchronously, so `imem` is addressed with `PCNext`, the *next* cycle's PC, so
the instruction is ready exactly when the PC changes.)

### 4.2 Decode: `controller`

The `controller` looks at `Instr[6:0]` (the opcode) and generates the control
signals. Actual excerpt:

```verilog
casex (OPcode)
    7'b0010011 : begin
        controls = 12'b100010000100; //i-type   ← addi: RegWrite=1, ALUSrc=1 (use the immediate)...
        gpu_instr = 0;
    end
    ...
    7'b0000111 : begin
        controls = 12'b000000000000; //          ← color: writes no register and no memory...
        gpu_instr = 1;               //          ← ...but enables the write to the GPU
    end
```

`controls` is split into `{RegWrite, ImmSrc, ALUSrc, MemWrite, ResultSrc,
Branch, ALUOp, Jump}`: twelve wires that steer the datapath's multiplexers.

### 4.3 Execute: `datapath`, `regfile`, `alu`

For `addi s1, zero, 50`: the register file reads `rs1 = x0` (always 0), `extend`
produces the sign-extended immediate 50, the ALU adds, and at the end of the
cycle 50 is written into `x9`.

For `color`: the register file has **five extra read ports** (`ga1..ga5` →
`gd1..gd5`) wired straight to the instruction's five fields, and the datapath
packs the values into a 64-bit command:

```verilog
g_instr = { g_c[11:0], g_h[9:0], g_w[9:0], g_y[8:0], g_x[9:0] };
//            color     height    width     y         x
```

For our pixel: `x=50, y=50, w=0, h=0, c=0x14D`.

### 4.4 FIFO → GPU → VRAM

- The command enters a 64-entry **FIFO** (`instruction_fifo`). The CPU keeps
  running without waiting; if the FIFO fills up, the CPU **freezes** (`stall`)
  until there's room.
- The **GPU** (`module gpu`) is an `IDLE → SETUP → PAINT` state machine. In
  `PAINT` it writes **one pixel per cycle** into the VRAM, at address
  `y * 320 + x`, sweeping the rectangle. For our pixel: address
  `50 * 320 + 50 = 16050`, value `0x14D`.
- The **VRAM** (`vga_memory_interface`) is a 320×240×12-bit dual-port memory:
  the GPU writes on one side while the VGA reads on the other.

### 4.5 VGA

The `vga_controller` counts pixels and lines of a 640×480@60 scan (800×525
cycles per frame in total, counting the blanking margins) and generates
`hsync`/`vsync`. Each VRAM pixel is drawn 2×2 on screen (`PIX_SCALE=2`): that's
why the machine "thinks" in 320×240 and the monitor sees 640×480.

`vsync` also goes back to the CPU: an `lw` from `0x00010000` reads it (§2,
`wait_vsync`).

```
            ┌────────────────────────── lw 0x10000 (vsync) ◀────────────────────┐
            ▼                                                                    │
  imem ─▶ CPU ─color─▶ FIFO ─▶ GPU ─writes─▶ VRAM ─reads─▶ VGA ─▶ hsync/vsync/rgb ┘
```

> **Experiment:** with `./rrm run dvd` open, think: how many cycles does the GPU
> need to paint `fill_screen`? (320×240 pixels at 1 pixel/cycle.) And how many
> cycles does a frame last? What happens if a program tries to clear the whole
> screen every frame?

---

## §5 Board level: what comes out of the pins

The SoC (`top`) doesn't know which board it's on. It's wrapped by a **board
module** ([`de1soc_top.v`](../processor/boards/de1soc/de1soc_top.v),
[`sockit_top.v`](../processor/boards/sockit/sockit_top.v)) that does four
things:

1. **Clock:** the board provides 50 MHz; VGA needs ~25 MHz. A flip-flop divides
   by 2 and the whole SoC runs at 25 MHz.
2. **Reset:** `KEY[0]` goes through two flip-flops (a synchronizer), plus an
   automatic reset at power-on.
3. **Color:** the SoC outputs 4 bits per channel (RGB444) and the board's video
   DAC (ADV7123) takes 8. The nibble is replicated: `0xD → 0xDD`. Our `0x14D`
   comes out as R=`0x11`, G=`0x44`, B=`0xDD`.
4. **DAC control:** `VGA_BLANK` (black outside the visible area), `VGA_CLK`
   (the DAC clock, inverted to sample in the middle of the pixel).

Which physical pin of the chip carries each signal is stated in the board's
`.qsf`, for example on the SoCKit:

```tcl
set_location_assignment PIN_AH3 -to VGA_BLANK_n
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to VGA_BLANK_n
```

---

## §6 FPGA level: the same Verilog, in silicon

Quartus **synthesizes** `top.v`: it turns every `always`, every `assign` and
every array into lookup tables (LUTs), flip-flops and memory blocks (M10K) of
the Cyclone V, and places and routes them inside the chip. The result is a
`.sof`, the FPGA's configuration.

What changes compared to simulation:

- **The program goes inside the `.sof`.** Memories are initialized at synthesis
  time from `memfile.mif` (Quartus doesn't read `$readmemb`). Changing the
  program means synthesizing again.
- **Anything that only works in simulation is a bug.** Large asynchronous-read
  memories, `===`, combinational dividers or `x` values in control signals
  simulate fine and fail (or don't fit) on the FPGA.
  [`boards/de1soc/README.md`](../processor/boards/de1soc/README.md#what-had-to-change-from-the-original-design)
  tells each of these cases as it was found in this project.

---

## Summary: the same thing, six times

| Level | Our pixel is... |
|---|---|
| C | `draw_rect(50, 50, 0, 0, 333)` |
| Assembly | `color a0, a1, a2, a3, a4` with `a0=50, a1=50, a2=0, a3=0, a4=333` |
| Machine code | `0x7358b507` at address `0x003c` |
| Microarchitecture | GPU command `{0x14D, 0, 0, 50, 50}` → `VRAM[16050] = 0x14D` |
| Board | `VGA_R=0x11, VGA_G=0x44, VGA_B=0xDD` for 2×2 `VGA_CLK` cycles on lines 100–101 |
| Monitor | a blue dot 100 px from the top edge and 100 px from the left |

Next step: get your hands dirty with the [exercises](05-exercises.md).
