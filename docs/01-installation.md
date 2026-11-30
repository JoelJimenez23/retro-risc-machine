# 1. Installation

There are two levels of installation. With the first one you can already do
almost everything; the second is only needed to take the design to a board.

| To... | You need |
|---|---|
| Compile, assemble, look at the bits | `gcc`, `make`, `python3` |
| Simulate with a window (`./rrm run`) | + Verilator, SDL2 |
| Simulate the board (`./rrm sim`) | + Verilator (and `python3-pil` to get PNGs) |
| Synthesize and program the FPGA | + Quartus Prime Lite with Cyclone V, USB cable |

The script flow is for **Linux** (or macOS). On Windows, use **WSL2** (Ubuntu)
for all the software and simulation work; Quartus can run on native Windows
(see [04-fpga.md](04-fpga.md#from-the-quartus-gui)).

## Software and simulation

**Ubuntu / Debian / WSL2:**

```bash
sudo apt install build-essential make python3 python3-pil verilator libsdl2-dev pkg-config
```

**Arch / Manjaro / CachyOS:**

```bash
sudo pacman -S base-devel python python-pillow verilator sdl2 pkgconf
```

**macOS (Homebrew):**

```bash
brew install verilator sdl2 pkg-config python pillow
```

The project has been tested with **Verilator 5.054**. Some older distributions
ship a 4.x; if building the simulator fails with unknown options, install a 5.x
(from a newer release's package manager or by
[building it](https://verilator.org/guide/latest/install.html)).

### Check that it works

From the root of the repository:

```bash
./rrm list               # builds ccrisc and rrmasm, and lists the programs
./rrm bin rect           # should print 17 instructions with their fields
./rrm run dvd            # opens a window with the bouncing logo
./rrm sim de1soc tiles   # ~1 min; leaves out/tiles/frame_de1soc.png
```

If `./rrm run` says `SDL2 not found`, `libsdl2-dev` / `sdl2` or `pkg-config`
is missing.

> **On WSL2** the window needs WSLg (Windows 11, built in). If you don't get
> windows, `./rrm sim` works anyway: it produces an image instead of opening a
> window.

## FPGA: Quartus Prime Lite

1. Download **Quartus Prime Lite Edition** (free) from the Intel/Altera
   website. When installing, tick the **Cyclone V** device package: without it
   you can't compile for either board. ModelSim/Questa is not needed.
2. The project has been used with Quartus 18.0 Standard and Quartus Prime Lite
   25.1; any version with Cyclone V support works.
3. Make the binaries reachable, in one of two ways:

   ```bash
   # option A: add them to PATH (in your ~/.bashrc or equivalent)
   export PATH="$HOME/intelFPGA_lite/<version>/quartus/bin:$PATH"

   # option B: tell rrm on every call
   QUARTUS_BIN=$HOME/intelFPGA_lite/<version>/quartus/bin ./rrm fpga sockit dvd
   ```

   The exact path depends on where you installed it; you're looking for the
   folder that contains `quartus_sh`, `quartus_pgm` and `jtagconfig`.

### USB-Blaster II on Linux (permissions)

Both boards have an on-board USB-Blaster II. On Linux, without a udev rule only
root can use it and `jtagconfig` says "No JTAG hardware available". Create
`/etc/udev/rules.d/51-usbblaster.rules` with:

```
# USB-Blaster
SUBSYSTEM=="usb", ATTR{idVendor}=="09fb", ATTR{idProduct}=="6001", MODE="0666"
# USB-Blaster II (before and after its firmware is loaded)
SUBSYSTEM=="usb", ATTR{idVendor}=="09fb", ATTR{idProduct}=="6010", MODE="0666"
SUBSYSTEM=="usb", ATTR{idVendor}=="09fb", ATTR{idProduct}=="6810", MODE="0666"
```

and reload the rules (or unplug and replug the board):

```bash
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Check with the board powered on and the USB cable in the **USB-Blaster** port
(not the UART one):

```bash
jtagconfig
```

It should list the cable and two devices: the HPS (`SOCVHPS`) and the FPGA.
`./rrm program` picks the FPGA automatically.

On Windows the USB-Blaster drivers are installed with Quartus (if not, they are
in `quartus/drivers/` and can be installed from Device Manager).

## Monitor

Any monitor with a **VGA** input that accepts 640×480 at 60 Hz. If your monitor
only has HDMI, an active VGA→HDMI adapter usually works.
