import argparse
import csv
import hashlib
import json
import math
import subprocess
import sys
import time

from datetime import datetime, timedelta, timezone
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parent.parent

ENGINE = (
    ROOT / "engine/build/large-scale/Release"
    / "astronomy_benchmark_engine.exe"
)

MANIFEST = (
    ROOT / "docs/datasets/spacetrack-manifest.json"
)

VALIDATION = ROOT / "docs/validation"

STEP74 = VALIDATION / "large-scale-step74.json"

REPORT = VALIDATION / "large-scale-step77.json"

SCALING = (
    VALIDATION / "step77-astronomy-scaling.csv"
)

TIMELINE = (
    VALIDATION / "step77-interference-timeline.csv"
)

RUNS = (
    ROOT / "data/processed/spacetrack/runs"
)

POSITION_SOURCE = (
    ROOT / "data/processed/visualization"
    / "step74/positions.bin"
)

SIZES = [
    100, 1000, 5000,
    10000, 20000, 32652
]

FOVS = [
    0.5, 1.0, 2.0, 5.0
]

DURATION = 1800
EXPOSURE_SECONDS = 30
WORKERS = 12


# ============================================
# 1. Common utilities
# ============================================

def require(condition, message):

    if not condition:
        raise RuntimeError(message)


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

    require(
        bool(rows),
        "Empty output table"
    )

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


def write_json(path, data):

    path.write_text(

        json.dumps(

            data,

            indent=2,

            ensure_ascii=False,

            allow_nan=False

        ) + "\n",

        encoding="utf-8"

    )


def sha256(path):

    digest = hashlib.sha256()

    with path.open("rb") as file:

        while chunk := file.read(1024 * 1024):

            digest.update(chunk)

    return digest.hexdigest().upper()


def parse_utc(value):

    return datetime.fromisoformat(
        value.replace("Z", "+00:00")
    )


def percentage(value, total):

    return (
        100.0 * value / total
        if total else None
    )


# ============================================
# 2. Verify nested datasets
# ============================================

def verify_datasets(manifest, sizes):

    datasets = {

        int(item["objects"]): item

        for item in manifest["datasets"]

    }

    largest = datasets[sizes[-1]]

    source = ROOT / largest["file"]

    source_hash = sha256(source)

    require(
        source_hash == largest["sha256"].upper(),
        "Source dataset checksum mismatch"
    )

    rows = read_csv(source)

    ids = [
        int(row["NORAD_CAT_ID"])
        for row in rows
    ]

    require(

        len(ids) == sizes[-1]

        and len(set(ids)) == len(ids),

        "Invalid catalog IDs"

    )

    for size in sizes:

        item = datasets[size]

        path = ROOT / item["file"]

        require(

            sha256(path) == item["sha256"].upper(),

            f"Dataset checksum mismatch: {size}"

        )

        require(

            read_csv(path) == rows[:size],

            f"Dataset is not a nested prefix: {size}"

        )

    return source, source_hash, ids


# ============================================
# 3. Validate engine output
# ============================================

def validate_output(
    directory,
    sizes,
    ids,
    start,
    duration,
    workers
):

    summary = read_json(
        directory / "summary.json"
    )

    require(

        summary["objects"] == sizes[-1]

        and summary["frames"] == duration + 1

        and summary["durationSeconds"] == duration

        and summary["stepSeconds"] == 1

        and summary["workers"] == workers,

        "Engine configuration mismatch"

    )

    for field in [
        "computeMs",
        "totalElapsedMs"
    ]:

        require(

            math.isfinite(summary[field])

            and summary[field] > 0,

            "Invalid engine timing"

        )

    objects = read_csv(
        directory / "objects.csv"
    )

    require(
        len(objects) == len(ids),
        "Object export count mismatch"
    )

    initialized = []

    for index, row in enumerate(objects):

        require(

            int(row["index"]) == index

            and int(row["norad_id"]) == ids[index]

            and row["initialized"] in ("0", "1"),

            "Object export order mismatch"

        )

        initialized.append(
            int(row["initialized"])
        )

    rows = read_csv(
        directory / "frames.csv"
    )

    require(

        len(rows) == (duration + 1) * len(sizes),

        "Frame count mismatch"

    )

    frames = {
        size: []
        for size in sizes
    }

    start_dt = parse_utc(start)

    for offset in range(duration + 1):

        previous_valid = 0
        previous_above = 0
        previous_size = 0

        for column, size in enumerate(sizes):

            row = rows[
                offset * len(sizes) + column
            ]

            valid = int(row["valid_objects"])

            above = int(row["above_horizon"])

            target = float(
                row["target_altitude_deg"]
            )

            solar = float(
                row["solar_altitude_deg"]
            )

            frame_ms = float(row["frame_ms"])

            require(

                int(row["offset_seconds"]) == offset

                and int(row["objects"]) == size

                and parse_utc(row["utc"])
                    == start_dt + timedelta(seconds=offset),

                "Frame identity mismatch"

            )

            require(

                0 <= above <= valid <= size

                and valid <= sum(initialized[:size])

                and 0 <= valid - previous_valid
                    <= size - previous_size

                and 0 <= above - previous_above
                    <= valid - previous_valid,

                "Invalid nested frame statistics"

            )

            require(

                math.isfinite(target)

                and math.isfinite(solar)

                and -90 <= target <= 90

                and -90 <= solar <= 90

                and math.isfinite(frame_ms)

                and frame_ms >= 0,

                "Invalid observation geometry"

            )

            eligible = target >= 20 and solar <= -18

            require(

                row["eligible"] == str(int(eligible)),

                "Observation eligibility mismatch"

            )

            if column > 0:

                first = frames[sizes[0]][offset]

                require(

                    target == first["targetAltitudeDeg"]

                    and solar == first["solarAltitudeDeg"]

                    and eligible == first["eligible"],

                    "Observation condition mismatch"

                )

            frames[size].append({

                "offset": offset,

                "utc": row["utc"],

                "valid": valid,

                "above": above,

                "targetAltitudeDeg": target,

                "solarAltitudeDeg": solar,

                "eligible": eligible,

                "frameMs": frame_ms

            })

            previous_valid = valid
            previous_above = above
            previous_size = size

    full = frames[sizes[-1]]

    eligible_frames = sum(
        row["eligible"]
        for row in full
    )

    require(

        eligible_frames == duration + 1

        and summary["eligibleFrames"] == eligible_frames,

        "Observation interval is not fully eligible"

    )

    require(

        summary["validStates"]
            == sum(row["valid"] for row in full),

        "Valid state count mismatch"

    )

    hits = []

    previous_key = (-1, -1)

    for row in read_csv(directory / "fov-hits.csv"):

        offset = int(row["offset_seconds"])

        index = int(row["index"])

        norad = int(row["norad_id"])

        angle = float(row["separation_deg"])

        key = (offset, index)

        require(

            0 <= offset <= duration

            and 0 <= index < len(ids)

            and ids[index] == norad

            and initialized[index] == 1

            and math.isfinite(angle)

            and 0 <= angle <= 2.5

            and key > previous_key

            and full[offset]["eligible"],

            "Invalid FOV hit"

        )

        hits.append(
            (offset, index, norad, angle)
        )

        previous_key = key

    require(

        len(hits)
            == summary["maximumFovHitOccurrences"],

        "FOV hit count mismatch"

    )

    return summary, frames, hits


# ============================================
# 4. Verify earlier propagation coverage
# ============================================

def verify_step74(
    source_hash,
    start,
    frames,
    duration
):

    previous = read_json(STEP74)

    require(

        previous["dataValidationPassed"]

        and previous["datasetSha256"] == source_hash

        and previous["startUtc"] == start

        and previous["objects"] == SIZES[-1]

        and previous["stepSeconds"] == 60,

        "Step 74 source mismatch"

    )

    require(

        sha256(POSITION_SOURCE)
            == previous["positionSha256"],

        "Position file checksum mismatch"

    )

    positions = np.memmap(

        POSITION_SOURCE,

        dtype="<f8",

        mode="r",

        shape=(
            previous["frames"],
            previous["objects"],
            3
        )

    )

    checked = 0

    for offset in range(0, duration + 1, 60):

        valid = int(

            np.isfinite(
                positions[offset // 60]
            ).all(axis=1).sum()

        )

        require(

            valid == frames[SIZES[-1]][offset]["valid"],

            f"Step 74 coverage mismatch: {offset}"

        )

        checked += 1

    del positions

    return checked


# ============================================
# 5. Analyze sampled interference
# ============================================

def evaluate_case(
    size,
    diameter,
    frames,
    hits,
    duration
):

    rows = frames[size]

    counts = np.zeros(
        duration + 1,
        dtype=np.int64
    )

    satellite_ids = set()

    selected_hits = []

    for offset, index, norad, angle in hits:

        if index >= size:
            continue

        if angle > diameter / 2:
            continue

        counts[offset] += 1

        satellite_ids.add(norad)

        selected_hits.append(
            (offset, norad)
        )

    above = np.asarray([
        row["above"]
        for row in rows
    ])

    valid = np.asarray([
        row["valid"]
        for row in rows
    ])

    require(

        np.all(counts <= above),

        "FOV hits exceed above-horizon objects"

    )

    affected = counts > 0

    exposure_count = (
        duration // EXPOSURE_SECONDS
    )

    # Non-overlapping 30-second exposures.
    # Each exposure uses [start, end) samples.

    exposure_hits = set()

    incomplete_exposures = set()

    for start in range(
        0,
        duration,
        EXPOSURE_SECONDS
    ):

        end = start + EXPOSURE_SECONDS

        exposure_id = (
            start // EXPOSURE_SECONDS
        )

        if affected[start:end].any():

            exposure_hits.add(exposure_id)

        if (valid[start:end] < size).any():

            incomplete_exposures.add(exposure_id)

    result = {

        "objects": size,

        "fovDiameterDeg": diameter,

        "samples": duration + 1,

        "validStates": int(valid.sum()),

        "invalidStates": int(
            size * (duration + 1) - valid.sum()
        ),

        "fovHitOccurrences": int(counts.sum()),

        "uniqueInterferingObjects":
            len(satellite_ids),

        "affectedSamples": int(
            affected.sum()
        ),

        "sampleInterferencePercent": percentage(

            int(affected.sum()),

            duration + 1

        ),

        "maximumSimultaneousObjects":
            int(counts.max()),

        "exposureSeconds": EXPOSURE_SECONDS,

        "exposureCount": exposure_count,

        "affectedExposures":
            len(exposure_hits),

        "affectedExposurePercent": percentage(

            len(exposure_hits),

            exposure_count

        ),

        "incompleteCoverageExposures":
            len(incomplete_exposures)

    }


    # Compare coarser grids against the 1-second grid.

    for interval in (5, 10):

        coarse_ids = {

            norad

            for offset, norad in selected_hits

            if offset % interval == 0

        }

        coarse_exposures = {

            offset // EXPOSURE_SECONDS

            for offset, norad in selected_hits

            if offset < duration

            and offset % interval == 0

        }

        require(

            coarse_ids.issubset(satellite_ids)

            and coarse_exposures.issubset(exposure_hits),

            "Coarse sampling consistency failure"

        )

        prefix = f"step{interval}s"

        result.update({

            f"{prefix}UniqueObjects":
                len(coarse_ids),

            f"{prefix}ObjectRecallPercent": percentage(

                len(coarse_ids),

                len(satellite_ids)

            ),

            f"{prefix}AffectedExposures":
                len(coarse_exposures),

            f"{prefix}ExposureRecallPercent": percentage(

                len(coarse_exposures),

                len(exposure_hits)

            ),

            f"{prefix}MissedAffectedExposures":

                len(exposure_hits - coarse_exposures)

        })

    return result, counts


# ============================================
# 6. Validate monotonic results
# ============================================

def verify_monotonic(results, sizes):

    indexed = {

        (row["objects"], row["fovDiameterDeg"]): row

        for row in results

    }

    fields = [

        "fovHitOccurrences",

        "uniqueInterferingObjects",

        "affectedSamples",

        "affectedExposures",

        "maximumSimultaneousObjects"

    ]

    for field in fields:

        for size in sizes:

            values = [

                indexed[size, fov][field]

                for fov in FOVS

            ]

            require(

                values == sorted(values),

                f"FOV monotonicity failure: {field}"

            )

        for fov in FOVS:

            values = [

                indexed[size, fov][field]

                for size in sizes

            ]

            require(

                values == sorted(values),

                f"Catalog monotonicity failure: {field}"

            )


# ============================================
# 7. Main experiment
# ============================================

def main():

    parser = argparse.ArgumentParser()

    parser.add_argument(
        "--smoke",
        action="store_true"
    )

    args = parser.parse_args()

    require(

        ENGINE.is_file(),

        "Astronomy benchmark engine missing"

    )

    sizes = [100] if args.smoke else SIZES

    duration = 60 if args.smoke else DURATION

    workers = WORKERS

    manifest = read_json(MANIFEST)

    source, source_hash, ids = (
        verify_datasets(manifest, sizes)
    )

    start = manifest["analysisStartUtc"]

    run_id = datetime.now(
        timezone.utc
    ).strftime("%Y%m%d-%H%M%S-%f")

    directory = RUNS / f"step77-{run_id}"

    directory.parent.mkdir(
        parents=True,
        exist_ok=True
    )

    wall_start = time.perf_counter()

    subprocess.run(

        [

            str(ENGINE),

            str(source),

            start,

            str(directory),

            str(duration),

            str(workers)

        ],

        cwd=ROOT,

        check=True

    )

    engine_wall_ms = (
        time.perf_counter() - wall_start
    ) * 1000

    summary, frames, hits = validate_output(

        directory,

        sizes,

        ids,

        start,

        duration,

        workers

    )

    checked_previous_frames = None

    if not args.smoke:

        checked_previous_frames = verify_step74(

            source_hash,

            start,

            frames,

            duration

        )

    results = []

    case_counts = {}

    for size in sizes:

        for diameter in FOVS:

            result, counts = evaluate_case(

                size,

                diameter,

                frames,

                hits,

                duration

            )

            results.append(result)

            case_counts[size, diameter] = counts

    verify_monotonic(
        results,
        sizes
    )

    if not args.smoke:

        require(

            len(hits) > 0,

            "Full experiment contains no FOV hits"

        )

    largest = frames[sizes[-1]]

    timeline = []

    for offset, row in enumerate(largest):

        timeline.append({

            "offset_seconds": offset,

            "utc": row["utc"],

            "eligible": int(row["eligible"]),

            "valid_objects": row["valid"],

            "invalid_objects":
                sizes[-1] - row["valid"],

            "above_horizon": row["above"],

            "target_altitude_deg":
                row["targetAltitudeDeg"],

            "solar_altitude_deg":
                row["solarAltitudeDeg"],

            "hits_fov_0_5_deg": int(
                case_counts[sizes[-1], 0.5][offset]
            ),

            "hits_fov_1_deg": int(
                case_counts[sizes[-1], 1.0][offset]
            ),

            "hits_fov_2_deg": int(
                case_counts[sizes[-1], 2.0][offset]
            ),

            "hits_fov_5_deg": int(
                case_counts[sizes[-1], 5.0][offset]
            )

        })

    local_timeline = directory / "timeline.csv"

    write_csv(
        local_timeline,
        timeline
    )

    report = {

        "project": "ORBIT-Lab",

        "step": 77,

        "schemaVersion": "1.0.0",

        "runId": run_id,

        "completedAtUtc":
            datetime.now(timezone.utc).isoformat(),

        "datasetSha256": source_hash,

        "engineSha256": sha256(ENGINE),

        "hitFileSha256": sha256(
            directory / "fov-hits.csv"
        ),

        "timelineSha256": sha256(
            local_timeline
        ),

        "observer": {

            "name": "Kitt Peak National Observatory",

            "latitudeDeg": 31.9647777777778,

            "longitudeDeg": -111.5995,

            "altitudeKm": 2.062,

            "altitudeDatumAssumption":
                "Geoid height used as ellipsoid height approximation",

            "sourceUrl":

                "https://pds.nasa.gov/ds-view/pds/viewContext.jsp"
                "?identifier=urn:nasa:pds:context:facility:observatory.kpno"

        },

        "target": {

            "id": "M42",

            "name": "Orion Nebula",

            "rightAscensionDeg": 83.82,

            "declinationDeg": -5.3875,

            "referenceFrame": "ICRS",

            "sourceUrl":
                "https://simbad.harvard.edu/simbad/sim-id?Ident=M42"

        },

        "startUtc": start,

        "endUtc": (

            parse_utc(start)

            + timedelta(seconds=duration)

        ).isoformat(),

        "durationSeconds": duration,

        "stepSeconds": 1,

        "minimumTargetAltitudeDeg": 20,

        "maximumSolarAltitudeDeg": -18,

        "fovShape": "circular",

        "fovDiameterDegrees": FOVS,

        "subsetSizes": sizes,

        "exposureSeconds": EXPOSURE_SECONDS,

        "experimentCount": len(results),

        "engineSummary": summary,

        "engineWallMs": engine_wall_ms,

        "minimumTargetAltitudeDegObserved": min(

            row["targetAltitudeDeg"]

            for row in largest

        ),

        "maximumSolarAltitudeDegObserved": max(

            row["solarAltitudeDeg"]

            for row in largest

        ),

        "previousCoverageFramesChecked":
            checked_previous_frames,

        "results": results,

        "monotonicityValidated": True,

        "approximateFrameTransformUsed": True,

        "brightnessEvaluated": False,

        "eclipseEvaluated": False,

        "continuousCrossingCoverageProven": False,

        "imageDamageEvaluated": False,

        "smokeTest": args.smoke,

        "passed": True

    }

    if args.smoke:

        report_path = directory / "smoke-summary.json"

    else:

        report_path = REPORT

        write_csv(
            SCALING,
            results
        )

        write_csv(
            TIMELINE,
            timeline
        )

        require(

            sha256(TIMELINE)
                == report["timelineSha256"],

            "Timeline export checksum mismatch"

        )

    write_json(
        report_path,
        report
    )

    print()
    print("========================================")
    print(" ORBIT-Lab Astronomy Evaluation")
    print("========================================")

    print(f"Objects: {sizes[-1]:,}")

    print(f"Experiments: {len(results)}")

    print(f"Eligible frames: {summary['eligibleFrames']}")

    for row in results:

        print(

            f"{row['objects']:>6,} objects | "

            f"FOV {row['fovDiameterDeg']:>3.1f} deg | "

            f"Hits {row['fovHitOccurrences']:>7,} | "

            f"Exposure interference "

            f"{row['affectedExposurePercent']:>7.3f}%"

        )

    print(f"Report: {report_path}")

    print("RESULT: VALIDATION PASSED")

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