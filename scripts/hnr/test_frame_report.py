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
    def test_hitches_without_shutdown_or_complete_pacing_window(self):
        result = report(*(f"TRIAEVUM_PRESENTATION_HITCH interval_ms={ms} presentation=1"
                          for ms in ("nan", "100.0", "101", "1000", "1100.5", "")))
        self.assertIn("logged_presentation_hitches 4 max_interval_ms 1100.5 over100_ms 3 over1000_ms 1", result)

    def test_separate_interpolation_modes_and_rates(self):
        result = report("TRIAEVUM_INTERPOLATION_BUDGET mode=latest_frame target_hz=60",
                        "TRIAEVUM_INTERPOLATION_BUDGET mode=interpolated target_hz=60",
                        "TRIAEVUM_INTERPOLATION_BUDGET mode=latest_frame target_hz=90",
                        "TRIAEVUM_INTERPOLATION_BUDGET mode=partial target_hz=")
        self.assertIn("interpolation_60hz_to_latest_frame 1", result)
        self.assertIn("interpolation_60hz_last_transition interpolated", result)
        self.assertIn("interpolation_90hz_last_transition latest_frame", result)
        self.assertNotIn("partial", result)

    def test_cumulative_copy_hits_and_helper_pressure(self):
        result = report("TRIAEVUM_COPY_REUSE frame=240 captures=10 derived=7 mapping_hits=2",
                        "TRIAEVUM_COPY_REUSE frame=480 captures=15 derived=8 mapping_hits=4 derived_images=6",
                        "TRIAEVUM_PIPELINE_REPLAY prior=4 missing=0 missing_vertices=3",
                        "TRIAEVUM_VISUAL_WORKERS helpers=2 batches=88 busy_batches=4 thermal_batches=14")
        self.assertIn("copy_reuse_captures 15", result)
        self.assertIn("copy_reuse_mapping_hits 4", result)
        self.assertIn("copy_reuse_derived_images 6", result)
        self.assertIn("pipeline_replay_missing_vertices 3", result)
        self.assertIn("visual_workers_thermal_batches 14", result)
        self.assertIn("visual_workers_busy_batches 4", result)

    def test_pass_windows(self):
        result = report("TRIAEVUM_PICA_PASS frame=240 reason=upload ends=7 reopens=2",
                        "TRIAEVUM_PICA_PASS frame=480 reason=upload ends=4 reopens=3",
                        "TRIAEVUM_PICA_PASS frame=480 reason=copy ends=1 reopens=2",
                        "TRIAEVUM_HNR frame=480 descriptor_sets_saved=9 descriptor_sets_rebound=3 "
                        "descriptor_sets_cross_pipeline=2",
                        "TRIAEVUM_MOBILE_DRAW frame=480 nri_mip_batches=1 nri_barriers_saved=6")
        for row in ("pica_upload_ends 11", "pica_upload_reopens 5", "descriptor_sets_rebound 3",
                    "descriptor_sets_saved 9", "descriptor_sets_cross_pipeline 2",
                    "nri_mip_batches 1", "nri_barriers_saved 6"):
            self.assertIn(row, result)
        self.assertNotIn("pica_copy", result)

    def test_panvk_cumulative_usage_and_no_timestamps(self):
        result = report("TRIAEVUM_PANVK descriptors=1 astc_push=1 timestamp_bits=0 timestamp_period_ns=0",
                        "TRIAEVUM_BCN_ASTC mode=available encoder=fp32",
                        "TRIAEVUM_BCN_ASTC mode=active descriptors=pool",
                        "TRIAEVUM_PANVK_DESCRIPTORS frame=240 peak_sets_per_slot=9 capacity_total=128 astc_mips=10",
                        "TRIAEVUM_PANVK_DESCRIPTORS frame=480 peak_sets_per_slot=10 capacity_total=64 "
                        "astc_mips=12 rgba_bytes=4096 astc_bytes=1024 sampler_hits=7 sampler_created=2",
                        "TRIAEVUM_PANVK_DESCRIPTORS frame=500 peak_sets_per_slot=",
                        "TRIAEVUM_PANVK timestamp_bits=99")
        for row in ("panvk_timestamp_bits 0", "panvk_astc_push 1", "panvk_descriptors 1", "astc_encoder fp32",
                    "astc_descriptors pool", "panvk_peak_sets_per_slot 10", "panvk_capacity_total 64",
                    "panvk_astc_mips 12", "panvk_rgba_bytes 4096", "panvk_astc_bytes 1024",
                    "panvk_sampler_hits 7", "panvk_sampler_created 2"):
            self.assertIn(row, result)
        self.assertNotIn("median_p95_ms", result)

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

    def test_pacer_windows_do_not_mix_caps_or_add_process_peaks(self):
        row = ("TRIAEVUM_PACING target_ms=16.67 submit_p95_ms=18 submit_p99_ms=21 submit_max_ms=31 "
               "within_2ms=100/120 window_spin_ms=8.125 window_sleep_ms=900 short_spins=40 peak_rss_kib=456")
        result = report(row, row.replace("456", "555"), row.replace("16.67", "33.33"),
                        "TRIAEVUM_PRESENTATION_HITCH interval_ms=700.2 presentation=880",
                        "TRIAEVUM_PRESENTATION_HITCH interval_ms=nan")
        self.assertIn("cadence target_ms 16.67 within_2ms 200 samples 240", result)
        self.assertIn("pacer_wait target_ms 16.67 windows 2 spin_ms 16.25 sleep_ms 1800.0 short_spins 80", result)
        self.assertIn("pacer_wait target_ms 33.33 windows 1 spin_ms 8.125", result)
        self.assertIn("process_peak_rss_kib 555", result)
        self.assertIn("logged_presentation_hitches 1 max_interval_ms 700.2", result)
        partial = report(row.split("short_spins")[0])
        self.assertIn("submit_intervals", partial)
        self.assertNotIn("pacer_wait", partial)
        self.assertNotIn("peak_rss", partial)
