import importlib.util
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
SPEC = importlib.util.spec_from_file_location("project_chaotix_frame", TOOLS / "project_chaotix_frame.py")
module = importlib.util.module_from_spec(SPEC)
assert SPEC and SPEC.loader
sys.modules[SPEC.name] = module
SPEC.loader.exec_module(module)


class ProjectionTests(unittest.TestCase):
    def test_perspective_projection_matches_source_formula(self):
        point = module.project_vertex([100, 50, 0], 0, 0, 1000, 200, 200, 160, 120)
        self.assertEqual(point, {"x": 180, "y": 110, "depth": 1000})

    def test_near_plane_rejects_nonpositive_depth(self):
        self.assertIsNone(module.project_vertex([0, 0, 0], 0, 0, 0, 200, 200, 160, 120))
        self.assertIsNone(module.project_vertex([0, 0, 0], 0, 0, -1, 200, 200, 160, 120))

    def test_wrap_delta_uses_source_stage_wrap_rule(self):
        self.assertEqual(module.source_wrap_delta(0, 1200, 2304), -2304)
        self.assertEqual(module.source_wrap_delta(0, -1200, 2304), 2304)
        self.assertEqual(module.source_wrap_delta(0, 0, 2304), 0)

    def test_uv_order_matches_source_face_order(self):
        self.assertEqual(module.uv_rect(10, 20, 30, 40), [[10, 60], [40, 60], [40, 20], [10, 20]])

    def test_block_side_hiding_thresholds(self):
        self.assertEqual(module.visible_block_faces(45), [0, 1, 2, 3, 5])
        self.assertEqual(module.visible_block_faces(44), [0, 1, 2, 3])
        self.assertEqual(module.visible_block_faces(-44), [0, 1, 2, 3])
        self.assertEqual(module.visible_block_faces(-45), [0, 1, 2, 3, 4])

    def test_display_sheet_metadata(self):
        self.assertEqual(module.CHAOTIX_DISPLAY_SHEET, "Data/Sprites/Chaotix/Display.gif")
        self.assertEqual(module.CHAOTIX_DISPLAY_SIZE, [512, 512])

    def test_ring_collected_animation_frames_keep_sparkle_uvs(self):
        mesh = {"type": "Ring", "property": 0}
        self.assertEqual(module.face_material(mesh, 0, 8)["uv"], module.uv_rect(173, 39, 16, 16))
        self.assertEqual(module.face_material(mesh, 0, 11)["uv"], module.uv_rect(230, 39, 16, 16))
        self.assertEqual(module.face_material(mesh, 0, 12), {"kind": "solid_color", "rgba32_source": 0})


if __name__ == "__main__":
    unittest.main()
