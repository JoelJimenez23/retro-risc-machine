# Retro RISC Machine on the Arrow SoCKit

Port of the SoC to the **Arrow SoCKit** (Cyclone V SX `5CSXFC6D6F31C6`). As on
the DE1-SoC, it only uses the FPGA side: neither the HPS (the ARM) nor the
DDR3. Everything fits in embedded memory.

The RTL is the same [`../../top.v`](../../top.v), with the same parameters;
this folder only holds the pin wrapper, the constraints and the Quartus
project. The build logic is the shared one in [`../common/`](../common/).

> **Status:** verified with the board-level simulation (frame rebuilt from the
> VGA pins, 480×640 and 50,400 `hsync` cycles) and with `make check` (42/42
> ports with a pin, correct device). **It has not been synthesized or tested on
> a physical SoCKit yet.** If you're the first one to do it, run
> `./rrm check sockit` after synthesizing: it compares the Fitter's actual
> pin-out with the `.qsf`.

---

## Getting started

From the root of the repository:

```bash
./rrm sim   sockit dvd     # (optional) frame from the pins -> out/dvd/frame_sockit.png
./rrm check sockit         # pins / device / revision
./rrm fpga  sockit dvd     # compiles the program, synthesizes and programs
```

Or, from this folder, with make:

```bash
make prog PROG=dvd   &&   make sim   &&   make build   &&   make program
```

Plug a monitor into the board's VGA port. **`KEY[0]` is reset** (not to be
confused with `KEY4`/`FPGA_RESET_n`, which clears every register in the chip,
nor with `KEY5`/`KEY6`, which reset the HPS).

Diagnostic LEDs:

| LED | Meaning |
|---|---|
| `LED[0]` | blinks ~once per second: the VGA scan is running |
| `LED[1]` | reset active |
| `LED[2]` | visible area (half brightness if there's video) |
| `LED[3]` | blinks at half the rate of `LED[0]` |

If `LED[0]` blinks and the monitor is black, the video hardware works: check
the cable, the monitor or the program (`./rrm sim` tells you without a board).

---

## SoCKit specifics

**JTAG chain.** The on-board USB-Blaster II sees two devices: the HPS
(`SOCVHPS`) and the FPGA. `make program` / `./rrm program sockit` work out the
FPGA's position with `jtagconfig`. If switch `SW4.1` (`JTAG_HPS_EN`) is *On*,
the HPS leaves the chain and the FPGA becomes the only device: the script
handles that too. To force it: `JTAG_INDEX=1 ./rrm program sockit`.

**Configuration switches (`SW6`, MSEL).** The `.sof` is loaded over JTAG, so
you normally don't need to touch `SW6`. Careful: if someone programmed the
board's EPCQ flash, at power-on it will boot *that* design until you load
yours.

**I/O standards.** Unlike the DE1-SoC, not everything is 3.3 V:

| Signals | Standard | Why it matters |
|---|---|---|
| `VGA_*`, `KEY`, `LED` | 3.3-V LVTTL | the ADV7123 is a 3.3 V part |
| `SW[3:0]` | **2.5 V** | that's how the manual declares them: their bank is not 3.3 V |
| `OSC_50_B3B` | **1.5 V** | that's how the reference `.qsf` declares it for bank 3B |

If you copy pins from another project, copy their `IO_STANDARD` too: Quartus
doesn't know what voltage the board powers each bank with, and a wrong standard
doesn't always produce an error.

**Device.** Production SoCKits carry the `5CSXFC6D6F31C6`; the earliest units,
`5CSXFC6D6F31C8ES` engineering samples. If the marking on yours ends in
`C8ES`, change the `DEVICE` line in [`sockit.qsf`](sockit.qsf) (`make check`
accepts both).

**Resources.** The 5CSXFC6 is larger than the DE1-SoC's 5CSEMA5, so the design
(≈26% of the DE1-SoC's embedded memory) fits with more room to spare. The exact
figures for this board come from `output_files/sockit.fit.summary` after the
first synthesis.

---

## Where the pins come from

The assignments in [`sockit.qsf`](sockit.qsf) are those of the **SoCKit User
Manual** (push-button, switch, LED and VGA tables, with their I/O standards),
cross-checked pin by pin against an existing `.qsf` from a SoCKit project: the
41 VGA (29), KEY, SW and LED assignments match in both sources.

The `OSC_50_B3B` → `PIN_AF14` clock is not in the manual's text tables and
comes only from the reference `.qsf`. It is consistent: `AF14` is a dedicated
clock input of the F31 package and the same pin the DE1-SoC uses for its
`CLOCK_50`.

As with any board: **check against your revision's manual before programming**
if something doesn't add up. The manual is on the SoCKit page at
[rocketboards.org](https://www.rocketboards.org/foswiki/Documentation/ArrowSoCKitEvaluationBoard).

---

## Differences from the DE1-SoC

Only in the wrapper; the SoC is identical.

| | DE1-SoC | SoCKit |
|---|---|---|
| Top level | `de1soc_top` | `sockit_top` |
| Clock | `CLOCK_50` (3.3 V) | `OSC_50_B3B` (1.5 V) |
| LEDs / switches | 10 / 10 | 4 / 4 |
| BLANK/SYNC names | `VGA_BLANK_N`, `VGA_SYNC_N` | `VGA_BLANK_n`, `VGA_SYNC_n` |

Port names follow each board's manual so they can be looked up verbatim. The
shared test bench maps them through [`board.h`](board.h).

Everything else (clocks, memory, why `imem` is synchronous, the `.mif`, the
`INIT_FILE` parameter problem, what to do if timing doesn't close) is explained
in the [DE1-SoC README](../de1soc/README.md) and applies here too.
