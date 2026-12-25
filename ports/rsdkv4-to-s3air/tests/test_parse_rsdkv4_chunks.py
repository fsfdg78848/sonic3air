import importlib.util
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
SPEC = importlib.util.spec_from_file_location("parse_rsdkv4_chunks", TOOLS / "parse_rsdkv4_chunks.py")
module = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
sys.modules[SPEC.name] = module
SPEC.loader.exec_module(module)


class ChunkTests(unittest.TestCase):
    def test_decodes_tile_plane_direction_and_collision_nibbles(self):
        raw = bytes([0x2E, 0x01, 0xAB]) + bytes(3 * 63)
        entries = module.decode_chunk_descriptors(raw)
        self.assertEqual(len(entries), 64)
        self.assertEqual(entries[0], {
            "visual_plane": 2,
            "direction": 3,
            "tile_index": 513,
            "collision_path_a": 10,
            "collision_path_b": 11,
        })

    def test_rejects_bad_descriptor_length(self):
        with self.assertRaises(module.FormatError):
            module.decode_chunk_descriptors(b"\x00\x00")

    def test_rejects_partial_chunk(self):
        with self.assertRaises(module.FormatError):
            module.decode_chunk_descriptors(bytes(3 * 63))


if __name__ == "__main__":
    unittest.main()
