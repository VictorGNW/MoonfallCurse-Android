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

    def test_periodic_flush_events_separate_from_summary(self):
        log = ["TRIAEVUM_NRI_PIPELINE_CACHE_FLUSH result=stored bytes=15 created=1 snapshot_ms=0.9 store_ms=5.2",
               "TRIAEVUM_NRI_PIPELINE_CACHE_FLUSH result=stored bytes=25 created=2 snapshot_ms=1.3 store_ms=3.1",
               "TRIAEVUM_NRI_PIPELINE_CACHE_SNAPSHOT result=deferred_memory bytes=55",
               "TRIAEVUM_NRI_PIPELINE_CACHE_FLUSH result=failed created=3 error=/private store_ms=90",
               "TRIAEVUM_NRI_PIPELINE_CACHE_FLUSH summary flushes=2 bytes=40 failures=1 skipped=1"]
        report = compare(log, ["TRIAEVUM_NRI_PIPELINE_CACHE_FLUSH result=worker_unavailable"])
        self.assertEqual(report["first"]["flush_events"], {
            "stored": 2, "failed": 1, "deferred_memory": 1, "max_stored_bytes": 25,
            "max_deferred_memory_bytes": 55, "max_snapshot_ms": 1.3, "max_store_ms": 5.2})
        self.assertEqual(report["first"]["flush_summary"]["bytes"], 40)
        self.assertEqual(report["second"]["flush_events"], {"worker_unavailable": 1})
        self.assertNotIn("flush_summary", report["second"])
        with self.assertRaises(ValueError):
            compare(log + log, log)

    def test_compare_stall_samples_and_only_shared_wait_counters(self):
        stall = "TRIAEVUM_PIPELINE_STALL frame=3 fragment=0000000000000abc shader_ms=4 pipeline_ms=300"
        log = [stall, stall, stall.replace("abc", "000"), stall.replace("abc", "ab")]
        report = compare(log + ["TRIAEVUM_PIPELINE_WAITS max_frame_wait_ms=1101.2 frames_over1000=1 over16=5"],
                         log + ["TRIAEVUM_PIPELINE_WAITS max_frame_wait_ms=11.3 frames_over1000=0 max_shader_ms=2",
                                "TRIAEVUM_FRAGMENT_LOOKAHEAD started=8 used=3 ready_on_draw=2"])
        self.assertEqual(report["repeated_stall_fragment_samples"], 1)
        self.assertNotIn("0000000000000abc", str(report))
        self.assertEqual(report["wait_delta_second_minus_first"],
                         {"max_frame_wait_ms": -1089.9, "frames_over1000": -1})
        self.assertEqual(report["second"]["FRAGMENT_LOOKAHEAD"]["ready_on_draw"], "2")
        partial = compare(log, ["TRIAEVUM_PIPELINE_WAITS frames_over1000=1"])
        self.assertNotIn("wait_delta_second_minus_first", partial)
        self.assertNotIn("repeated_stall_fragment_samples", partial)

    def test_truncated_shutdown_and_private_values(self):
        report = compare(['TRIAEVUM_NRI_PIPELINE_CACHE {"created":',
                          'TRIAEVUM_NRI_PIPELINE_CACHE_STORE result=/private error=oops path=/private'],
                         ['TRIAEVUM_NRI_PIPELINE_CACHE {"created":4,"creation_failures":"/private"}'])
        self.assertTrue(report["first"]["incomplete_pipeline_receipt"])
        self.assertEqual(report["second"]["NRI_PIPELINE_CACHE"], {"created": 4})
        self.assertNotIn("/private", str(report))

    def test_replay_and_partial_checkpoint_logs(self):
        first = ["TRIAEVUM_PIPELINE_REPLAY prior=8 missing=8",
                 "TRIAEVUM_PIPELINE_REPLAY local=8 local_vertices=7 path=/private",
                 "TRIAEVUM_PIPELINE_CHECKPOINT observed=1 saved=0",
                 "TRIAEVUM_PIPELINE_CHECKPOINT observed=2 saved=1",
                 "TRIAEVUM_PIPELINE_CHECKPOINT observed=3 saved="]
        report = compare(first, ["TRIAEVUM_PIPELINE_REPLAY prior=9 missing=0 missing_vertices=3"])
        self.assertEqual(report["first"]["replay"], {"prior": 8, "missing": 8, "local": 8, "local_vertices": 7})
        self.assertEqual(report["second"]["replay"], {"prior": 9, "missing": 0, "missing_vertices": 3})
        self.assertEqual(report["first"]["checkpoint"], {"attempts": 2, "failures": 1,
                                                        "last_saved": True, "observed": 2})
        self.assertNotIn("/private", str(report))
        with self.assertRaises(ValueError):
            compare(first + first, first)
