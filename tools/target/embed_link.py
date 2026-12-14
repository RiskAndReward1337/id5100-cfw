"""Package a freshly built link2 for the optional MAIN startup profile."""
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import dbg


def generate(image, symbols):
    base = 0x1D000
    page, tick = dbg.check_module(image, base, {"mod": (base, 0x1E000)})
    if page or tick != symbols["_tick"] or not tick or len(image) % 4 or image[:8] != b"RMOD\0\0\0\1":
        raise ValueError("expected a tick-only RMOD v1 matching the ELF")
    mode = symbols["_link_mode"] - base
    if not 16 <= mode < len(image) or image[mode] or "_remote_grant" in symbols:
        raise ValueError("expected quiet link2 without remote input")
    lines = [f"#define LINK_PROBE_OFFSET {mode}u", "static const uint8_t link_image[] = {"]
    for i in range(0, len(image), 16):
        lines.append("    " + ",".join(f"0x{x:02x}" for x in image[i:i+16]) + ",")
    return "\n".join(lines + ["};", ""])


if __name__ == "__main__":
    nm, path, output = sys.argv[1:]
    binary = Path(path)
    listing = subprocess.check_output([nm, binary.with_suffix(".elf")], text=True)
    symbols = {name: int(addr, 16) for addr, _, name in
               (line.split() for line in listing.splitlines() if len(line.split()) == 3)}
    Path(output).write_text(generate(binary.read_bytes(), symbols))
