import io
import unittest
from contextlib import redirect_stdout

from frame_report import summarize


def report(*lines):
    output = io.StringIO()
    with redirect_stdout(output):
        summarize(lines)
    return output.getvalue()


class MobileReportTests(unittest.TestCase):
    def test_resource_pressure(self):
        result = report("TRIAEVUM_RESOURCE_PRESSURE frame=5 thermal_limited=1",
                        "TRIAEVUM_RESOURCE_PRESSURE frame=10 trim=1",
                        "TRIAEVUM_RESOURCE_PRESSURE frame=20 thermal_limited=0",
                        "TRIAEVUM_RESOURCE_PRESSURE frame= trim=1",
                        "TRIAEVUM_PIPELINE_REPLAY local=5 local_vertices=2")
        self.assertIn("android_memory_trims 1", result)
        self.assertIn("thermal_limit_events 1", result)
        self.assertIn("thermal_limited_last 0", result)
        self.assertIn("pipeline_replay_local_vertices 2", result)

    def test_partial_session_and_failed_checkpoint(self):
        result = report("adb: TRIAEVUM_PIPELINE_REPLAY prior=8 missing=6",
                        "TRIAEVUM_PIPELINE_REPLAY local=5",
                        "TRIAEVUM_PIPELINE_CHECKPOINT observed=1 saved=0",
                        "TRIAEVUM_PIPELINE_CHECKPOINT observed=2 saved=1",
                        "TRIAEVUM_PIPELINE_STALL frame=6264 shader_ms=11.919 pipeline_ms=1119.295",
                        "TRIAEVUM_PIPELINE_STALL frame=6265 shader_ms=8 pipeline_ms=",
                        "TRIAEVUM_BCN_ASTC mode=available path=/private")
        self.assertIn("pipeline_replay_local 5", result)
        self.assertIn("sampled_stalls 1 worst_frame 6264", result)
        self.assertIn("wait_ms 1131.214", result)
        self.assertIn("checkpoint_failures 1", result)
        self.assertNotIn("astc_upload_recorded", result)
        self.assertNotIn("/private", result)

    def test_windowed_counters_and_cumulative_values(self):
        result = report("TRIAEVUM_GPU_PASS pass=frame window=240 samples=240 p50_ms=10 p95_ms=19 p99_ms=22",
                        "TRIAEVUM_HNR frame=240 draws=16 native_geometry=12 direct_materials=10",
                        "TRIAEVUM_HNR frame=480 draws=15 native_geometry=10 direct_materials=9",
                        "TRIAEVUM_UMA frame=240 arena_reclaimed_bytes=123",
                        "TRIAEVUM_UMA frame=480 arena_reclaimed_bytes=125",
                        "TRIAEVUM_BCN_ASTC result=recorded size=128x128 mips=4",
                        "TRIAEVUM_PACING target_ms=16.67 submit_p95_ms=18 submit_p99_ms=21 submit_max_ms=456")
        for row in ("frame 1 240 10.000 19.000 22.000", "draws 31", "direct_materials 19",
                    "uma_arena_reclaimed_bytes 125", "astc_upload_recorded 1", "max_ms 456.0"):
            self.assertIn(row, result)

    def test_missing_values_are_not_zero(self):
        with self.assertRaises(ValueError):
            report("TRIAEVUM_PIPELINE_STALL frame=2 shader_ms=nan pipeline_ms=2")
