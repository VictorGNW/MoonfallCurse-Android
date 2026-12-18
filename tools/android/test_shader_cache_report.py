import unittest

from shader_cache_report import compare


class ShaderReportTests(unittest.TestCase):
    def test_catalogue_miss_does_not_count_as_compile(self):
        log = ["TRIAEVUM_FRAGMENT_ARTIFACT_MISS stage=fragment source=5 bytes=12",
               "TRIAEVUM_SPIRV_CACHE hits=1 compiled=0"]
        report = compare(log, log)
        self.assertEqual(report["repeated_compile_samples"], 0)
        self.assertIsNone(report["same_compiler_contract"])
        self.assertEqual(report["second"]["SPIRV_CACHE"]["hits"], "1")

    def test_compilation_without_shutdown(self):
        log = ["TRIAEVUM_SPIRV_CACHE_CONFIG enabled=1 contract=123",
               "TRIAEVUM_SPIRV_COMPILED total=1 stage=fragment source=5 bytes=12"]
        report = compare(log, [log[0].replace("123", "124"), log[1]])
        self.assertFalse(report["same_compiler_contract"])
        self.assertEqual(report["repeated_compile_samples"], 1)
        self.assertNotIn("SHADERC_AUDIT", report["second"])

    def test_multiple_sessions_rejected(self):
        with self.assertRaises(ValueError):
            compare(["TRIAEVUM_SPIRV_CACHE hits=1"] * 2, [])

    def test_pipeline_stall_without_shutdown(self):
        stall = "TRIAEVUM_PIPELINE_STALL frame=28 fragment=ff shader_ms=3.123 pipeline_ms=1270.005"
        report = compare([stall], ["TRIAEVUM_PIPELINE_WAITS over1000=0 ready=2 save_failed=0",
                                   "TRIAEVUM_SHADER_REUSE memory_hits=12",
                                   "TRIAEVUM_HYBRID_PREPARATION max_complete_ms=7.011"])
        self.assertEqual(report["first"]["sampled_stalls"],
                         [{"frame": "28", "shader_ms": "3.123", "pipeline_ms": "1270.005"}])
        self.assertNotIn("PIPELINE_WAITS", report["first"])
        self.assertEqual(report["second"]["PIPELINE_WAITS"]["over1000"], "0")
        self.assertEqual(report["second"]["SHADER_REUSE"]["memory_hits"], "12")
        self.assertEqual(report["second"]["HYBRID_PREPARATION"]["max_complete_ms"], "7.011")

    def test_pipeline_only(self):
        report = compare(['TRIAEVUM_NRI_PIPELINE_CACHE {"initial_cache_bytes":12}'],
                         ["TRIAEVUM_NRI_PIPELINE_CACHE_STORE result=failed error=/private/data"])
        self.assertEqual(report["first"]["NRI_PIPELINE_CACHE"]["initial_cache_bytes"], 12)
        self.assertEqual(report["second"]["NRI_PIPELINE_CACHE_STORE"], {"result": "failed"})

    def test_replay_and_partial_checkpoint_logs(self):
        first = ["TRIAEVUM_PIPELINE_REPLAY prior=8 missing=8",
                 "TRIAEVUM_PIPELINE_REPLAY local=8 local_vertices=7 path=/private",
                 "TRIAEVUM_PIPELINE_CHECKPOINT observed=1 saved=0",
                 "TRIAEVUM_PIPELINE_CHECKPOINT observed=2 saved=1",
                 "TRIAEVUM_PIPELINE_CHECKPOINT observed=3 saved="]
        report = compare(first, ["TRIAEVUM_PIPELINE_REPLAY prior=9 missing=3"])
        self.assertEqual(report["first"]["replay"], {"prior": 8, "missing": 8, "local": 8, "local_vertices": 7})
        self.assertNotIn("local", report["second"]["replay"])
        self.assertEqual(report["first"]["checkpoint"], {"attempts": 2, "failures": 1,
                                                        "last_saved": True, "observed": 2})
        self.assertNotIn("/private", str(report))
        with self.assertRaises(ValueError):
            compare(first + first, first)
