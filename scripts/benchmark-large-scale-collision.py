import argparse
import csv
import hashlib
import json
import math
import platform
import statistics
import subprocess
import sys

from datetime import datetime, timezone
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent

ENGINE = (
    ROOT / "engine/build/large-scale/Release"
    / "collision_benchmark_engine.exe"
)

MANIFEST = (
    ROOT / "docs/datasets/spacetrack-manifest.json"
)

REPORT = (
    ROOT / "docs/validation/large-scale-step72.json"
)

RUNS = (
    ROOT / "data/processed/spacetrack/runs"
)

EXPECTED_SIZES = [
    100, 1000, 5000, 10000,
    20000, 30000, 32652
]

AUDIT_OFFSETS = [0, 43200, 86400]

FRAME_OFFSETS = list(range(0, 86401, 3600))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha256(path):
    digest = hashlib.sha256()

    with path.open("rb") as file:
        while chunk := file.read(1024 * 1024):
            digest.update(chunk)

    return digest.hexdigest().upper()


def read_json(path):
    return json.loads(
        path.read_text(encoding="utf-8-sig")
    )


def read_csv(path):
    with path.open(
        "r",
        encoding="utf-8-sig",
        newline=""
    ) as file:
        return list(csv.DictReader(file))


def write_csv(path, rows):
    require(bool(rows), "Empty CSV output")

    with path.open(
        "w",
        encoding="utf-8-sig",
        newline=""
    ) as file:
        writer = csv.DictWriter(
            file,
            fieldnames=list(rows[0].keys())
        )

        writer.writeheader()
        writer.writerows(rows)


def pair_count(objects):
    return objects * (objects - 1) // 2


def reduction(total, checked):
    if total == 0:
        return None

    return 100.0 * (1.0 - checked / total)


def valid_time(value):
    number = float(value)

    require(
        math.isfinite(number) and number >= 0,
        "Invalid execution time"
    )

    return number


def evaluate_dataset(
    dataset,
    start,
    run_directory
):
    objects = int(dataset["objects"])

    input_path = ROOT / dataset["file"]

    require(
        input_path.is_file(),
        f"Missing dataset: {input_path}"
    )

    input_hash = sha256(input_path)

    require(
        input_hash == dataset["sha256"].upper(),
        f"Dataset checksum mismatch: {objects}"
    )

    output = run_directory / f"objects-{objects:05d}"

    print(
        f"\n[EXPERIMENT] {objects:,} objects",
        flush=True
    )

    process = subprocess.run(
        [
            str(ENGINE),
            str(input_path),
            start,
            str(output)
        ],
        cwd=ROOT
    )

    require(
        process.returncode in (0, 2),
        f"Engine execution failed: {process.returncode}"
    )

    summary = read_json(output / "summary.json")

    frames = read_csv(output / "frames.csv")

    require(
        summary["objects"] == objects,
        "Object count mismatch"
    )

    require(
        summary["radiusKm"] == 100.0
        and summary["durationSeconds"] == 86400
        and summary["stepSeconds"] == 3600,
        "Benchmark configuration mismatch"
    )

    require(
        [
            int(row["offset_seconds"])
            for row in frames
        ] == FRAME_OFFSETS,
        "Frame offsets mismatch"
    )

    audited = [
        row for row in frames
        if row["brute_ms"] != ""
    ]

    require(
        [
            int(row["offset_seconds"])
            for row in audited
        ] == AUDIT_OFFSETS,
        "Missing brute-force audit frames"
    )

    theoretical_pairs = pair_count(objects)

    possible_checks = 0
    grid_checks = 0
    hash_checks = 0
    detected_occurrences = 0

    grid_times = []
    hash_times = []

    all_matched = True

    for row in frames:
        valid = int(row["valid_objects"])
        failed = int(row["failed_objects"])

        possible = int(row["possible_pairs"])

        gc = int(row["grid_checks"])
        hc = int(row["hash_checks"])

        gh = int(row["grid_hits"])
        hh = int(row["hash_hits"])

        require(
            2 <= valid <= objects
            and failed == objects - valid,
            "Object accounting mismatch"
        )

        require(
            possible == pair_count(valid),
            "Possible pair count mismatch"
        )

        require(
            0 <= gh <= gc <= possible
            and 0 <= hh <= hc <= possible,
            "Distance check accounting mismatch"
        )

        possible_checks += possible

        grid_checks += gc
        hash_checks += hc

        detected_occurrences += hh

        grid_times.append(
            valid_time(row["grid_ms"])
        )

        hash_times.append(
            valid_time(row["hash_ms"])
        )

        all_matched &= (
            row["grid_hash_match"] == "1"
            and gh == hh
        )

        if row["brute_ms"] != "":
            require(
                int(row["brute_checks"]) == possible,
                "Incomplete all-pairs audit"
            )

            all_matched &= (
                row["brute_match"] == "1"
                and int(row["brute_hits"]) == hh
            )

    # Compare execution times at identical audit frames.

    brute_audit_ms = sum(
        valid_time(row["brute_ms"])
        for row in audited
    )

    grid_audit_ms = sum(
        valid_time(row["grid_ms"])
        for row in audited
    )

    hash_audit_ms = sum(
        valid_time(row["hash_ms"])
        for row in audited
    )

    brute_audit_checks = sum(
        int(row["brute_checks"])
        for row in audited
    )

    hash_audit_checks = sum(
        int(row["hash_checks"])
        for row in audited
    )

    require(
        hash_audit_ms > 0
        and grid_audit_ms > 0,
        "Invalid audit timing"
    )

    require(
        all_matched == summary["allResultsMatched"],
        "Result flag mismatch"
    )

    require(
        (process.returncode == 0) == all_matched,
        "Exit code mismatch"
    )

    # Verify exported candidate counts.
    # Unique pairs are counted across all sampled frames.

    unique_pairs = set()

    exported_occurrences = 0

    with (
        output / "proximity-pairs.csv"
    ).open(
        "r",
        encoding="utf-8-sig",
        newline=""
    ) as file:

        for row in csv.DictReader(file):
            a = int(row["primary_id"])
            b = int(row["secondary_id"])
            distance = float(row["distance_km"])

            require(
                a < b
                and math.isfinite(distance)
                and 0 <= distance <= 100.0,
                "Invalid exported pair"
            )

            unique_pairs.add((a, b))

            exported_occurrences += 1

    require(
        exported_occurrences == detected_occurrences,
        "Exported pair count mismatch"
    )

    peak = summary["peakWorkingSetBytes"]

    result = {
        "objects": objects,

        "datasetSha256": input_hash,

        "theoreticalPairsPerFrame":
            theoretical_pairs,

        "frames": len(frames),

        "auditedFrames": len(audited),

        "minimumValidObjects": min(
            int(row["valid_objects"])
            for row in frames
        ),

        "initializationFailures":
            summary["initializationFailures"],

        "possiblePairChecksAcrossFrames":
            possible_checks,

        "gridDistanceChecks": grid_checks,

        "hashDistanceChecks": hash_checks,

        "gridReductionPercent": reduction(
            possible_checks,
            grid_checks
        ),

        "hashReductionPercent": reduction(
            possible_checks,
            hash_checks
        ),

        "actualBruteForceChecks":
            brute_audit_checks,

        "hashChecksOnAuditedFrames":
            hash_audit_checks,

        "bruteForceAuditMs": brute_audit_ms,

        "gridAuditMs": grid_audit_ms,

        "hashAuditMs": hash_audit_ms,

        "hashSpeedupVsBruteForce":
            brute_audit_ms / hash_audit_ms,

        "gridSpeedupVsBruteForce":
            brute_audit_ms / grid_audit_ms,

        "hashSpeedupVsGrid":
            grid_audit_ms / hash_audit_ms,

        "medianGridFrameMs":
            statistics.median(grid_times),

        "medianHashFrameMs":
            statistics.median(hash_times),

        "maximumHashFrameMs":
            max(hash_times),

        "totalGridMs": sum(grid_times),

        "totalHashMs": sum(hash_times),

        "detectedPairOccurrences":
            detected_occurrences,

        "uniqueDetectedPairs":
            len(unique_pairs),

        "peakWorkingSetMiB": (
            peak / (1024 ** 2)
            if peak is not None
            else None
        ),

        "totalElapsedMs":
            summary["totalElapsedMs"],

        "allResultsMatched":
            all_matched
    }

    print(
        f"[RESULT] N={objects:,} "
        f"reduction={result['hashReductionPercent']:.6f}% "
        f"speedup={result['hashSpeedupVsBruteForce']:.3f}x "
        f"matched={all_matched}",
        flush=True
    )

    return result


def main():
    parser = argparse.ArgumentParser()

    parser.add_argument(
        "--smoke",
        action="store_true",
        help="Run the 100-object dataset only"
    )

    args = parser.parse_args()

    require(
        ENGINE.is_file(),
        "Collision benchmark engine not found"
    )

    manifest = read_json(MANIFEST)

    datasets = sorted(
        manifest["datasets"],
        key=lambda item: int(item["objects"])
    )

    require(
        [
            int(item["objects"])
            for item in datasets
        ] == EXPECTED_SIZES,
        "Unexpected dataset sizes"
    )

    if args.smoke:
        datasets = datasets[:1]

    run_id = datetime.now(timezone.utc).strftime(
        "%Y%m%d-%H%M%S-%f"
    )

    run_directory = RUNS / f"step72-{run_id}"

    run_directory.mkdir(
        parents=True,
        exist_ok=False
    )

    start = manifest["analysisStartUtc"]

    results = []

    for dataset in datasets:
        results.append(
            evaluate_dataset(
                dataset,
                start,
                run_directory
            )
        )

    passed = all(
        result["allResultsMatched"]
        for result in results
    )

    report = {
        "project": "ORBIT-Lab",
        "step": 72,
        "schemaVersion": "1.0.0",

        "runId": run_id,

        "completedAtUtc":
            datetime.now(timezone.utc).isoformat(),

        "engineSha256": sha256(ENGINE),

        "platform": platform.platform(),

        "pythonVersion":
            platform.python_version(),

        "processor": platform.processor(),

        "source": "Space-Track GP",

        "referenceFrame": "TEME",

        "startUtc": start,

        "durationSeconds": 86400,

        "stepSeconds": 3600,

        "thresholdKm": 100.0,

        "gridCellSizeKm": 100.0,

        "hashMaxLoadFactor": 0.75,

        "algorithms": [
            "All-Pairs",
            "Spatial Grid",
            "Spatial Hash"
        ],

        "auditOffsetsSeconds":
            AUDIT_OFFSETS,

        "repetitions": 1,

        "smokeTest": args.smoke,

        "continuousTimeCoverageValidated": False,

        "collisionProbabilityEvaluated": False,

        "scope": (
            "Discrete snapshot proximity screening; "
            "failed propagated states excluded"
        ),

        "datasets": results,

        "allResultsMatched": passed
    }

    # Smoke tests never overwrite the research report.

    report_path = (
        run_directory / "smoke-summary.json"
        if args.smoke else REPORT
    )

    report_path.parent.mkdir(
        parents=True,
        exist_ok=True
    )

    report_path.write_text(
        json.dumps(
            report,
            indent=2,
            ensure_ascii=False,
            allow_nan=False
        ) + "\n",
        encoding="utf-8"
    )

    if not args.smoke:
        write_csv(
            REPORT.parent / "step72-scaling.csv",
            results
        )

    print()
    print("========================================")
    print(" FINAL COLLISION BENCHMARK")
    print("========================================")

    print(
        f"{'Objects':>8} "
        f"{'Brute(ms)':>12} "
        f"{'Hash(ms)':>12} "
        f"{'Speedup':>12} "
        f"{'Reduction':>13}"
    )

    for result in results:
        print(
            f"{result['objects']:>8,} "
            f"{result['bruteForceAuditMs']:>12.3f} "
            f"{result['hashAuditMs']:>12.3f} "
            f"{result['hashSpeedupVsBruteForce']:>11.2f}x "
            f"{result['hashReductionPercent']:>12.6f}%"
        )

    print(f"Report: {report_path}")

    print(
        "RESULT:",
        "PASSED" if passed else "MISMATCH FOUND"
    )

    return 0 if passed else 2


if __name__ == "__main__":
    try:
        sys.exit(main())

    except Exception as error:
        print(
            f"[ERROR] {error}",
            file=sys.stderr
        )

        sys.exit(1)