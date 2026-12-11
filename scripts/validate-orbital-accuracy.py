import csv
import hashlib
import json
import math
import platform
import subprocess
import sys

from datetime import datetime, timezone, timedelta
from pathlib import Path

import numpy as np
import sgp4

from sgp4.api import Satrec, SatrecArray, WGS72
from sgp4.api import jday, accelerated, SGP4_ERRORS


ROOT = Path(__file__).resolve().parent.parent

ENGINE = (
    ROOT / "engine/build/large-scale/Release/accuracy_engine.exe"
)

INPUT = (
    ROOT / "data/processed/spacetrack/objects_all.csv"
)

MANIFEST = (
    ROOT / "docs/datasets/spacetrack-manifest.json"
)

PREVIOUS_REPORT = (
    ROOT / "docs/validation/large-scale-step70.json"
)

REPORT = (
    ROOT / "docs/validation/large-scale-step71.json"
)

DURATION = 86400
FULL_STEP = 3600
DETAIL_STEP = 60
BATCH_SIZE = 512

# Engineering tolerances, not physical accuracy targets.

POSITION_TOLERANCE_M = 10.0
VELOCITY_TOLERANCE_MPS = 0.01

STATE_DTYPE = np.dtype([
    ("norad_id", "<i4"),
    ("offset", "<u4"),
    ("status", "<i4"),
    ("position", "<f8", (3,)),
    ("velocity", "<f8", (3,))
])

assert STATE_DTYPE.itemsize == 60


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
    with path.open("r", encoding="utf-8-sig") as file:
        return json.load(file)


def read_csv(path):
    with path.open(
        "r",
        encoding="utf-8-sig",
        newline=""
    ) as file:
        return list(csv.DictReader(file))


def write_csv(path, rows, fields):
    with path.open(
        "w",
        encoding="utf-8-sig",
        newline=""
    ) as file:
        writer = csv.DictWriter(
            file,
            fieldnames=fields
        )

        writer.writeheader()
        writer.writerows(rows)


def parse_utc(text):
    import re

    normalized = text.strip().replace("Z", "+00:00")

    # Normalize fractional seconds for Python 3.10.
    normalized = re.sub(
        r"\.(\d+)",
        lambda match: "." + match.group(1)[:6].ljust(6, "0"),
        normalized,
        count=1
    )

    value = datetime.fromisoformat(normalized)

    if value.tzinfo is None:
        value = value.replace(tzinfo=timezone.utc)

    return value.astimezone(timezone.utc)


def format_utc(value):
    return value.isoformat().replace("+00:00", "Z")


# ============================================
# Reference SGP4 initialization
# ============================================

def create_reference_satellite(row):

    epoch = parse_utc(row["EPOCH"])

    origin = datetime(
        1949, 12, 31,
        tzinfo=timezone.utc
    )

    epoch_days = (
        epoch - origin
    ).total_seconds() / 86400.0

    rev_day_to_rad_min = (
        2.0 * math.pi / 1440.0
    )

    norad_id = int(row["NORAD_CAT_ID"])

    library_id = (
        norad_id if norad_id <= 99999 else 0
    )

    sat = Satrec()

    sat.sgp4init(
        WGS72,
        "i",
        library_id,
        epoch_days,

        float(row["BSTAR"]),

        float(row["MEAN_MOTION_DOT"])
        * rev_day_to_rad_min / 1440.0,

        float(row["MEAN_MOTION_DDOT"])
        * rev_day_to_rad_min / (1440.0 ** 2),

        float(row["ECCENTRICITY"]),

        math.radians(
            float(row["ARG_OF_PERICENTER"])
        ),

        math.radians(
            float(row["INCLINATION"])
        ),

        math.radians(
            float(row["MEAN_ANOMALY"])
        ),

        float(row["MEAN_MOTION"])
        * rev_day_to_rad_min,

        math.radians(
            float(row["RA_OF_ASC_NODE"])
        )
    )

    if sat.error != 0:
        return None

    return sat


def create_julian_dates(start, offsets):

    jd, fraction = jday(
        start.year,
        start.month,
        start.day,
        start.hour,
        start.minute,
        start.second + start.microsecond / 1e6
    )

    fractions = (
        fraction + offsets / 86400.0
    )

    days = np.floor(fractions)

    return (
        np.ascontiguousarray(
            jd + days,
            dtype=np.float64
        ),
        np.ascontiguousarray(
            fractions - days,
            dtype=np.float64
        )
    )


# ============================================
# Statistical evaluation
# ============================================

def error_statistics(values):

    values = np.asarray(values)

    values = values[np.isfinite(values)]

    if values.size == 0:
        return {
            "samples": 0,
            "mean": None,
            "rmse": None,
            "p50": None,
            "p95": None,
            "p99": None,
            "max": None
        }

    return {
        "samples": int(values.size),
        "mean": float(np.mean(values)),
        "rmse": float(np.sqrt(
            np.mean(values ** 2)
        )),
        "p50": float(np.percentile(values, 50)),
        "p95": float(np.percentile(values, 95)),
        "p99": float(np.percentile(values, 99)),
        "max": float(np.max(values))
    }


def describe_status(code):

    code = int(code)

    custom = {
        0: "Success",
        -1: "Initialization failed",
        -2: "Unknown ORBIT-Lab error",
        -3: "Non-finite state"
    }

    return custom.get(
        code,
        SGP4_ERRORS.get(code, "Unknown status")
    )


# ============================================
# C++ output generation
# ============================================

def run_cpp_engine(
    input_path,
    start_text,
    step,
    output_path
):
    subprocess.run(
        [
            str(ENGINE),
            str(input_path),
            start_text,
            str(DURATION),
            str(step),
            str(output_path)
        ],
        cwd=ROOT,
        check=True
    )


# ============================================
# State comparison
# ============================================

def compare_states(
    name,
    rows,
    cpp_path,
    start,
    step,
    output_directory
):
    object_count = len(rows)

    offsets = np.arange(
        0,
        DURATION + 1,
        step,
        dtype=np.uint32
    )

    frame_count = len(offsets)

    expected_bytes = (
        object_count
        * frame_count
        * STATE_DTYPE.itemsize
    )

    require(
        cpp_path.stat().st_size == expected_bytes,
        "C++ binary size mismatch"
    )

    cpp = np.memmap(
        cpp_path,
        dtype=STATE_DTYPE,
        mode="r",
        shape=(object_count, frame_count)
    )

    expected_ids = np.array(
        [int(row["NORAD_CAT_ID"]) for row in rows],
        dtype=np.int32
    )

    require(
        np.all(
            cpp["norad_id"] ==
            expected_ids[:, None]
        ),
        "C++ NORAD ID order mismatch"
    )

    require(
        np.all(cpp["offset"] == offsets[None, :]),
        "C++ frame offset mismatch"
    )

    jd, fr = create_julian_dates(start, offsets)

    reference_codes = np.full(
        (object_count, frame_count),
        -1,
        dtype=np.int32
    )

    position_errors = np.full(
        (object_count, frame_count),
        np.nan,
        dtype=np.float64
    )

    velocity_errors = np.full_like(
        position_errors,
        np.nan
    )

    for begin in range(
        0,
        object_count,
        BATCH_SIZE
    ):

        end = min(
            begin + BATCH_SIZE,
            object_count
        )

        satellites = []
        indexes = []

        for index in range(begin, end):

            sat = create_reference_satellite(
                rows[index]
            )

            if sat is not None:
                satellites.append(sat)
                indexes.append(index)

        if not satellites:
            continue

        indexes = np.asarray(
            indexes,
            dtype=np.int64
        )

        reference = SatrecArray(satellites)

        codes, positions, velocities = (
            reference.sgp4(jd, fr)
        )

        codes = codes.astype(np.int32)

        finite_reference = (
            np.isfinite(positions).all(axis=2)
            & np.isfinite(velocities).all(axis=2)
        )

        codes[
            (codes == 0) & ~finite_reference
        ] = -3

        reference_codes[indexes] = codes

        cpp_batch = cpp[indexes]

        finite_cpp = (
            np.isfinite(
                cpp_batch["position"]
            ).all(axis=2)

            & np.isfinite(
                cpp_batch["velocity"]
            ).all(axis=2)
        )

        require(
            not np.any(
                (cpp_batch["status"] == 0)
                & ~finite_cpp
            ),
            "Non-finite successful C++ state"
        )

        valid = (
            (cpp_batch["status"] == 0)
            & (codes == 0)
        )

        position_diff = np.full(
            valid.shape,
            np.nan
        )

        velocity_diff = np.full(
            valid.shape,
            np.nan
        )

        # Convert km to m.

        position_diff[valid] = (
            np.linalg.norm(
                cpp_batch["position"][valid]
                - positions[valid],
                axis=1
            ) * 1000.0
        )

        # Convert km/s to m/s.

        velocity_diff[valid] = (
            np.linalg.norm(
                cpp_batch["velocity"][valid]
                - velocities[valid],
                axis=1
            ) * 1000.0
        )

        position_errors[indexes] = position_diff
        velocity_errors[indexes] = velocity_diff

        if end % 4096 == 0 or end == object_count:
            print(
                f"[REFERENCE] {name}: "
                f"{end}/{object_count}"
            )

    cpp_codes = cpp["status"]

    matches = cpp_codes == reference_codes

    jointly_valid = (
        (cpp_codes == 0)
        & (reference_codes == 0)
    )

    require(
        np.isfinite(
            position_errors[jointly_valid]
        ).all(),
        "Invalid position error"
    )

    require(
        np.isfinite(
            velocity_errors[jointly_valid]
        ).all(),
        "Invalid velocity error"
    )

    exceeds = jointly_valid & (
        (position_errors > POSITION_TOLERANCE_M)
        | (velocity_errors > VELOCITY_TOLERANCE_MPS)
    )

    issues = ~matches | exceeds

    # ========================================
    # Error metrics for each simulation frame
    # ========================================

    frame_rows = []

    for frame_index, offset in enumerate(offsets):

        position_stats = error_statistics(
            position_errors[:, frame_index]
        )

        velocity_stats = error_statistics(
            velocity_errors[:, frame_index]
        )

        frame_rows.append({
            "offset_seconds": int(offset),

            "utc": format_utc(
                start + timedelta(seconds=int(offset))
            ),

            "compared_states":
                position_stats["samples"],

            "position_rmse_m":
                position_stats["rmse"],

            "position_p95_m":
                position_stats["p95"],

            "position_max_m":
                position_stats["max"],

            "velocity_rmse_mps":
                velocity_stats["rmse"],

            "velocity_max_mps":
                velocity_stats["max"],

            "status_mismatches": int(
                np.count_nonzero(
                    ~matches[:, frame_index]
                )
            )
        })

    write_csv(
        output_directory / f"{name}-frames.csv",
        frame_rows,
        list(frame_rows[0].keys())
    )

    # ========================================
    # Save every out-of-tolerance or
    # status-mismatch sample
    # ========================================

    issue_fields = [
        "norad_id",
        "offset_seconds",
        "cpp_status",
        "reference_status",
        "position_error_m",
        "velocity_error_mps"
    ]

    with (
        output_directory / f"{name}-issues.csv"
    ).open(
        "w",
        encoding="utf-8-sig",
        newline=""
    ) as file:

        writer = csv.DictWriter(
            file,
            fieldnames=issue_fields
        )

        writer.writeheader()

        for object_index, frame_index in np.argwhere(
            issues
        ):

            position_error = position_errors[
                object_index, frame_index
            ]

            velocity_error = velocity_errors[
                object_index, frame_index
            ]

            writer.writerow({
                "norad_id": int(
                    expected_ids[object_index]
                ),

                "offset_seconds": int(
                    offsets[frame_index]
                ),

                "cpp_status": int(
                    cpp_codes[object_index, frame_index]
                ),

                "reference_status": int(
                    reference_codes[
                        object_index, frame_index
                    ]
                ),

                "position_error_m": (
                    float(position_error)
                    if np.isfinite(position_error)
                    else ""
                ),

                "velocity_error_mps": (
                    float(velocity_error)
                    if np.isfinite(velocity_error)
                    else ""
                )
            })

    # ========================================
    # Failed object details
    # ========================================

    affected = np.flatnonzero(
        np.any(
            (cpp_codes != 0)
            | (reference_codes != 0),
            axis=1
        )
    )

    failure_rows = []

    for index in affected:

        cpp_failed = np.flatnonzero(
            cpp_codes[index] != 0
        )

        ref_failed = np.flatnonzero(
            reference_codes[index] != 0
        )

        cpp_first = (
            int(cpp_codes[index, cpp_failed[0]])
            if cpp_failed.size else None
        )

        ref_first = (
            int(reference_codes[index, ref_failed[0]])
            if ref_failed.size else None
        )

        failure_rows.append({
            "noradId": int(expected_ids[index]),

            "cppFailures": int(cpp_failed.size),
            "referenceFailures": int(ref_failed.size),

            "cppFirstError": cpp_first,
            "referenceFirstError": ref_first,

            "cppFirstFailureOffset": (
                int(offsets[cpp_failed[0]])
                if cpp_failed.size else None
            ),

            "referenceFirstFailureOffset": (
                int(offsets[ref_failed[0]])
                if ref_failed.size else None
            ),

            "referenceErrorDescription": (
                describe_status(ref_first)
                if ref_first is not None else ""
            ),

            "allStatusesIdentical": bool(
                np.all(matches[index])
            )
        })

    failure_fields = [
        "noradId",
        "cppFailures",
        "referenceFailures",
        "cppFirstError",
        "referenceFirstError",
        "cppFirstFailureOffset",
        "referenceFirstFailureOffset",
        "referenceErrorDescription",
        "allStatusesIdentical"
    ]

    write_csv(
        output_directory / f"{name}-failures.csv",
        failure_rows,
        failure_fields
    )

    total = object_count * frame_count

    matching_count = int(
        np.count_nonzero(matches)
    )

    jointly_valid_count = int(
        np.count_nonzero(jointly_valid)
    )

    mismatch_count = total - matching_count

    exceeds_count = int(
        np.count_nonzero(exceeds)
    )

    unknown_count = int(
        np.count_nonzero(cpp_codes < -1)
    )

    passed = (
        mismatch_count == 0
        and exceeds_count == 0
        and unknown_count == 0
        and jointly_valid_count > 0
    )

    result = {
        "name": name,
        "objects": object_count,
        "frames": frame_count,
        "stepSeconds": step,
        "samples": total,

        "jointlySuccessfulSamples":
            jointly_valid_count,

        "cppFailedSamples": int(
            np.count_nonzero(cpp_codes != 0)
        ),

        "referenceFailedSamples": int(
            np.count_nonzero(reference_codes != 0)
        ),

        "matchingStatuses": matching_count,
        "statusMismatches": mismatch_count,

        "statusAgreementPercent":
            100.0 * matching_count / total,

        "outsideTolerance": exceeds_count,

        "unknownCppErrors": unknown_count,

        "positionErrorMeters":
            error_statistics(position_errors),

        "velocityErrorMetersPerSecond":
            error_statistics(velocity_errors),

        "affectedObjects": failure_rows,

        "passed": passed
    }

    return result


# ============================================
# Main experiment
# ============================================

def main():

    for path in [
        ENGINE,
        INPUT,
        MANIFEST,
        PREVIOUS_REPORT
    ]:
        require(
            path.is_file(),
            f"Missing required file: {path}"
        )

    require(
        accelerated,
        "SGP4 accelerated reference unavailable"
    )

    manifest = read_json(MANIFEST)

    previous = read_json(PREVIOUS_REPORT)

    dataset = next(
        item for item in manifest["datasets"]
        if item["file"].endswith("objects_all.csv")
    )

    input_hash = sha256(INPUT)

    require(
        input_hash == dataset["sha256"].upper(),
        "Dataset checksum mismatch"
    )

    require(
        input_hash ==
        previous["datasetSha256"].upper(),
        "Step 70 dataset mismatch"
    )

    rows = read_csv(INPUT)

    require(
        len(rows) == manifest["validUniqueObjects"],
        "Dataset object count mismatch"
    )

    start_text = manifest["analysisStartUtc"]

    start = parse_utc(start_text)

    max_workers = max(
        run["workers"]
        for run in previous["runs"]
        if run["variant"] == "optimized"
    )

    previous_run = next(
        run for run in previous["runs"]
        if run["variant"] == "optimized"
        and run["workers"] == max_workers
    )

    previous_failures_path = (
        INPUT.parent
        / "runs"
        / f"step70-{previous['runId']}"
        / previous_run["name"]
        / "failures.csv"
    )

    previous_failures = read_csv(
        previous_failures_path
    )

    failed_ids = {
        int(row["norad_id"])
        for row in previous_failures
    }

    require(
        len(failed_ids) > 0,
        "Previous failure report is empty"
    )

    detailed_rows = [
        row for row in rows
        if int(row["NORAD_CAT_ID"]) in failed_ids
    ]

    require(
        len(detailed_rows) == len(failed_ids),
        "Missing failed object in source dataset"
    )

    run_id = datetime.now(timezone.utc).strftime(
        "%Y%m%d-%H%M%S-%f"
    )

    output_directory = (
        INPUT.parent
        / "runs"
        / f"step71-{run_id}"
    )

    output_directory.mkdir(
        parents=True,
        exist_ok=False
    )

    detail_input = (
        output_directory / "detail-input.csv"
    )

    write_csv(
        detail_input,
        detailed_rows,
        list(rows[0].keys())
    )

    full_binary = (
        output_directory / "full-states.bin"
    )

    detail_binary = (
        output_directory / "detail-states.bin"
    )

    print("[1] Full dataset validation")

    run_cpp_engine(
        INPUT,
        start_text,
        FULL_STEP,
        full_binary
    )

    full_result = compare_states(
        "full",
        rows,
        full_binary,
        start,
        FULL_STEP,
        output_directory
    )

    print("[2] Detailed failure validation")

    run_cpp_engine(
        detail_input,
        start_text,
        DETAIL_STEP,
        detail_binary
    )

    detail_result = compare_states(
        "detail",
        detailed_rows,
        detail_binary,
        start,
        DETAIL_STEP,
        output_directory
    )

    previous_by_id = {
        int(row["norad_id"]): row
        for row in previous_failures
    }

    current_by_id = {
        row["noradId"]: row
        for row in detail_result["affectedObjects"]
    }

    # Verify the same failure counts and first
    # SGP4 error codes reported in Step 70.

    failures_reproduced = (
        set(previous_by_id) == set(current_by_id)
    )

    for norad_id, old in previous_by_id.items():

        current = current_by_id.get(norad_id)

        if current is None:
            failures_reproduced = False
            continue

        count = int(old["propagation_failures"])

        first_error = old["first_error"]

        expected_offset = None

        if old["first_failure_utc"]:
            expected_offset = int(
                (
                    parse_utc(old["first_failure_utc"])
                    - start
                ).total_seconds()
            )

        error_reproduced = False

        if "Error: " in first_error:

            expected_code = int(
                first_error.rsplit("Error: ", 1)[1]
            )

            error_reproduced = (
                current["cppFirstError"]
                == expected_code
                and current["referenceFirstError"]
                == expected_code
            )

        reproduced = (
            current["cppFailures"] == count
            and current["referenceFailures"] == count
            and error_reproduced
            and current["cppFirstFailureOffset"]
                == expected_offset
            and current["referenceFirstFailureOffset"]
                == expected_offset
            and current["allStatusesIdentical"]
        )

        failures_reproduced &= reproduced

    passed = bool(
        full_result["passed"]
        and detail_result["passed"]
        and failures_reproduced
    )

    report = {
        "project": "ORBIT-Lab",
        "step": 71,
        "schemaVersion": "1.0.0",

        "validationType":
            "SGP4 implementation agreement",

        "completedAtUtc": format_utc(
            datetime.now(timezone.utc)
        ),

        "runId": run_id,

        "datasetSha256": input_hash,

        "engineSha256": sha256(ENGINE),

        "fullBinarySha256": sha256(full_binary),

        "detailBinarySha256": sha256(detail_binary),

        "referenceLibrary": "python-sgp4",
        "referenceVersion": sgp4.__version__,

        "referenceAccelerated": accelerated,

        "pythonVersion": platform.python_version(),
        "numpyVersion": np.__version__,

        "gravityModel": "WGS72",
        "operationMode": "i",
        "referenceFrame": "TEME",

        "startUtc": start_text,
        "durationSeconds": DURATION,

        "positionToleranceMeters":
            POSITION_TOLERANCE_M,

        "velocityToleranceMetersPerSecond":
            VELOCITY_TOLERANCE_MPS,

        "totalComparedSamples":
            full_result["samples"]
            + detail_result["samples"],

        "fullDataset": full_result,

        "failureDetail": detail_result,

        "previousFailuresReproduced":
            bool(failures_reproduced),

        "physicalOrbitAccuracyValidated": False,

        "passed": passed
    }

    REPORT.parent.mkdir(
        parents=True,
        exist_ok=True
    )

    with REPORT.open(
        "w",
        encoding="utf-8"
    ) as file:
        json.dump(
            report,
            file,
            indent=2,
            ensure_ascii=False,
            allow_nan=False
        )

    print()
    print("========================================")
    print(" ORBIT-Lab ACCURACY VALIDATION SUMMARY")
    print("========================================")

    print(
        f"Objects: {full_result['objects']}"
    )

    print(
        f"Samples: {report['totalComparedSamples']}"
    )

    print(
        "Position statistics (m):",
        full_result["positionErrorMeters"]
    )

    print(
        "Velocity statistics (m/s):",
        full_result["velocityErrorMetersPerSecond"]
    )

    print(
        "Status agreement:",
        full_result["statusAgreementPercent"]
    )

    print(
        "Failure status agreement:",
        detail_result["statusAgreementPercent"]
    )

    print(
        "Previous failures reproduced:",
        failures_reproduced
    )

    print(f"Report: {REPORT}")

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