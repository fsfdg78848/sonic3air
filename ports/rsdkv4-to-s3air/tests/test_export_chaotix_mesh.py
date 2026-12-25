import importlib.util
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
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
        self.assertEqual(mesh["faces"][0]["vertices"], [0, 1, 2, 3])
        self.assertEqual(mesh["faces"][5]["vertices"], [20, 21, 22, 23])

    def test_wall_property_scales_y_extent(self):
        mesh = module.build_mesh(self.make_obj("Wall", x=0, y=0, prop=3))
        self.assertEqual(mesh["vertices"][0], [-48, -96, -48])
        self.assertEqual(len(mesh["faces"]), 1)

    def test_ring_is_single_quad(self):
        mesh = module.build_mesh(self.make_obj("Ring", x=0, y=0))
        self.assertEqual(mesh["vertices"][0], [-24, -24, 0])
        self.assertEqual(len(mesh["faces"]), 1)


if __name__ == "__main__":
    unittest.main()
