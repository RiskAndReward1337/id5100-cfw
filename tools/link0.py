#!/usr/bin/env python3
"""Load, unload and inspect the link0 RAM module (notes/LINK.md) over RTS05.

    python3 tools/link0.py status
    python3 tools/link0.py load   [--image work/link0/link0.bin]
    python3 tools/link0.py unload

load:   idle checks -> (unload whatever tick module is running) -> idle checks
        -> write in 16-byte steps, read back every 32-byte block and repair
        any that differ -> enable the tick. Replaces kissrx too.
unload: clear the module pointer, then if SCI4 was left enabled mid-burst,
        stop it (SCR=0) and set its module-stop bit again.

Touches only MAIN RAM in the module window, the pool module pointer and the
SCI4 registers. Never arms, keys or changes radio settings. One serial
owner: dbg.Port takes a lock on the port.
"""
from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import dbg  # noqa: E402

BASE = 0x1D000
SHADOW, SHADOW_END = 0x1E000, 0x1E444
# I/O registers read little-endian byte-wise: MSTPCRB bit 27 (SCI4) is bit 3 of 0x80017.
MSTPB_SCI4_BYTE, MSTPB_SCI4_BIT = 0x80017, 0x08
SCI4_SCR = 0x88262
IDLE = [  # address, expected bytes (MAIN 1.82, disarmed, no TX, no command queued)
    (0x1C318, bytes(4)), (0x8C000, b"\0"), (0x8C060, b"\0"), (0x871E8, b"\0"),
    (0x8721D, b"\x0c"), (0x1C32C, bytes(2)), (0x11D3B, bytes(1)), (0x1C3F8, bytes(1)),
]


def open_port(dev: str) -> dbg.Port:
    p = dbg.Port(dev, 9600)
    r = p.request("P")
    if r != "pNI7O4":
        p.close()
        raise SystemExit(f"expected pNI7O4, got {r!r}")
    p.learn_version(r)
    p.layout = dict(p.layout, read=32, write=16)
    return p


def idle_checks(p: dbg.Port, want_ptr: bool | None = None) -> None:
    ver = dbg.peek(p, 0xFFF00480, 8)
    if ver != b"1.82-E00":
        raise SystemExit(f"MAIN is {ver!r}; link0 was checked against 1.82-E00")
    for addr, want in IDLE:
        got = dbg.peek(p, addr, len(want))
        if got != want:
            raise SystemExit(f"not idle: 0x{addr:x} = {got.hex()} (want {want.hex()})")
    if dbg.peek(p, 0x12422, 1)[0] & 0x80:
        raise SystemExit("not idle: TX path active (0x12422 bit 7)")
    ptr = int.from_bytes(dbg.peek(p, dbg.MOD_PTR, 4), "big")
    if want_ptr is not None and bool(ptr) != want_ptr:
        raise SystemExit(f"module pointer is 0x{ptr:x}")


def sci4_state(p: dbg.Port) -> tuple[bool, int]:
    stopped = dbg.peek(p, MSTPB_SCI4_BYTE, 1)[0] & MSTPB_SCI4_BIT
    return not stopped, dbg.peek(p, SCI4_SCR, 1)[0]


def unload(p: dbg.Port) -> None:
    ptr = int.from_bytes(dbg.peek(p, dbg.MOD_PTR, 4), "big")
    if ptr:
        dbg.require_dtc_idle(p)
        dbg.write_pool(p, dbg.MOD_PTR, bytes(4))
        print(f"module at 0x{ptr:x} disabled")
    time.sleep(0.2)  # no tick can run now
    on, scr = sci4_state(p)
    if on:
        # Left mid-burst. Stop the transmitter, then put SCI4 back in module stop.
        dbg.write_pool(p, SCI4_SCR, b"\0")
        b = dbg.peek(p, MSTPB_SCI4_BYTE, 1)[0] | MSTPB_SCI4_BIT
        dbg.write_pool(p, MSTPB_SCI4_BYTE, bytes([b]))
        print(f"SCI4 was enabled (SCR {scr:02x}); stopped")
    on, _ = sci4_state(p)
    if on:
        raise SystemExit("SCI4 still enabled after unload")


def symbol(elf: Path, name: str) -> int | None:
    nm = Path.home() / "opt/rx/bin/rx-elf-nm"
    try:
        out = subprocess.run([str(nm), str(elf)], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == name:
            return int(parts[0], 16)
    return None


def load(p: dbg.Port, image: bytes) -> None:
    page, tick = dbg.check_module(image, BASE, p.layout)
    if BASE + len(image) > SHADOW:
        raise SystemExit("image overlaps the display shadow at 0x1E000")
    idle_checks(p)
    unload(p)
    idle_checks(p, want_ptr=False)
    print(f"writing {len(image)} bytes at 0x{BASE:x} (sha256 {hashlib.sha256(image).hexdigest()[:16]})")
    # Block by block: a lost reply (the link's stall watchdog needs ~2 s to
    # recover) costs one block retry, not the load. The pointer is still 0,
    # so a partial image never runs.
    retries = 0
    for off in range(0, len(image), 32):
        want = image[off:off + 32]
        for attempt in range(6):
            try:
                if dbg.peek(p, BASE + off, len(want)) == want:
                    break
                dbg.write_pool(p, BASE + off, want)
            except SystemExit as e:
                retries += 1
                print(f"0x{BASE + off:x}: {e}; retrying", flush=True)
                time.sleep(2.5)
        else:
            raise SystemExit(f"block 0x{BASE + off:x} would not verify; module pointer left at 0")
    if retries:
        print(f"{retries} lost replies recovered")
    idle_checks(p, want_ptr=False)
    dbg.write_pool(p, dbg.MOD_PTR, BASE.to_bytes(4, "big"))
    time.sleep(0.5)
    print(f"enabled (tick 0x{tick:x}); ping {p.request('P')}")


def status(p: dbg.Port, elf: Path) -> None:
    ptr = int.from_bytes(dbg.peek(p, dbg.MOD_PTR, 4), "big")
    on, scr = sci4_state(p)
    print(f"module pointer 0x{ptr:x}  SCI4 {'on' if on else 'stopped'} (SCR {scr:02x})")
    k = symbol(elf, "_k")
    if ptr == BASE and k:
        raw = dbg.peek(p, k, 76)
        u = lambda o: int.from_bytes(raw[o:o + 4], "big")  # noqa: E731
        print(f"passes {u(40)}  ax sent/lost {u(56)}/{u(52)}  runs {u(60)}  commits {u(64)}  "
              f"refreshes {u(68)}  wire_lost {u(72)}  gen {raw[28]}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("action", choices=("status", "load", "unload"))
    ap.add_argument("--port", default="/dev/ttyUSB0")
    ap.add_argument("--image", type=Path, default=ROOT / "work/link0/link0.bin")
    args = ap.parse_args()
    p = open_port(args.port)
    try:
        if args.action == "load":
            load(p, args.image.read_bytes())
        elif args.action == "unload":
            idle_checks(p)
            unload(p)
        status(p, args.image.with_suffix(".elf"))
    finally:
        p.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
