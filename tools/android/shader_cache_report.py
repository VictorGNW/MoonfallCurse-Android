"""Compare shader reuse in two Android native-stderr logs, one run per file."""
import argparse
import json
from pathlib import Path
import re

PREFIXES = ("SPIRV_CACHE_CONFIG", "SPIRV_CACHE", "PASS_SHADER_CACHE", "SHADERC_AUDIT",
            "NRI_CACHE_LOAD", "NRI_PIPELINE_CACHE_STORE", "NRI_PIPELINE_CACHE", "SHADER_REUSE",
            "PIPELINE_WAITS", "HYBRID_PREPARATION", "FRAGMENT_LOOKAHEAD")
FIELDS = re.compile(r"(\w+)=([^\s]+)")
NUMBER = re.compile(r"[0-9]{1,20}(?:[.][0-9]{1,9})?")
INTEGER = re.compile(r"[0-9]{1,20}")
STORE_RESULTS = {"stored", "failed", "skipped", "deferred", "worker_unavailable"}


def record_flush(result, name, text):
    row = dict(FIELDS.findall(text.partition(" error=")[0]))
    if text.startswith("summary "):
        if "flush_summary" in result:
            raise ValueError("multiple flush summaries, supply one session per file")
        result["flush_summary"] = {k: int(row[k]) for k in ("flushes", "bytes", "failures", "skipped")
                                   if INTEGER.fullmatch(row.get(k, ""))}
        return
    status = row.get("result")
    if name == "NRI_PIPELINE_CACHE_SNAPSHOT":
        if status != "deferred_memory":
            return
    elif status not in STORE_RESULTS:
        return
    # A summary counts operations already logged. Keep the two sources separate.
    events = result.setdefault("flush_events", {})
    events[status] = events.get(status, 0) + 1
    for key in ("snapshot_ms", "store_ms", "bytes"):
        if NUMBER.fullmatch(row.get(key, "")):
            value = float(row[key]) if "." in row[key] else int(row[key])
            metric = "max_" + key if key != "bytes" else "max_" + status + "_bytes"
            events[metric] = max(events.get(metric, 0), value)


def session(lines, stalled_fragments=None):
    result = {}
    compiled = set()
    misses = 0
    stalls = []
    checkpoints = 0
    failed = 0
    replay = {}
    for line in lines:
        _, tag, body = line.partition("TRIAEVUM_")
        if not tag:
            continue
        name, _, text = body.partition(" ")
        if name == "FRAGMENT_ARTIFACT_MISS":
            misses += 1
        elif name == "SPIRV_COMPILED":
            row = dict(FIELDS.findall(text))
            if all(row.get(k) for k in ("stage", "source", "bytes")):
                compiled.add((row["stage"], row["source"], row["bytes"]))
        elif name == "PIPELINE_REPLAY":
            row = dict(FIELDS.findall(text))
            for key in ("prior", "missing", "missing_vertices", "local", "local_vertices"):
                if INTEGER.fullmatch(row.get(key, "")):
                    if key in replay:
                        raise ValueError("multiple replay sessions, supply one session per file")
                    replay[key] = int(row[key])
        elif name == "PIPELINE_CHECKPOINT":
            row = dict(FIELDS.findall(text))
            if row.get("saved") in ("0", "1") and INTEGER.fullmatch(row.get("observed", "")):
                checkpoints += 1
                failed += row["saved"] == "0"
                result["checkpoint"] = {"attempts": checkpoints, "failures": failed,
                                        "last_saved": row["saved"] == "1", "observed": int(row["observed"])}
        elif name == "PIPELINE_STALL":
            row = dict(FIELDS.findall(text))
            if all(NUMBER.fullmatch(row.get(k, ""))
                   for k in ("frame", "shader_ms", "pipeline_ms")):
                stalls.append({k: row[k] for k in ("frame", "shader_ms", "pipeline_ms")})
                fragment = row.get("fragment", "").lower()
                if (stalled_fragments is not None and re.fullmatch(r"[a-f0-9]{16}", fragment)
                        and int(fragment, 16)):
                    stalled_fragments.add(fragment)
        elif name in ("NRI_PIPELINE_CACHE_FLUSH", "NRI_PIPELINE_CACHE_SNAPSHOT"):
            record_flush(result, name, text)
        elif name in PREFIXES:
            if name in result:
                raise ValueError(f"multiple {name} records, supply one session per file")
            if name == "NRI_PIPELINE_CACHE":
                try:
                    raw = json.loads(text)
                except ValueError:
                    raw = None
                if not isinstance(raw, dict):
                    result["incomplete_pipeline_receipt"] = True
                    continue
                result[name] = {k: raw[k] for k in ("initial_cache_bytes", "created",
                                "creation_nanoseconds", "creation_failures")
                                if type(raw.get(k)) is int and raw[k] >= 0}
            else:
                # Exclude paths and free-form error messages.
                result[name] = {k: v for k, v in FIELDS.findall(text.partition(" error=")[0])
                                if NUMBER.fullmatch(v) or (k == "result" and v in STORE_RESULTS)}
    if replay:
        result["replay"] = replay
    if stalls:
        result["sampled_stalls"] = stalls
    if not result and not compiled and not misses:
        raise ValueError("no shader or pipeline diagnostics found")
    result["fragment_catalogue_miss_lines"] = misses
    result["sampled_compiled_sources"] = len(compiled)
    return result, compiled


def compare(first, second):
    first_stalls, second_stalls = set(), set()
    a, left = session(first, first_stalls)
    b, right = session(second, second_stalls)
    contracts = [run.get("SPIRV_CACHE_CONFIG", {}).get("contract") for run in (a, b)]
    same = None if any(c in (None, "0") for c in contracts) else contracts[0] == contracts[1]
    report = {"first": a, "second": b, "same_compiler_contract": same,
              "repeated_compile_samples": len(left & right)}
    if first_stalls and second_stalls:
        report["repeated_stall_fragment_samples"] = len(first_stalls & second_stalls)
    before, after = (run.get("PIPELINE_WAITS", {}) for run in (a, b))
    delta = {}
    for key in ("max_frame_wait_ms", "max_shader_ms", "max_pipeline_ms", "frames_over100", "frames_over1000"):
        if key in before and key in after:
            if key.endswith("_ms"):
                delta[key] = round(float(after[key]) - float(before[key]), 3)
            elif INTEGER.fullmatch(before[key]) and INTEGER.fullmatch(after[key]):
                delta[key] = int(after[key]) - int(before[key])
    if delta:
        report["wait_delta_second_minus_first"] = delta
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("first", type=Path)
    parser.add_argument("second", type=Path)
    args = parser.parse_args()
    try:
        with args.first.open(errors="replace") as a, args.second.open(errors="replace") as b:
            print(json.dumps(compare(a, b), indent=2))
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
