import unittest

from frame_gen_report import METRICS, summarize


class FrameGenReportTest(unittest.TestCase):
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
