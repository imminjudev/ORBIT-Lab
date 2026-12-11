import argparse
import csv
import hashlib
import json
import math
import statistics
import sys

from datetime import datetime, timezone
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parent.parent

VALIDATION = ROOT / "docs/validation"

DATA = ROOT / "data/processed/visualization"

REPORT = VALIDATION / "large-scale-step76.json"

SCALING = VALIDATION / "step76-rendering-scaling.csv"

SIZES = [
    100,
    1000,
    5000,
    10000,
    20000,
    32652
]

REPETITIONS = 3
SOURCE_FRAMES = 10


def require(condition, message):

    if not condition:
        raise RuntimeError(message)


def read_json(path):

    return json.loads(
        path.read_text(encoding="utf-8-sig")
    )


def sha256(path):

    digest = hashlib.sha256()

    with path.open("rb") as file:

        while chunk := file.read(1024 * 1024):

            digest.update(chunk)

    return digest.hexdigest().upper()


def close(actual, expected):

    require(
        math.isclose(
            actual,
            expected,
            rel_tol=1e-8,
            abs_tol=1e-6
        ),
        f"Measurement mismatch: {actual} != {expected}"
    )


def calculate(values):

    array = np.asarray(
        values,
        dtype=np.float64
    )

    require(
        array.ndim == 1
        and array.size > 0
        and np.isfinite(array).all()
        and np.all(array >= 0),
        "Invalid measurement samples"
    )

    return {

        "samples": int(array.size),

        "mean": float(array.mean()),

        "p50": float(np.percentile(array, 50)),

        "p95": float(np.percentile(array, 95)),

        "p99": float(np.percentile(array, 99)),

        "max": float(array.max())

    }


def verify_statistics(stored, values):

    computed = calculate(values)

    require(
        stored["samples"] == computed["samples"],
        "Sample count mismatch"
    )

    for key in [
        "mean", "p50", "p95", "p99", "max"
    ]:

        close(
            stored[key],
            computed[key]
        )


def create_cases():

    cases = []

    for size in SIZES:

        cases.append(
            ("Entity", size, False)
        )

        cases.append(
            ("PointPrimitive", size, False)
        )

    cases.append(
        ("PointPrimitive", SIZES[-1], True)
    )

    return cases


def verify_sources(browser):

    step74 = read_json(
        VALIDATION / "large-scale-step74.json"
    )

    step75 = read_json(
        VALIDATION / "large-scale-step75.json"
    )

    require(
        step74["dataValidationPassed"]
        and step75["dataValidationPassed"],
        "Previous validation incomplete"
    )

    require(
        browser["datasetSha256"]
        == step74["datasetSha256"]
        == step75["datasetSha256"],
        "Dataset provenance mismatch"
    )

    require(
        browser["startUtc"] == step74["startUtc"]
        and browser["sourceObjectCount"] == SIZES[-1]
        and step74["objects"] == SIZES[-1]
        and browser["sourcePairOccurrences"]
            == step75["verifiedPairOccurrences"],
        "Source configuration mismatch"
    )

    position_path = (
        DATA / "step74/positions.bin"
    )

    catalog_path = (
        DATA / "step74/catalog.json"
    )

    timeline_path = (
        DATA / "step75/timeline.json"
    )

    require(
        sha256(position_path)
        == step74["positionSha256"],
        "Position file hash mismatch"
    )

    require(
        sha256(catalog_path)
        == step74["catalogSha256"],
        "Catalog hash mismatch"
    )

    require(
        sha256(timeline_path)
        == step75["timelineSha256"],
        "Timeline hash mismatch"
    )

    positions = np.memmap(

        position_path,

        dtype="<f8",

        mode="r",

        shape=(
            step74["frames"],
            SIZES[-1],
            3
        )

    )

    valid = np.isfinite(
        positions[:SOURCE_FRAMES]
    ).all(axis=2)

    counts = {

        size: valid[:, :size].sum(
            axis=1
        ).tolist()

        for size in SIZES

    }

    del positions

    return step74, step75, counts


def verify_configuration(browser):

    require(
        browser["project"] == "ORBIT-Lab"
        and browser["step"] == 76
        and browser["completed"] is True,
        "Incomplete browser report"
    )

    settings = browser["settings"]

    expected = {

        "sizes": SIZES,

        "repetitions": REPETITIONS,

        "warmupMs": 2000,

        "measurementMs": 5000,

        "updateIntervalMs": 500,

        "width": 960,

        "height": 540,

        "sourceFrames": SOURCE_FRAMES,

        "lineCount": 200

    }

    require(
        settings == expected,
        "Benchmark settings mismatch"
    )

    require(
        browser["sourceFrameIndices"]
        == list(range(SOURCE_FRAMES)),
        "Source frame mismatch"
    )

    environment = browser["environment"]

    require(
        environment["cesiumVersion"].split(".")[:2]
        == ["1", "124"],
        "Unexpected Cesium version"
    )

    require(
        environment["canvasWidth"] == 960
        and environment["canvasHeight"] == 540,
        "Render resolution mismatch"
    )

    require(
        browser["gpuExecutionTimeMeasured"] is False
        and browser["fullApplicationPerformanceMeasured"]
            is False,
        "Invalid measurement scope"
    )


def verify_run(run, valid_counts):

    raw = run["raw"]

    intervals = raw["frameIntervalsMs"]

    submissions = raw["cpuSubmissionMs"]

    updates = raw["updateSamplesMs"]

    slots = raw["appliedSlots"]

    require(
        len(intervals)
        == len(submissions)
        == run["renderedFrames"]
        and len(intervals) > 0,
        "Frame accounting mismatch"
    )

    require(
        len(slots)
        == len(updates)
        == run["appliedUpdates"]
        and 1 <= len(slots) <= SOURCE_FRAMES,
        "Update accounting mismatch"
    )

    require(
        slots == sorted(set(slots))
        and all(
            isinstance(slot, int)
            and 0 <= slot < SOURCE_FRAMES
            for slot in slots
        ),
        "Invalid applied update sequence"
    )

    require(
        run["expectedUpdates"] == SOURCE_FRAMES
        and run["missedUpdates"]
            == SOURCE_FRAMES - len(slots),
        "Missed update mismatch"
    )

    expected_counts = [

        valid_counts[run["count"]][slot]

        for slot in slots

    ]

    require(
        run["minimumVisibleObjects"]
            == min(expected_counts)
        and run["maximumVisibleObjects"]
            == max(expected_counts),
        "Visible object count mismatch"
    )

    elapsed = run["elapsedMs"]

    require(
        math.isfinite(elapsed)
        and elapsed >= 5000,
        "Insufficient measurement time"
    )

    close(
        sum(intervals),
        elapsed
    )

    close(
        run["fps"],
        len(intervals) * 1000 / elapsed
    )

    verify_statistics(
        run["frameTime"],
        intervals
    )

    verify_statistics(
        run["cpuSubmission"],
        submissions
    )

    verify_statistics(
        run["updateTime"],
        updates
    )

    require(
        math.isfinite(run["creationMs"])
        and run["creationMs"] >= 0,
        "Invalid creation measurement"
    )

    for key in [
        "heapBeforeBytes",
        "heapAfterBytes"
    ]:

        value = run[key]

        require(
            value is None
            or (
                math.isfinite(value)
                and value >= 0
            ),
            "Invalid heap measurement"
        )


def summarize(runs, cases):

    results = []

    for method, size, lines in cases:

        group = [

            run for run in runs

            if (
                run["method"],
                run["count"],
                run["lines"]
            ) == (method, size, lines)

        ]

        require(
            sorted(
                run["repetition"]
                for run in group
            ) == [1, 2, 3],
            "Missing repeated measurements"
        )

        def median(values):

            return statistics.median(values)

        heap_values = [

            run[key]

            for run in group

            for key in [
                "heapBeforeBytes",
                "heapAfterBytes"
            ]

            if run[key] is not None

        ]

        results.append({

            "method": method,

            "count": size,

            "lines": lines,

            "repetitions": len(group),

            "medianFps": median(
                run["fps"]
                for run in group
            ),

            "medianP50FrameMs": median(
                run["frameTime"]["p50"]
                for run in group
            ),

            "medianP95FrameMs": median(
                run["frameTime"]["p95"]
                for run in group
            ),

            "medianP99FrameMs": median(
                run["frameTime"]["p99"]
                for run in group
            ),

            "medianCpuSubmissionMs": median(
                run["cpuSubmission"]["mean"]
                for run in group
            ),

            "medianUpdateMs": median(
                run["updateTime"]["mean"]
                for run in group
            ),

            "medianCreationMs": median(
                run["creationMs"]
                for run in group
            ),

            "maximumMissedUpdates": max(
                run["missedUpdates"]
                for run in group
            ),

            "maximumObservedJsHeapMiB": (

                max(heap_values) / 1048576

                if len(heap_values) == len(group) * 2

                else None

            )

        })

    return results


def main():

    parser = argparse.ArgumentParser()

    parser.add_argument(
        "browser_report",
        type=Path
    )

    args = parser.parse_args()

    browser = read_json(
        args.browser_report
    )

    verify_configuration(browser)

    step74, step75, valid_counts = (
        verify_sources(browser)
    )

    cases = create_cases()

    runs = browser["runs"]

    expected_runs = len(cases) * REPETITIONS

    require(
        len(runs)
        == browser["experimentCount"]
        == expected_runs,
        "Experiment count mismatch"
    )

    for run in runs:

        require(
            (
                run["method"],
                run["count"],
                run["lines"]
            ) in cases,
            "Unknown benchmark case"
        )

        verify_run(
            run,
            valid_counts
        )

    api = browser["api"]

    require(
        len(api["positionSamplesMs"])
        == len(api["conjunctionSamplesMs"])
        == SOURCE_FRAMES,
        "API sample count mismatch"
    )

    require(
        api["positionFrameBytes"]
        == step74["frameBytes"],
        "API frame size mismatch"
    )

    verify_statistics(
        api["position"],
        api["positionSamplesMs"]
    )

    verify_statistics(
        api["conjunction"],
        api["conjunctionSamplesMs"]
    )

    scaling = summarize(
        runs,
        cases
    )

    require(
        len(browser["scaling"]) == len(scaling),
        "Scaling result count mismatch"
    )

    for actual, expected in zip(
        browser["scaling"],
        scaling
    ):

        for key, value in expected.items():

            if value is None:

                require(
                    actual[key] is None,
                    "Unavailable value mismatch"
                )

            elif isinstance(value, (str, bool, int)):

                require(
                    actual[key] == value,
                    f"Scaling mismatch: {key}"
                )

            else:

                close(
                    actual[key],
                    value
                )

    comparison = []

    for size in SIZES:

        entity = next(
            row for row in scaling

            if row["count"] == size
            and row["method"] == "Entity"
        )

        primitive = next(
            row for row in scaling

            if row["count"] == size
            and row["method"] == "PointPrimitive"
            and not row["lines"]
        )

        comparison.append({

            "objects": size,

            "entityFps": entity["medianFps"],

            "primitiveFps": primitive["medianFps"],

            "fpsRatio":

                primitive["medianFps"]
                / entity["medianFps"],

            "cpuTimeRatio": (

                entity["medianCpuSubmissionMs"]
                / primitive["medianCpuSubmissionMs"]

                if primitive["medianCpuSubmissionMs"] > 0

                else None

            )

        })

    without_lines = next(
        row for row in scaling

        if row["method"] == "PointPrimitive"
        and row["count"] == SIZES[-1]
        and not row["lines"]
    )

    with_lines = next(
        row for row in scaling
        if row["lines"]
    )

    line_comparison = {

        "withoutLinesFps":
            without_lines["medianFps"],

        "withLinesFps":
            with_lines["medianFps"],

        "fpsReductionPercent":

            100 * (
                1 - with_lines["medianFps"]
                / without_lines["medianFps"]
            )

    }

    browser.update({

        "browserReportSha256":
            sha256(args.browser_report),

        "sourcePositionSha256":
            step74["positionSha256"],

        "sourcePairSha256":
            step75["pairSha256"],

        "validatedAtUtc":
            datetime.now(timezone.utc).isoformat(),

        "scaling": scaling,

        "comparison": comparison,

        "lineComparison": line_comparison,

        "measurementConsistencyValidated": True,

        "renderingPerformanceEvaluated": True,

        "performanceThresholdApplied": False,

        "passed": True

    })

    REPORT.write_text(

        json.dumps(

            browser,

            indent=2,

            ensure_ascii=False,

            allow_nan=False

        ) + "\n",

        encoding="utf-8"

    )

    with SCALING.open(

        "w",

        encoding="utf-8-sig",

        newline=""

    ) as file:

        writer = csv.DictWriter(

            file,

            fieldnames=list(scaling[0])

        )

        writer.writeheader()

        writer.writerows(scaling)

    print()
    print("========================================")
    print(" ORBIT-Lab Rendering Performance")
    print("========================================")

    print(f"Experiments: {len(runs)}")
    print("Resolution: 960 x 540")

    for row in comparison:

        print(
            f"{row['objects']:>6,} objects | "
            f"Entity: {row['entityFps']:.2f} FPS | "
            f"Primitive: {row['primitiveFps']:.2f} FPS | "
            f"Ratio: {row['fpsRatio']:.3f}x"
        )

    print()

    print(
        "Line comparison:",
        json.dumps(line_comparison)
    )

    print(f"Report: {REPORT}")

    print("RESULT: MEASUREMENT VALIDATION PASSED")

    return 0


if __name__ == "__main__":

    try:

        sys.exit(main())

    except Exception as error:

        print(
            f"[ERROR] {error}",
            file=sys.stderr
        )

        sys.exit(1)