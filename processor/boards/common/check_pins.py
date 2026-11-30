#!/usr/bin/env python3
"""
Checks that the .qsf and the top level agree, and that Quartus actually
applied the pins.

Quartus SILENTLY ignores a `set_location_assignment` whose node does not exist
in the top level (it only emits a Warning 169177 that gets lost among hundreds
of others). This script catches that class of mistake, which is the one that
leaves a board dead.

Two phases:

  1) BEFORE compiling — compares the ports declared in the top level with the
     nodes assigned in the .qsf. Does not need Quartus.

  2) AFTER compiling — if output_files/<revision>.pin exists (the pin-out file
     the Fitter generates), checks that every port ended up on the pin the .qsf
     asked for. This is the truth about the hardware, not an intention.

It also checks three things that leave the board dead without a clear error:

  - that the .qsf you are looking at is the one Quartus really reads (the .qsf
    name follows the REVISION name in the .qpf, not the top-level name; a
    de1_soc_top.qsf with no revision behind it is ignored entirely);
  - that the DEVICE is the board's (Quartus defaults to 5CGXFC7C7F23C8 in new
    projects: another package, other pins);
  - that the Fitter report is not from a compilation older than the .qsf.

Usage:  python3 check_pins.py <board>_top.v [<revision>.qsf]
        without a .qsf, the revision is taken from the .qpf

Works for any board in boards/: the expected device is derived from the
top-level name (DEVICES table below).
"""
import glob
import os
import re
import sys

# Valid device(s) per board wrapper. The SoCKit shipped with 5CSXFC6D6F31C6
# and, in the earliest units, with 5CSXFC6D6F31C8ES engineering samples: check
# the marking on the chip if in doubt.
DEVICES = {
    'de1soc_top': ('Terasic DE1-SoC', ('5CSEMA5F31C6',)),
    'sockit_top': ('Arrow SoCKit',    ('5CSXFC6D6F31C6', '5CSXFC6D6F31C8ES')),
}

# Ports that must reach the video DAC for the board to produce a picture.
# (The case of the BLANK/SYNC names depends on the board: _N / _n.)
VGA_BUSES   = ('VGA_R', 'VGA_G', 'VGA_B')
VGA_SCALARS = ('VGA_HS', 'VGA_VS', 'VGA_BLANK_N', 'VGA_SYNC_N', 'VGA_CLK')

PORT_RE = re.compile(
    r'^\s*(input|output|inout)\s+(?:wire|reg)?\s*'
    r'(?:\[\s*(\d+)\s*:\s*(\d+)\s*\])?\s*(\w+)'
)
LOC_RE = re.compile(r'^\s*set_location_assignment\s+PIN_(\S+)\s+-to\s+(\S+)', re.M)
TOP_RE = re.compile(r'^\s*set_global_assignment\s+-name\s+TOP_LEVEL_ENTITY\s+(\S+)', re.M)
REV_RE = re.compile(r'^\s*PROJECT_REVISION\s*=\s*"([^"]+)"', re.M)


def top_ports(path, entity):
    """Nodes the top level really exposes: scalars and bus bits."""
    src = open(path, encoding='utf-8', errors='replace').read()
    m = re.search(r'^\s*module\s+' + re.escape(entity) + r'\b', src, re.M)
    if not m:
        sys.exit(f"ERROR: can't find `module {entity}` in {path}")
    # Cut up to the ');' that closes the port list.
    body = src[m.end():]
    end = body.find(');')
    if end < 0:
        sys.exit(f"ERROR: port list of {entity} is not closed")
    body = body[:end]

    nodes, groups = {}, {}
    for line in body.splitlines():
        line = line.split('//')[0]
        pm = PORT_RE.match(line)
        if not pm:
            continue
        direction, hi, lo, name = pm.group(1), pm.group(2), pm.group(3), pm.group(4)
        if hi is None:
            nodes[name] = direction
            groups[name] = None
        else:
            hi, lo = int(hi), int(lo)
            for i in range(min(hi, lo), max(hi, lo) + 1):
                nodes[f"{name}[{i}]"] = direction
            groups[name] = (max(hi, lo), min(hi, lo))
    return nodes, groups


def revisions():
    """Revisions declared in the .qpf. Each one's .qsf is named <rev>.qsf."""
    revs = []
    for qpf in glob.glob('*.qpf'):
        txt = open(qpf, encoding='utf-8', errors='replace').read()
        revs += REV_RE.findall(txt)
    return revs


def phase0(qsf, qsf_txt, entity):
    """What Quartus really reads, and for which chip."""
    failures = 0
    revs = revisions()

    print("[0] project")
    print(f"    revisions in the .qpf : {', '.join(revs) if revs else '(none)'}")

    this_rev = os.path.splitext(os.path.basename(qsf))[0]
    if revs and this_rev not in revs:
        failures += 1
        print(f"\n    FAIL: Quartus IGNORES {qsf} entirely.")
        print(f"          The .qsf name follows the REVISION in the .qpf, not the")
        print(f"          top-level name. Quartus only reads: "
              f"{', '.join(r + '.qsf' for r in revs)}")
        print(f"          Rename this file to {revs[0]}.qsf (the TOP_LEVEL_ENTITY")
        print(f"          inside can still be whatever you want).")
    else:
        print(f"    this .qsf ({qsf}) IS the one Quartus reads.")

    # Stray .qsf files with no revision behind them: silently ignored.
    orphans = [f for f in glob.glob('*.qsf')
               if os.path.splitext(os.path.basename(f))[0] not in revs]
    if orphans:
        print(f"\n    WARNING: .qsf files Quartus ignores (no revision behind them):")
        for f in orphans:
            n = len(LOC_RE.findall(open(f, encoding='utf-8', errors='replace').read()))
            print(f"      - {f}  ({n} pins inside, all useless)")

    dm = re.search(r'^\s*set_global_assignment\s+-name\s+DEVICE\s+(\S+)', qsf_txt, re.M)
    dev = dm.group(1) if dm else None
    print(f"\n    DEVICE: {dev}")
    board, valid = DEVICES.get(entity, (None, ()))
    if board is None:
        print(f"    (unknown top '{entity}': device not checked)")
    elif dev not in valid:
        failures += 1
        print(f"    FAIL: the {board} uses {' or '.join(valid)}.")
        print(f"          {dev} is another chip/package: the pin names don't")
        print(f"          match and the .sof is useless on this board.")
        print(f"          (5CGXFC7C7F23C8 is what Quartus puts by default in")
        print(f"          new projects.)")
    return failures


def main():
    top_v = sys.argv[1] if len(sys.argv) > 1 else 'de1soc_top.v'
    if len(sys.argv) > 2:
        qsf = sys.argv[2]
    else:
        revs = revisions()
        qsf = f"{revs[0]}.qsf" if revs else 'de1_soc.qsf'

    qsf_txt = open(qsf, encoding='utf-8', errors='replace').read()
    tm = TOP_RE.search(qsf_txt)
    if not tm:
        sys.exit(f"ERROR: {qsf} does not define TOP_LEVEL_ENTITY")
    entity = tm.group(1)

    qsf_failures = phase0(qsf, qsf_txt, entity)

    print(f"\n    top level        : {entity}")
    print(f"    ports read from  : {top_v}\n")

    nodes, groups = top_ports(top_v, entity)
    locs = {}          # node -> PIN
    dup_nodes = []
    for pin, node in LOC_RE.findall(qsf_txt):
        if node in locs:
            dup_nodes.append(node)
        locs[node] = pin

    # --- Phase 1: .qsf <-> top level consistency ----------------------------
    no_pin = sorted(n for n in nodes if n not in locs)
    ghost = sorted(n for n in locs if n not in nodes)

    by_pin = {}
    for node, pin in locs.items():
        by_pin.setdefault(pin, []).append(node)
    dup_pins = {p: ns for p, ns in by_pin.items() if len(ns) > 1}

    failures = qsf_failures

    print(f"[1] .qsf vs top level")
    print(f"    top-level nodes : {len(nodes)}")
    print(f"    pins in the .qsf: {len(locs)}")

    if no_pin:
        failures += 1
        print(f"\n    FAIL: {len(no_pin)} port(s) WITHOUT a pin "
              f"(Quartus will place them on a random pin):")
        for n in no_pin:
            print(f"      - {n}")
    if ghost:
        failures += 1
        print(f"\n    FAIL: {len(ghost)} pin(s) assigned to nodes THAT DON'T EXIST")
        print(f"          (Quartus silently ignores them -> Warning 169177):")
        for n in ghost:
            print(f"      - {n}  (PIN_{locs[n]})")
    if dup_pins:
        failures += 1
        print(f"\n    FAIL: physical pin(s) used by several nodes:")
        for p, ns in sorted(dup_pins.items()):
            print(f"      - PIN_{p}: {', '.join(ns)}")
    if dup_nodes:
        failures += 1
        print(f"\n    WARNING: node(s) assigned twice (the last one wins): "
              f"{', '.join(sorted(set(dup_nodes)))}")

    if not failures:
        print(f"    OK: every port has exactly one pin and none is left over.")

    # Buses: check that the .qsf covers the full width of each port
    print(f"\n    buses:")
    for name, rng in sorted(groups.items()):
        if rng is None:
            state = "ok" if name in locs else "NO PIN"
            print(f"      {name:12s} scalar         {state}")
        else:
            hi, lo = rng
            have = sum(1 for i in range(lo, hi + 1) if f"{name}[{i}]" in locs)
            total = hi - lo + 1
            print(f"      {name:12s} [{hi}:{lo}]  {have}/{total} pins"
                  f"{'' if have == total else '   <-- INCOMPLETE'}")

    # --- Phase 2: what the Fitter really did --------------------------------
    rev = os.path.splitext(os.path.basename(qsf))[0]
    pin_file = os.path.join('output_files', f'{rev}.pin')

    print(f"\n[2] actual Fitter result ({pin_file})")
    if not os.path.exists(pin_file):
        print("    doesn't exist yet: compile the project and run this again.")
        return 1 if failures else 0

    # A pin-out older than the .qsf describes a compilation that no longer applies.
    if os.path.getmtime(pin_file) < os.path.getmtime(qsf):
        failures += 1
        print(f"    FAIL: the pin-out is OLDER than {qsf}.")
        print(f"          It comes from an earlier compilation: it says nothing")
        print(f"          about the current pins. Recompile and try again.")

    real, iostd = {}, {}
    for line in open(pin_file, encoding='utf-8', errors='replace'):
        if not line.startswith(('#', '-')) and ':' in line:
            parts = [p.strip() for p in line.split(':')]
            if len(parts) >= 4 and parts[0] and parts[1] and parts[1] != 'Location':
                real[parts[0]] = parts[1]
                iostd[parts[0]] = parts[3]

    bad, ok = [], 0
    for node, pin in sorted(locs.items()):
        got = real.get(node)
        if got is None:
            bad.append((node, f"PIN_{pin}", "NOT IN the pin-out"))
        elif got.upper() != pin.upper():
            bad.append((node, f"PIN_{pin}", f"ended up on {got}"))
        else:
            ok += 1

    print(f"    ports in the pin-out at the requested location: {ok}/{len(locs)}")
    if bad:
        failures += 1
        print(f"    FAIL:")
        for node, want, got in bad[:20]:
            print(f"      - {node}: wanted {want}, {got}")
        if len(bad) > 20:
            print(f"      ... and {len(bad) - 20} more")
    else:
        print(f"    OK: the hardware ended up exactly where the .qsf said.")

    # --- Phase 3: the video path, which decides whether there is a picture ---
    print(f"\n[3] VGA path (without it the board gives no video)")
    by_upper = {n.upper(): n for n in nodes}
    vga_nodes = [f"{b}[{i}]" for b in VGA_BUSES for i in range(8)] + \
                [by_upper.get(n, n) for n in VGA_SCALARS]
    bad_vga, bad_io = [], []
    for n in vga_nodes:
        want = locs.get(n)
        got = real.get(n)
        if want is None:
            bad_vga.append(f"{n}: no pin in the .qsf")
        elif got is None:
            bad_vga.append(f"{n}: not in the pin-out")
        elif got.upper() != want.upper():
            bad_vga.append(f"{n}: wanted PIN_{want}, ended up on {got}")
        elif '3.3' not in iostd.get(n, ''):
            # The ADV7123 is a 3.3 V part; at 2.5 V the levels fall short.
            bad_io.append(f"{n}: I/O at '{iostd.get(n)}' instead of 3.3-V LVTTL")

    if bad_vga:
        failures += 1
        print(f"    FAIL: {len(bad_vga)} of {len(vga_nodes)} video signals wrong:")
        for m in bad_vga[:12]:
            print(f"      - {m}")
        if len(bad_vga) > 12:
            print(f"      ... and {len(bad_vga) - 12} more")
    else:
        print(f"    OK: all {len(vga_nodes)} video signals on their correct pin.")
        print(f"        (24 color + HS/VS/BLANK/SYNC/CLK)")
    if bad_io:
        failures += 1
        print(f"    FAIL: wrong I/O standard on {len(bad_io)} signal(s):")
        for m in bad_io[:6]:
            print(f"      - {m}")

    print()
    print("RESULT:", "ALL OK" if not failures else f"{failures} block(s) with failures")
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
