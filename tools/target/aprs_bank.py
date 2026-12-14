"""Compile a user-exported ID-5100 memory CSV into C initializer rows.

The compiler keeps only memories whose ``Bank Name`` is ``APRS`` and emits a
C fragment such as::

    {144390000u,0,"N AMERICA"},
    {144987500u,1,"WB4APR"},

The first field is the frequency in Hz, the second selects the baud rate
(``0`` = 1200 Bd, ``1`` = 9600 Bd) and the third is the validated ASCII label.
When the export contains no ``APRS`` bank the output is an empty file and the
firmware supplies its own defaults.

Only the Python standard library is used, so the module is portable to any
host that can run the firmware build.
"""

from __future__ import annotations

import csv
from decimal import Decimal, InvalidOperation
from pathlib import Path
from typing import NamedTuple, Sequence

BANK_NAME = "APRS"
MAX_ENTRIES = 32
MAX_LABEL_CHARS = 16

_BAUD_BY_PREFIX = {"1200": 0, "9600": 1}

# Inclusive tuning windows in MHz.
_BANDS = ((Decimal(144), Decimal(148)), (Decimal(420), Decimal(450)))

# Duplex spellings that mean "simplex"; anything else is a repeater shift.
_SIMPLEX_VALUES = frozenset({"", "simp", "simplex", "off"})

# The only column required to exist for a file to be interpretable.
_REQUIRED_FIELDS = ("bank",)

# Normalized CSV header spelling -> canonical field name.
_HEADER_ALIASES = {
    "bank name": "bank",
    "bank": "bank",
    "bank channel": "channel",
    "channel": "channel",
    "name": "name",
    "frequency": "frequency",
    "frequency (mhz)": "frequency",
    "frequency in mhz": "frequency",
    "freq": "frequency",
    "freq (mhz)": "frequency",
    "mode": "mode",
    "duplex": "duplex",
}


class AprsBankError(ValueError):
    """Raised when the file or an ``APRS`` row cannot be compiled."""


class Entry(NamedTuple):
    """One compiled memory."""

    frequency_hz: int
    baud: int
    label: str


def _normalize(text: object) -> str:
    return " ".join(str(text).strip().lower().split())


def _canonical_fields(fieldnames: Sequence[str] | None) -> dict[str, str]:
    """Map canonical field names to the actual header spellings used."""
    if not fieldnames:
        raise AprsBankError("CSV has no header row")
    fields: dict[str, str] = {}
    for header in fieldnames:
        if header is None:
            continue
        canonical = _HEADER_ALIASES.get(_normalize(header))
        if canonical is not None:
            fields.setdefault(canonical, header)
    missing = [name for name in _REQUIRED_FIELDS if name not in fields]
    if missing:
        raise AprsBankError("missing required column(s): " + ", ".join(missing))
    return fields


def _value(row: dict[str, str | None], fields: dict[str, str], name: str) -> str | None:
    header = fields.get(name)
    if header is None:
        return None
    return row.get(header)


def _parse_name(raw: str | None) -> tuple[int, str]:
    if raw is None:
        raise AprsBankError("missing Name")
    parts = raw.strip().split(None, 1)
    if len(parts) != 2:
        raise AprsBankError("Name must be '1200 <label>' or '9600 <label>'")
    prefix, label = parts
    baud = _BAUD_BY_PREFIX.get(prefix)
    if baud is None:
        raise AprsBankError("Name must start with 1200 or 9600")
    label = label.strip()
    if not label:
        raise AprsBankError("Name label is empty")
    if len(label) > MAX_LABEL_CHARS:
        raise AprsBankError(f"label is longer than {MAX_LABEL_CHARS} characters")
    for char in label:
        code = ord(char)
        if code < 0x20 or code > 0x7E or char in ('"', "\\"):
            raise AprsBankError("label contains a non-ASCII or unsafe character")
    return baud, label


def _parse_frequency(raw: str | None) -> int:
    if raw is None:
        raise AprsBankError("missing Frequency")
    text = raw.strip()
    if not text:
        raise AprsBankError("empty Frequency")
    try:
        mhz = Decimal(text)
    except InvalidOperation:
        raise AprsBankError(f"invalid Frequency {raw!r}") from None
    if not mhz.is_finite():
        raise AprsBankError(f"invalid Frequency {raw!r}")
    if not any(low <= mhz <= high for low, high in _BANDS):
        raise AprsBankError(f"Frequency {raw!r} is outside 144-148 or 420-450 MHz")
    hz = mhz * Decimal(1_000_000)
    if hz != hz.to_integral_value():
        raise AprsBankError(f"Frequency {raw!r} has sub-Hz precision")
    return int(hz)


def _check_mode(raw: str | None) -> None:
    if raw is None or _normalize(raw) != "fm":
        raise AprsBankError("Mode must be FM")


def _check_duplex(raw: str | None) -> None:
    if raw is None:
        return
    if _normalize(raw) not in _SIMPLEX_VALUES:
        raise AprsBankError("Duplex must indicate simplex")


def _parse_channel(raw: str | None) -> int | None:
    if raw is None:
        return None
    text = raw.strip()
    if not text:
        return None
    try:
        channel = int(text)
    except ValueError:
        raise AprsBankError(f"invalid Bank Channel {raw!r}") from None
    if channel < 0:
        raise AprsBankError(f"invalid Bank Channel {raw!r}")
    return channel


def _render(entries: Sequence[Entry]) -> str:
    if not entries:
        return ""
    return "".join(
        '{%du,%d,"%s"},\n' % (entry.frequency_hz, entry.baud, entry.label)
        for entry in entries
    )


def generate(source: Path, output: Path) -> list[Entry]:
    """Compile ``source`` CSV into ``output`` and return the compiled entries.

    Raises :class:`AprsBankError` for a malformed ``APRS`` row, a duplicate
    frequency, more than :data:`MAX_ENTRIES` entries, or a file without a
    usable header.
    """
    source = Path(source)
    output = Path(output)

    collected: list[tuple[int | None, int, int, int, str]] = []
    seen_frequencies: dict[int, int] = {}

    with source.open("r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        fields = _canonical_fields(reader.fieldnames)

        for line_no, row in enumerate(reader, start=2):
            bank = _value(row, fields, "bank")
            if bank is None or bank.strip().upper() != BANK_NAME:
                continue  # unrelated bank: skip without validating its data
            try:
                baud, label = _parse_name(_value(row, fields, "name"))
                frequency_hz = _parse_frequency(_value(row, fields, "frequency"))
                _check_mode(_value(row, fields, "mode"))
                _check_duplex(_value(row, fields, "duplex"))
                channel = _parse_channel(_value(row, fields, "channel"))
            except AprsBankError as exc:
                raise AprsBankError(f"line {line_no}: {exc}") from None
            if frequency_hz in seen_frequencies:
                raise AprsBankError(
                    f"line {line_no}: duplicate frequency {frequency_hz} Hz "
                    f"(already on line {seen_frequencies[frequency_hz]})"
                )
            seen_frequencies[frequency_hz] = line_no
            collected.append((channel, line_no, frequency_hz, baud, label))

    if len(collected) > MAX_ENTRIES:
        raise AprsBankError(
            f"APRS bank has {len(collected)} entries; maximum is {MAX_ENTRIES}"
        )

    collected.sort(key=lambda item: (item[0] is None, item[0] or 0, item[1]))

    entries = [Entry(hz, baud, label) for _, _, hz, baud, label in collected]
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(_render(entries), encoding="ascii")
    return entries
