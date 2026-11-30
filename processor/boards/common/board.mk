# ---------------------------------------------------------------------------
# Retro RISC Machine — shared board flow (Verilator + Quartus)
#
# Included by each board's Makefile (boards/<board>/Makefile), which first
# defines:
#
#   BOARD        Quartus revision name (= <BOARD>.qsf, <BOARD>.qpf)
#   TOP_ENTITY   top-level module of the board wrapper
#
# Targets:
#
#   make prog PROG=dvd     compiles examples/dvd.c -> memfile.dat + memfile.mif
#   make prog SRC=path.c   ... or any .c / .s of yours (absolute, or relative to here)
#   make sim               simulates the BOARD from its pins and dumps frame.ppm
#   make check             verifies that the .qsf and the top level agree
#   make build             synthesizes with Quartus (quartus_sh --flow compile)
#   make program           loads the .sof into the FPGA over USB-Blaster II
#   make clean             deletes generated files
#
# `make prog` leaves memfile.dat/.mif in the board directory: the .mif is what
# Quartus puts into instruction memory (imem's ram_init_file attribute) and the
# .dat is what $readmemb reads in simulation.
#
# Quartus: if its binaries are not on your PATH, say where they are with
#   make build QUARTUS_BIN=$HOME/intelFPGA_lite/<version>/quartus/bin
# ---------------------------------------------------------------------------

PROG    ?= dvd

ROOT    := ../../..
COMMON  := ../common
RTL     := ../../top.v
CCRISC  := $(ROOT)/compiler-c-risc/build/ccrisc
RRMASM  := $(ROOT)/compiler-risc-bin/build/rrmasm
DAT2MIF := $(ROOT)/compiler-risc-bin/build/dat2mif
LIB     := $(ROOT)/compiler-c-risc/lib/rrm.c
SRC     ?= $(ROOT)/compiler-c-risc/examples/$(PROG).c

# Must match IMEM_WORDS in the board wrapper (and in top.v): the .mif DEPTH
# and the memory depth must be equal.
IMEM_WORDS := 4096

WARMUP ?= 1500000       # 50 MHz clock cycles before capturing the frame

QUARTUS_BIN ?=
Q := $(if $(QUARTUS_BIN),$(QUARTUS_BIN)/,)

.PHONY: prog sim check build program clean tools

tools:
	@$(MAKE) -s -C $(ROOT)/compiler-c-risc
	@$(MAKE) -s -C $(ROOT)/compiler-risc-bin

# SRC can be C (goes through ccrisc) or a hand-written .s (doesn't).
prog: tools
ifeq ($(suffix $(SRC)),.s)
	cp $(SRC) program.s
else
	$(CCRISC) -o program.s $(LIB) $(SRC)
endif
	$(RRMASM) program.s memfile.dat
	$(DAT2MIF) memfile.dat memfile.mif $(IMEM_WORDS)

memfile.dat:
	@echo "No program loaded. Run first: make prog PROG=<name>" >&2
	@false

# BOARD-level simulation: instantiates the <TOP_ENTITY> wrapper and emulates
# the ADV7123 DAC, rebuilding a frame from the PINS (VGA_R/G/B, HS, VS, BLANK,
# CLK). Unlike the SDL simulator in processor/, which reads the `vram` array
# from the inside, this does validate VGA timing, pixel doubling and the
# RGB444->888 expansion. board.h maps each board's pin names.
sim: memfile.dat board.h $(COMMON)/tb_board.cpp $(TOP_ENTITY).v $(RTL)
	verilator --cc --exe --build -j 0 -O2 -Wno-fatal -DRRM_SIM_INIT \
	    --top-module $(TOP_ENTITY) -Mdir obj_sim -CFLAGS -I$(CURDIR) \
	    $(TOP_ENTITY).v $(RTL) $(COMMON)/tb_board.cpp -o tb_board
	./obj_sim/tb_board $(WARMUP) frame.ppm

check:
	python3 $(COMMON)/check_pins.py $(TOP_ENTITY).v $(BOARD).qsf

build:
	$(Q)quartus_sh --flow compile $(BOARD)

program:
	QUARTUS_BIN="$(QUARTUS_BIN)" JTAG_INDEX="$(JTAG_INDEX)" \
	    $(COMMON)/program.sh output_files/$(BOARD).sof

clean:
	rm -rf output_files db incremental_db obj_sim *.qws *.s *.ppm *.png \
	       memfile.dat memfile.mif
