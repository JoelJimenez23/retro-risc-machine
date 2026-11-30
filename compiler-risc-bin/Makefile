# Retro RISC Machine - assembler toolchain
#
#   make            build all tools into build/
#   make rrmasm     build only the assembler
#   make bin2hex    build only the binary->hex helper
#   make dat2mif    build only the binary->Quartus .mif helper
#   make test       assemble every program in examples/
#   make clean      remove build artifacts

CC      := cc
CFLAGS  := -std=c11 -Wall -Wextra -Iinclude -O2
BUILD   := build

# Assembler sources (everything except the standalone helper tools).
ASM_SRCS := src/main.c src/isa.c src/lexer.c src/parser.c src/codegen.c src/io_utils.c
ASM_OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(ASM_SRCS))

RRMASM  := $(BUILD)/rrmasm
BIN2HEX := $(BUILD)/bin2hex
DAT2MIF := $(BUILD)/dat2mif

.PHONY: all rrmasm bin2hex dat2mif test clean

all: $(RRMASM) $(BIN2HEX) $(DAT2MIF)

rrmasm: $(RRMASM)
bin2hex: $(BIN2HEX)
dat2mif: $(DAT2MIF)

$(RRMASM): $(ASM_OBJS) | $(BUILD)
	$(CC) $(CFLAGS) $(ASM_OBJS) -o $@

$(BIN2HEX): src/bin2hex.c | $(BUILD)
	$(CC) $(CFLAGS) $< -o $@

$(DAT2MIF): src/dat2mif.c | $(BUILD)
	$(CC) $(CFLAGS) $< -o $@

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

# Assemble every example; each writes build/<name>.dat.
test: $(RRMASM)
	@for f in examples/*.txt; do \
		name=$$(basename $$f .txt); \
		printf 'assembling %-16s ' "$$name"; \
		$(RRMASM) $$f $(BUILD)/$$name.dat || exit 1; \
	done

clean:
	rm -rf $(BUILD)
