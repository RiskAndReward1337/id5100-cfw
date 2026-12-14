"""Private directory builders use synthetic fixtures only."""
import struct
import tempfile
import unittest
from pathlib import Path

from tools.target.pnw_directory import generate, generate_memories


class DriveImport(unittest.TestCase):
    def test_directory(self):
        with tempfile.TemporaryDirectory() as d:
            p, dest = Path(d)/"r.csv", Path(d)/"records.inc"
            p.write_text("Sub Name,Mode,Frequency,Latitude,Longitude,Repeater Call Sign,Name\n"
                         "WA,FM,,47,-122,,Empty\n"
                         "Washingt,FM,146.8,47,-122,,Local\n"
                         "WA,FM,146.8,47,-122,,Local\n"
                         "Oregon,DV,443.025,45,-122,AB1CD  B,Example\n"
                         "OR,DV,1292,45,-122,TEST,Outside\n"
                         "WA,FM,145.1,-122,47,,Swapped\n")
            generate(p,dest)
            self.assertEqual(dest.read_text().splitlines(), [
                '{146800000u, {2820000, -7320000}, "LOCAL", "FM"},',
                '{443025000u, {2700000, -7320000}, "AB1CD B", "DV"},',
            ])

    def test_memory_table(self):
        with tempfile.TemporaryDirectory() as d:
            p, dest = Path(d)/"source", Path(d)/"names.inc"
            data=bytearray(94+295000)
            data[:9]=b"^Icom D51"
            struct.pack_into("<I",data,52,1000)
            for i,name in enumerate(("TEST","DUPE","INACTIVE")):
                start=94+295*i
                struct.pack_into("<BI",data,start,i!=2,146520000)
                data[start+15:start+15+len(name)*2]=name.encode("utf-16le")
            p.write_bytes(data)
            generate_memories(p,dest)
            self.assertEqual(dest.read_text(),'{146520000u, "TEST"},\n')
            p.write_bytes(data[:-1])
            with self.assertRaises(ValueError):
                generate_memories(p,dest)
