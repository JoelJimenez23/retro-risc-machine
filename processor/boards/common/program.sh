#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Loads a .sof into the FPGA through the board's on-board USB-Blaster II.
#
#   program.sh output_files/<board>.sof
#
# On Cyclone V SoC boards (DE1-SoC, SoCKit) the JTAG chain has TWO devices: the
# ARM processor (HPS, shown as SOCVHPS) and the FPGA. quartus_pgm must be told
# which one gets the .sof (the "@N"). This script works it out from
# `jtagconfig`: it uses the first device that is NOT the HPS.
#
# Optional variables:
#   QUARTUS_BIN   directory of the Quartus binaries if they are not on PATH
#   JTAG_INDEX    force the FPGA's position in the chain (1, 2, ...)
# ---------------------------------------------------------------------------
set -euo pipefail

SOF="${1:?usage: program.sh <file.sof>}"
Q="${QUARTUS_BIN:+$QUARTUS_BIN/}"

[ -f "$SOF" ] || { echo "error: $SOF does not exist — run 'make build' first" >&2; exit 1; }
command -v "${Q}jtagconfig" >/dev/null || {
    echo "error: jtagconfig not found. Add Quartus to your PATH or use QUARTUS_BIN=..." >&2
    exit 1
}

CHAIN="$("${Q}jtagconfig" 2>&1 || true)"
echo "$CHAIN"

if [ -z "${JTAG_INDEX:-}" ]; then
    # jtagconfig prints:   1) <cable> [usb]
    #                        4BA00477   SOCVHPS
    #                        02D020DD   5CSEBA6(.|ES)/5CSEMA6/..
    # Every line with an 8-hex-digit IDCODE is a device, in chain order.
    JTAG_INDEX="$(echo "$CHAIN" | awk '
        /^[0-9]+\)/ { if (seen) exit; seen = 1; n = 0; next }
        /^[[:space:]]+[0-9A-Fa-f]{8}[[:space:]]/ {
            n++
            if ($2 !~ /SOCVHPS/) { print n; exit }
        }')"
fi

if [ -z "${JTAG_INDEX:-}" ]; then
    cat >&2 <<'EOF'
error: no FPGA found in the JTAG chain. Check:
  - that the board is powered on and the USB cable is in the "USB Blaster" port
  - on Linux, the USB-Blaster udev rules (see docs/01-installation.md)
  - that `jtagconfig` (above) lists the cable
EOF
    exit 1
fi

echo "==> programming $SOF into device @$JTAG_INDEX of the chain"
"${Q}quartus_pgm" -m jtag -o "p;$SOF@$JTAG_INDEX"
echo "done. The .sof is volatile: it is lost when the board is powered off."
