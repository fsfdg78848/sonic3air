import importlib.util
import struct
import sys
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "parse_rsdkv4_act.py"
SPEC = importlib.util.spec_from_file_location("parse_rsdkv4_act", SCRIPT)
module = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
sys.modules[SPEC.name] = module
SPEC.loader.exec_module(module)


class ReaderTests(unittest.TestCase):
    def test_parses_minimal_act_with_optional_values(self):
        blob = bytearray()
        blob += bytes([4]) + b"TEST"
        blob += bytes([1, 9, 9, 9, 2])
        blob += bytes([2, 0, 1, 0])
        blob += struct.pack("<HH", 386, 393)
        blob += struct.pack("<H", 1)
        blob += struct.pack("<HBBii", 0x0803, 3, 5, 65536, -131072)
        blob += struct.pack("<iB", -7, 2)
        blob += struct.pack("<i", 123)

        result = module.parse_act(bytes(blob), {3: "Block"})
        self.assertEqual(result["title_card"], "TEST")
        self.assertEqual(result["foreground_chunks"], {"width": 2, "height": 1, "cell_count": 2})
        self.assertEqual(result["tile_ids"]["histogram"], {386: 1, 393: 1})
        self.assertEqual(result["objects"][0]["type_name"], "Block")
        self.assertEqual(result["objects"][0]["x_pixels"], 1.0)
        self.assertEqual(result["objects"][0]["y_pixels"], -2.0)
        self.assertEqual(result["objects"][0]["optional"], {"state": -7, "direction": 2, "value0": 123})
        self.assertEqual(result["bytes_consumed"], len(blob))

    def test_rejects_truncated_act(self):
        with self.assertRaises(module.FormatError):
            module.parse_act(b"\x04TEST")

    def test_parses_stage_config_and_object_script_mapping(self):
        blob = bytearray([0]) + bytearray(96) + bytearray([1])
        blob += bytes([3]) + b"SFX" + bytes([5]) + b"a.wav"
        blob += bytes([1]) + bytes([5]) + b"Block"
        blob += bytes([9]) + b"Block.txt"
        parsed = module.parse_stage_config(bytes(blob))
        self.assertFalse(parsed["load_globals"])
        self.assertEqual(parsed["sfx"][0], {"name": "SFX", "file": "a.wav"})
        self.assertEqual(parsed["objects"][0], {"type_id": 1, "name": "Block", "script": "Block.txt"})


if __name__ == "__main__":
    unittest.main()
