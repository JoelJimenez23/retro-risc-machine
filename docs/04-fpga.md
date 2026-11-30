# 4. FPGA with Quartus

The same `processor/top.v` you simulate is synthesized for a Cyclone V FPGA.
Two boards are supported, with the same flow:

| | Terasic DE1-SoC | Arrow SoCKit |
|---|---|---|
| Chip | Cyclone V SE `5CSEMA5F31C6` | Cyclone V SX `5CSXFC6D6F31C6` |
| Folder | [`processor/boards/de1soc/`](../processor/boards/de1soc/README.md) | [`processor/boards/sockit/`](../processor/boards/sockit/README.md) |
| Clock | `CLOCK_50` | `OSC_50_B3B` |
| Reset | `KEY[0]` | `KEY[0]` |
| Diagnostic LEDs | `LEDR[9:0]` | `LED[3:0]` |
| Video | VGA (ADV7123) | VGA (ADV7123) |
| Status | synthesized (resources and Fmax measured in its README) | verified in pin-level simulation and with `check`; **not yet synthesized or tested on a board** |

Only the FPGA side of the chip is used: the ARM processor (HPS) and the DDR3
memory are not involved.

## Quick flow

```bash
./rrm sim   sockit dvd      # 1) would the picture come out right? (no Quartus, ~1 min)
./rrm check sockit          # 2) are pins, device and revision consistent?
./rrm fpga  sockit dvd      # 3) compile program + synthesize + program (5-10 min)
```

`./rrm fpga` is `synth` + `program`. Separately:

```bash
./rrm synth   sockit dvd    # leaves processor/boards/sockit/output_files/sockit.sof
./rrm program sockit        # loads that .sof (lost when the board is powered off)
```

> **Changing the program means synthesizing again.** The program goes *inside*
> the `.sof` as the initial contents of instruction memory. There is no way
> (yet) to load another program without going through Quartus: that's one of
> the [advanced exercises](05-exercises.md).

After programming, plug the monitor into the board's VGA port. `KEY[0]`
restarts the program.

### Is it working? The LEDs tell you

Before looking at the monitor, look at the LEDs:

- **DE1-SoC:** `LEDR[7:0]` count frames (the high ones blink slowly),
  `LEDR[8]` = reset, `LEDR[9]` = visible area (half brightness).
- **SoCKit:** `LED[0]` blinks about once a second, `LED[3]` at half that rate,
  `LED[1]` = reset, `LED[2]` = visible area (half brightness).

If the frame LED blinks, **the VGA scan is running**. If the monitor is still
black or says "no signal", the problem is in the cable, the monitor or the
program, not in the video hardware.

## From the Quartus GUI

If you prefer the GUI (or run Quartus on native Windows):

1. Generate the program image: `./rrm prog sockit dvd`. This leaves
   `processor/boards/sockit/memfile.mif`. (On Windows, run this step in WSL in
   the same folder.)
2. In Quartus: *File → Open Project* → `processor/boards/sockit/sockit.qpf`.
3. *Processing → Start Compilation*.
4. *Tools → Programmer*: *Hardware Setup* → USB-Blaster II; *Auto Detect*;
   select the **5CSXFC6D6** device (not `SOCVHPS`), *Change File* →
   `output_files/sockit.sof`, tick *Program/Configure* and *Start*.

If you change the program (step 1), recompile (step 3): Quartus doesn't notice
on its own that the `.mif` changed unless you recompile.

## What's in each board folder

```
processor/boards/<board>/
├── <board>_top.v     wrapper: clock, reset, RGB444→888, LEDs. Instantiates `top`.
├── <board>.qsf       Quartus settings: device, files, PINS and I/O standards
├── <board>.sdc       timing constraints: clocks and paths that don't matter
├── <board>.qpf       the project (only names the revision)
├── board.h           pin names for the shared test bench
├── Makefile          3 lines: board name + include ../common/board.mk
└── README.md         details and quirks of that board
```

The shared logic (compiling the program, simulating, checking pins,
programming) lives in [`processor/boards/common/`](../processor/boards/common/).
To add a new board with VGA, copy the folder of the most similar one, change
the pin names and the device, add an entry to the `DEVICES` table in
`common/check_pins.py`, and check it with `./rrm sim <board>` and
`./rrm check <board>`.

## `./rrm check`: the pin checker

[`common/check_pins.py`](../processor/boards/common/check_pins.py) catches the
mistakes that leave a board dead **without a clear error** from Quartus:

- A `set_location_assignment` to a port that doesn't exist (Quartus ignores it
  with a warning lost among hundreds).
- A top-level port without a pin (Quartus puts it on a random pin).
- A `.qsf` that Quartus doesn't read (the `.qsf` name follows the `.qpf`
  **revision**, not the module name).
- A wrong `DEVICE` (Quartus picks a different chip by default in new projects).

After synthesizing, run it again: it compares against the actual *Fitter*
report (`output_files/<board>.pin`) and checks that all 29 video signals are on
their pin and at 3.3 V.

## Common problems

| Symptom | What to check |
|---|---|
| `quartus_sh: command not found` | Quartus is not on PATH: use `QUARTUS_BIN=...` ([installation](01-installation.md#fpga-quartus-prime-lite)) |
| Device error / "device not supported" | the Cyclone V package is missing from the Quartus install |
| `No JTAG hardware available` | udev rules, cable in the wrong port, or board powered off |
| `program.sh: no FPGA found in the JTAG chain` | same as above; or force the position: `JTAG_INDEX=2 ./rrm program sockit` |
| Negative slack in the Timing Analyzer | is the `.sdc` missing? Without it Quartus assumes 1 GHz. The report must list `clk25` at 40 ns |
| `Error (113025) ... memfile.dat` | Quartus doesn't read the `$readmemb` format; it must use `memfile.mif` (generated by `./rrm prog`) |
| LEDs blink but no picture | VGA cable, monitor (does it accept 640×480@60?), or the program doesn't draw: try it with `./rrm sim` |
| Nothing on LEDs or monitor | was the right `.sof` programmed? Is `KEY[0]` held down? Run `./rrm check` again after synthesizing |

More technical details (memory, clocks, what had to change in the design to make
it synthesizable) are in the [DE1-SoC README](../processor/boards/de1soc/README.md):
they apply equally to the SoCKit.
