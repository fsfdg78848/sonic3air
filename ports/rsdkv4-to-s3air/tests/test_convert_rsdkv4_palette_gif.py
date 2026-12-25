import unittest
from PIL import Image
from tools.convert_rsdkv4_palette_gif import convert_frame

class ConvertRsdkv4PaletteGifTests(unittest.TestCase):
    def make_indexed_image(self):
        image = Image.new("P", (3, 1))
        palette = [255, 0, 255, 255, 0, 255, 32, 64, 96] + [0, 0, 0] * 253
        image.putpalette(palette)
        image.putdata([0, 1, 2])
        return image

    def test_only_palette_index_zero_becomes_transparent(self):
        result = convert_frame(self.make_indexed_image())
        self.assertEqual(result.mode, "RGBA")
        self.assertEqual(result.size, (3, 1))
        self.assertEqual(result.getpixel((0, 0)), (255, 0, 255, 0))
        self.assertEqual(result.getpixel((1, 0)), (255, 0, 255, 255))
        self.assertEqual(result.getpixel((2, 0)), (32, 64, 96, 255))

    def test_rejects_animated_image_without_explicit_frame(self):
        image = self.make_indexed_image()
        image.info["n_frames"] = 2
        image.n_frames = 2
        with self.assertRaisesRegex(ValueError, "pass --frame"):
            convert_frame(image)

    def test_rejects_out_of_range_frame(self):
        with self.assertRaisesRegex(ValueError, "out of range"):
            convert_frame(self.make_indexed_image(), frame_index=1)

if __name__ == "__main__":
    unittest.main()
