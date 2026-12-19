import unittest

from frame_gen_report import COPY_COUNTS, METRICS, summarize


class FrameGenReportTest(unittest.TestCase):
    def test_copy_scopes_are_separate_and_absent_in_old_reports(self):
        row = ("TRIAEVUM_FRAME_GEN kind=endpoint native_replays=2 repeated=1 dropped=0 "
               + " ".join(f"{key}=1" for key in METRICS))
        extended = row + " " + " ".join(f"{key}={i}" for i, key in enumerate(COPY_COUNTS))
        groups, skipped = summarize([row, extended, row + " native_captures=1",
                                     extended.replace("visual_derived=5", "visual_derived=-1"),
                                     extended.replace("repeated=1", "repeated=9")])
        self.assertEqual(skipped, 3)
        samples = groups["endpoint", 2, 1]
        self.assertEqual(samples["gpu_ms"], [1, 1])
        self.assertEqual(samples["native_captures"], [0])
        self.assertEqual(samples["visual_captures"], [4])
        self.assertEqual(samples["visual_derive_hits"], [7])

    def test_separates_mixed_frames_and_filters_incomplete_samples(self):
        row = ("TRIAEVUM_FRAME_GEN kind=intermediate native_replays=1 repeated=0 dropped=0 "
               + " ".join(f"{key}=1" for key in METRICS))
        groups, skipped = summarize([
            "TRIAEVUM_GPU_PASS unrelated", row, row.replace("native_replays=1", "native_replays=0"),
            row.replace("repeated=0", "repeated=1"), row.replace("dropped=0", "dropped=1"),
            row.replace("gpu_ms=1", "gpu_ms=nan"), row.split("overlay_ms")[0],
            row.replace("intermediate", "snapshot").replace("visual_ms=1", "visual_ms=-1"),
        ])
        self.assertEqual(skipped, 3)
        self.assertEqual(len(groups), 4)
        self.assertNotIn("visual_ms", groups["snapshot", 1, 0])
        self.assertEqual(groups["intermediate", 1, 0]["gpu_ms"], [1.0])
