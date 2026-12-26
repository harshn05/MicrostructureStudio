#!/usr/bin/env python3
"""Validate Phase 2C.2 raw kernel observations and derive summary statistics."""

from __future__ import annotations

import argparse
import csv
import math
import statistics
import sys
from collections import defaultdict
from pathlib import Path


SCHEMA_VERSION = "2C2-kernel-v1"
MEASURED_BLOCKS = tuple(range(1, 12))
INPUT_SEED = 12345
DIMENSIONS = (256, 512, 1024)
ARITHMETIC_VARIANTS = {
    "squared_distance",
    "square_root",
    "arrival_transform",
    "combined_eligibility",
    "checksum_control",
}
OWNERSHIP_VARIANTS = {"compare_only", "compare_update"}
ACCESS_PATTERNS = {"contiguous", "row_span", "permuted_row_span"}

RAW_FIELDS = [
    "schema_version",
    "family",
    "variant",
    "width",
    "height",
    "candidate_count",
    "owner_arrival_working_set_bytes",
    "touched_index_count",
    "access_pattern",
    "update_fraction_percent",
    "block_index",
    "order_position",
    "inner_repetitions",
    "elapsed_ns",
    "ns_per_candidate",
    "candidates_per_second",
    "checksum_value",
    "successful_update_count",
    "input_seed",
    "order_seed",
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
]

METADATA_FIELDS = [
    "input_seed",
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
]

SUMMARY_FIELDS = [
    "schema_version",
    "family",
    "variant",
    "width",
    "height",
    "candidate_count",
    "owner_arrival_working_set_bytes",
    "touched_index_count",
    "access_pattern",
    "update_fraction_percent",
    "sample_count",
    "median_elapsed_ns",
    "min_elapsed_ns",
    "max_elapsed_ns",
    "mad_elapsed_ns",
    "median_ns_per_candidate",
    "median_candidates_per_second",
]


class ValidationError(RuntimeError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValidationError(message)


def parse_int(row: dict[str, str], field: str, row_number: int) -> int:
    value = row[field]
    try:
        return int(value)
    except (TypeError, ValueError) as error:
        raise ValidationError(
            f"Row {row_number}: {field} must be an integer, got {value!r}"
        ) from error


def parse_float(row: dict[str, str], field: str, row_number: int) -> float:
    value = row[field]
    try:
        parsed = float(value)
    except (TypeError, ValueError) as error:
        raise ValidationError(
            f"Row {row_number}: {field} must be numeric, got {value!r}"
        ) from error
    require(math.isfinite(parsed), f"Row {row_number}: {field} must be finite")
    return parsed


def optional_int(row: dict[str, str], field: str, row_number: int) -> int | None:
    value = row[field].strip()
    if not value:
        return None
    try:
        return int(value)
    except ValueError as error:
        raise ValidationError(
            f"Row {row_number}: {field} must be blank or an integer"
        ) from error


def case_key(row: dict[str, str]) -> tuple:
    fraction = row["update_fraction_percent"].strip()
    return (
        row["family"],
        int(row["width"]),
        int(row["height"]),
        int(row["candidate_count"]),
        row["access_pattern"],
        int(fraction) if fraction else None,
    )


def variant_key(row: dict[str, str]) -> tuple:
    return case_key(row) + (row["variant"],)


def close_enough(actual: float, expected: float) -> bool:
    return math.isclose(actual, expected, rel_tol=1e-9, abs_tol=1e-9)


def load_raw(path: Path) -> list[dict[str, str]]:
    require(path.is_file(), f"Raw CSV does not exist: {path}")
    with path.open("r", newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream)
        require(reader.fieldnames == RAW_FIELDS, "Raw CSV header does not match schema 2C2-kernel-v1")
        rows = list(reader)
    require(bool(rows), "Raw CSV contains no observation rows")
    return rows


def validate_rows(rows: list[dict[str, str]]) -> None:
    metadata_reference = None
    cases: dict[tuple, list[dict[str, str]]] = defaultdict(list)
    variants: dict[tuple, list[dict[str, str]]] = defaultdict(list)
    blocks: dict[tuple, list[dict[str, str]]] = defaultdict(list)

    for row_number, row in enumerate(rows, start=2):
        require(row["schema_version"] == SCHEMA_VERSION,
                f"Row {row_number}: unsupported schema version")
        for field in RAW_FIELDS:
            require(row[field] is not None, f"Row {row_number}: missing field {field}")

        metadata = tuple(row[field] for field in METADATA_FIELDS)
        if metadata_reference is None:
            metadata_reference = metadata
        else:
            require(metadata == metadata_reference,
                    f"Row {row_number}: host/build metadata differs within one capture")

        width = parse_int(row, "width", row_number)
        height = parse_int(row, "height", row_number)
        candidate_count = parse_int(row, "candidate_count", row_number)
        owner_arrival_working_set_bytes = parse_int(
            row, "owner_arrival_working_set_bytes", row_number
        )
        touched_index_count = parse_int(row, "touched_index_count", row_number)
        block_index = parse_int(row, "block_index", row_number)
        order_position = parse_int(row, "order_position", row_number)
        inner_repetitions = parse_int(row, "inner_repetitions", row_number)
        input_seed = parse_int(row, "input_seed", row_number)
        order_seed = parse_int(row, "order_seed", row_number)
        hardware_threads = parse_int(row, "hardware_threads", row_number)
        elapsed_ns = parse_float(row, "elapsed_ns", row_number)
        ns_per_candidate = parse_float(row, "ns_per_candidate", row_number)
        candidates_per_second = parse_float(row, "candidates_per_second", row_number)
        checksum = parse_float(row, "checksum_value", row_number)
        fraction = optional_int(row, "update_fraction_percent", row_number)
        update_count = optional_int(row, "successful_update_count", row_number)

        require(width in DIMENSIONS and height == width,
                f"Row {row_number}: unexpected domain dimensions {width}x{height}")
        require(candidate_count == width * height // 4,
                f"Row {row_number}: candidate count must be exactly one quarter of the domain")
        require(block_index in MEASURED_BLOCKS,
                f"Row {row_number}: measured block must be in 1..11")
        require(inner_repetitions == 1,
                f"Row {row_number}: this protocol requires exactly one inner repetition")
        require(elapsed_ns > 0.0, f"Row {row_number}: elapsed_ns must be positive")
        require(candidate_count > 0, f"Row {row_number}: candidate_count must be positive")
        require(input_seed == INPUT_SEED,
                f"Row {row_number}: unexpected input seed {input_seed}")
        require(order_seed >= 0, f"Row {row_number}: order seed must be non-negative")
        require(hardware_threads >= 0,
                f"Row {row_number}: hardware_threads must be non-negative")
        require(bool(row["compiler_id"]) and bool(row["compiler_version"]),
                f"Row {row_number}: compiler metadata is incomplete")
        require(bool(row["build_configuration"]) and
                row["build_configuration"].lower() == "release",
                f"Row {row_number}: capture must use Release configuration")
        require(bool(row["host_os"]) and bool(row["architecture"]) and
                bool(row["source_revision"]),
                f"Row {row_number}: host or source metadata is incomplete")
        require(close_enough(ns_per_candidate, elapsed_ns / candidate_count),
                f"Row {row_number}: ns_per_candidate is inconsistent")
        require(close_enough(
            candidates_per_second, candidate_count * 1.0e9 / elapsed_ns
        ), f"Row {row_number}: candidates_per_second is inconsistent")

        if row["family"] == "arithmetic":
            require(owner_arrival_working_set_bytes == 0 and touched_index_count == 0,
                    f"Row {row_number}: arithmetic rows must not report ownership working-set data")
            require(row["access_pattern"] == "sequential",
                    f"Row {row_number}: arithmetic access pattern must be sequential")
            require(fraction is None and update_count is None,
                    f"Row {row_number}: arithmetic rows must not report update counts")
        elif row["family"] == "ownership":
            require(
                owner_arrival_working_set_bytes == width * height * 12,
                f"Row {row_number}: owner/arrival working-set byte count is inconsistent",
            )
            require(touched_index_count == candidate_count,
                    f"Row {row_number}: touched-index count must equal unique candidate count")
            require(row["access_pattern"] in ACCESS_PATTERNS,
                    f"Row {row_number}: unknown ownership access pattern")
            require(fraction in (0, 25, 50, 100),
                    f"Row {row_number}: invalid ownership update fraction")
            expected_updates = candidate_count * fraction // 100
            require(update_count == expected_updates,
                    f"Row {row_number}: successful update count does not match requested fraction")
            require(close_enough(checksum, float(expected_updates)),
                    f"Row {row_number}: ownership checksum does not match update count")
        else:
            raise ValidationError(f"Row {row_number}: unknown family {row['family']!r}")

        cases[case_key(row)].append(row)
        variants[variant_key(row)].append(row)
        blocks[case_key(row) + (block_index,)].append(row)

    require(metadata_reference is not None, "No metadata was found")
    require(metadata_reference[0] == str(INPUT_SEED),
            "Capture metadata input seed does not match the required seed")
    require(metadata_reference[4].lower() == "release",
            "Capture was not built in Release configuration")

    expected_case_keys = set()
    for dimension in DIMENSIONS:
        count = dimension * dimension // 4
        expected_case_keys.add(("arithmetic", dimension, dimension, count, "sequential", None))
        for pattern in ACCESS_PATTERNS:
            for fraction in (0, 25, 50, 100):
                expected_case_keys.add(
                    ("ownership", dimension, dimension, count, pattern, fraction)
                )
    require(set(cases) == expected_case_keys,
            "Raw CSV does not contain the exact required benchmark case matrix")

    for key, case_rows in cases.items():
        expected_variants = ARITHMETIC_VARIANTS if key[0] == "arithmetic" else OWNERSHIP_VARIANTS
        actual_variants = {row["variant"] for row in case_rows}
        require(actual_variants == expected_variants,
                f"Case {key}: variant coverage mismatch")
        for variant in expected_variants:
            rows_for_variant = variants[key + (variant,)]
            observed_blocks = [parse_int(row, "block_index", 0) for row in rows_for_variant]
            require(sorted(observed_blocks) == list(MEASURED_BLOCKS),
                    f"Case {key}, variant {variant}: expected 11 measured observations")

            checksums = [parse_float(row, "checksum_value", 0) for row in rows_for_variant]
            require(all(close_enough(value, checksums[0]) for value in checksums[1:]),
                    f"Case {key}, variant {variant}: result checksum changes between blocks")
            update_values = {
                optional_int(row, "successful_update_count", 0)
                for row in rows_for_variant
            }
            require(len(update_values) == 1,
                    f"Case {key}, variant {variant}: update count changes between blocks")

    order_seeds_by_case: dict[tuple, set[int]] = defaultdict(set)
    for key, block_rows in blocks.items():
        case = key[:-1]
        expected_variants = ARITHMETIC_VARIANTS if case[0] == "arithmetic" else OWNERSHIP_VARIANTS
        positions = [parse_int(row, "order_position", 0) for row in block_rows]
        require(len(block_rows) == len(expected_variants),
                f"Case/block {key}: variant count is incomplete")
        require(sorted(positions) == list(range(len(expected_variants))),
                f"Case/block {key}: order positions are missing or duplicated")
        require({row["variant"] for row in block_rows} == expected_variants,
                f"Case/block {key}: variant coverage is incomplete")
        block_seeds = {parse_int(row, "order_seed", 0) for row in block_rows}
        require(len(block_seeds) == 1,
                f"Case/block {key}: variants do not share one recorded order seed")
        order_seeds_by_case[case].update(block_seeds)

    for case, seeds in order_seeds_by_case.items():
        require(len(seeds) == len(MEASURED_BLOCKS),
                f"Case {case}: each measured block must use a distinct order seed")


def derive_summaries(
    rows: list[dict[str, str]],
    output_path: Path,
) -> int:
    groups: dict[tuple, list[dict[str, str]]] = defaultdict(list)
    for row in rows:
        groups[variant_key(row)].append(row)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=SUMMARY_FIELDS)
        writer.writeheader()
        for key in sorted(groups):
            group = groups[key]
            elapsed = [float(row["elapsed_ns"]) for row in group]
            per_candidate = [float(row["ns_per_candidate"]) for row in group]
            throughput = [float(row["candidates_per_second"]) for row in group]
            median_elapsed = statistics.median(elapsed)
            deviations = [abs(value - median_elapsed) for value in elapsed]
            family, width, height, count, pattern, fraction, variant = key
            writer.writerow({
                "schema_version": SCHEMA_VERSION,
                "family": family,
                "variant": variant,
                "width": width,
                "height": height,
                "candidate_count": count,
                "owner_arrival_working_set_bytes": group[0]["owner_arrival_working_set_bytes"],
                "touched_index_count": group[0]["touched_index_count"],
                "access_pattern": pattern,
                "update_fraction_percent": "" if fraction is None else fraction,
                "sample_count": len(group),
                "median_elapsed_ns": format(median_elapsed, ".17g"),
                "min_elapsed_ns": format(min(elapsed), ".17g"),
                "max_elapsed_ns": format(max(elapsed), ".17g"),
                "mad_elapsed_ns": format(statistics.median(deviations), ".17g"),
                "median_ns_per_candidate": format(
                    statistics.median(per_candidate), ".17g"
                ),
                "median_candidates_per_second": format(
                    statistics.median(throughput), ".17g"
                ),
            })
    return len(groups)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate 2C2-kernel-v1 raw CSV and derive summary statistics."
    )
    parser.add_argument("raw_csv", type=Path)
    parser.add_argument(
        "--summary-output",
        type=Path,
        help="Summary CSV path (default: <raw-stem>-summary.csv)",
    )
    args = parser.parse_args()

    summary_path = args.summary_output or args.raw_csv.with_name(
        args.raw_csv.stem + "-summary.csv"
    )

    try:
        rows = load_raw(args.raw_csv)
        validate_rows(rows)
        summary_count = derive_summaries(rows, summary_path)
    except (OSError, ValidationError, csv.Error) as error:
        print(f"VALIDATION FAILED: {error}", file=sys.stderr)
        return 1

    print(
        f"VALIDATION PASSED: {len(rows)} raw observations across "
        f"{summary_count} variant groups."
    )
    print(f"Derived summary CSV: {summary_path}")
    print("Raw observations were retained unchanged.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
