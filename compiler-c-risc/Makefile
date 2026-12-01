# Retro RISC Machine - C compiler (ccrisc)
#
#   make            build build/ccrisc
#   make test       compile every program in examples/ to build/<name>.s
#   make clean      remove build artifacts
#
# ccrisc lowers a small C subset to RISC-V assembly text, which the sibling
# assembler (../compiler-risc-bin/rrmasm) turns into the CPU's memfile.dat.

CC      := cc
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Iinclude -O2
BUILD   := build

SRCS := src/main.c src/lexer.c src/parser.c src/ast.c src/symbols.c src/codegen.c src/io_utils.c
OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS))

CCRISC := $(BUILD)/ccrisc

.PHONY: all test clean

all: $(CCRISC)

$(CCRISC): $(OBJS) | $(BUILD)
	$(CC) $(CFLAGS) $(OBJS) -o $@

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

LIB := lib/rrm.c    # standard library (compiled together with every program)

# Compile every example (with the library) to build/<name>.s
test: $(CCRISC)
	@for f in examples/*.c; do \
		name=$$(basename $$f .c); \
		printf 'compiling %-16s ' "$$name"; \
		$(CCRISC) -o $(BUILD)/$$name.s $(LIB) $$f || exit 1; \
	done

clean:
	rm -rf $(BUILD)
