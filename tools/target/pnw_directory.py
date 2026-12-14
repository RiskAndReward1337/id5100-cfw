"""Convert an owner-supplied Icom repeater CSV into private RX directory rows."""
import csv
import re
import struct
from pathlib import Path


def generate_memories(source: Path, output: Path) -> None:
    """Only export active receive frequencies and display labels, never raw records."""
    data = source.read_bytes()
    if not data.startswith(b"^Icom D51") or len(data) < 94:
        raise ValueError("expected RT Systems ID-5100 file")
    count = struct.unpack_from("<I", data, 52)[0]
    if count != 1000 or len(data) < 94 + count * 295:
        raise ValueError("unexpected channel table")
    names = {}
    for i in range(count):
        at = 94 + 295 * i
        enabled, hz = struct.unpack_from("<BI", data, at)
        if enabled != 1 or not 108000000 <= hz <= 999999999:
            continue
        text = data[at+15:at+47].decode("utf-16le").split("\0")[0].strip()
        name = re.sub("[^A-Za-z0-9 /+.-]", "", text)[:12]
        if name:
            names.setdefault(hz, name)
    if not names:
        raise ValueError("no named receive frequencies found")
    output.write_text("".join(f'{{{hz}u, "{name}"}},\n' for hz, name in sorted(names.items())), encoding="ascii")
    print(f"Compiled {len(names)} private memory labels")


def generate(source: Path, output: Path) -> None:
    records = {}
    with source.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream):
            if row["Sub Name"].strip().upper() not in {"WA", "OR", "WASHINGTON", "WASHINGT", "OREGON"}:
                continue
            if row["Mode"] not in {"DV", "FM"}:
                continue
            freq = row["Frequency"].strip()
            if not re.fullmatch(r"[0-9]+(?:\.[0-9]+)?", freq):
                continue
            hz = round(float(freq) * 1_000_000)
            if not (144000000 <= hz <= 148000000 or 420000000 <= hz <= 450000000):
                continue
            if not row["Latitude"] or not row["Longitude"]:
                continue
            lat, lon = (round(float(row[key]) * 60000) for key in ("Latitude", "Longitude"))
            if not (41*60000 <= lat <= 50*60000 and -126*60000 <= lon <= -116*60000):
                continue
            name = " ".join((row["Repeater Call Sign"].strip() or row["Name"]).upper().split())
            name = re.sub("[^A-Z0-9 /-]", "", name)[:10]
            if name:
                records[hz, lat, lon, name, row["Mode"]] = None
    if not 1 <= len(records) <= 1600:
        raise ValueError(f"expected 1..1600 WA/OR VHF/UHF records, found {len(records)}")
    output.write_text("".join(
        f'{{{hz}u, {{{lat}, {lon}}}, "{name}", "{mode}"}},\n'
        for hz, lat, lon, name, mode in sorted(records)
    ), encoding="ascii")
    print(f"Compiled {len(records)} private repeater entries")
