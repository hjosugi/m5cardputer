import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
import app_slot  # noqa: E402

SECTOR = app_slot.SECTOR


def record(sequence, state=0xFFFFFFFF):
    body = struct.pack("<I", sequence) + b"\xff" * 20 + struct.pack("<II", state, app_slot.sequence_crc(sequence))
    return body.ljust(SECTOR, b"\xff")


class OtadataTest(unittest.TestCase):
    def test_crc_matches_records_written_by_launcher(self):
        # M5Launcher 2.8.0 が実機に書いた記録。
        self.assertEqual(app_slot.sequence_crc(2), 0x55F63774)
        self.assertEqual(app_slot.sequence_crc(3), 0xED4A5011)

    def test_selects_second_slot_and_keeps_newest_record(self):
        before = record(2) + record(3)
        after = app_slot.select_slot(before, 1, 2)
        self.assertEqual(app_slot.active_sequence(after[:SECTOR]), 4)
        self.assertEqual(after[SECTOR:], before[SECTOR:])

    def test_reinstalling_the_active_slot_still_selects_it(self):
        after = app_slot.select_slot(record(4) + record(3), 1, 2)
        self.assertEqual(app_slot.active_sequence(after[SECTOR:]), 6)

    def test_blank_and_invalid_records(self):
        blank = b"\xff" * (2 * SECTOR)
        self.assertEqual(app_slot.active_sequence(app_slot.select_slot(blank, 0, 2)[:SECTOR]), 1)
        self.assertEqual(app_slot.active_sequence(record(5, state=4)), 0)

    def test_rejects_unknown_slot(self):
        with self.assertRaises(app_slot.SlotError):
            app_slot.select_slot(b"\xff" * (2 * SECTOR), 2, 2)


class TableTest(unittest.TestCase):
    def test_parses_entries_and_ota_index(self):
        def entry(name, kind, subtype, offset, size):
            return b"\xaa\x50" + struct.pack("<BBII", kind, subtype, offset, size) + name.ljust(16, b"\0") + bytes(4)

        table = entry(b"app0", 0, 0x20, 0x10000, 0x150000) + entry(b"nemo32", 0, 0x11, 0x5D0000, 0x230000)
        parsed = app_slot.parse_table(table.ljust(0xC00, b"\xff"))
        self.assertEqual([(item.name, item.ota_index) for item in parsed], [("app0", None), ("nemo32", 1)])

    def test_rejects_blank_table(self):
        with self.assertRaises(app_slot.SlotError):
            app_slot.parse_table(b"\xff" * 0xC00)


if __name__ == "__main__":
    unittest.main()
