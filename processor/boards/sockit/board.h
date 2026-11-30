// SoCKit pin-name mapping for the shared test bench (../common/tb_board.cpp).
#pragma once
#include "Vsockit_top.h"

using Dut = Vsockit_top;
#define CLK50         OSC_50_B3B     // 50 MHz oscillator in bank 3B
#define VGA_BLANK     VGA_BLANK_n    // ADV7123 BLANK, active low
#define KEY_RELEASED  0xF            // KEY[3:0] released (active low)
