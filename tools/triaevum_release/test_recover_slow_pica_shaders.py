import struct
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from tools.triaevum_release.merge_shader_packs import binary_hash, decode, encode
from tools.triaevum_release.recover_slow_pica_shaders import CACHE_HEADER, fnv, recover


class SlowPicaShaderTests(unittest.TestCase):
    def test_recover_only_logged_source_with_a_matching_compiler_and_checksum(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            base = root / "base.o3ps"
            module = struct.pack("<5I", 0x07230203, 0x10300, 0, 1, 0)
            base.write_bytes(encode(3, {(3, 1, 2, 3): module}))
            source = b"synthetic fragment"
            lower_priority = b"another shader"
            primary = binary_hash(source)
            log = root / "diagnostics.zip"
            with ZipFile(log, "w") as archive:
                archive.writestr("logs/native.log",
                                 f"Native PICA AOT shader miss: stage=nri_fragment, source=0x{primary:x}, name=a.frag\n"
                                 f"Native PICA AOT shader miss: stage=nri_fragment, source=0x{binary_hash(lower_priority):x}, name=b.frag\n")
                archive.writestr("logs/native-stderr.log",
                                 "TRIAEVUM_SHADER_COMPILE_SLOW ms=95.0 shader=a.frag\n"
                                 "TRIAEVUM_SHADER_COMPILE_SLOW ms=55.0 shader=b.frag\n")
            contract = b"test compiler"
            body = contract + source + module
            header = CACHE_HEADER.pack(0x32565053, 2, 2, len(contract), len(source), 5,
                                       len(body), fnv(body, 14695981039346656037))
            cache = root / "shader.spvc"
            cache.write_bytes(header + body)
            output = root / "supplement.o3ps"
            result = recover([log], base, [root], contract.decode(), output, 1)
            self.assertEqual((result["observed_misses"], result["selected"], result["recovered_modules"]), (2, 1, 1))
            key = (3, primary, fnv(source, 1099511628211 ^ len(source)), len(source))
            self.assertEqual(decode(output.read_bytes()), (3, {key: module}))
            self.assertEqual(recover([log], base, [root], "different compiler", None, 1)["recovered_modules"], 0)
            cache.write_bytes(header + body[:-1] + b"\x01")
            self.assertEqual(recover([log], base, [root], contract.decode(), None, 1)["recovered_modules"], 0)


if __name__ == "__main__":
    unittest.main()
