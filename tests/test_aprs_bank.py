"""Tests for the ID-5100 APRS memory-bank compiler."""

from __future__ import annotations

import csv
import tempfile
import unittest
from pathlib import Path

from tools.target.aprs_bank import AprsBankError, Entry, generate

HEADER = ["Bank Name", "Bank Channel", "Name", "Frequency", "Mode", "Duplex"]


class GenerateTests(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.addCleanup(self._tmp.cleanup)

    def write_csv(self, rows, header=HEADER) -> Path:
        path = self.tmp / "memories.csv"
        with path.open("w", encoding="utf-8", newline="") as handle:
            writer = csv.writer(handle)
            writer.writerow(header)
            writer.writerows(rows)
        return path

    def run_generate(self, rows, header=HEADER):
        source = self.write_csv(rows, header)
        output = self.tmp / "aprs.inc"
        entries = generate(source, output)
        return entries, output.read_text(encoding="ascii")

    # --- happy path -------------------------------------------------------

    def test_basic_rows_and_channel_order(self):
        rows = [
            ["APRS", "2", "1200 N AMERICA", "144.390", "FM", ""],
            ["APRS", "1", "9600 WB4APR", "144.9875", "FM", ""],
        ]
        entries, text = self.run_generate(rows)
        self.assertEqual(
            entries,
            [Entry(144987500, 1, "WB4APR"), Entry(144390000, 0, "N AMERICA")],
        )
        self.assertEqual(
            text,
            '{144987500u,1,"WB4APR"},\n{144390000u,0,"N AMERICA"},\n',
        )

    def test_skips_unrelated_banks_without_validating_them(self):
        rows = [
            ["2M CALL", "x", "garbage", "not-a-freq", "AM", "DUP+"],
            ["APRS", "1", "1200 APRS", "144.390", "FM", ""],
            ["", "", "", "", "", ""],
        ]
        entries, text = self.run_generate(rows)
        self.assertEqual(entries, [Entry(144390000, 0, "APRS")])
        self.assertEqual(text, '{144390000u,0,"APRS"},\n')

    def test_no_matching_bank_yields_empty_include(self):
        rows = [["2M", "1", "1200 X", "145.000", "FM", ""]]
        entries, text = self.run_generate(rows)
        self.assertEqual(entries, [])
        self.assertEqual(text, "")
        self.assertEqual((self.tmp / "aprs.inc").stat().st_size, 0)

    def test_header_only_file_yields_empty_include(self):
        source = self.write_csv([])
        output = self.tmp / "aprs.inc"
        self.assertEqual(generate(source, output), [])
        self.assertEqual(output.read_text(encoding="ascii"), "")

    def test_bank_name_is_case_insensitive(self):
        rows = [["aprs", "1", "1200 lower", "144.390", "FM", ""]]
        entries, _ = self.run_generate(rows)
        self.assertEqual(entries, [Entry(144390000, 0, "lower")])

    def test_duplex_column_may_be_absent(self):
        header = ["Bank Name", "Bank Channel", "Name", "Frequency", "Mode"]
        rows = [["APRS", "1", "1200 NODUP", "144.390", "FM"]]
        entries, text = self.run_generate(rows, header)
        self.assertEqual(entries, [Entry(144390000, 0, "NODUP")])

    def test_blank_or_missing_channel_keeps_file_order(self):
        header = ["Bank Name", "Name", "Frequency", "Mode"]
        rows = [
            ["APRS", "1200 FIRST", "144.390", "FM"],
            ["APRS", "1200 SECOND", "145.000", "FM"],
        ]
        entries, _ = self.run_generate(rows, header)
        self.assertEqual([e.label for e in entries], ["FIRST", "SECOND"])

    def test_band_edges_are_inclusive(self):
        rows = [
            ["APRS", "1", "1200 LOW", "144.000", "FM", ""],
            ["APRS", "2", "1200 HIGH", "148.000", "FM", ""],
            ["APRS", "3", "1200 U1", "420.000", "FM", ""],
            ["APRS", "4", "1200 U2", "450.000", "FM", ""],
        ]
        entries, _ = self.run_generate(rows)
        self.assertEqual(
            [e.frequency_hz for e in entries],
            [144000000, 148000000, 420000000, 450000000],
        )

    def test_exactly_32_entries_is_allowed(self):
        rows = [
            ["APRS", str(i), f"1200 L{i}", f"{144 + i * 0.001:.3f}", "FM", ""]
            for i in range(32)
        ]
        entries, _ = self.run_generate(rows)
        self.assertEqual(len(entries), 32)

    # --- malformed rows ---------------------------------------------------

    def test_invalid_baud_prefix_rejected(self):
        rows = [["APRS", "1", "9600X BAD", "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_missing_label_rejected(self):
        rows = [["APRS", "1", "1200", "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_frequency_out_of_band_rejected(self):
        for frequency in ("155.000", "419.999", "450.001", "29.500"):
            with self.subTest(frequency=frequency):
                rows = [["APRS", "1", "1200 X", frequency, "FM", ""]]
                with self.assertRaises(AprsBankError):
                    self.run_generate(rows)

    def test_non_numeric_frequency_rejected(self):
        rows = [["APRS", "1", "1200 X", "not-a-number", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_non_fm_mode_rejected(self):
        for mode in ("AM", "DV", "FM-N", ""):
            with self.subTest(mode=mode):
                rows = [["APRS", "1", "1200 X", "144.390", mode, ""]]
                with self.assertRaises(AprsBankError):
                    self.run_generate(rows)

    def test_non_simplex_duplex_rejected(self):
        for duplex in ("-", "+", "DUP+", "DUP-", "-0.600"):
            with self.subTest(duplex=duplex):
                rows = [["APRS", "1", "1200 X", "144.390", "FM", duplex]]
                with self.assertRaises(AprsBankError):
                    self.run_generate(rows)

    def test_non_integer_channel_rejected(self):
        rows = [["APRS", "one", "1200 X", "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_duplicate_frequency_rejected(self):
        rows = [
            ["APRS", "1", "1200 FIRST", "144.390", "FM", ""],
            ["APRS", "2", "9600 SECOND", "144.390", "FM", ""],
        ]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_more_than_32_entries_rejected(self):
        rows = [
            ["APRS", str(i), f"1200 L{i}", f"{144 + i * 0.001:.3f}", "FM", ""]
            for i in range(33)
        ]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_label_longer_than_16_rejected(self):
        rows = [["APRS", "1", "1200 " + "A" * 17, "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_missing_frequency_column_rejected_for_aprs_row(self):
        header = ["Bank Name", "Bank Channel", "Name", "Mode", "Duplex"]
        rows = [["APRS", "1", "1200 X", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows, header)

    def test_no_header_row_rejected(self):
        path = self.tmp / "empty.csv"
        path.write_text("", encoding="utf-8")
        with self.assertRaises(AprsBankError):
            generate(path, self.tmp / "aprs.inc")

    # --- injection --------------------------------------------------------

    def test_quote_in_label_rejected(self):
        rows = [["APRS", "1", '1200 EVIL"}; system("x");//', "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_backslash_in_label_rejected(self):
        rows = [["APRS", "1", '1200 EVIL\\"', "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_newline_in_label_rejected(self):
        rows = [["APRS", "1", "1200 LINE\nBREAK", "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_non_ascii_label_rejected(self):
        rows = [["APRS", "1", "1200 CAF\u00c9", "144.390", "FM", ""]]
        with self.assertRaises(AprsBankError):
            self.run_generate(rows)

    def test_compiled_output_is_never_injectable(self):
        rows = [["APRS", "1", "1200 SAFE-1", "144.390", "FM", ""]]
        _, text = self.run_generate(rows)
        self.assertNotIn("\\", text)
        self.assertEqual(text.count('"'), 2)


if __name__ == "__main__":
    unittest.main()
