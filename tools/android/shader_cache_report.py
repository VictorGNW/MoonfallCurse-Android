"""Compare shader reuse in two Android native-stderr logs, one run per file."""
import argparse
import json
from pathlib import Path
import re

PREFIXES = ("SPIRV_CACHE_CONFIG", "SPIRV_CACHE", "PASS_SHADER_CACHE", "SHADERC_AUDIT",
            "NRI_CACHE_LOAD", "NRI_PIPELINE_CACHE_STORE", "NRI_PIPELINE_CACHE", "SHADER_REUSE",
            "PIPELINE_WAITS", "HYBRID_PREPARATION")
FIELDS = re.compile(r"(\w+)=([^\s]+)")


def session(lines):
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
            for key in ("prior", "missing", "local", "local_vertices"):
                if re.fullmatch(r"[0-9]+", row.get(key, "")):
                    if key in replay:
                        raise ValueError("multiple replay sessions, supply one session per file")
                    replay[key] = int(row[key])
        elif name == "PIPELINE_CHECKPOINT":
            row = dict(FIELDS.findall(text))
            if row.get("saved") in ("0", "1") and row.get("observed", "").isdigit():
                checkpoints += 1
                failed += row["saved"] == "0"
                result["checkpoint"] = {"attempts": checkpoints, "failures": failed,
                                        "last_saved": row["saved"] == "1", "observed": int(row["observed"])}
        elif name == "PIPELINE_STALL":
            row = dict(FIELDS.findall(text))
            if all(re.fullmatch(r"[0-9]+(?:[.][0-9]+)?", row.get(k, ""))
                   for k in ("frame", "shader_ms", "pipeline_ms")):
                stalls.append({k: row[k] for k in ("frame", "shader_ms", "pipeline_ms")})
        elif name in PREFIXES:
            if name in result:
                raise ValueError(f"multiple {name} records, supply one session per file")
            if name == "NRI_PIPELINE_CACHE":
                raw = json.loads(text)
                result[name] = {k: raw[k] for k in ("initial_cache_bytes", "created",
                                "creation_nanoseconds", "creation_failures") if k in raw}
            else:
                # Exclude paths and free-form error messages.
                result[name] = {k: v for k, v in FIELDS.findall(text)
                                if re.fullmatch(r"[0-9.]+", v) or k == "result"}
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
    a, left = session(first)
    b, right = session(second)
    contracts = [run.get("SPIRV_CACHE_CONFIG", {}).get("contract") for run in (a, b)]
    same = None if any(c in (None, "0") for c in contracts) else contracts[0] == contracts[1]
    return {"first": a, "second": b, "same_compiler_contract": same,
            "repeated_compile_samples": len(left & right)}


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
