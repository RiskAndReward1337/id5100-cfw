#!/usr/bin/env python3
"""Live head mirror: render the radio's display block through the real head
firmware and hand the pixels back to the XIAO web page.

    work/venv/bin/python tools/headsim/live.py --xiao 192.168.1.40

Data path (notes/LINK.md): MAIN RAM 0xC94 display block -> link0 RAM module
-> SCI4 -> XIAO /api/head -> this process -> head 1.27 image under Unicorn
(publish + paint, ~50 ms) -> POST /api/head/fb -> browser canvas.

The head image is private (bring your own; default is the packed 1.27 head
from work/releases). The OTA token is read from the gitignored
hardware/xiao-kiss/main/local_config.h. Nothing is written to the radio.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
from display_drill import INTERMEDIATE, SIZE, VISIBLE  # noqa: E402
from home_drill import HomeDrill  # noqa: E402
from adl_drill import PAINT  # noqa: E402

FRAMEBUFFER, FB_BYTES = 0x20000008, 320 * 128 // 8


class Renderer:
    def __init__(self, image: bytes):
        self.image = image
        self.drill = HomeDrill(image)
        self.mismatches = 0

    def render(self, block: bytes) -> bytes:
        uc = self.drill.head.uc
        # Same seeding as adl_drill.render: force the head's full-copy publish path.
        uc.mem_write(VISIBLE + 4, block[4:5])
        uc.mem_write(VISIBLE + 0x440, bytes([(block[0x440] - 1) & 255]))
        # The paint dispatcher draws over the previous frame without clearing
        # every region; on a reused emulator old pixels pile up (a clock digit
        # drawn over the last one, radar ghosts). Start each frame blank, which
        # is what a fresh emulator renders.
        uc.mem_write(FRAMEBUFFER, bytes(FB_BYTES))
        try:
            self.drill.paint(block)
        except RuntimeError as e:
            # The drill asserts a full-copy publish; rarely the head publishes
            # only part of it. The real head holds the whole block (it has seen
            # every delta), so install the block as published and paint that.
            # Painting the half-published state drew a stale clock cell ("18:0█").
            if "publish mismatch" not in str(e):
                raise
            self.mismatches += 1
            uc.mem_write(INTERMEDIATE, block)
            uc.mem_write(VISIBLE, block)
            self.drill._call(PAINT)
        return bytes(uc.mem_read(FRAMEBUFFER, FB_BYTES))


def token(path: Path) -> str:
    m = re.search(r'#define OTA_TOKEN "([^"]+)"', path.read_text())
    if not m:
        raise SystemExit(f"no OTA_TOKEN in {path}")
    return m.group(1)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--xiao", required=True, help="XIAO host or IP")
    ap.add_argument("--head", type=Path, default=ROOT / "work/releases/aprs-menu-1.66/candidate-head.bin",
                    help="raw head flash image matching the installed head (default: 1.27)")
    ap.add_argument("--config", type=Path, default=ROOT / "hardware/xiao-kiss/main/local_config.h")
    ap.add_argument("--interval", type=float, default=0.15, help="poll interval in seconds")
    ap.add_argument("--save", type=Path, help="also write each block here (for offline replay)")
    args = ap.parse_args()
    base = f"http://{args.xiao}"
    tok = token(args.config)
    renderer = Renderer(args.head.read_bytes())
    seq, renders, errors, last_note = None, 0, 0, 0.0
    print(f"live head mirror: {base}, head image {args.head.name}", flush=True)
    while True:
        try:
            url = f"{base}/api/head" + (f"?since={seq}" if seq is not None else "")
            with urllib.request.urlopen(url, timeout=5) as r:
                j = json.load(r)
            if "block" in j:
                block = bytes.fromhex(j["block"])
                if len(block) != SIZE:
                    raise ValueError(f"block is {len(block)} bytes")
                t = time.monotonic()
                before = renderer.mismatches
                try:
                    fb = renderer.render(block)
                except Exception as e:  # a bad block must not kill the mirror
                    print(f"seq {j['seq']}: render failed ({e}); skipping, fresh emulator", flush=True)
                    renderer = Renderer(renderer.image)
                    seq = j["seq"]
                    time.sleep(args.interval)
                    continue
                ms = (time.monotonic() - t) * 1000
                req = urllib.request.Request(f"{base}/api/head/fb", data=fb, method="POST",
                                             headers={"X-Token": tok, "X-Seq": str(j["seq"]),
                                                      "Content-Type": "application/octet-stream"})
                with urllib.request.urlopen(req, timeout=5) as r:
                    r.read()
                if renderer.mismatches != before:
                    print(f"seq {j['seq']}: partial head publish; painted the full block", flush=True)
                    if args.save:
                        args.save.mkdir(parents=True, exist_ok=True)
                        (args.save / f"mismatch-{j['seq']}.blk").write_bytes(block)
                if args.save:
                    args.save.mkdir(parents=True, exist_ok=True)
                    (args.save / f"{int(time.time() * 1000)}-{j['seq']}.blk").write_bytes(block)
                renders += 1
                if time.monotonic() - last_note > 10:
                    print(f"seq {j['seq']} rendered in {ms:.0f} ms (complete={j['complete']}, "
                          f"{renders} renders, {renderer.mismatches} selective publishes)", flush=True)
                    last_note = time.monotonic()
            seq = j["seq"]
            errors = 0
        except (urllib.error.URLError, TimeoutError, ConnectionError, ValueError) as e:
            errors += 1
            if errors in (1, 10) or errors % 100 == 0:
                print(f"XIAO unreachable or bad reply ({e}); retrying", flush=True)
            time.sleep(min(5.0, args.interval * errors))
            continue
        time.sleep(args.interval)


if __name__ == "__main__":
    sys.exit(main())
