import argparse
import csv
import hashlib
import json
import math
import os
import platform
import statistics
import struct
import subprocess
import sys

from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parent.parent

ENGINE = (
    ROOT / "engine/build/large-scale/Release"
    / "parallel_collision_engine.exe"
)

MANIFEST = (
    ROOT / "docs/datasets/spacetrack-manifest.json"
)

STEP69 = (
    ROOT / "docs/validation/large-scale-step69.json"
)

STEP72 = (
    ROOT / "docs/validation/large-scale-step72.json"
)

REPORT = (
    ROOT / "docs/validation/large-scale-step73.json"
)

SCALING = (
    ROOT / "docs/validation/step73-parallel-scaling.csv"
)

RUNS = (
    ROOT / "data/processed/spacetrack/runs"
)

DURATION = 86400
STEP = 60
RADIUS = 100.0

PAIR_DTYPE = np.dtype([
    ("a", "<i4"),
    ("b", "<i4"),
    ("distance", "<f8")
])

HEADER = struct.Struct("<IQ")

assert PAIR_DTYPE.itemsize == 16
assert HEADER.size == 12


# ============================================
# 1. Common utilities
# ============================================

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
            fieldnames=list(rows[0])
        )

        writer.writeheader()
        writer.writerows(rows)


def pair_count(n):
    return n * (n - 1) // 2


def find_dataset(manifest, count):
    return next(
        item for item in manifest["datasets"]
        if int(item["objects"]) == count
    )


def dataset_path(dataset):
    path = ROOT / dataset["file"]

    require(
        path.is_file(),
        f"Missing dataset: {path}"
    )

    require(
        sha256(path) == dataset["sha256"].upper(),
        "Dataset checksum mismatch"
    )

    return path


def finite_number(value):
    value = float(value)

    require(
        math.isfinite(value) and value >= 0,
        "Invalid numeric measurement"
    )

    return value


# ============================================
# 2. Execute and validate one benchmark
# ============================================

def run_case(
    input_path,
    object_count,
    start,
    directory,
    workers,
    duration,
    step,
    radius
):
    print(
        f"\n[RUN] {directory.name}",
        flush=True
    )

    subprocess.run(
        [
            str(ENGINE),
            str(input_path),
            start,
            str(directory),
            str(duration),
            str(step),
            str(workers),
            str(radius)
        ],
        cwd=ROOT,
        check=True
    )

    summary = read_json(
        directory / "summary.json"
    )

    frames = read_csv(
        directory / "frames.csv"
    )

    expected_offsets = list(
        range(0, duration + 1, step)
    )

    require(
        summary["objects"] == object_count,
        "Object count mismatch"
    )

    require(
        summary["workers"] == workers
        and summary["batchSize"] == 12
        and summary["durationSeconds"] == duration
        and summary["stepSeconds"] == step,
        "Experiment configuration mismatch"
    )

    require(
        math.isclose(
            summary["radiusKm"],
            radius,
            rel_tol=0,
            abs_tol=1e-9
        ),
        "Search radius mismatch"
    )

    require(
        summary["frames"] == len(expected_offsets),
        "Summary frame count mismatch"
    )

    require(
        [
            int(row["offset_seconds"])
            for row in frames
        ] == expected_offsets,
        "Frame offset mismatch"
    )

    canonical = []

    possible_total = 0
    checks_total = 0
    hits_total = 0
    failed_total = 0

    frame_times = []

    failure_counts = Counter()

    for row in frames:

        offset = int(row["offset_seconds"])
        valid = int(row["valid_objects"])
        failed = int(row["failed_objects"])

        possible = int(row["possible_pairs"])
        checks = int(row["distance_checks"])
        hits = int(row["hits"])

        require(
            valid + failed == object_count,
            "Frame object accounting mismatch"
        )

        require(
            possible == pair_count(valid),
            "Possible pair accounting mismatch"
        )

        require(
            0 <= hits <= checks <= possible,
            "Search accounting mismatch"
        )

        possible_total += possible
        checks_total += checks
        hits_total += hits
        failed_total += failed

        failure_counts[offset] = failed

        frame_times.append(
            finite_number(row["frame_ms"])
        )

        canonical.append([
            offset,
            valid,
            failed,
            possible,
            checks,
            hits
        ])

    require(
        summary["possiblePairs"] == possible_total
        and summary["distanceChecks"] == checks_total
        and summary["hits"] == hits_total
        and summary["failedStates"] == failed_total,
        "Summary accounting mismatch"
    )

    failure_path = directory / "failures.csv"

    exported_failures = Counter(
        int(row["offset_seconds"])
        for row in read_csv(failure_path)
    )

    require(
        sum(exported_failures.values()) == failed_total,
        "Failure count mismatch"
    )

    require(
        all(
            exported_failures[offset] == count
            for offset, count in failure_counts.items()
        ),
        "Failure frame mismatch"
    )

    pair_path = directory / "pairs.bin"

    expected_bytes = (
        len(frames) * HEADER.size
        + hits_total * PAIR_DTYPE.itemsize
    )

    require(
        pair_path.stat().st_size == expected_bytes,
        "Binary output size mismatch"
    )

    compute_ms = finite_number(
        summary["totalComputeMs"]
    )

    require(
        compute_ms > 0,
        "Invalid computation time"
    )

    total_ms = finite_number(
        summary["totalElapsedMs"]
    )

    peak = summary["peakWorkingSetBytes"]

    frame_signature = hashlib.sha256(
        json.dumps(
            canonical,
            separators=(",", ":")
        ).encode("utf-8")
    ).hexdigest().upper()

    return {
        "name": directory.name,

        "objects": object_count,
        "workers": workers,
        "frames": len(frames),

        "durationSeconds": duration,
        "stepSeconds": step,
        "radiusKm": radius,

        "initializationFailures":
            summary["initializationFailures"],

        "failedStates": failed_total,

        "possiblePairs": possible_total,
        "distanceChecks": checks_total,
        "hits": hits_total,

        "reductionPercent":
            100.0 * (
                1.0 - checks_total / possible_total
            ),

        "computeMs": compute_ms,
        "totalElapsedMs": total_ms,

        "framesPerSecond":
            len(frames) * 1000.0 / compute_ms,

        "p50TaskMs":
            float(np.percentile(frame_times, 50)),

        "p95TaskMs":
            float(np.percentile(frame_times, 95)),

        "p99TaskMs":
            float(np.percentile(frame_times, 99)),

        "maxTaskMs": max(frame_times),

        "maxSpeedKmS": finite_number(
            summary["maxSpeedKmS"]
        ),

        "peakWorkingSetMiB": (
            peak / 1048576.0
            if peak is not None
            else None
        ),

        "pairBinaryBytes": expected_bytes,

        "pairSha256": sha256(pair_path),

        "failureSha256": sha256(failure_path),

        "frameSignature": frame_signature
    }


# ============================================
# 3. Binary reader
# ============================================

def read_pair_frames(directory, radius):

    frames = read_csv(
        directory / "frames.csv"
    )

    path = directory / "pairs.bin"

    with path.open("rb") as file:

        for row in frames:

            header = file.read(HEADER.size)

            require(
                len(header) == HEADER.size,
                "Incomplete binary frame header"
            )

            offset, count = HEADER.unpack(header)

            require(
                offset == int(row["offset_seconds"])
                and count == int(row["hits"]),
                "Binary frame metadata mismatch"
            )

            size = count * PAIR_DTYPE.itemsize

            payload = file.read(size)

            require(
                len(payload) == size,
                "Incomplete binary pair data"
            )

            pairs = np.frombuffer(
                payload,
                dtype=PAIR_DTYPE
            )

            require(
                np.all(pairs["a"] < pairs["b"])
                and np.isfinite(
                    pairs["distance"]
                ).all()
                and np.all(pairs["distance"] >= 0)
                and np.all(
                    pairs["distance"] <= radius + 1e-9
                ),
                "Invalid proximity pair"
            )

            if len(pairs) > 1:

                ordered = (
                    (pairs["a"][1:] > pairs["a"][:-1])
                    |
                    (
                        (pairs["a"][1:] == pairs["a"][:-1])
                        &
                        (pairs["b"][1:] > pairs["b"][:-1])
                    )
                )

                require(
                    ordered.all(),
                    "Duplicate or unsorted pairs"
                )

            yield offset, pairs

        require(
            file.read(1) == b"",
            "Unexpected trailing binary data"
        )


def pair_set(pairs):
    return set(zip(
        pairs["a"].tolist(),
        pairs["b"].tolist()
    ))


def verify_identical(reference, candidate):

    for field in [
        "objects",
        "frames",
        "durationSeconds",
        "stepSeconds",
        "radiusKm",
        "initializationFailures",
        "failedStates",
        "possiblePairs",
        "distanceChecks",
        "hits",
        "pairSha256",
        "failureSha256",
        "frameSignature"
    ]:

        require(
            reference[field] == candidate[field],
            f"Parallel result mismatch: {field}"
        )


# ============================================
# 4. Step 72 cross-validation
# ============================================

def verify_step72(directory, previous_report):

    previous_directory = (
        RUNS
        / f"step72-{previous_report['runId']}"
        / "objects-32652"
    )

    old_frames = {
        int(row["offset_seconds"]): row

        for row in read_csv(
            previous_directory / "frames.csv"
        )
    }

    new_frames = {
        int(row["offset_seconds"]): row

        for row in read_csv(
            directory / "frames.csv"
        )
    }

    expected = defaultdict(list)

    for row in read_csv(
        previous_directory / "proximity-pairs.csv"
    ):

        expected[
            int(row["offset_seconds"])
        ].append((
            int(row["primary_id"]),
            int(row["secondary_id"]),
            float(row["distance_km"])
        ))

    checked_frames = 0
    checked_pairs = 0

    for offset, pairs in read_pair_frames(
        directory,
        RADIUS
    ):

        if offset not in old_frames:
            continue

        old = old_frames[offset]
        new = new_frames[offset]

        require(
            int(old["valid_objects"])
                == int(new["valid_objects"])
            and int(old["hash_checks"])
                == int(new["distance_checks"])
            and int(old["hash_hits"])
                == int(new["hits"]),
            "Step 72 frame accounting mismatch"
        )

        reference = np.array(
            expected[offset],
            dtype=PAIR_DTYPE
        )

        require(
            len(reference) == len(pairs),
            "Step 72 pair count mismatch"
        )

        require(
            np.array_equal(
                reference["a"], pairs["a"]
            )
            and np.array_equal(
                reference["b"], pairs["b"]
            ),
            "Step 72 pair identifiers mismatch"
        )

        require(
            np.allclose(
                reference["distance"],
                pairs["distance"],
                rtol=0,
                atol=1e-9
            ),
            "Step 72 distance mismatch"
        )

        checked_frames += 1
        checked_pairs += len(pairs)

    require(
        checked_frames == 25,
        "Incomplete Step 72 cross-validation"
    )

    print(
        f"[PASS] Step 72: "
        f"{checked_frames} frames, "
        f"{checked_pairs:,} pairs"
    )

    return {
        "frames": checked_frames,
        "pairOccurrences": checked_pairs,
        "matched": True
    }


# ============================================
# 5. Temporal screening validation
# ============================================

def validate_temporal(
    manifest,
    start,
    directory,
    workers
):

    count = 1000

    input_path = dataset_path(
        find_dataset(manifest, count)
    )

    duration = 3600

    fine_step = 1
    coarse_step = 60

    assumed_speed = 12.0

    numerical_margin = 1e-6

    expanded_radius = (
        RADIUS
        + assumed_speed * coarse_step
        + numerical_margin
    )

    fine_dir = directory / "temporal-fine"
    coarse_dir = directory / "temporal-expanded"

    fine = run_case(
        input_path,
        count,
        start,
        fine_dir,
        workers,
        duration,
        fine_step,
        RADIUS
    )

    coarse = run_case(
        input_path,
        count,
        start,
        coarse_dir,
        workers,
        duration,
        coarse_step,
        expanded_radius
    )

    require(
        fine["failedStates"] == 0
        and coarse["failedStates"] == 0,
        "Temporal audit has missing propagated states"
    )

    require(
        max(
            fine["maxSpeedKmS"],
            coarse["maxSpeedKmS"]
        ) <= assumed_speed,
        "Observed velocity exceeds assumed bound"
    )

    candidates = {
        offset: pair_set(pairs)

        for offset, pairs in read_pair_frames(
            coarse_dir,
            expanded_radius
        )
    }

    fine_hits = 0
    between_frame_hits = 0
    missed = 0

    for offset, pairs in read_pair_frames(
        fine_dir,
        RADIUS
    ):

        # Nearest 60-second sampling instant.

        nearest = (
            (offset + coarse_step // 2)
            // coarse_step
            * coarse_step
        )

        actual = pair_set(pairs)

        fine_hits += len(actual)

        if offset % coarse_step != 0:
            between_frame_hits += len(actual)

        missed += len(
            actual - candidates[nearest]
        )

    require(
        fine_hits > 0
        and between_frame_hits > 0,
        "Temporal test has no intermediate hits"
    )

    recall = (
        100.0 * (fine_hits - missed) / fine_hits
    )

    print(
        f"[TEMPORAL] Fine occurrences: {fine_hits:,}"
    )

    print(
        f"[TEMPORAL] Missed: {missed:,}"
    )

    print(
        f"[TEMPORAL] Sample recall: {recall:.6f}%"
    )

    return {
        "objects": count,
        "durationSeconds": duration,

        "fineStepSeconds": fine_step,
        "coarseStepSeconds": coarse_step,

        "thresholdKm": RADIUS,

        "assumedMaxSpeedKmS": assumed_speed,

        "observedMaxSpeedKmS": max(
            fine["maxSpeedKmS"],
            coarse["maxSpeedKmS"]
        ),

        "expandedRadiusKm": expanded_radius,

        "fineOccurrences": fine_hits,

        "intermediateOccurrences":
            between_frame_hits,

        "missedOccurrences": missed,

        "sampleRecallPercent": recall,

        "allFineSamplesCovered":
            missed == 0,

        "continuousSpeedBoundProven": False,

        "continuousTimeCoverageProven": False,

        "fineRun": fine,
        "coarseRun": coarse
    }


# ============================================
# 6. Repeated performance statistics
# ============================================

def summarize_runs(runs, worker_counts):

    groups = []

    for workers in worker_counts:

        group = [
            run for run in runs

            if run["workers"] == workers
        ]

        require(
            bool(group),
            "Missing worker benchmark"
        )

        def median(field):
            return statistics.median(
                run[field] for run in group
            )

        memory = [
            run["peakWorkingSetMiB"]
            for run in group

            if run["peakWorkingSetMiB"] is not None
        ]

        groups.append({
            "workers": workers,

            "repetitions": len(group),

            "medianComputeMs":
                median("computeMs"),

            "medianTotalElapsedMs":
                median("totalElapsedMs"),

            "medianFramesPerSecond":
                median("framesPerSecond"),

            "medianP95TaskMs":
                median("p95TaskMs"),

            "medianP99TaskMs":
                median("p99TaskMs"),

            "maximumPeakWorkingSetMiB": (
                max(memory)
                if len(memory) == len(group)
                else None
            )
        })

    baseline = groups[0]["medianComputeMs"]

    for group in groups:

        speedup = (
            baseline / group["medianComputeMs"]
        )

        group["speedup"] = speedup

        group["parallelEfficiencyPercent"] = (
            100.0 * speedup / group["workers"]
        )

    return groups


# ============================================
# 7. Main experiment
# ============================================

def main():

    parser = argparse.ArgumentParser()

    parser.add_argument(
        "--smoke",
        action="store_true"
    )

    parser.add_argument(
        "--repetitions",
        type=int,
        default=3
    )

    args = parser.parse_args()

    require(
        2 <= args.repetitions <= 5,
        "Repetitions must be between 2 and 5"
    )

    require(
        ENGINE.is_file(),
        "Parallel collision engine not found"
    )

    manifest = read_json(MANIFEST)

    count = 100 if args.smoke else 32652

    dataset = find_dataset(
        manifest,
        count
    )

    input_path = dataset_path(dataset)

    start = manifest["analysisStartUtc"]

    maximum_workers = min(
        12,
        os.cpu_count() or 1
    )

    worker_counts = sorted({
        worker

        for worker in [
            1, 2, 4, 6, 8, 12, maximum_workers
        ]

        if worker <= maximum_workers
    })

    if args.smoke:

        worker_counts = sorted({
            1, maximum_workers
        })

    duration = (
        600 if args.smoke else DURATION
    )

    repetitions = (
        1 if args.smoke else args.repetitions
    )

    run_id = datetime.now(timezone.utc).strftime(
        "%Y%m%d-%H%M%S-%f"
    )

    directory = RUNS / f"step73-{run_id}"

    directory.mkdir(
        parents=True,
        exist_ok=False
    )

    runs = []

    reference = None
    reference_dir = None

    # Alternate case order to reduce order bias.

    for repetition in range(1, repetitions + 1):

        order = (
            worker_counts
            if repetition % 2 == 1
            else list(reversed(worker_counts))
        )

        for workers in order:

            name = f"w{workers:02d}-r{repetition:02d}"

            case_directory = directory / name

            result = run_case(
                input_path,
                count,
                start,
                case_directory,
                workers,
                duration,
                STEP,
                RADIUS
            )

            result["repetition"] = repetition

            if reference is None:

                reference = result

                reference_dir = case_directory

            else:

                verify_identical(
                    reference,
                    result
                )

                # Keep only the canonical binary.
                # Other runs retain their recorded hashes.

                (
                    case_directory / "pairs.bin"
                ).unlink()

                print(
                    "[PASS] Binary and frame results match."
                )

            runs.append(result)

    groups = summarize_runs(
        runs,
        worker_counts
    )

    step72_validation = None
    temporal_validation = None

    previous_failures_reproduced = None

    if not args.smoke:

        previous = read_json(STEP72)

        old_dataset = next(
            row for row in previous["datasets"]

            if row["objects"] == count
        )

        require(
            previous["startUtc"] == start
            and old_dataset["datasetSha256"].upper()
                == dataset["sha256"].upper(),
            "Step 72 source mismatch"
        )

        step72_validation = verify_step72(
            reference_dir,
            previous
        )

        old_propagation = read_json(STEP69)

        require(
            old_propagation["totalObjects"] == count
            and old_propagation["frameCount"]
                == reference["frames"]
            and old_propagation["initializationFailures"] == 0
            and reference["initializationFailures"] == 0,
            "Step 69 experiment scope mismatch"
        )

        previous_failures_reproduced = (
            reference["failedStates"]
            == old_propagation["failedPropagations"]
        )

        require(
            previous_failures_reproduced,
            "Previous failure count mismatch"
        )

        temporal_validation = validate_temporal(
            manifest,
            start,
            directory,
            maximum_workers
        )

    else:

        for _, _pairs in read_pair_frames(
            reference_dir,
            RADIUS
        ):
            pass

    passed = (
        args.smoke
        or temporal_validation["allFineSamplesCovered"]
    )

    best = min(
        groups,
        key=lambda row: row["medianComputeMs"]
    )

    report = {
        "project": "ORBIT-Lab",
        "step": 73,
        "schemaVersion": "1.0.0",

        "runId": run_id,

        "completedAtUtc":
            datetime.now(timezone.utc).isoformat(),

        "platform": platform.platform(),
        "processor": platform.processor(),

        "engineSha256": sha256(ENGINE),

        "datasetSha256": dataset["sha256"],

        "startUtc": start,

        "referenceFrame": "TEME",

        "objects": count,

        "frames": duration // STEP + 1,

        "durationSeconds": duration,
        "stepSeconds": STEP,
        "thresholdKm": RADIUS,

        "parallelStrategy":
            "Bounded frame-level parallelism",

        "batchSize": 12,

        "repetitionsPerCase": repetitions,

        "smokeTest": args.smoke,

        "binaryFormat": {
            "byteOrder": "little-endian",

            "frameHeaderBytes": 12,

            "frameHeader":
                "uint32 offset, uint64 pair count",

            "pairBytes": 16,

            "pairRecord":
                "int32 idA, int32 idB, float64 distanceKm"
        },

        "canonicalBinary": (
            reference_dir / "pairs.bin"
        ).relative_to(ROOT).as_posix(),

        "referenceResult": reference,

        "scaling": groups,

        "bestWorkerCount": best["workers"],

        "bestComputeMs": best["medianComputeMs"],

        "step72CrossValidation":
            step72_validation,

        "previousFailureCountReproduced":
            previous_failures_reproduced,

        "temporalValidation":
            temporal_validation,

        "allParallelResultsIdentical": True,

        "collisionProbabilityEvaluated": False,

        "continuousTimeCoverageValidated": False,

        "runs": runs,

        "passed": passed
    }

    report_path = (
        directory / "smoke-summary.json"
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

        write_csv(SCALING, groups)

    print()
    print("========================================")
    print(" FINAL PARALLEL COLLISION BENCHMARK")
    print("========================================")

    print(
        f"{'Workers':>8} "
        f"{'Compute(ms)':>14} "
        f"{'Total(ms)':>12} "
        f"{'Speedup':>10} "
        f"{'Efficiency':>12}"
    )

    for row in groups:

        print(
            f"{row['workers']:>8} "
            f"{row['medianComputeMs']:>14.3f} "
            f"{row['medianTotalElapsedMs']:>12.3f} "
            f"{row['speedup']:>9.3f}x "
            f"{row['parallelEfficiencyPercent']:>11.2f}%"
        )

    print(f"Best worker count: {best['workers']}")

    print(
        f"Detected occurrences: "
        f"{reference['hits']:,}"
    )

    print(
        f"Failed states: "
        f"{reference['failedStates']:,}"
    )

    print(
        f"Pair reduction: "
        f"{reference['reductionPercent']:.6f}%"
    )

    print(f"Report: {report_path}")

    print(
        "RESULT:",
        "PASSED" if passed else "DIFFERENCES FOUND"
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