#!/usr/bin/env python3
"""Live head mirror: render the radio's display block through the real head
firmware and hand the pixels back to the XIAO web page.

    work/venv/bin/python tools/headsim/live.py --xiao <xiao-address>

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
from display_drill import DisplayDrill  # noqa: E402
from adl_drill import PAINT, TOUCH, TOUCH_RESULT  # noqa: E402
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3  # noqa: E402

FRAMEBUFFER, FB_BYTES = 0x20000008, 320 * 128 // 8


class LiveDrill(HomeDrill):
    """HomeDrill without its UC_HOOK_MEM_READ over the display block. That hook
    only records which bytes a painter reads (for the drills), and in Unicorn
    2.1.4 it breaks Thumb IT state: a skipped 32-bit conditional load inside an
    ITE does not consume its slot, so later code runs predicated. It crashed the
    MENU screen (class 6, `blo` at 0804 2DD0) and dropped the F-3 highlight on
    Home. Without it every screen renders; the drills keep their hook."""
    def __init__(self, image: bytes):
        DisplayDrill.__init__(self, image)
        alias = bytes(image) + b"\xff" * (0x100000 - len(image))
        self.head.uc.mem_map(0, 0x100000)  # STM32 aliases flash at 0
        self.head.uc.mem_write(0, alias)
        self.reads: set[int] = set()


class Renderer:
    def __init__(self, image: bytes):
        self.image = image
        self.drill = LiveDrill(image)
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


    def touch(self, x: int, y: int) -> bytes:
        """The real head's touch decoder on the screen last rendered: the event
        bytes the head itself would write to MAIN 0x12046 ([class, code, 0])."""
        uc = self.drill.head.uc
        uc.mem_write(TOUCH_RESULT, b"\0\0\0")
        for reg, value in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3),
                              (1, x, y, TOUCH_RESULT)):
            uc.reg_write(reg, value)
        self.drill._call(TOUCH, count=5_000_000)
        return bytes(uc.mem_read(TOUCH_RESULT, 3))


def decode_pending(base: str, tok: str, renderer: "Renderer", have_screen: bool) -> None:
    """Remote control: decode a web tap waiting on the XIAO (notes/LINK.md)."""
    req = urllib.request.Request(f"{base}/api/touch/pending", headers={"X-Token": tok})
    with urllib.request.urlopen(req, timeout=3) as r:
        if r.status != 200:
            return
        j = json.load(r)
    cls, code = (renderer.touch(j["x"], j["y"])[:2] if have_screen else (0, 0))
    print(f"tap {j['x']},{j['y']} -> {cls:02x} {code:02x}", flush=True)
    req = urllib.request.Request(f"{base}/api/input?id={j['id']}&cls={cls}&code={code}", data=b"",
                                 method="POST", headers={"X-Token": tok})
    try:
        urllib.request.urlopen(req, timeout=3).read()
    except urllib.error.HTTPError:
        pass  # superseded by a newer tap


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
    ap.add_argument("--interval", type=float, default=0.02, help="poll interval in seconds")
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
            decode_pending(base, tok, renderer, renders > 0)
        except (urllib.error.URLError, TimeoutError, ConnectionError, ValueError) as e:
            errors += 1
            if errors in (1, 10) or errors % 100 == 0:
                print(f"XIAO unreachable or bad reply ({e}); retrying", flush=True)
            time.sleep(min(5.0, args.interval * errors))
            continue
        time.sleep(args.interval)


if __name__ == "__main__":
    sys.exit(main())
