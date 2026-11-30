#!/usr/bin/env python3
"""Generate architecture diagrams (SVG) for the Retro RISC Machine SoC (top.v).

Run:  python3 gen_diagrams.py   ->  writes *.svg here (then render to PNG).
Pure-stdlib; no external deps. Kept editable so diagrams track the RTL.
"""
import html

# ---- palette (subsystem -> (fill, stroke, title-color)) -------------------
PAL = {
    "cpu":   ("#dbeafe", "#2563eb", "#1e3a8a"),
    "mem":   ("#dcfce7", "#16a34a", "#14532d"),
    "io":    ("#fae8ff", "#a21caf", "#701a75"),
    "fifo":  ("#fef3c7", "#d97706", "#78350f"),
    "gpu":   ("#ede9fe", "#7c3aed", "#4c1d95"),
    "vram":  ("#ccfbf1", "#0d9488", "#134e4a"),
    "vga":   ("#fee2e2", "#dc2626", "#7f1d1d"),
    "out":   ("#e2e8f0", "#475569", "#1e293b"),
    "note":  ("#f8fafc", "#cbd5e1", "#334155"),
}
INK = "#334155"

def esc(s): return html.escape(str(s))

def header(w, h, title, subtitle=""):
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" font-family="Segoe UI, Helvetica, Arial, sans-serif">
<defs>
  <marker id="arr" markerWidth="12" markerHeight="12" refX="9" refY="4" orient="auto" markerUnits="userSpaceOnUse">
    <path d="M0,0 L9,4 L0,8 Z" fill="{INK}"/></marker>
  <marker id="arrO" markerWidth="12" markerHeight="12" refX="9" refY="4" orient="auto" markerUnits="userSpaceOnUse">
    <path d="M0,0 L9,4 L0,8 Z" fill="#94a3b8"/></marker>
  <filter id="sh" x="-20%" y="-20%" width="140%" height="140%">
    <feDropShadow dx="0" dy="2" stdDeviation="3" flood-color="#0f172a" flood-opacity="0.16"/></filter>
</defs>
<rect x="0" y="0" width="{w}" height="{h}" fill="#ffffff"/>
<rect x="0" y="0" width="{w}" height="64" fill="#0f172a"/>
<text x="28" y="34" fill="#ffffff" font-size="22" font-weight="700">{esc(title)}</text>
<text x="28" y="52" fill="#94a3b8" font-size="13">{esc(subtitle)}</text>
'''

def box(x, y, w, h, kind, title, lines=None, tfs=15, rx=12):
    fill, stroke, tc = PAL[kind]
    s = f'<g filter="url(#sh)"><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" stroke="{stroke}" stroke-width="2"/></g>'
    s += f'<text x="{x+w/2}" y="{y+22}" text-anchor="middle" fill="{tc}" font-size="{tfs}" font-weight="700">{esc(title)}</text>'
    if lines:
        for i, ln in enumerate(lines):
            s += f'<text x="{x+w/2}" y="{y+42+i*16}" text-anchor="middle" fill="#475569" font-size="12">{esc(ln)}</text>'
    return s

def label(x, y, text, size=12, color="#334155", weight="400", anchor="middle", bg=False):
    s = ""
    if bg:
        w = len(text) * size * 0.58 + 8
        s += f'<rect x="{x-w/2}" y="{y-size+2}" width="{w}" height="{size+6}" rx="4" fill="#ffffff" fill-opacity="0.92"/>'
    s += f'<text x="{x}" y="{y}" text-anchor="{anchor}" fill="{color}" font-size="{size}" font-weight="{weight}">{esc(text)}</text>'
    return s

def arrow(x1, y1, x2, y2, text=None, dashed=False, faint=False, tsize=12):
    dash = ' stroke-dasharray="6 4"' if dashed else ''
    col = "#94a3b8" if faint else INK
    mk = "arrO" if faint else "arr"
    s = f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{col}" stroke-width="2"{dash} marker-end="url(#{mk})"/>'
    if text:
        s += label((x1+x2)/2, (y1+y2)/2 - 5, text, size=tsize, bg=True)
    return s

def path(pts, text=None, dashed=False, faint=False, tat=None):
    dash = ' stroke-dasharray="6 4"' if dashed else ''
    col = "#94a3b8" if faint else INK
    mk = "arrO" if faint else "arr"
    d = "M " + " L ".join(f"{x},{y}" for x, y in pts)
    s = f'<path d="{d}" fill="none" stroke="{col}" stroke-width="2"{dash} marker-end="url(#{mk})"/>'
    if text and tat:
        s += label(tat[0], tat[1], text, bg=True)
    return s

def footer(w, h, note):
    return f'<text x="28" y="{h-16}" fill="#94a3b8" font-size="12">{esc(note)}</text>\n</svg>\n'

def write(name, content):
    with open(name, "w") as f:
        f.write(content)
    print("wrote", name)


# ===========================================================================
# 1) GLOBAL
# ===========================================================================
def global_diagram():
    W, H = 1480, 900
    s = header(W, H, "Retro RISC Machine — SoC (top.v)",
               "Single-cycle RV32I+M CPU + GPU + VGA. 320x240 framebuffer scanned out at 640x480@60. "
               "One clock: clk = 25 MHz pixel clock.")
    # inputs
    s += label(70, 110, "clk (25 MHz)", 13, "#0f172a", "700")
    s += label(70, 130, "reset", 13, "#0f172a", "700")
    s += arrow(120, 122, 175, 250, faint=True)

    # CPU cluster (left)
    s += box(150, 230, 250, 150, "cpu", "RISC CPU  (risc)",
             ["controller + datapath", "single-cycle RV32I + M", "decodes 'color' -> GPU"], tfs=17)
    # imem
    s += box(150, 100, 250, 90, "mem", "Instruction Memory (imem)",
             ["4096 x 32, synchronous read", "(memfile.dat / memfile.mif)"])
    s += path([(230, 230), (230, 190)], "PCNext", tat=(270, 212))
    s += path([(320, 190), (320, 230)], "Instr[31:0]", tat=(372, 212))
    # dmem + vsync periph
    s += box(150, 430, 250, 80, "mem", "Data Memory (dmem)", ["1024 x 32 words", "asynchronous read"])
    s += box(150, 540, 250, 70, "io", "vsync peripheral @ 0x10000",
             ["lw returns the vsync bit"])
    s += path([(230, 380), (230, 430)], "DataAdr / WriteData", tat=(232, 408))
    s += path([(320, 430), (320, 380)], "ReadData", tat=(360, 408))
    s += path([(260, 510), (260, 540)], faint=True)
    s += label(275, 528, "ReadData mux", 11, "#a21caf", anchor="start")

    # video pipeline (right, horizontal)
    yv = 250
    s += box(470, yv, 190, 150, "fifo", "Command FIFO",
             ["first-word", "fall-through", "64 x 64-bit"])
    s += box(720, yv, 190, 150, "gpu", "GPU  (my_gpu)",
             ["FSM:", "IDLE->SETUP->PAINT", "rasterizes rectangles"])
    s += box(970, yv, 200, 150, "vram", "VRAM  (my_vram)",
             ["320 x 240 x 12-bit", "dual port", "GPU writes / VGA reads"])
    s += box(1230, yv, 190, 150, "vga", "VGA controller",
             ["25 MHz, 800x525", "generates hsync/vsync", "scan x,y"])

    # CPU -> FIFO
    s += path([(400, 300), (470, 300)], "g_instr[63:0]", tat=(437, 288))
    s += label(437, 318, "wr_en", 10, "#d97706")
    # FIFO full -> CPU stall
    s += path([(470, 362), (400, 362)], faint=True)
    s += label(437, 380, "full -> stall", 10, "#d97706")
    # FIFO -> GPU
    s += path([(660, 300), (720, 300)], "cmd[63:0]", tat=(690, 288))
    s += path([(720, 350), (660, 350)], "rd_en", tat=(690, 368))
    # GPU -> VRAM (write port)
    s += path([(910, 300), (970, 300)], "addr/data/we", tat=(940, 288))
    # VRAM <-> VGA
    s += path([(1230, 320), (1170, 320)], "x, y, video_on", tat=(1200, 308))
    s += path([(1170, 360), (1230, 360)], faint=True)
    # VGA -> outputs
    s += box(1230, 470, 190, 70, "out", "VGA monitor", ["640 x 480", "(each pixel 2x2)"])
    s += path([(1325, 400), (1325, 470)], "hsync / vsync", tat=(1325, 438))
    # VRAM rgb -> monitor
    s += path([(1070, 400), (1070, 600), (1325, 600), (1325, 540)], "rgb[11:0]", tat=(1160, 590))
    # vsync feedback to peripheral
    s += path([(1230, 385), (1200, 385), (1200, 660), (440, 660), (440, 575), (402, 575)],
              "vsync (fed back to the 0x10000 peripheral)", dashed=True, faint=True, tat=(800, 652))

    s += footer(W, H, "Generated from top.v · processor/docs/architecture/gen_diagrams.py · "
                      "hsync/vsync/video_on are delayed 1 cycle to match the registered VRAM read")
    write("00_global.svg", s)


# ===========================================================================
# 2) CPU (single-cycle datapath + controller)
# ===========================================================================
def cpu_diagram():
    W, H = 1500, 840
    s = header(W, H, "Single-cycle RV32I+M CPU  (risc = controller + datapath)",
               "One cycle per instruction. The controller decodes the opcode and drives the datapath's muxes/ALU. "
               "mul/div and a full FIFO stall the CPU.")
    # controller band on top
    s += box(250, 96, 960, 88, "io", "controller  (decodes opcode / funct3 / funct7)",
             ["RegWrite · ImmSrc · ALUSrc · MemWrite · ResultSrc · Branch · ALUOp · Jump · Up · Sub · gpu_instr",
              "PCSrc = Branch & ((beq & Zero) | (bne & ~Zero)) | Jump      // blt/bge/bltu/bgeu: never taken"], tfs=15)

    # main datapath row (y center ~ 455)
    s += box(60, 410, 110, 92, "cpu", "PC", ["flopr 32b", "held on stall"])
    s += box(230, 410, 140, 92, "mem", "imem", ["sync read", "Instr[31:0]"])
    s += box(450, 350, 180, 210, "cpu", "Register File", ["32 x 32b", "2 RV read ports", "5 GPU read ports", "x0 = 0"])
    s += box(710, 402, 120, 84, "cpu", "muxes", ["ALUSrc / Up"])
    s += box(910, 392, 140, 120, "cpu", "ALU", ["add/sub/sll/slt", "sltu/xor/srl/sra", "or/and · Zero"])
    s += box(1120, 410, 150, 92, "mem", "dmem", ["load / store", "async read"])
    s += box(1320, 392, 120, 120, "cpu", "mux3", ["Result:", "Exec / mem", "/ PC+4"])
    # extend + mul/div + PC update
    s += box(710, 590, 150, 82, "cpu", "extend", ["immediate", "I/S/B/U/J"])
    s += box(900, 590, 200, 82, "cpu", "multiplier / divider", ["RV32M, multi-cycle", "1 / 33 cycles -> stall"])
    s += box(60, 600, 340, 82, "cpu", "PC update", ["PC+4  or  PC+imm  (by PCSrc)"])

    # main flow
    s += arrow(170, 456, 230, 456, "PCNext")
    s += arrow(370, 456, 450, 456, "instr")
    s += arrow(630, 440, 710, 440, "rs1/rs2")
    s += arrow(830, 444, 910, 444, "SrcA/B")
    s += arrow(858, 620, 940, 512, "imm")
    s += arrow(1050, 452, 1120, 452, "addr")
    s += arrow(1270, 452, 1320, 430, "readdata")
    # ALUResult routed BELOW dmem
    s += path([(1000, 512), (1000, 552), (1392, 552), (1392, 512)], "ALUResult", tat=(1200, 545))
    # mul/div result -> mux3
    s += path([(1100, 640), (1420, 640), (1420, 512)], "MulResult / DivResult", faint=True, tat=(1260, 632))
    # write-back along the bottom, back into regfile from the left
    s += path([(1350, 512), (1350, 762), (30, 762), (30, 520), (450, 520)],
              "Result -> rd  (write-back)", tat=(690, 774))
    # PC update -> PC
    s += arrow(115, 600, 115, 502, "PCNext")
    s += path([(95, 410), (95, 380), (30, 380), (30, 600), (60, 600)], faint=True)
    s += label(150, 585, "current PC", 10, "#94a3b8", anchor="start")

    # controller control lines (dashed down onto the datapath)
    for cx in (300, 520, 770, 980, 1195, 1380):
        s += arrow(cx, 184, cx, 250, dashed=True, faint=True)
    s += label(645, 240, "control signals", 11, "#94a3b8")

    s += footer(W, H, "Modules: controller, datapath { flopr, adder, regfile, extend, mux, mux3, alu, "
                      "multiplier, divider } · top.v")
    write("01_cpu.svg", s)


# ===========================================================================
# 3) GPU FSM
# ===========================================================================
def gpu_diagram():
    W, H = 1300, 760
    s = header(W, H, "GPU — rectangle rasterizer  (my_gpu)",
               "Reads a 64-bit command from the FIFO and paints a rectangle pixel by pixel into the VRAM.")
    # command decode
    s += box(60, 110, 560, 150, "fifo", "64-bit command (cmd_in)",
             ["x[9:0]  y[18:10]  w[28:19]  h[38:29]  color[50:39]",
              "x:0..319   y:0..239   w,h: size-1   color: RGB444"], tfs=15)
    # FSM states
    s += box(120, 380, 200, 110, "gpu", "IDLE", ["if FIFO not empty:", "latch the command,", "fifo_rd_en=1"])
    s += box(430, 380, 200, 110, "gpu", "SETUP", ["writes pixel (0,0)", "of the rectangle"])
    s += box(740, 380, 220, 110, "gpu", "PAINT", ["writes the current pixel", "advances curr_w/curr_h", "until the last one"])
    s += arrow(320, 435, 430, 435, "cmd ready")
    s += arrow(630, 435, 740, 435, "")
    s += path([(850, 490), (850, 570), (220, 570), (220, 490)], "last_pixel -> IDLE", tat=(535, 560))
    s += path([(840, 380), (840, 340), (960, 340), (960, 435), (962, 435)], "next pixel (loop)", faint=True, tat=(900, 332))

    # output to vram
    s += box(740, 620, 220, 80, "vram", "-> VRAM", ["vram_addr = y*320 + x", "vram_data = color12"])
    s += arrow(850, 490, 850, 620, "we / addr / data")
    # decode arrow
    s += arrow(340, 260, 220, 380, "decode", faint=True)

    s += footer(W, H, "FSM IDLE->SETUP->PAINT · 1 pixel per cycle · in_bounds clips to 320x240")
    write("02_gpu.svg", s)


# ===========================================================================
# 4) FIFO (FWFT)
# ===========================================================================
def fifo_diagram():
    W, H = 1200, 640
    s = header(W, H, "Command FIFO — first-word fall-through  (my_fifo)",
               "Circular queue between the CPU (producer) and the GPU (consumer). 64 words of 64 bits (FIFO_DEPTH).")
    s += box(80, 250, 180, 110, "cpu", "CPU (producer)", ["writes g_instr", "on `color`;", "full -> CPU stall"])
    # ring buffer cells
    cells_x = 360
    for i in range(8):
        fill = "#fef3c7"
        s += f'<rect x="{cells_x+i*60}" y="270" width="56" height="70" rx="6" fill="{fill}" stroke="#d97706" stroke-width="2"/>'
        s += label(cells_x+i*60+28, 312, f"m{i}", 12, "#78350f")
    s += label(cells_x+240, 250, "mem[0 .. DEPTH-1]", 13, "#78350f", "700")
    s += label(cells_x+30, 380, "tail (read)", 11, "#16a34a", "700")
    s += arrow(cells_x+30, 366, cells_x+30, 342, )
    s += label(cells_x+7*60+28, 380, "head (write)", 11, "#2563eb", "700")
    s += arrow(cells_x+7*60+28, 366, cells_x+7*60+28, 342, )

    s += box(940, 250, 180, 110, "gpu", "GPU (consumer)", ["dout = mem[tail]", "(combinational)", "rd_en -> tail++"])
    s += arrow(260, 305, 360, 305, "din / wr_en")
    s += arrow(cells_x+8*60-10, 305, 940, 305, "dout")

    s += box(360, 430, 760, 110, "note", "Why first-word fall-through?",
             ["With a registered output, dout lagged one command behind and the GPU lost the LAST command.",
              "Now dout = mem[tail] is combinational: the oldest command is visible AT ONCE; rd_en only advances tail."], tfs=14)
    s += footer(W, H, "assign dout = mem[tail];  ·  do_rd = rd_en & !empty  ·  count drives full/empty  ·  "
                      "full freezes the CPU (ext_stall)")
    write("03_fifo.svg", s)


# ===========================================================================
# 5) VGA controller
# ===========================================================================
def vga_diagram():
    W, H = 1300, 760
    s = header(W, H, "VGA controller — 640x480@60 timing  (my_vga)",
               "Runs at the 25 MHz pixel clock (CLK_DIV=1, so p_tick is always 1). "
               "Two counters generate the position and the sync signals.")
    s += box(70, 110, 220, 90, "vga", "clk = 25 MHz pixel clock", ["p_tick = 1 every cycle", "(VGA_DIV = CLK_DIV = 1)"])
    s += box(70, 250, 250, 100, "vga", "h_count  (0..799)", ["counts PIXELS per row", "800 px = 1 row"])
    s += box(70, 400, 250, 100, "vga", "v_count  (0..524)", ["counts ROWS per frame", "525 rows = 1 frame"])
    s += arrow(180, 200, 180, 250, "p_tick")
    s += path([(320, 300), (360, 300), (360, 450), (320, 450)], "row wrap -> v_count++", tat=(330, 380))

    # timing bands
    bx, bw = 470, 760
    s += label(bx, 250, "ONE FRAME = 525 rows (16.8 ms = 60 Hz)", 14, "#0f172a", "700", anchor="start")
    s += f'<rect x="{bx}" y="265" width="{bw*480//525}" height="46" rx="4" fill="#bbf7d0" stroke="#16a34a"/>'
    s += label(bx + bw*480//525/2, 293, "VISIBLE  rows 0..479", 12, "#14532d")
    off = bw*480//525
    s += f'<rect x="{bx+off}" y="265" width="{bw*45//525}" height="46" rx="4" fill="#fecaca" stroke="#dc2626"/>'
    s += label(bx+off+ bw*45//525/2, 285, "BLANK", 10, "#7f1d1d")
    s += label(bx+off+ bw*45//525/2, 300, "480..524", 9, "#7f1d1d")
    s += label(bx, 340, "hsync: 1 pulse per ROW   ·   vsync: 1 pulse per FRAME (rows 513..514, active low)", 13, "#334155", anchor="start")

    s += box(bx, 400, 340, 110, "vga", "outputs", ["hsync = ~(h in 688..783)", "vsync = ~(v in 513..514)", "video_on = h<640 & v<480"])
    s += box(bx+380, 400, 340, 110, "io", "vsync -> CPU", ["exposed at 0x10000", "wait_vsync() waits for its edge", "= 1 iteration per frame"])
    s += arrow(bx+340, 455, bx+380, 455, "vsync")

    s += footer(W, H, "HD=640 HF=16 HB=48 HR=96 (799)  ·  VD=480 VF=10 VB=33 VR=2 (524)  ·  x,y feed the VRAM read port")
    write("04_vga.svg", s)


# ===========================================================================
# 6) VRAM dual-port
# ===========================================================================
def vram_diagram():
    W, H = 1240, 680
    s = header(W, H, "VRAM — 320x240x12 dual-port framebuffer  (my_vram)",
               "One memory, two clients: the GPU writes pixels and the VGA reads them for display, each pixel shown 2x2.")
    s += box(520, 250, 200, 160, "vram", "vram[0 .. 76799]", ["320 x 240", "12-bit RGB444", "= 0.92 Mbit (M10K)"])
    # write port (GPU)
    s += box(80, 150, 220, 120, "gpu", "PORT A — write", ["from the GPU", "we = vram_we &", "addr < 76800"])
    s += arrow(300, 250, 520, 300, "addr / data / we")
    # read port (VGA)
    s += box(80, 400, 220, 130, "vga", "PORT B — read", ["from the VGA", "read_addr =", "(y>>1)*320 + (x>>1)", "registered (1 cycle)"])
    s += arrow(300, 430, 520, 360, "x, y")
    s += arrow(520, 380, 300, 470, "rgb_out", )
    # to monitor
    s += box(880, 300, 250, 90, "out", "rgb_out -> monitor", ["if video_on (delayed)", "else black"])
    s += arrow(720, 330, 880, 330, "12-bit")

    s += box(470, 470, 700, 110, "note", "Real-hardware note",
             ["320x240x12 = 921,600 bits: ~90 M10K blocks, 26% of the DE1-SoC's embedded memory.",
              "The read is registered (M10K has no async read): top delays hsync/vsync/video_on by 1 cycle."], tfs=13)
    s += footer(W, H, "PIX_SCALE=2: VGA coordinates are shifted right by 1 (pixel doubling)  ·  "
                      "separate write/read always blocks = simple dual-port M10K")
    write("05_vram.svg", s)


if __name__ == "__main__":
    global_diagram()
    cpu_diagram()
    gpu_diagram()
    fifo_diagram()
    vga_diagram()
    vram_diagram()
    print("done")
