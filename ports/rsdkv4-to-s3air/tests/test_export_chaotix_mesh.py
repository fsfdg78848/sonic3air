import importlib.util
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
spec = importlib.util.spec_from_file_location("parse_rsdkv4_act", TOOLS / "parse_rsdkv4_act.py")
parser_module = importlib.util.module_from_spec(spec)
assert spec and spec.loader
sys.modules[spec.name] = parser_module
spec.loader.exec_module(parser_module)
SPEC = importlib.util.spec_from_file_location("export_chaotix_mesh", TOOLS / "export_chaotix_mesh.py")
module = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
sys.modules[SPEC.name] = module
SPEC.loader.exec_module(module)


class MeshTests(unittest.TestCase):
    def make_obj(self, name, x=100, y=100, prop=1, zoff=0):
        return {
            "index": 7, "type_name": name, "property": prop,
            "x_fixed_16_16": x << 16, "y_fixed_16_16": y << 16,
            "optional": {"value3": zoff},
        }

    def test_block_vertex_and_six_faces(self):
        mesh = module.build_mesh(self.make_obj("Block", x=100, y=100, prop=2, zoff=1))
        self.assertEqual(mesh["vertices"][0], [252, -348, -24])
        self.assertEqual(len(mesh["vertices"]), 24)
        self.assertEqual(len(mesh["faces"]), 6)
        self.assertEqual(mesh["block_kind"], "breakable")

    def test_wall_property_scales_y_extent(self):
        mesh = module.build_mesh(self.make_obj("Wall", x=0, y=0, prop=3))
        self.assertEqual(mesh["vertices"][0], [-48, -96, -48])
        self.assertEqual(len(mesh["faces"]), 1)

    def test_ring_is_single_quad(self):
        mesh = module.build_mesh(self.make_obj("Ring", x=0, y=0))
        self.assertEqual(mesh["vertices"][0], [-24, -24, 0])
        self.assertEqual(len(mesh["faces"]), 1)


class StageDimensionTests(unittest.TestCase):
    def test_act_width_selected_from_bonus_stage_property(self):
        objects = [{"type_name": "Bonus Stage", "property": 1}]
        self.assertEqual(module.get_stage_dimensions(objects), (2304, 2304, 1))
        objects[0]["property"] = 0
        self.assertEqual(module.get_stage_dimensions(objects), (1536, 1536, 0))

    def test_requires_exactly_one_stage_controller(self):
        with self.assertRaises(ValueError):
            module.get_stage_dimensions([])


if __name__ == "__main__":
    unittest.main()
