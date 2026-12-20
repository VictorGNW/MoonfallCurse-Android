"""Summarize one native-stderr.log without mixing counters and timestamps."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
from statistics import median
from math import isfinite


def summarize(lines):
    passes = defaultdict(list)
    counters = Counter()
    slow = []
    stalls = []
    pacing = defaultdict(list)
    waits = defaultdict(list)
    cadence = defaultdict(Counter)
    hitches = []
    flags = {}
    # GPU percentiles, submission intervals and blocking CPU waits describe
    # different intervals. Never combine or double-count those samples.
    for line in lines:
        _, tag, body = line.partition("TRIAEVUM_")
        if not tag:
            continue
        tag, *tokens = (tag + body).split()
        fields = dict(token.split("=", 1) for token in tokens if "=" in token)
        try:
            if tag == "TRIAEVUM_GPU_PASS" and fields["window"] == "240":
                row = (int(fields["samples"]), *(float(fields[k + "_ms"]) for k in ("p50", "p95", "p99")))
                if row[0] > 0 and all(isfinite(q) and q >= 0 for q in row[1:]):
                    passes[fields["pass"]].append(row)
            elif tag == "TRIAEVUM_PICA_PASS":
                reason = fields["reason"]
                ends, reopens = int(fields["ends"]), int(fields["reopens"])
                if reason in ("upload", "copy", "attachment", "shadow", "display", "frame", "other") and 0 <= reopens <= ends:
                    counters[f"pica_{reason}_ends"] += ends
                    counters[f"pica_{reason}_reopens"] += reopens
            elif tag in ("TRIAEVUM_MOBILE_DRAW", "TRIAEVUM_HNR") and "frame" in fields:
                for key in ("scene_materials", "general_world", "general_projected_shadows",
                            "geometry_binds_saved", "pool_binds_saved", "block_pixels", "split_mips", "batched_mips",
                            "descriptor_sets_saved", "descriptor_sets_rebound", "descriptor_sets_cross_pipeline",
                            "nri_mip_batches", "nri_barriers_saved",
                            "direct_materials", "draws", "native_geometry", "complex_materials",
                            "color_mips", "shadow_barriers", "shadow_reused", "vk_fallback_sets"):
                    if key in fields:
                        counters[key] += int(fields[key])
            elif tag == "TRIAEVUM_PICA_PIPELINE_SLOW":
                value = float(fields["ms"])
                if isfinite(value) and value >= 0:
                    slow.append(value)
            elif tag == "TRIAEVUM_PIPELINE_STALL":
                frame = int(fields["frame"])
                shader, pipeline = float(fields["shader_ms"]), float(fields["pipeline_ms"])
                if frame >= 0 and all(isfinite(x) and x >= 0 for x in (shader, pipeline)):
                    stalls.append((shader + pipeline, frame, shader, pipeline))
            elif tag == "TRIAEVUM_INTERPOLATION_BUDGET":
                mode = fields["mode"]
                target = int(fields["target_hz"])
                if mode in ("interpolated", "latest_frame") and target in (60, 90):
                    counters[f"interpolation_{target}hz_to_{mode}"] += 1
                    flags[f"interpolation_{target}hz_last_transition"] = mode
            elif tag == "TRIAEVUM_PRESENTATION_HITCH":
                interval = float(fields["interval_ms"])
                if isfinite(interval) and interval > 0:
                    hitches.append(interval)
            elif tag == "TRIAEVUM_PACING":
                target, p95, p99, peak = (float(fields[k]) for k in
                                          ("target_ms", "submit_p95_ms", "submit_p99_ms", "submit_max_ms"))
                if not all(isfinite(x) and x >= 0 for x in (target, p95, p99, peak)):
                    continue
                pacing[target].append((p95, p99, peak))
                if fields.get("peak_rss_kib", "").isdigit():
                    rss = int(fields["peak_rss_kib"])
                    if rss > 0:
                        flags["process_peak_rss_kib"] = max(flags.get("process_peak_rss_kib", 0), rss)
                near, _, count = fields.get("within_2ms", "").partition("/")
                if near.isdigit() and count.isdigit() and 0 <= int(near) <= int(count) and int(count):
                    cadence[target]["near"] += int(near)
                    cadence[target]["samples"] += int(count)
                if "window_spin_ms" in fields and "window_sleep_ms" in fields:
                    spin, sleep = float(fields["window_spin_ms"]), float(fields["window_sleep_ms"])
                    shortened = int(fields["short_spins"])
                    if all(isfinite(x) and x >= 0 for x in (spin, sleep)) and shortened >= 0:
                        waits[target].append((spin, sleep, shortened))
            elif tag == "TRIAEVUM_COPY_REUSE" and fields.get("frame", "").isdigit():
                # Session totals printed every 240 frames, never per-window values.
                for key in ("captures", "derived", "shared_derived", "mapping_hits", "transfer_captures",
                            "compute_captures", "batched_boundaries", "derived_images"):
                    if fields.get(key, "").isdigit():
                        flags["copy_reuse_" + key] = int(fields[key])
            elif tag == "TRIAEVUM_RESOURCE_PRESSURE" and fields.get("frame", "").isdigit():
                if fields.get("thermal_limited") in ("0", "1"):
                    limited = int(fields["thermal_limited"])
                    counters["thermal_limit_events"] += limited
                    flags["thermal_limited_last"] = limited
                if fields.get("trim") == "1":
                    counters["android_memory_trims"] += 1
            elif tag == "TRIAEVUM_PANVK":
                for key in ("descriptors", "astc_push"):
                    if fields.get(key) in ("0", "1"):
                        flags["panvk_" + key] = int(fields[key])
                if fields.get("timestamp_bits", "").isdigit() and int(fields["timestamp_bits"]) <= 64:
                    flags["panvk_timestamp_bits"] = int(fields["timestamp_bits"])
            elif tag == "TRIAEVUM_PANVK_DESCRIPTORS" and fields.get("frame", "").isdigit():
                # Cumulative session figures and current capacity, never window deltas.
                for key in ("peak_sets_per_slot", "capacity_total", "astc_mips", "rgba_bytes", "astc_bytes",
                            "sampler_hits", "sampler_created"):
                    if fields.get(key, "").isdigit():
                        flags["panvk_" + key] = int(fields[key])
            elif tag == "TRIAEVUM_BCN_ASTC":
                if fields.get("mode") in ("available", "active", "disabled", "unsupported"):
                    flags["astc_mode"] = fields["mode"]
                if fields.get("encoder") in ("none", "fp16", "fp32"):
                    flags["astc_encoder"] = fields["encoder"]
                if fields.get("descriptors") in ("push", "pool"):
                    flags["astc_descriptors"] = fields["descriptors"]
                if fields.get("result") == "recorded":
                    flags["astc_upload_recorded"] = 1
                if fields.get("fallback") in ("upload", "pipeline"):
                    flags["astc_fallback"] = fields["fallback"]
            elif tag in ("TRIAEVUM_PIPELINE_REPLAY", "TRIAEVUM_PIPELINE_WAITS",
                         "TRIAEVUM_VISUAL_POOL", "TRIAEVUM_VISUAL_WORKERS", "TRIAEVUM_UMA"):
                for key in ("prior", "missing", "missing_vertices", "local", "local_vertices",
                            "batches", "busy_batches", "thermal_batches", "caller_only_batches",
                            "requested", "ready", "failed", "deferred",
                            "expired", "invalid", "frames_over100", "frames_over1000", "save_failed",
                            "helpers", "helper_draws", "caller_draws", "arena_reclaimed_bytes",
                            "texture_upload_capacity", "vertex_capacity", "uniform_capacity"):
                    if fields.get(key, "").isdigit():
                        flags[tag[9:].lower() + "_" + key] = int(fields[key])
            elif tag == "TRIAEVUM_PIPELINE_CHECKPOINT" and fields.get("saved") in ("0", "1"):
                counters["checkpoint_attempts"] += 1
                counters["checkpoint_failures"] += fields["saved"] == "0"
        except (KeyError, ValueError):
            continue  # The final log line can be incomplete during adb pull.
    if not (passes or counters or flags or pacing or stalls or slow or hitches):
        raise ValueError("No complete rendering records")
    if passes:
        print("pass windows samples median_p50_ms median_p95_ms median_p99_ms")
    for name, rows in sorted(passes.items()):
        samples, *quantiles = zip(*rows)
        print(name, len(rows), sum(samples), *(f"{median(q):.3f}" for q in quantiles))
    for key, count in sorted(counters.items()):
        print(key, count)
    for key, value in sorted(flags.items()):
        print(key, value)
    for target, rows in sorted(pacing.items()):
        p95, p99, peak = zip(*rows)
        print("submit_intervals target_ms", target, "windows", len(rows),
              "median_p95_ms", median(p95), "median_p99_ms", median(p99), "max_ms", max(peak))
        if target in cadence:
            print("cadence target_ms", target, "within_2ms", cadence[target]["near"],
                  "samples", cadence[target]["samples"])
        if target in waits:
            spin, sleep, shortened = zip(*waits[target])
            print("pacer_wait target_ms", target, "windows", len(spin),
                  "spin_ms", round(sum(spin), 3), "sleep_ms", round(sum(sleep), 3),
                  "short_spins", sum(shortened))
    if hitches:
        # Android rate-limits these lines. Counts here are lower bounds.
        print("logged_presentation_hitches", len(hitches), "max_interval_ms", max(hitches),
              "over100_ms", sum(ms > 100 for ms in hitches), "over1000_ms", sum(ms > 1000 for ms in hitches))
    if stalls:
        total, frame, shader, pipeline = max(stalls)
        print("sampled_stalls", len(stalls), "worst_frame", frame, "shader_ms", shader,
              "pipeline_ms", pipeline, "wait_ms", round(total, 3))
    if slow:
        print("logged_slow_pipelines", len(slow), "max_ms", max(slow))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(encoding="utf-8", errors="replace") as stream:
        summarize(stream)
