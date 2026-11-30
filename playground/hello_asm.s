// hello_asm.s — a program written directly in assembly, no C involved.
//
//   ./rrm run hello_asm        ./rrm bin hello_asm
//
// Paints a flag with three vertical stripes (blue, white, red) using only
// addi/slli/or and the custom instruction `color x, y, w, h, c`, which paints a
// (w+1) x (h+1) pixel rectangle with color c (12 bits, 0xRGB).
//
// Careful: the assembler accepts more than the CPU implements. Stick to what
// the `controller` in processor/top.v decodes: R-type, addi/andi/ori/xori/
// slti/sltiu, slli/srli/srai, lw/sw, beq/bne, lui, jal/j and color.
// (blt/bge/bltu/bgeu assemble but are NEVER taken; lb/sb/... act as lw/sw.)

    // Colors. An addi carries a 12-bit SIGNED immediate (-2048..2047), so
    // 0xF00 or 0xFFF don't fit in one go: they are built with shifts.
    addi t0, zero, 0xF      // t0 = 0x00F  (full blue)
    slli t1, t0, 4          // t1 = 0x0F0  (green)
    slli t2, t0, 8          // t2 = 0xF00  (red)
    or   t3, t0, t1         // t3 = 0x0FF
    or   t3, t3, t2         // t3 = 0xFFF  (white)

    addi a1, zero, 0        // y = 0
    addi a3, zero, 239      // h = 240 pixels - 1 (full height)
    addi a2, zero, 105      // w = 106 pixels - 1

    addi a0, zero, 0        // stripe 1: x = 0, blue
    color a0, a1, a2, a3, t0

    addi a0, zero, 106      // stripe 2: x = 106, white
    color a0, a1, a2, a3, t3

    addi a0, zero, 212      // stripe 3: x = 212, red
    addi a2, zero, 107      //           w = 108 - 1, to reach exactly 320
    color a0, a1, a2, a3, t2

end:
    j end                   // the CPU has no "stop": it stays in a loop
