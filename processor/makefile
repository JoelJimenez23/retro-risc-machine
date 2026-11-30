# Retro RISC Machine - full SoC (CPU + GPU + VGA) Verilator/SDL2 simulator.
#
#   make            build the simulator (obj_dir/Vtop)
#   make run        build and run it (renders the VGA output in an SDL2 window)
#   make clean      remove the build directory
#
# The program the CPU runs is loaded from memfile.dat by `imem` (top.v). Build a
# program from C with the sibling toolchain and drop it in here as memfile.dat:
#
#   ../compiler-c-risc/build/ccrisc -o game.s ../compiler-c-risc/lib/rrm.c game.c
#   ../compiler-risc-bin/build/rrmasm game.s memfile.dat
#   make run
#
# The SoC is 320x240 RGB444, scanned out as 640x480@60 with pixel doubling: the
# same parameters the board builds use (see boards/), so what you see here is
# what the board produces. The SDL2 window is 640x480 with the texture stretched.

VERILATOR ?= verilator
TOP       := top
RTL       := top.v          # single-file SoC; top module is `top`
TB        := sim_main.cpp    # SDL2 harness: reads the RTL raster coords, one present per frame

SDL2_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null)
SDL2_LIBS   := $(shell pkg-config --libs   sdl2 2>/dev/null)

ifeq ($(SDL2_LIBS),)
$(error "SDL2 not found. Install libsdl2-dev (apt) / sdl2 (pacman) / sdl2 (brew)")
endif

# --public-flat-rw exposes the internal nets the harness reads for the exact
# pixel coordinate (top.w_pixel_x/y, video_on); without it -O3 inlines them.
# -DRRM_SIM_INIT enables imem's $readmemb. Quartus does NOT define this macro,
# so in synthesis the program image comes in through the .mif only.
VFLAGS := --cc --exe --build -j 0 -O3 -Wno-fatal --public-flat-rw -DRRM_SIM_INIT --top-module $(TOP) \
          -CFLAGS "$(SDL2_CFLAGS) -O2" \
          -LDFLAGS "$(SDL2_LIBS)"

EXE := obj_dir/V$(TOP)

all: $(EXE)

$(EXE): $(RTL) $(TB)
	$(VERILATOR) $(VFLAGS) $(RTL) $(TB)

run: $(EXE)
	./$(EXE)

clean:
	rm -rf obj_dir

.PHONY: all run clean
