#!/usr/bin/env python3
"""Validate the schema and independently recompute native benchmark summaries."""

import csv
import math
import statistics
import sys
from collections import defaultdict
from pathlib import Path

HEADER = [
    "record_type", "workload", "size", "grains_or_expected_nuclei",
    "seed", "run_index", "nucleation_rate", "minimum_velocity",
    "maximum_velocity", "metric", "value", "minimum", "maximum", "mad",
]
METRICS = {"step_total_ms", "steps_per_second", "render_ms", "coverage", "nucleus_count"}


def close(actual, expected):
    return math.isclose(actual, expected, rel_tol=1e-5, abs_tol=1e-6)


def main(path):
    metadata = {}
    raw = defaultdict(list)
    summaries = {}
    header_seen = False

    with Path(path).open(newline="", encoding="utf-8-sig") as stream:
        for line_number, row in enumerate(csv.reader(stream), 1):
            if not row:
                continue
            if row[0] == "metadata":
                if len(row) != 3:
                    raise ValueError(f"line {line_number}: metadata row must have 3 columns")
                metadata[row[1]] = row[2]
                continue
            if row[0] == "record_type":
                if header_seen or row != HEADER:
                    raise ValueError(f"line {line_number}: unexpected or duplicate CSV header")
                header_seen = True
                continue
            if not header_seen:
                raise ValueError(f"line {line_number}: data appeared before header")
            if len(row) != len(HEADER):
                raise ValueError(f"line {line_number}: expected 14 columns, got {len(row)}")

            kind, workload, size, count, seed, run_index = row[:6]
            metric, value = row[9], float(row[10])
            key = (workload, int(size), int(count), int(seed), metric)
            if metric not in METRICS:
                raise ValueError(f"line {line_number}: unknown metric {metric}")
            if kind == "run":
                if row[11:] != ["", "", ""]:
                    raise ValueError(f"line {line_number}: raw row has summary fields")
                raw[key].append((int(run_index), value))
            elif kind == "summary":
                if run_index:
                    raise ValueError(f"line {line_number}: summary run_index must be blank")
                summaries[key] = (value, float(row[11]), float(row[12]), float(row[13]))
            else:
                raise ValueError(f"line {line_number}: unknown record type {kind}")

    required_metadata = {
        "schema_version", "compiler", "cpp_standard", "hardware_threads",
        "os", "architecture", "build_configuration", "source_revision",
        "seed", "warmup_runs", "measured_runs", "steps_per_run", "delta_time",
    }
    missing = required_metadata - metadata.keys()
    if missing:
        raise ValueError(f"missing metadata: {', '.join(sorted(missing))}")
    if metadata["schema_version"] != "2":
        raise ValueError("schema_version must be 2")

    workload_keys = {(k[0], k[1], k[2], k[3]) for k in raw}
    if len(workload_keys) != 18:
        raise ValueError(f"expected 18 workloads, found {len(workload_keys)}")

    for key, samples in raw.items():
        samples.sort()
        if [index for index, _ in samples] != list(range(7)):
            raise ValueError(f"{key}: expected raw run indices 0..6")
        values = [value for _, value in samples]
        if key not in summaries:
            raise ValueError(f"{key}: missing summary row")
        reported = summaries.pop(key)
        median = statistics.median(values)
        mad = statistics.median(abs(value - median) for value in values)
        expected = (median, min(values), max(values), mad)
        if not all(close(a, b) for a, b in zip(reported, expected)):
            raise ValueError(f"{key}: summary does not match raw observations")

    if summaries:
        raise ValueError(f"{len(summaries)} summary rows have no raw observations")
    expected_groups = 18 * len(METRICS)
    if len(raw) != expected_groups:
        raise ValueError(f"expected {expected_groups} raw metric groups, found {len(raw)}")

    print(f"PASS: {len(workload_keys)} workloads, {len(raw)} metric groups, "
          f"{len(raw) * 7} raw rows and {expected_groups} verified summaries.")
    print(f"Source revision: {metadata['source_revision']}")
    print(f"CPU model: {metadata.get('cpu_model', 'not reported')}")
    print(f"Machine: {metadata.get('machine_name', 'not reported')}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python ValidateNativeBenchmarkCsv.py <benchmark.csv>")
    try:
        main(sys.argv[1])
    except (OSError, ValueError, KeyError) as error:
        raise SystemExit(f"FAIL: {error}")
