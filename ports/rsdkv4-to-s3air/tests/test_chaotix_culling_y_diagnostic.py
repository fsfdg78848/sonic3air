import unittest
from tools.diagnose_chaotix_visibility import trunc_div, visible

class CullingYDiagnosticTests(unittest.TestCase):
    def obj(self, kind, x, y):
        return {"kind": kind, "x": x << 16, "y": y << 16}

    def test_first_updated_camera_layer(self):
        self.assertEqual(trunc_div(-(8000-380), 6*96), -13)

    def test_literal_object_y_selects_none_in_negative_layer(self):
        items = [self.obj("Block", 100, 8000), self.obj("Wall", 200, 9000)]
        self.assertEqual(visible(items, 2304, -13, False)["visible"], 0)

    def test_geometry_y_candidate_selects_active_objects(self):
        items = [self.obj("Block", 100, 8000), self.obj("Wall", 200, 9000)]
        self.assertEqual(visible(items, 2304, -13, True)["visible"], 2)

    def test_right_column_is_exclusive(self):
        items = [self.obj("Block", 767, 8000), self.obj("Wall", 768, 8000)]
        self.assertEqual(visible(items, 2304, -13, True)["visible"], 1)

if __name__ == "__main__":
    unittest.main()
