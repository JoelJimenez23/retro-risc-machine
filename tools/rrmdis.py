#!/usr/bin/env python3
"""
rrmdis — teaching disassembler for the Retro RISC Machine.

Reads a memfile.dat (one instruction per line, 32 '0'/'1' characters, exactly
what imem's $readmemb loads) and, for every word, shows:

  - its address (PC) and its value in hex,
  - the bits split into the FIELDS the CPU decoder looks at
    (opcode, rd, funct3, rs1, rs2, funct7, immediate...),
  - and the assembly instruction those fields mean.

It is the reverse of rrmasm: it shows that the "binary" is not magic, just the
same fields that the `controller` module in processor/top.v splits apart with
wires (Instr[6:0], Instr[11:7], ...).

Usage:
    python3 tools/rrmdis.py memfile.dat            # the whole program
    python3 tools/rrmdis.py memfile.dat -n 10      # only the first 10
    python3 tools/rrmdis.py memfile.dat --no-fields

Instructions that rrmasm accepts but the hardware does NOT implement (blt, bge,
bltu, bgeu are never taken; lb/lh/lbu/lhu/sb/sh behave as lw/sw) are flagged
with "<- HW!" so they don't catch you by surprise.
"""
import argparse
import sys

ABI = ["zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
       "s0", "s1", "a0", "a1", "a2", "a3", "a4", "a5",
       "a6", "a7", "s2", "s3", "s4", "s5", "s6", "s7",
       "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"]

R_OPS = {  # (funct7, funct3) -> mnemonic
    (0x00, 0): "add", (0x20, 0): "sub", (0x00, 1): "sll", (0x00, 2): "slt",
    (0x00, 3): "sltu", (0x00, 4): "xor", (0x00, 5): "srl", (0x20, 5): "sra",
    (0x00, 6): "or", (0x00, 7): "and",
    (0x01, 0): "mul", (0x01, 1): "mulh", (0x01, 2): "mulhsu", (0x01, 3): "mulhu",
    (0x01, 4): "div", (0x01, 5): "divu", (0x01, 6): "rem", (0x01, 7): "remu",
}
I_OPS = {0: "addi", 2: "slti", 3: "sltiu", 4: "xori", 6: "ori", 7: "andi"}
LOADS = {0: "lb", 1: "lh", 2: "lw", 4: "lbu", 5: "lhu"}
STORES = {0: "sb", 1: "sh", 2: "sw"}
BRANCHES = {0: "beq", 1: "bne", 4: "blt", 5: "bge", 6: "bltu", 7: "bgeu"}

NO_HW = {"blt", "bge", "bltu", "bgeu", "lb", "lh", "lbu", "lhu", "sb", "sh"}


def bits(w, hi, lo):
    return (w >> lo) & ((1 << (hi - lo + 1)) - 1)


def sext(v, nbits):
    return v - (1 << nbits) if v & (1 << (nbits - 1)) else v


def r(n):
    return ABI[n]


def split(word_str, cuts):
    """Split the 32-bit string (MSB first) into chunks of the given widths."""
    out, i = [], 0
    for c in cuts:
        out.append(word_str[i:i + c])
        i += c
    return "|".join(out)


def decode(w, pc):
    """Return (format, fields_text, asm)."""
    s = format(w, "032b")
    op = bits(w, 6, 0)
    rd, f3, rs1, rs2, f7 = bits(w, 11, 7), bits(w, 14, 12), bits(w, 19, 15), bits(w, 24, 20), bits(w, 31, 25)

    if op == 0b0110011:                                   # R
        m = R_OPS.get((f7, f3), "?")
        return ("R", split(s, [7, 5, 5, 3, 5, 7]) + f"   f7={f7:07b} rs2={rs2} rs1={rs1} f3={f3:03b} rd={rd}",
                f"{m} {r(rd)}, {r(rs1)}, {r(rs2)}")

    if op == 0b0010011:                                   # I arithmetic / shifts
        imm = sext(bits(w, 31, 20), 12)
        if f3 in (1, 5):
            sh = bits(w, 24, 20)
            m = "slli" if f3 == 1 else ("srai" if f7 == 0x20 else "srli")
            return ("I", split(s, [7, 5, 5, 3, 5, 7]) + f"   f7={f7:07b} shamt={sh} rs1={rs1} f3={f3:03b} rd={rd}",
                    f"{m} {r(rd)}, {r(rs1)}, {sh}")
        m = I_OPS.get(f3, "?")
        return ("I", split(s, [12, 5, 3, 5, 7]) + f"   imm={imm} rs1={rs1} f3={f3:03b} rd={rd}",
                f"{m} {r(rd)}, {r(rs1)}, {imm}")

    if op == 0b0000011:                                   # loads
        imm = sext(bits(w, 31, 20), 12)
        m = LOADS.get(f3, "?")
        return ("I", split(s, [12, 5, 3, 5, 7]) + f"   imm={imm} rs1={rs1} f3={f3:03b} rd={rd}",
                f"{m} {r(rd)}, {imm}({r(rs1)})")

    if op == 0b0100011:                                   # stores
        imm = sext((bits(w, 31, 25) << 5) | bits(w, 11, 7), 12)
        m = STORES.get(f3, "?")
        return ("S", split(s, [7, 5, 5, 3, 5, 7]) + f"   imm={imm} rs2={rs2} rs1={rs1} f3={f3:03b}",
                f"{m} {r(rs2)}, {imm}({r(rs1)})")

    if op == 0b1100011:                                   # branches
        imm = sext((bits(w, 31, 31) << 12) | (bits(w, 7, 7) << 11) |
                   (bits(w, 30, 25) << 5) | (bits(w, 11, 8) << 1), 13)
        m = BRANCHES.get(f3, "?")
        return ("B", split(s, [7, 5, 5, 3, 5, 7]) + f"   imm={imm} rs2={rs2} rs1={rs1} f3={f3:03b}",
                f"{m} {r(rs1)}, {r(rs2)}, 0x{pc + imm:04x}")

    if op == 0b1101111:                                   # jal
        imm = sext((bits(w, 31, 31) << 20) | (bits(w, 19, 12) << 12) |
                   (bits(w, 20, 20) << 11) | (bits(w, 30, 21) << 1), 21)
        m = f"j 0x{pc + imm:04x}" if rd == 0 else f"jal {r(rd)}, 0x{pc + imm:04x}"
        return ("J", split(s, [20, 5, 7]) + f"   imm={imm} rd={rd}", m)

    if op == 0b0110111:                                   # lui
        imm = bits(w, 31, 12)
        return ("U", split(s, [20, 5, 7]) + f"   imm=0x{imm:05x} rd={rd}",
                f"lui {r(rd)}, {imm}")

    if op == 0b0000111:                                   # color (custom instruction)
        x, y, wr, hr, c = bits(w, 11, 7), bits(w, 16, 12), bits(w, 21, 17), bits(w, 26, 22), bits(w, 31, 27)
        return ("COLOR", split(s, [5, 5, 5, 5, 5, 7]) + f"   c={c} h={hr} w={wr} y={y} x={x}",
                f"color {r(x)}, {r(y)}, {r(wr)}, {r(hr)}, {r(c)}")

    return ("?", s, f"<unknown opcode {op:07b}>")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("memfile", help="memfile.dat (32 '0'/'1' characters per line)")
    ap.add_argument("-n", type=int, default=None, help="show only the first N")
    ap.add_argument("--no-fields", action="store_true", help="don't show the bits split into fields")
    a = ap.parse_args()

    words = []
    for ln, line in enumerate(open(a.memfile), 1):
        line = line.strip()
        if not line:
            continue
        if len(line) != 32 or set(line) - {"0", "1"}:
            sys.exit(f"{a.memfile}:{ln}: not a 32-bit binary word: {line!r}")
        words.append(int(line, 2))

    if a.n is not None:
        words = words[:a.n]

    for i, w in enumerate(words):
        pc = 4 * i
        fmt, fields, asm = decode(w, pc)
        warn = "   <- HW! not implemented by the CPU" if asm.split()[0] in NO_HW else ""
        print(f"0x{pc:04x}  {w:08x}  {fmt:5s} {asm}{warn}")
        if not a.no_fields:
            print(f"                      {fields}")


if __name__ == "__main__":
    main()
