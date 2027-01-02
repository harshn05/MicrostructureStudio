#!/usr/bin/env python3
"""Validate Phase 2D serial/OpenMP raw growth measurements and derive summaries."""

from __future__ import annotations

import argparse
import csv
import math
import statistics
from collections import defaultdict
from pathlib import Path


SCHEMA_VERSION = "2D-growth-render-v2"
INPUT_SEED = 12345
WARMUP_BLOCKS = 3
MEASURED_BLOCKS = tuple(range(1, 12))
STEPS_PER_SAMPLE = 4
DELTA_TIME = 0.25
VARIANTS = {
    "serial": (1, 1),
    "parallel_1": (1, 1),
    "parallel_2": (2, 2),
    "parallel_4": (4, 4),
    "parallel_8": (8, 8),
    "parallel_16": (16, 16),
}
RAW_FIELDS = [
    "schema_version",
    "workload",
    "workload_type",
    "size",
    "grains_or_expected_nuclei",
    "seed",
    "block_index",
    "variant",
    "requested_threads",
    "actual_threads",
    "order_seed",
    "order_position",
    "warmup_blocks",
    "measured_blocks",
    "steps_per_sample",
    "delta_time",
    "elapsed_ns",
    "ns_per_step",
    "steps_per_second",
    "render_elapsed_ns",
    "render_ns_per_frame",
    "final_time",
    "coverage",
    "nucleus_count",
    "state_hash",
    "state_verified",
    "compiler_id",
    "compiler_version",
    "cxx_standard",
    "build_configuration",
    "host_os",
    "architecture",
    "hardware_threads",
    "cpu_model",
    "machine_name",
    "source_revision",
    "openmp_version",
]
CONSTANT_FIELDS = [
    "schema_version",
    "seed",
    "warmup_blocks",
    "measured_blocks",
    "steps_per_sample",
    "delta_time",
    "compiler_id",
    "compiler_version",
    "cxx_standard",
    "build_configuration",
    "host_os",
    "architecture",
    "hardware_threads",
    "cpu_model",
    "machine_name",
    "source_revision",
    "openmp_version",
]
SUMMARY_FIELDS = [
    "schema_version",
    "workload",
    "workload_type",
    "size",
    "grains_or_expected_nuclei",
    "variant",
    "requested_threads",
    "actual_threads",
    "sample_count",
    "median_elapsed_ns",
    "min_elapsed_ns",
    "max_elapsed_ns",
    "mad_elapsed_ns",
    "median_ns_per_step",
    "median_steps_per_second",
    "median_render_ns_per_frame",
    "min_render_ns_per_frame",
    "max_render_ns_per_frame",
    "mad_render_ns_per_frame",
    "median_render_speedup_vs_serial",
    "median_speedup_vs_serial",
    "min_speedup_vs_serial",
    "max_speedup_vs_serial",
    "mad_speedup_vs_serial",
    "parallel_efficiency",
    "median_final_time",
    "median_coverage",
    "median_nucleus_count",
    "state_verified",
]


class ValidationError(RuntimeError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValidationError(message)


def parse_int(row: dict[str, str], field: str, row_number: int) -> int:
    try:
        return int(row[field])
    except (TypeError, ValueError) as error:
        raise ValidationError(
            f"Row {row_number}: {field} must be an integer, got {row.get(field)!r}"
        ) from error


def parse_float(row: dict[str, str], field: str, row_number: int) -> float:
    try:
        value = float(row[field])
    except (TypeError, ValueError) as error:
        raise ValidationError(
            f"Row {row_number}: {field} must be numeric, got {row.get(field)!r}"
        ) from error
    require(math.isfinite(value), f"Row {row_number}: {field} must be finite")
    return value


def close(actual: float, expected: float) -> bool:
    return math.isclose(actual, expected, rel_tol=1e-9, abs_tol=1e-9)


def expected_workloads() -> dict[str, tuple[str, int, int]]:
    result: dict[str, tuple[str, int, int]] = {}
    for size in (256, 512, 1024):
        for grains in (16, 64, 256):
            name = f"injected_{size}_{grains}"
            result[name] = ("injected", size, grains)
    for size in (256, 512, 1024):
        for expected_nuclei in (4, 16, 64):
            name = f"stochastic_{size}_{expected_nuclei}"
            result[name] = ("stochastic", size, expected_nuclei)
    return result


def median_absolute_deviation(values: list[float]) -> float:
    median = statistics.median(values)
    return statistics.median(abs(value - median) for value in values)


def validate(raw_path: Path, summary_path: Path) -> None:
    expected = expected_workloads()
    rows: list[dict[str, str]] = []
    with raw_path.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream)
        require(reader.fieldnames == RAW_FIELDS,
                f"Unexpected raw CSV header: {reader.fieldnames!r}")
        for row_number, row in enumerate(reader, 2):
            require(None not in row, f"Row {row_number}: extra CSV columns")
            require(all(row.get(field, "") != "" for field in RAW_FIELDS),
                    f"Row {row_number}: one or more required columns are empty")
            rows.append(row)

    require(rows, "Raw CSV contains no observations")
    constant_values: dict[str, str] = {}
    for field in CONSTANT_FIELDS:
        values = {row[field] for row in rows}
        require(len(values) == 1,
                f"Metadata field {field} changes within the capture: {sorted(values)}")
        constant_values[field] = next(iter(values))

    require(constant_values["schema_version"] == SCHEMA_VERSION,
            "Unexpected schema version")
    require(int(constant_values["seed"]) == INPUT_SEED,
            "Unexpected fixed input seed")
    require(int(constant_values["warmup_blocks"]) == WARMUP_BLOCKS,
            "Expected exactly three warm-up blocks")
    require(int(constant_values["measured_blocks"]) == len(MEASURED_BLOCKS),
            "Expected exactly eleven measured blocks")
    require(int(constant_values["steps_per_sample"]) == STEPS_PER_SAMPLE,
            "Unexpected steps per sample")
    require(close(float(constant_values["delta_time"]), DELTA_TIME),
            "Unexpected timestep")
    require(constant_values["build_configuration"].lower() == "release",
            "Phase 2D performance measurements must use Release")
    require(constant_values["source_revision"] not in {"", "unavailable"},
            "Source revision metadata is missing")
    require(int(constant_values["hardware_threads"]) >= 1,
            "Hardware thread count is unavailable")
    require(int(constant_values["openmp_version"]) > 0,
            "OpenMP compiler/runtime metadata is unavailable")

    workload_groups: dict[tuple[str, str, int, int, int], list[dict[str, str]]] = defaultdict(list)
    seen_samples: set[tuple[str, int, str, int]] = set()

    for row_number, row in enumerate(rows, 2):
        require(row["schema_version"] == SCHEMA_VERSION,
                f"Row {row_number}: wrong schema version")
        workload = row["workload"]
        require(workload in expected, f"Row {row_number}: unknown workload {workload}")
        expected_type, expected_size, expected_count = expected[workload]
        require(row["workload_type"] == expected_type,
                f"Row {row_number}: workload type mismatch for {workload}")
        size = parse_int(row, "size", row_number)
        count = parse_int(row, "grains_or_expected_nuclei", row_number)
        seed = parse_int(row, "seed", row_number)
        require((size, count) == (expected_size, expected_count),
                f"Row {row_number}: workload dimensions/count mismatch")
        require(seed == INPUT_SEED, f"Row {row_number}: input seed mismatch")

        block = parse_int(row, "block_index", row_number)
        require(block in MEASURED_BLOCKS, f"Row {row_number}: invalid block {block}")
        variant = row["variant"]
        require(variant in VARIANTS, f"Row {row_number}: unknown variant {variant}")
        expected_requested, expected_actual = VARIANTS[variant]
        requested = parse_int(row, "requested_threads", row_number)
        actual = parse_int(row, "actual_threads", row_number)
        require(requested == expected_requested,
                f"Row {row_number}: requested thread count mismatch for {variant}")
        require(actual == expected_actual,
                f"Row {row_number}: actual OpenMP thread count mismatch for {variant}")
        if variant == "serial":
            require(actual == 1, "Serial baseline must report one caller thread")

        order_position = parse_int(row, "order_position", row_number)
        require(0 <= order_position < len(VARIANTS),
                f"Row {row_number}: order position out of range")
        order_seed = parse_int(row, "order_seed", row_number)
        require(order_seed > 0, f"Row {row_number}: invalid order seed")

        require(parse_int(row, "warmup_blocks", row_number) == WARMUP_BLOCKS,
                f"Row {row_number}: warm-up metadata mismatch")
        require(parse_int(row, "measured_blocks", row_number) == len(MEASURED_BLOCKS),
                f"Row {row_number}: measured-block metadata mismatch")
        require(parse_int(row, "steps_per_sample", row_number) == STEPS_PER_SAMPLE,
                f"Row {row_number}: step count mismatch")
        require(close(parse_float(row, "delta_time", row_number), DELTA_TIME),
                f"Row {row_number}: timestep mismatch")

        elapsed = parse_float(row, "elapsed_ns", row_number)
        require(elapsed > 0.0, f"Row {row_number}: elapsed time must be positive")
        ns_per_step = parse_float(row, "ns_per_step", row_number)
        steps_per_second = parse_float(row, "steps_per_second", row_number)
        require(close(ns_per_step, elapsed / STEPS_PER_SAMPLE),
                f"Row {row_number}: ns_per_step does not match elapsed time")
        require(close(steps_per_second, STEPS_PER_SAMPLE * 1.0e9 / elapsed),
                f"Row {row_number}: throughput does not match elapsed time")
        render_elapsed = parse_float(row, "render_elapsed_ns", row_number)
        render_per_frame = parse_float(row, "render_ns_per_frame", row_number)
        require(render_elapsed > 0.0,
                f"Row {row_number}: render elapsed time must be positive")
        require(close(render_per_frame, render_elapsed / 10.0),
                f"Row {row_number}: render_ns_per_frame does not match render elapsed time")
        require(close(parse_float(row, "final_time", row_number), 1.0),
                f"Row {row_number}: final simulation time must be 1.0")
        coverage = parse_float(row, "coverage", row_number)
        require(0.0 <= coverage <= 1.0,
                f"Row {row_number}: coverage is outside [0, 1]")
        require(parse_int(row, "nucleus_count", row_number) >= 0,
                f"Row {row_number}: nucleus count must be non-negative")
        require(row["state_verified"].lower() == "true",
                f"Row {row_number}: sample was not state-verified")
        require(len(row["state_hash"]) == 16 and
                all(character in "0123456789abcdef" for character in row["state_hash"].lower()),
                f"Row {row_number}: invalid state hash")

        key = (workload, size, count, seed, block, variant)
        require(key not in seen_samples, f"Row {row_number}: duplicate sample {key}")
        seen_samples.add(key)
        workload_groups[(workload, expected_type, size, count, seed)].append(row)

    require(len(rows) == len(expected) * len(MEASURED_BLOCKS) * len(VARIANTS),
            f"Expected {len(expected) * len(MEASURED_BLOCKS) * len(VARIANTS)} "
            f"raw observations, found {len(rows)}")

    summary_rows: list[dict[str, str | int | float]] = []
    for workload_key, samples in workload_groups.items():
        workload, workload_type, size, count, seed = workload_key
        require(len(samples) == len(MEASURED_BLOCKS) * len(VARIANTS),
                f"{workload}: incomplete sample count")

        by_block: dict[int, list[dict[str, str]]] = defaultdict(list)
        for row in samples:
            by_block[int(row["block_index"])].append(row)

        serial_elapsed: dict[int, float] = {}
        serial_render_elapsed: dict[int, float] = {}
        order_signatures: set[tuple[str, ...]] = set()
        order_seeds: set[str] = set()
        for block in MEASURED_BLOCKS:
            block_rows = by_block.get(block, [])
            require(len(block_rows) == len(VARIANTS),
                    f"{workload}, block {block}: expected six variants")
            require({row["variant"] for row in block_rows} == set(VARIANTS),
                    f"{workload}, block {block}: missing or duplicate variant")
            require({int(row["order_position"]) for row in block_rows} ==
                    set(range(len(VARIANTS))),
                    f"{workload}, block {block}: order positions are incomplete")
            require(len({row["order_seed"] for row in block_rows}) == 1,
                    f"{workload}, block {block}: order seed differs across variants")
            block_order_seed = block_rows[0]["order_seed"]
            require(block_order_seed not in order_seeds,
                    f"{workload}: order seed was reused across measured blocks")
            order_seeds.add(block_order_seed)
            order_signatures.add(tuple(
                row["variant"] for row in
                sorted(block_rows, key=lambda item: int(item["order_position"]))
            ))
            require(len({row["state_hash"] for row in block_rows}) == 1,
                    f"{workload}, block {block}: exact state hashes differ")
            require(len({row["coverage"] for row in block_rows}) == 1,
                    f"{workload}, block {block}: coverage differs")
            require(len({row["nucleus_count"] for row in block_rows}) == 1,
                    f"{workload}, block {block}: nucleus count differs")
            serial_row = next(row for row in block_rows if row["variant"] == "serial")
            serial_elapsed[block] = float(serial_row["elapsed_ns"])
            serial_render_elapsed[block] = float(serial_row["render_elapsed_ns"])

        require(len(order_seeds) == len(MEASURED_BLOCKS),
                f"{workload}: measured blocks did not use distinct order seeds")
        require(len(order_signatures) >= 3,
                f"{workload}: variant execution order was not sufficiently shuffled")

        workload_state_hashes = {row["state_hash"] for row in samples}
        require(len(workload_state_hashes) == 1,
                f"{workload}: fixed-seed state changed between blocks")

        for variant, (requested_threads, actual_threads) in VARIANTS.items():
            variant_samples = [
                row for row in samples if row["variant"] == variant
            ]
            require(len(variant_samples) == len(MEASURED_BLOCKS),
                    f"{workload}, {variant}: expected eleven samples")
            times = [float(row["elapsed_ns"]) for row in variant_samples]
            ns_per_step_values = [float(row["ns_per_step"]) for row in variant_samples]
            throughputs = [float(row["steps_per_second"]) for row in variant_samples]
            render_times = [float(row["render_ns_per_frame"]) for row in variant_samples]
            render_speedups = [
                serial_render_elapsed[int(row["block_index"])] /
                float(row["render_elapsed_ns"])
                for row in variant_samples
            ]
            speedups = [
                serial_elapsed[int(row["block_index"])] / float(row["elapsed_ns"])
                for row in variant_samples
            ]
            median_speedup = statistics.median(speedups)
            efficiency = "" if variant == "serial" else median_speedup / requested_threads
            template = variant_samples[0]

            summary_rows.append({
                "schema_version": SCHEMA_VERSION,
                "workload": workload,
                "workload_type": workload_type,
                "size": size,
                "grains_or_expected_nuclei": count,
                "variant": variant,
                "requested_threads": requested_threads,
                "actual_threads": actual_threads,
                "sample_count": len(times),
                "median_elapsed_ns": statistics.median(times),
                "min_elapsed_ns": min(times),
                "max_elapsed_ns": max(times),
                "mad_elapsed_ns": median_absolute_deviation(times),
                "median_ns_per_step": statistics.median(ns_per_step_values),
                "median_steps_per_second": statistics.median(throughputs),
                "median_render_ns_per_frame": statistics.median(render_times),
                "min_render_ns_per_frame": min(render_times),
                "max_render_ns_per_frame": max(render_times),
                "mad_render_ns_per_frame": median_absolute_deviation(render_times),
                "median_render_speedup_vs_serial": statistics.median(render_speedups),
                "median_speedup_vs_serial": median_speedup,
                "min_speedup_vs_serial": min(speedups),
                "max_speedup_vs_serial": max(speedups),
                "mad_speedup_vs_serial": median_absolute_deviation(speedups),
                "parallel_efficiency": efficiency,
                "median_final_time": statistics.median(
                    [float(row["final_time"]) for row in variant_samples]
                ),
                "median_coverage": statistics.median(
                    [float(row["coverage"]) for row in variant_samples]
                ),
                "median_nucleus_count": statistics.median(
                    [int(row["nucleus_count"]) for row in variant_samples]
                ),
                "state_verified": "true",
            })

    require(len(workload_groups) == len(expected),
            f"Expected {len(expected)} workload groups, found {len(workload_groups)}")
    require(len(summary_rows) == len(expected) * len(VARIANTS),
            "Unexpected summary group count")

    with summary_path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=SUMMARY_FIELDS)
        writer.writeheader()
        for row in summary_rows:
            writer.writerow(row)

    print(
        f"PASS: {len(workload_groups)} workloads, {len(VARIANTS)} variants, "
        f"{len(MEASURED_BLOCKS)} measured blocks, {len(rows)} raw samples."
    )
    print(
        f"PASS: all {len(workload_groups) * len(MEASURED_BLOCKS)} blocks contain "
        "the complete randomized variant set and exact serial/parallel state match."
    )
    print(f"Derived {len(summary_rows)} summary rows: {summary_path}")
    print(f"Source revision: {constant_values['source_revision']}")
    print(f"Host CPU: {constant_values['cpu_model']}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("raw_csv", type=Path)
    parser.add_argument("--summary-output", required=True, type=Path)
    arguments = parser.parse_args()
    try:
        validate(arguments.raw_csv, arguments.summary_output)
    except (OSError, ValueError, KeyError, ValidationError) as error:
        raise SystemExit(f"FAIL: {error}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
