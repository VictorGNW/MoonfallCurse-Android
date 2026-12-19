"""Group Vulkan presentation samples without summing overlapping GPU intervals."""
import argparse
from collections import defaultdict
from math import ceil, isfinite
from pathlib import Path
from statistics import median

METRICS = ("gpu_ms", "native_ms", "visual_ms", "match_ms", "analysis_ms", "sample_ms",
           "native_draws", "visual_draws", "pica_ms", "transfer_ms", "capture_ms",
           "derive_ms", "scanout_ms", "overlay_ms")


COPY_COUNTS = tuple(f"{stage}_{field}" for stage in ("native", "visual")
                    for field in ("captures", "derived", "capture_hits", "derive_hits"))


def summarize(lines):
    groups = defaultdict(lambda: defaultdict(list))
    skipped = 0
    for line in lines:
        _, tag, body = line.partition("TRIAEVUM_FRAME_GEN ")
        if not tag:
            continue
        try:
            fields = dict(token.split("=", 1) for token in body.split() if "=" in token)
            key = fields["kind"], int(fields["native_replays"]), int(fields["repeated"])
            if key[0] not in {"none", "snapshot", "intermediate", "endpoint", "direct", "resync"} or key[1] < 0 or key[2] not in (0, 1):
                raise ValueError
            values = {name: float(fields[name]) for name in METRICS}
            # Older builds omit all eight fields. A partial set is a truncated record.
            if any(name in fields for name in COPY_COUNTS):
                counts = {name: int(fields[name]) for name in COPY_COUNTS}
                if any(not 0 <= count < 2**64 for count in counts.values()):
                    raise ValueError
                values.update(counts)
            if int(fields["dropped"]) or values["gpu_ms"] < 0 or not all(map(isfinite, values.values())):
                raise ValueError
        except (KeyError, ValueError, OverflowError):
            skipped += 1
            continue
        for name, value in values.items():
            if value >= 0:
                groups[key][name].append(value)
    return groups, skipped


def report(lines):
    groups, skipped = summarize(lines)
    print(f"groups={len(groups)} skipped={skipped}")
    for (kind, native, repeated), metrics in sorted(groups.items()):
        print(f"kind={kind} native_replays={native} repeated={repeated}")
        for name, samples in metrics.items():
            samples.sort()
            p95 = samples[ceil(len(samples) * 0.95) - 1]
            p99 = samples[ceil(len(samples) * 0.99) - 1]
            print(f"  {name:14} n={len(samples)} median={median(samples):.3f} p95={p95:.3f} p99={p99:.3f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    with parser.parse_args().log.open(errors="replace") as stream:
        report(stream)
