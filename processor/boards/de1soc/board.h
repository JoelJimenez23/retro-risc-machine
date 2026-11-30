// DE1-SoC pin-name mapping for the shared test bench (../common/tb_board.cpp).
#pragma once
#include "Vde1soc_top.h"

using Dut = Vde1soc_top;
#define CLK50         CLOCK_50       // the board's 50 MHz clock
#define VGA_BLANK     VGA_BLANK_N    // ADV7123 BLANK, active low
#define KEY_RELEASED  0xF            // KEY[3:0] released (active low)
