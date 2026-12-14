"""The duplex loader may release P05 only when it identifies its own tick."""
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from tools import link0 as link


class DuplexLoader(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.image = Path(folder.name) / "link1.bin"
        self.port = SimpleNamespace(layout=link.dbg.LAYOUTS["4"])
        self.tick = link.BASE + 16
        header = b"RMOD" + (1).to_bytes(4, "big") + bytes(4) + self.tick.to_bytes(4, "big")
        self.image.write_bytes(header + bytes(range(32)))
        self.ram = dict(link.IDLE)
        self.ram.update({
            0xFFF00480: b"1.83-E00", 0x8C060: b"\x20", 0x12422: bytes(1),
            link.dbg.MOD_PTR: link.BASE.to_bytes(4, "big"), link.BASE: header,
            self.tick: bytes(range(32)), link.MSTPB_SCI4_BYTE: bytes(1),
            link.SCI4_SCR: b"\x30", link.dbg.DTCST: bytes(1),
            link.MSG_BOX: bytes(4),
        })
        self.writes = []

    def write(self, port, addr, data):
        self.writes.append(addr)
        self.ram[addr] = data

    def run_unload(self):
        syms = getattr(self, "syms", {})
        with patch.object(link, "symbol",
                          side_effect=lambda e, n: syms.get(n, self.tick if n == "_tick" else
                                                         (None if n == "_rin" else 0x1d100))), \
                patch.object(link.dbg, "peek", side_effect=lambda p, a, n: self.ram[a]), \
                patch.object(link.dbg, "write_pool", side_effect=self.write), \
                patch.object(link.time, "sleep"):
            link.idle_checks(self.port, image=self.image)
            link.unload(self.port, self.image)

    def test_unload_order(self):
        self.run_unload()
        self.assertEqual(self.writes, [link.dbg.MOD_PTR, link.SCI4_SCR, link.MSTPB_SCI4_BYTE, 0x8C060])
        self.assertEqual(self.ram[0x8C060], bytes(1))
        self.assertEqual(self.ram[link.MSTPB_SCI4_BYTE], b"\x08")

    def test_live_message_mailbox_invalidated_before_the_module_pointer(self):
        self.ram[link.MSG_BOX] = link.MSG_BOX_MAGIC
        self.run_unload()
        self.assertEqual(self.writes[:2], [link.MSG_BOX, link.dbg.MOD_PTR])
        self.assertEqual(self.ram[link.MSG_BOX], bytes(4))

    def test_link3_press_released_on_unload_only_if_still_ours(self):
        rin = 0x1d800
        self.syms = {"_rin": rin}
        for head, released in ((b"\x03\x12", True), (b"\x1d\x04", False)):
            with self.subTest(head=head):
                self.writes = []
                self.ram[rin + link.RIN_ON] = b"\x01\x01\x03\x12"   # on, active, cls 03, code 12
                self.ram[link.HEAD_EVT] = head
                self.ram[link.dbg.MOD_PTR] = link.BASE.to_bytes(4, "big")
                self.ram[0x8C060] = b"\x20"
                self.ram[link.SCI4_SCR] = b"\x30"
                self.ram[link.MSTPB_SCI4_BYTE] = bytes(1)
                self.run_unload()
                self.assertEqual(link.HEAD_EVT in self.writes, released)
                self.assertEqual(self.ram[link.HEAD_EVT], bytes(2) if released else head)

    def test_boot_loaded_link_can_be_unloaded(self):
        self.ram[0xFFF00480] = b"1.85-E00"
        self.run_unload()
        self.assertIn(link.dbg.MOD_PTR, self.writes)
        self.assertEqual(self.ram[link.dbg.MOD_PTR], bytes(4))

    def test_foreign_code_or_other_input_pins_refused(self):
        for addr, data in ((self.tick, bytes(32)), (0x8C060, b"\x21"), (link.BASE, bytes(16)),
                           (0x1C32C, b"\x05\x08"), (0x12422, b"\x80")):
            with self.subTest(addr=addr), patch.dict(self.ram, {addr: data}):
                with self.assertRaises(SystemExit):
                    self.run_unload()
                self.assertFalse(self.writes)

    def test_mode_only_changes_owned_selector(self):
        addr = self.tick + 31
        syms = {"_tick": self.tick, "_peer": self.tick + 4, "_link_mode": addr}
        with patch.object(link, "symbol", side_effect=lambda e, name: syms.get(name)), \
                patch.object(link.dbg, "peek", side_effect=lambda p, a, n: self.ram[a]), \
                patch.object(link.dbg, "write_pool", side_effect=self.write), \
                patch.object(link.time, "sleep"):
            link.set_mode(self.port, self.image, "mirror")
            self.assertEqual(self.ram[addr], b"\x01")
            link.set_mode(self.port, self.image, "quiet")
            self.assertEqual(self.ram[addr], b"\x00")
            syms["_link_mode"] = link.SHADOW
            with self.assertRaises(SystemExit):
                link.set_mode(self.port, self.image, "probe")
            self.assertEqual(self.writes, [addr, addr])
