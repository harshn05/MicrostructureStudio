#!/usr/bin/env python3
"""Validate paired Phase 2C.1 raw profiling CSV files."""
import csv
import math
import statistics
import sys
from collections import defaultdict
from pathlib import Path

EXPECTED_SCHEMA = "2C1-raw-v1"
EXPECTED_RUNS = 7
EXPECTED_WORKLOADS = {
    (kind, size, count)
    for kind, sizes, counts in (
        ("injected", (256, 512, 1024), (16, 64, 256)),
        ("stochastic", (256, 512, 1024), (4, 16, 64)),
    )
    for size in sizes
    for count in counts
}
NUMERIC_FIELDS = (
    "hardware_threads", "seed", "warmup_runs", "measured_runs",
    "steps_per_sample", "render_iterations_per_sample", "size",
    "grains_or_target_nuclei", "run_index", "nucleation_ms", "growth_ms",
    "external_step_ms", "render_ms", "external_render_ms",
    "bounding_box_pixels", "row_scan_pixels", "annulus_pixels",
    "ownership_updates", "grains_visited", "grains_skipped_before_birth",
    "nonempty_bounding_boxes", "rows_visited", "rows_rejected_vertical",
    "rows_with_candidate_spans", "arrival_evaluations",
    "ownership_comparisons", "grain_setup_ms", "row_chord_ms",
    "candidate_processing_ms", "render_edge_pixels_per_frame", "coverage",
    "nucleus_count",
)

def load(path, expected_mode):
    with Path(path).open("r", newline="", encoding="utf-8") as stream:
        reader = csv.DictReader(stream)
        required = set(NUMERIC_FIELDS) | {
            "schema_version", "profile_instrumentation", "build_configuration",
            "source_revision", "compiler", "workload",
        }
        if reader.fieldnames is None or set(reader.fieldnames) != required:
            raise ValueError(f"{path}: unexpected CSV columns")
        rows = list(reader)
    if len(rows) != len(EXPECTED_WORKLOADS) * EXPECTED_RUNS:
        raise ValueError(f"{path}: expected 126 raw rows, found {len(rows)}")
    grouped = defaultdict(list)
    metadata = None
    for row in rows:
        if row["schema_version"] != EXPECTED_SCHEMA:
            raise ValueError(f"{path}: unsupported schema {row['schema_version']}")
        if row["profile_instrumentation"] != expected_mode:
            raise ValueError(f"{path}: expected instrumentation={expected_mode}")
        if row["build_configuration"].lower() != "release":
            raise ValueError(f"{path}: build configuration must be Release")
        current = tuple(row[k] for k in (
            "profile_instrumentation", "build_configuration", "source_revision",
            "compiler", "hardware_threads", "seed", "warmup_runs",
            "measured_runs", "steps_per_sample", "render_iterations_per_sample",
        ))
        if metadata is None:
            metadata = current
        elif current != metadata:
            raise ValueError(f"{path}: inconsistent run metadata")
        for field in NUMERIC_FIELDS:
            value = float(row[field])
            if not math.isfinite(value):
                raise ValueError(f"{path}: non-finite {field}")
        if int(row["seed"]) != 12345 or int(row["warmup_runs"]) != 2:
            raise ValueError(f"{path}: unexpected seed or warmup count")
        if int(row["measured_runs"]) != EXPECTED_RUNS:
            raise ValueError(f"{path}: unexpected measured run count")
        if int(row["steps_per_sample"]) != 4:
            raise ValueError(f"{path}: unexpected steps per sample")
        key = (row["workload"], int(row["size"]),
               int(row["grains_or_target_nuclei"]))
        if key not in EXPECTED_WORKLOADS:
            raise ValueError(f"{path}: unexpected workload {key}")
        grouped[key].append(row)
    if set(grouped) != EXPECTED_WORKLOADS:
        raise ValueError(f"{path}: workload matrix incomplete")
    for key, samples in grouped.items():
        indices = sorted(int(row["run_index"]) for row in samples)
        if indices != list(range(1, EXPECTED_RUNS + 1)):
            raise ValueError(f"{path}: invalid run indices for {key}: {indices}")
    return grouped, metadata

def main():
    if len(sys.argv) != 3:
        raise SystemExit(
            "Usage: python tests/profiling/ValidateNativeProfilingCsv.py "
            "<baseline-raw.csv> <instrumented-raw.csv>"
        )
    baseline, baseline_meta = load(sys.argv[1], "disabled")
    instrumented, instrumented_meta = load(sys.argv[2], "enabled")
    if baseline_meta[1:] != instrumented_meta[1:]:
        raise ValueError("Baseline and instrumented metadata do not match")
    all_baseline = []
    all_instrumented = []
    print("workload,size,count,baseline_step_median_ms,instrumented_step_median_ms,overhead_percent")
    for key in sorted(EXPECTED_WORKLOADS):
        base_values = [float(r["external_step_ms"]) for r in baseline[key]]
        profile_values = [float(r["external_step_ms"]) for r in instrumented[key]]
        base_median = statistics.median(base_values)
        profile_median = statistics.median(profile_values)
        overhead = ((profile_median / base_median) - 1.0) * 100.0 if base_median else float("nan")
        all_baseline.extend(base_values)
        all_instrumented.extend(profile_values)
        print(f"{key[0]},{key[1]},{key[2]},{base_median:.6f},{profile_median:.6f},{overhead:.1f}")
    base_total = statistics.median(all_baseline)
    profile_total = statistics.median(all_instrumented)
    overall = ((profile_total / base_total) - 1.0) * 100.0 if base_total else float("nan")
    print(f"Validated {len(EXPECTED_WORKLOADS)} workloads and "
          f"{len(EXPECTED_WORKLOADS) * EXPECTED_RUNS} paired observations.")
    print(f"Aggregate observation median: baseline={base_total:.6f} ms, "
          f"instrumented={profile_total:.6f} ms, ratio delta={overall:.1f}%")
    print(f"Source revision: {baseline_meta[2]}; compiler: {baseline_meta[3]}")

if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, csv.Error) as error:
        raise SystemExit(f"Validation failed: {error}")
