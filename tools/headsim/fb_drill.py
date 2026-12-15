#!/usr/bin/env python3
"""Framebuffer mode drill: raw pixels over the MAIN->head link, in Unicorn.

    work/venv/bin/python tools/headsim/fb_drill.py --out work/fb-drill

Builds the draw-list head image (as build_aprs_head.py --adl) plus the two
framebuffer hooks from target/ui/head_fb.S, then drives the real head code:

  * frames at link offsets 0x1000..0x23FF go through the stock USART3 byte
    handler and land in the framebuffer, leaving the staging block alone;
  * frames below 0x444 still reach staging; frames outside the window or
    running past its end change nothing;
  * stock publish turns the pending byte into the display task's redraw
    request (20002B37);
  * with "FB" at block +0x43E the display call pushes the framebuffer
    untouched: the LCD controller, modelled from its command stream
    (B1 page, 13 column, 1D data) on FSMC, receives exactly the sent image;
  * without the marker the stock display function runs (clears and paints).
"""
from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from unicorn import UC_HOOK_MEM_WRITE

from adl_drill import adl_image
from display_drill import STAGING, version_block, link_frame
from home_drill import HomeDrill

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/controller"))
import build_aprs_head  # noqa: E402

FB, FB_BYTES, FB_LINK = 0x20000008, 0x1400, 0x1000
PENDING, REDRAW = 0x20002B36, 0x20002B37
LCD_CMD, LCD_DATA = 0x6000FFFF, 0x60010000
FB_CODE = 0x08084F80
RX_HOOK, RX_STOCK = 0x08032060, bytes.fromhex("40 f2 44 41")
REDRAW_HOOK, REDRAW_STOCK = 0x08031116, bytes.fromhex("00 f0 6f fb")
LABEL_STRINGS = 0x08084FE8
PUBLISH = 0x08031A32
MARK = 0x43E
W, H = 320, 128


def assemble(directory: Path):
    """Return (rx hook, redraw hook, code, redraw entry) from head_fb.S."""
    elf = directory / "head-fb.elf"
    subprocess.check_call([
        "arm-none-eabi-gcc", "-mcpu=cortex-m3", "-mthumb", "-nostdlib",
        f"-Wl,-Ttext={FB_CODE:#x},--section-start=.fb_rx_hook={RX_HOOK:#x}",
        f"-Wl,--section-start=.fb_redraw_hook={REDRAW_HOOK:#x},-e,fb_rx",
        "-Wl,--defsym=stock_push=0x08031362,--defsym=stock_display=0x080317f8",
        str(ROOT / "target/ui/head_fb.S"), "-o", str(elf)], stderr=subprocess.DEVNULL)
    parts = []
    for section in (".fb_rx_hook", ".fb_redraw_hook", ".text"):
        out = directory / f"{section[1:]}.bin"
        subprocess.check_call(["arm-none-eabi-objcopy", "-O", "binary", "-j", section, str(elf), str(out)])
        parts.append(out.read_bytes())
    symbols = subprocess.check_output(["arm-none-eabi-nm", str(elf)], text=True)
    entry = next(int(line.split()[0], 16) for line in symbols.splitlines() if line.endswith(" fb_redraw"))
    return (*parts, entry)


def fb_image(stock: bytes, directory: Path):
    image = bytearray(adl_image(stock, directory))
    rx, redraw, code, entry = assemble(directory)
    if FB_CODE + len(code) > LABEL_STRINGS:
        raise RuntimeError(f"framebuffer code reaches the label strings ({len(code)} bytes)")
    _hook, shim, _targets = build_aprs_head.assemble(directory, False, True)
    if build_aprs_head.CAVE + len(shim) > FB_CODE:
        raise RuntimeError("draw-list shim reaches the framebuffer code")
    for address, stock_bytes, data in ((RX_HOOK, RX_STOCK, rx), (REDRAW_HOOK, REDRAW_STOCK, redraw),
                                       (FB_CODE, b"\xff" * len(code), code)):
        offset = address - build_aprs_head.BASE
        if bytes(image[offset:offset + len(data)]) != stock_bytes:
            raise RuntimeError(f"unexpected bytes at {address:#x}")
        image[offset:offset + len(data)] = data
    return bytes(image), entry, len(code)


class Lcd:
    """The panel controller as the push drives it: B1 page, 13 col, 1D data."""

    def __init__(self, uc):
        self.ram = bytearray(FB_BYTES)
        self.page = self.col = 0
        self.cmd = None
        self.args = []
        self.writes = 0
        uc.hook_add(UC_HOOK_MEM_WRITE, self._write, begin=LCD_CMD, end=LCD_DATA)

    def _write(self, uc, access, address, size, value, user):
        value &= 0xFF
        if address == LCD_CMD:
            self.cmd, self.args = value, []
        elif address == LCD_DATA:
            self.writes += 1
            if self.cmd == 0x1D:
                if self.page < 16 and self.col < W:
                    self.ram[self.page * W + self.col] = value
                self.col += 1
                return
            self.args.append(value)
            if self.cmd == 0xB1 and len(self.args) == 1:
                self.page = value
            elif self.cmd == 0x13 and len(self.args) == 2:
                self.col = self.args[0] | self.args[1] << 8


def test_image() -> bytes:
    """A frame with structure everywhere: border, diagonals, a dithered disc, text-free."""
    frame = bytearray(FB_BYTES)
    for y in range(H):
        for x in range(W):
            dx, dy = x - 230, y - 64
            on = (x in (0, W - 1) or y in (0, H - 1) or
                  abs(x - y * 2.5) < 1.5 or abs((W - x) - y * 2.5) < 1.5 or
                  (dx * dx + dy * dy < 50 * 50 and (x + y) % 2 == 0) or
                  (20 <= x < 120 and 20 <= y < 108 and (x // 10 + y // 11) % 2 == 0))
            if on:
                frame[y // 8 * W + x] |= 1 << (y % 8)
    return bytes(frame)


def to_png(frame: bytes, path: Path):
    path.parent.mkdir(parents=True, exist_ok=True)
    pbm = path.with_suffix(".pbm")
    rows = bytearray()
    for y in range(H):
        for xb in range(0, W, 8):
            byte = 0
            for bit in range(8):
                if (frame[y // 8 * W + xb + bit] >> (y % 8)) & 1:
                    byte |= 0x80 >> bit
            rows.append(byte)
    pbm.write_bytes(b"P4\n%d %d\n" % (W, H) + bytes(rows))
    subprocess.run(["magick", str(pbm), "-filter", "point", "-resize", "300%", str(path)], check=True)
    pbm.unlink()


def run(image: bytes, entry: int, out: Path | None):
    drill = HomeDrill(image)
    uc = drill.head.uc
    lcd = Lcd(uc)
    block = bytearray(version_block([""] * 7, "version"))
    block[MARK:MARK + 2] = b"FB"
    drill.publish(bytes(block))
    staging = bytes(uc.mem_read(STAGING, 0x444))

    frame = test_image()
    for start in range(0, FB_BYTES, 0x400):            # five 1 KiB link frames
        drill.feed(link_frame(FB_LINK + start, frame[start:start + 0x400]))
    assert bytes(uc.mem_read(FB, FB_BYTES)) == frame, "framebuffer differs from the sent frames"
    assert bytes(uc.mem_read(STAGING, 0x444)) == staging, "framebuffer frames touched staging"
    assert uc.mem_read(PENDING, 1)[0] == 1, "no pending redraw after a framebuffer write"

    # Rejected: past the window, crossing its end, below it but above 0x444.
    for offset, data in ((FB_LINK + FB_BYTES, b"\x55"), (FB_LINK + FB_BYTES - 1, b"\xaa\xaa"), (0x0800, b"\x11")):
        drill.feed(link_frame(offset, data))
    assert bytes(uc.mem_read(FB, FB_BYTES)) == frame and bytes(uc.mem_read(STAGING, 0x444)) == staging

    uc.mem_write(REDRAW, b"\0")
    drill._call(PUBLISH)
    assert uc.mem_read(REDRAW, 1)[0] == 1 and uc.mem_read(PENDING, 1)[0] == 0, "publish did not request a redraw"

    drill._call(entry)                                  # the display task's call, marker set
    assert lcd.ram == frame, "LCD did not receive the framebuffer"
    assert bytes(uc.mem_read(FB, FB_BYTES)) == frame, "framebuffer mode repainted the framebuffer"
    pushed = lcd.writes
    # Stock offsets still reach staging (a one-byte change at +4).
    drill.feed(link_frame(4, bytes([block[4] ^ 1])))
    assert uc.mem_read(STAGING + 4, 1)[0] == block[4] ^ 1
    drill.feed(link_frame(4, bytes([block[4]])))
    if out:
        to_png(bytes(lcd.ram), out / "fb-lcd.png")

    # Marker cleared: the stock display function clears and paints again.
    block[MARK:MARK + 2] = b"\0\0"
    block[0x440] = (block[0x440] + 1) & 0xFF
    drill.publish(bytes(block))
    drill._call(entry)
    assert bytes(uc.mem_read(FB, FB_BYTES)) != frame and lcd.ram != frame, "stock display did not repaint"
    if out:
        to_png(bytes(lcd.ram), out / "stock-lcd.png")
    return pushed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, default=ROOT / "work/images/F_app.bin")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        image, entry, size = fb_image(args.image.read_bytes(), Path(tmp))
    writes = run(image, entry, args.out)
    print(f"framebuffer mode passed: {size} code bytes, 5,120-byte frame in five link frames, "
          f"LCD matched ({writes} data writes), window bounds, stock offsets, publish redraw, stock fallback")


if __name__ == "__main__":
    main()
