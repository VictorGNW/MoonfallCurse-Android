"""Summarize one native-stderr.log without mixing counters and timestamps."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median


def summarize(lines):
    passes = defaultdict(list)
    counters = Counter()
    slow = []
    for line in lines:
        if not line.startswith("TRIAEVUM_"):
            continue
        tag, *tokens = line.split()
        fields = dict(token.split("=", 1) for token in tokens if "=" in token)
        try:
            if tag == "TRIAEVUM_GPU_PASS" and fields["window"] == "240":
                row = (int(fields["samples"]), *(float(fields[k + "_ms"]) for k in ("p50", "p95", "p99")))
                if row[0] > 0:
                    passes[fields["pass"]].append(row)
            elif tag in ("TRIAEVUM_MOBILE_DRAW", "TRIAEVUM_HNR") and "frame" in fields:
                for key in ("scene_materials", "general_world", "general_projected_shadows",
                            "geometry_binds_saved", "pool_binds_saved", "block_pixels", "split_mips"):
                    if key in fields:
                        counters[key] += int(fields[key])
            elif tag == "TRIAEVUM_PICA_PIPELINE_SLOW":
                slow.append(float(fields["ms"]))
        except (KeyError, ValueError):
            continue  # The final log line can be incomplete during adb pull.
    if not passes:
        raise ValueError("No complete GPU windows")
    print("pass windows samples median_p50_ms median_p95_ms median_p99_ms")
    for name, rows in sorted(passes.items()):
        samples, *quantiles = zip(*rows)
        print(name, len(rows), sum(samples), *(f"{median(q):.3f}" for q in quantiles))
    for key, count in sorted(counters.items()):
        print(key, count)
    if slow:
        print("logged_slow_pipelines", len(slow), "max_ms", max(slow))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(encoding="utf-8", errors="replace") as stream:
        summarize(stream)
