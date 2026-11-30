# 5. Exercises

Exercises ordered by abstraction level. Each one says what to touch, what to
investigate and **how to check** that it's right. The first ones only need the
simulator; the last ones, a board.

Work in `playground/` for your programs. If you modify the compiler or the
Verilog, do it on a git branch (`git switch -c my-exercise`) so you can compare
against the original.

> **Golden rule:** `make test` compiling the examples does **not** prove
> anything: it only says there are no syntax errors. You test by **running**:
> `./rrm run`, `./rrm sim`, and self-checking programs (see
> [simulation](03-simulation.md#self-checking-programs)).

---

## Level 1 — Programming the machine (C)

### E1. Your first animation

Copy `playground/template.c` to `playground/e1.c`. Add a second square with a
different speed and color, and make it change color every time it bounces.

- **Check:** `./rrm run e1`.
- **Investigate:** what happens if you remove `wait_vsync()`? And if you remove
  the "erase where it was" step? Explain what you see in terms of what the GPU
  does.

### E2. Shapes

Use `line` and `fill_triangle` from [`lib/rrm.c`](../compiler-c-risc/lib/rrm.c)
to draw a house, a star or your initials.

- **Investigate:** `fill_triangle` emits one `color` command per line; `line`
  emits one per pixel. Compare how many commands each needs for the same
  triangle. Why is filling cheaper than drawing the outline?

### E3. The cost of a function

```bash
./rrm list        # instructions of every program
```

Write a program that calls `draw_rect` once, then 5 times, then 20 (no loop,
one call after another). Write down the instruction count.

- **Investigate:** does it grow linearly? Why? (Hint:
  [§2 of the levels doc](02-abstraction-levels.md#2-assembly-level-what-the-compiler-generates).)
  What happens if the 20 calls go inside a `for`? What is this machine's limit
  and what imposes it?

---

## Level 2 — The compiler (C → assembly)

### E4. Reading what the compiler generates

Write a small program with an `if/else`, a `while` and a `for`. Look at
`./rrm asm <prog>` and point out, for each C construct, which labels and which
jumps it generates.

- **Investigate:** the compiler only uses `beq`, `bne` and `j` for control
  flow, and `slt` to compare. How does `if (a >= b)` translate with just that?

### E5. Useless copies

In [§2](02-abstraction-levels.md#2-assembly-level-what-the-compiler-generates)
`rect.c` generates 17 instructions, 10 of which are `addi rX, rY, 0` copies.
Find in [`compiler-c-risc/src/codegen.c`](../compiler-c-risc/src/codegen.c)
(function `gen_call`) where the arguments are copied into the parameters.

- **Investigate:** when is it *safe* not to copy and use the argument's register
  directly? (Think of a function that modifies its parameter.)
- **Implement** the optimization for the safe case.
- **Check:** `./rrm list` before and after (the instruction count must go down)
  and that **all** examples still look the same (`./rrm sim de1soc <example>`
  and compare the images; `selftest_m` must stay all green).

Read [`compiler-c-risc/README.md`](../compiler-c-risc/README.md) first; the
`CLAUDE.md` in that folder also summarizes the internal architecture.

---

## Level 3 — Assembly and machine code

### E6. Encoding by hand

Without tools, encode in binary: `addi a0, zero, -1`, `add t0, t1, t2`,
`sw a0, 8(sp)` and `color a0, a1, a2, a3, a4`. Check your result by writing
them into `playground/e6.s` and running `./rrm bin e6`.

- **Investigate:** why is the `sw` immediate split into two pieces of the word?
  What's the advantage for the hardware of `rs1`, `rs2` and `rd` always being
  in the same positions?

### E7. A pure-assembly program

Starting from [`playground/hello_asm.s`](../playground/hello_asm.s), write a
gradient in assembly: a loop that paints 16 horizontal stripes with 16 shades
of one color.

- **Check:** `./rrm run e7`, and compare it with the size of
  [`examples/gradient.c`](../compiler-c-risc/examples/gradient.c) compiled
  (`./rrm list`). Can you beat the compiler?

### E8. The assembler lies

`rrmasm` accepts `blt`, `bge`, `bltu` and `bgeu`, but the CPU **never** takes
them. Write a `.s` that proves it: paint the screen green if a `blt` that should
jump does jump, and red if it doesn't.

- **Check:** `./rrm run e8` should come out **red**. Keep this program: it's the
  test for exercise E9.
- **Investigate:** `./rrm bin e8` flags the instruction with `<- HW!`. Which
  part of the 32-bit word tells `beq` apart from `blt`? Which part of the
  hardware ignores it?

---

## Level 4 — Microarchitecture (Verilog)

Everything is in [`processor/top.v`](../processor/top.v). Before touching it,
read the FPGA constraints in
[`CLAUDE.md`](../CLAUDE.md#fpga-constraints-on-the-rtl): whatever you write has
to be synthesizable, not just simulate.

### E9. Implementing `blt`, `bge`, `bltu`, `bgeu`

The branch decision is in the `controller`:

```verilog
wire BranchTaken = Branch & ((Funct3 == 3'b000 &  Zero) |   // beq
                             (Funct3 == 3'b001 & ~Zero));    // bne
```

There is only one ALU flag, `Zero`. `blt` needs to know whether `rs1 < rs2`
(signed), and `bltu`, unsigned.

- **Design** where that signal comes from (a new ALU flag? a separate
  comparison in the datapath?) and route it to the `controller`.
- **Check:** your E8 program turns green. Write a version that tests all four
  branches with positive and negative numbers and the case `0x80000000` vs `1`
  (signed and unsigned give different answers). All examples must keep working.
- **Extra:** remove the `<- HW!` flag for those instructions in
  `tools/rrmdis.py`, and make the compiler use `bge` instead of `slt` + `beq`.
  How many instructions does `cube.c` save?

### E10. An input peripheral: the push-buttons

Today the CPU's only input is `vsync` at address `0x00010000`. Add the board's
push-buttons at `0x00010004`, following the same pattern:

1. In `top`: a new input port (e.g. `input wire [3:0] keys`) and one more branch
   in the read multiplexer, next to `sel_vsync`.
2. In the board wrappers (`de1soc_top.v`, `sockit_top.v`): connect `~KEY`
   (active low) through a two-flip-flop synchronizer, like `KEY[0]`.
3. In [`sim_main.cpp`](../processor/sim_main.cpp): drive `top->keys` from the
   PC keyboard using SDL events.
4. In the compiler: a new intrinsic `read_keys()`, copying how `wait_vsync()`
   is implemented in `gen_call` (`codegen.c`).
5. A game: a paddle moved with the buttons.

- **Check:** in the simulator with the keyboard; `./rrm check <board>` to make
  sure no pin is missing; and on the board.
- **Investigate:** why does an input coming from a button need to be
  synchronized? What could happen otherwise?

### E11. Measuring time: a cycle counter

Add a 32-bit counter that increments every cycle and read it with `lw` at
`0x00010008`. Use it to measure how many cycles a division (`/`) and a
multiplication (`*`) take, and paint the result as bars on screen.

- **Check:** compare against what the design says (multiplication: 1 stall
  cycle; division: 33). Does it match? What else are you counting without
  meaning to?

---

## Level 5 — Board and FPGA

### E12. Reading the synthesis reports

Synthesize the same program for both boards (or for the one you have) and look
in `processor/boards/<board>/output_files/`:

- `*.fit.summary`: ALMs, registers, memory bits, M10K blocks, DSPs.
- `*.sta.summary`: the *slack* of `clk25`.

- **Investigate:** which module of `top.v` uses the most memory and why? What's
  the Fmax and how much margin is there over 25 MHz? Compare the utilization
  percentage between the DE1-SoC and the SoCKit.

### E13. A real PLL

The 25 MHz clock comes from dividing 50 MHz by 2; the VGA standard asks for
25.175 MHz. Use Quartus's *IP Catalog* to generate a 25.175 MHz PLL and replace
the divider in your board's wrapper (and its `create_generated_clock` in the
`.sdc`).

- **Check:** the monitor still shows a picture; in the monitor's menu, look at
  the frequency it detects before and after.
- **Investigate:** why did the divide-by-2 work anyway?

### E14. LEDs driven by the program

Add a **write** peripheral: an `sw` to `0x00010010` sets the board's LEDs. (Look
at how `dmem` avoids writing RAM when the address is the peripheral's.) Use it
to show on the LEDs, for example, the number of bounces of the E1 animation.

---

## Final project (open-ended)

Some bigger ideas that combine several levels:

- **A complete game** using the E10 buttons: Pong, Snake, Breakout. The
  4096-instruction limit forces you to think about code size.
- **UART loader:** have the program arrive over the serial port instead of
  living inside the `.sof`, so changing the program doesn't require
  re-synthesizing.
- **Sprites:** a GPU mode that copies an 8×8 block from a pattern memory instead
  of painting a flat color.
- **`jalr`:** implement it in the CPU and change the compiler to call functions
  instead of copying them (and with that, allow recursion).
