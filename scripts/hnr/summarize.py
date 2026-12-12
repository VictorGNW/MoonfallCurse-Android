"""Summarize sampled HNR sequences in native-stderr.log. No device identifiers."""
import argparse
from collections import Counter
from pathlib import Path

TAG = "TRIAEVUM_HNR_SHADOW "
FIELDS = ("seq ns kind complete host resets identified expected draws mismatches "
          "opaque candidates first_pc first_pipeline fills transfers materialize present order").split()
HEX = {"first_pc", "first_pipeline", "order"}


def summarize(path):
    totals, kinds, first = Counter(), Counter(), Counter()
    errors = 0
    with path.open(errors="replace") as log:
        for line_no, line in enumerate(log, 1):
            _, tag, data = line.partition(TAG)
            if not tag:
                continue
            try:
                parts = data.split()
                values = dict(item.split("=", 1) for item in parts)
                if len(parts) != len(values):
                    raise ValueError("duplicate field")
                row = {k: int(values[k], 16 if k in HEX else 10) for k in FIELDS}
                if min(row.values()) < 0 or not (
                    row["candidates"] <= row["opaque"] <= row["draws"]
                    and row["identified"] <= row["draws"]
                    and row["materialize"] <= row["transfers"]
                ):
                    raise ValueError("invalid counters")
            except (KeyError, ValueError):
                print(f"Malformed HNR record at line {line_no}")
                errors += 1
                continue
            if row["complete"] != 1 or row["draws"] != row["expected"] or row["mismatches"]:
                print(f"Failed sequence at line {line_no}, seq={row['seq']} ns={row['ns']}")
                errors += 1
                continue
            kinds[row["kind"]] += 1
            for k in ("draws", "identified", "opaque", "candidates", "fills",
                      "transfers", "materialize", "present"):
                totals[k] += row[k]
            if row["candidates"]:
                first[row["first_pc"], row["first_pipeline"]] += 1
    print(f"Valid sampled sequences={sum(kinds.values())} errors={errors} kinds={dict(kinds)}")
    print(" ".join(f"{k}={v}" for k, v in totals.items()))
    for (pc, pipeline), count in first.most_common(10):
        print(f"First candidate in {count} samples: pc={pc:08x} pipeline={pipeline:016x}")
    return 1 if errors else (0 if kinds else 2)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    raise SystemExit(summarize(parser.parse_args().log))
