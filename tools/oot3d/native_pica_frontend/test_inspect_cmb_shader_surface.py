import struct
import unittest

from inspect_cmb_shader_surface import inspect_cmb, inspect_mm3d_cmb, inspect_shbin


def model():
    data = bytearray(0x220)
    data[:4] = b"cmb "
    struct.pack_into("<II", data, 4, len(data), 6)
    struct.pack_into("<I", data, 0x28, 0x44)
    struct.pack_into("<I", data, 0x2C, 0x1D4)
    struct.pack_into("<I", data, 0x34, 0x200)
    data[0x44:0x48] = b"mats"
    struct.pack_into("<II", data, 0x48, 0x18C, 1)
    data[0x1D4:0x1D8] = b"tex "
    data[0x51] = 1
    struct.pack_into("<I", data, 0x50 + 0x120, 1)
    struct.pack_into("<HH", data, 0x50 + 0x15C, 0x2100, 0x1E01)
    data[0x200:0x204] = b"luts"
    struct.pack_into("<I", data, 0x204, 0x20)
    return data


def mm3d_model():
    data = bytearray(0x390)
    data[:4] = b"cmb "
    struct.pack_into("<II", data, 4, len(data), 10)
    mats = 0x48
    tex = mats + 12 + 2 * 0x16C
    sklm = tex + 0x10
    mshs = sklm + 0x10
    struct.pack_into("<3I", data, 0x28, mats, tex, sklm)
    struct.pack_into("<4sII", data, mats, b"mats", tex - mats, 2)
    struct.pack_into("<I", data, mats + 12 + 0x16C + 0x138, 1)
    struct.pack_into("<4sI", data, tex, b"tex ", 0x10)
    struct.pack_into("<4sII", data, sklm, b"sklm", 0x38, 0x10)
    struct.pack_into("<4sII", data, mshs, b"mshs", 0x28, 2)
    data[mshs + 16 + 12 + 2] = 1
    return data


class SurfaceTests(unittest.TestCase):
    def test_material_and_tev_table(self):
        count, luts, keys, ops, flags = inspect_cmb(model())
        self.assertEqual((count, luts, keys), (1, 0, 0))
        self.assertEqual(ops, {"2100/1E01": 1})
        self.assertEqual(flags, {"vertex=1 fragment=0": 1})

    def test_negative_stage_rejected(self):
        data = model()
        struct.pack_into("<h", data, 0x50 + 0x124, -1)
        with self.assertRaisesRegex(ValueError, "negative"):
            inspect_cmb(data)

    def test_stage_must_stay_inside_mats(self):
        data = model()
        struct.pack_into("<H", data, 0x50 + 0x124, 2)
        with self.assertRaisesRegex(ValueError, "out-of-bounds"):
            inspect_cmb(data)

    def test_too_many_stages(self):
        data = model()
        struct.pack_into("<I", data, 0x50 + 0x120, 7)
        with self.assertRaisesRegex(ValueError, "six"):
            inspect_cmb(data)

    def test_truncated_model(self):
        with self.assertRaises(ValueError):
            inspect_cmb(model()[:0x100])

    def test_truncated_shader(self):
        with self.assertRaises(ValueError):
            inspect_shbin(b"DVLB\x01\0\0\0")

    def test_mm3d_authored_materials_and_mesh_bindings(self):
        self.assertEqual(inspect_mm3d_cmb(mm3d_model()), (2, 1, 2, 1))

    def test_mm3d_rejects_unbound_mesh_material(self):
        data = mm3d_model()
        mshs = struct.unpack_from("<I", data, 0x30)[0] + 0x10
        data[mshs + 16 + 2] = 2
        with self.assertRaisesRegex(ValueError, "material index"):
            inspect_mm3d_cmb(data)

    def test_mm3d_rejects_truncated_material_table(self):
        data = mm3d_model()
        struct.pack_into("<I", data, 0x48 + 8, 3)
        with self.assertRaisesRegex(ValueError, "out-of-bounds"):
            inspect_mm3d_cmb(data)


if __name__ == "__main__":
    unittest.main()
