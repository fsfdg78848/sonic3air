import unittest
from tools.chaotix_camera_runtime import (
    CameraState, advance_camera, is_object_visible, layer_from_world_z, trunc_div,
)


def fp(value):
    return value << 16


class ChaotixCameraRuntimeTests(unittest.TestCase):
    def test_integer_division_truncates_toward_zero(self):
        self.assertEqual(trunc_div(-7, 3), -2)
        self.assertEqual(trunc_div(7, -3), -2)

    def test_layer_from_source_flip_sign_order(self):
        self.assertEqual(layer_from_world_z(8000), -13)
        self.assertEqual(layer_from_world_z(380), 0)
        self.assertEqual(layer_from_world_z(-196), 1)

    def test_camera_translation_uses_signed_shift_by_seven(self):
        state = CameraState(stage_height=2304)
        moved, dirty, wrapped = advance_camera(
            state, x_velocity=255, y_velocity=-255, z_velocity=-256
        )
        self.assertEqual((moved.world_x, moved.world_y, moved.world_z),
                         (2305, -2306, 7998))
        self.assertTrue(dirty)
        self.assertFalse(wrapped)

    def test_active_column_uses_left_inclusive_right_exclusive_bounds(self):
        self.assertTrue(is_object_visible(fp(767), fp(3072), 2304, 2304))
        self.assertFalse(is_object_visible(fp(768), fp(3072), 2304, 2304))
        self.assertFalse(is_object_visible(fp(1535), fp(3072), 2304, 2304))
        self.assertFalse(is_object_visible(fp(1536), fp(3072), 2304, 2304))
        self.assertTrue(is_object_visible(fp(768), fp(3072), 2304, 2304,
                                          current_column=1))
        self.assertTrue(is_object_visible(fp(1535), fp(3072), 2304, 2304,
                                          current_column=1))

    def test_layer_window_is_strict_at_six_units(self):
        self.assertTrue(is_object_visible(fp(100), fp(-1535), 2304, 2304))
        self.assertFalse(is_object_visible(fp(100), fp(-1536), 2304, 2304))
        self.assertTrue(is_object_visible(fp(100), fp(7679), 2304, 2304))
        self.assertFalse(is_object_visible(fp(100), fp(7680), 2304, 2304))

    def test_column_wrap_resets_z_and_column_without_forcing_block_rebuild(self):
        state = CameraState(world_z=-25000, current_layer=42, stage_height=2304)
        moved, dirty, wrapped = advance_camera(state)
        self.assertTrue(wrapped)
        self.assertFalse(dirty)
        self.assertEqual(moved.current_column, 1)
        self.assertEqual(moved.current_layer, 0)
        self.assertEqual(moved.drawn_layer, 0)
        self.assertEqual(moved.world_z, 5000)


if __name__ == "__main__":
    unittest.main()
