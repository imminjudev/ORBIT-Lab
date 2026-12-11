import csv
import gzip
import hashlib
import json
import re
import subprocess
import sys

from datetime import datetime, timedelta, timezone
from pathlib import Path

import numpy as np
import astropy
import astropy_iers_data

from astropy import units as u
from astropy.time import Time
from astropy.coordinates import (
    TEME,
    ITRS,
    CartesianRepresentation
)
from astropy.utils import iers


ROOT = Path(__file__).resolve().parent.parent

RAW = ROOT / "data/raw/precise-orbit"
PROCESSED = ROOT / "data/processed/precise-orbit"

ENGINE = (
    ROOT
    / "engine/build/large-scale/Release"
    / "accuracy_engine.exe"
)

SP3 = RAW / "IGS0OPSFIN_20250010000_01D_15M_ORB.SP3.gz"

GP_HISTORY = RAW / "gp-history.csv"

METADATA = RAW / "igs_satellite_metadata.snx"

REPORT = (
    ROOT
    / "docs/validation/large-scale-step71b.json"
)

NORAD_IDS = [36585, 39533, 41019]

STEP = 900
EXPECTED_FRAMES = 96

MAX_GP_AGE_SECONDS = 4 * 86400

STATE_DTYPE = np.dtype([
    ("norad_id", "<i4"),
    ("offset", "<u4"),
    ("status", "<i4"),
    ("position", "<f8", (3,)),
    ("velocity", "<f8", (3,))
])

assert STATE_DTYPE.itemsize == 60

iers.conf.auto_download = False
iers.conf.iers_degraded_accuracy = "error"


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


def parse_utc(text):

    text = text.strip().replace("Z", "+00:00")

    text = re.sub(
        r"\.(\d+)",
        lambda match:
            "." + match.group(1)[:6].ljust(6, "0"),
        text,
        count=1
    )

    value = datetime.fromisoformat(text)

    if value.tzinfo is None:
        value = value.replace(tzinfo=timezone.utc)

    return value.astimezone(timezone.utc)


def format_utc(value):

    return value.isoformat().replace("+00:00", "Z")


def read_csv(path):

    with path.open(
        "r",
        encoding="utf-8-sig",
        newline=""
    ) as file:

        return list(csv.DictReader(file))


def write_csv(path, rows):

    require(len(rows) > 0, "Empty CSV output")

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


# ============================================
# 2. SP3 precise orbit parser
# ============================================

def read_sp3(path):

    with gzip.open(
        path,
        "rt",
        encoding="ascii"
    ) as file:

        lines = file.read().splitlines()

    require(
        len(lines) > 0,
        "Empty SP3 file"
    )

    require(
        lines[0].startswith(("#cP", "#dP")),
        "Unsupported SP3 version"
    )

    require(
        lines[-1].strip() == "EOF",
        "Incomplete SP3 file"
    )

    header = lines[0].split()

    declared_frames = int(header[6])

    frame_name = header[8]

    require(
        frame_name == "IGS20",
        f"Unsupported reference frame: {frame_name}"
    )

    time_system = None

    for line in lines:

        if line.startswith("%c"):

            time_system = line[9:12].strip()

            break

    require(
        time_system == "GPS",
        f"Unsupported time system: {time_system}"
    )

    frames = []
    current = None

    for line in lines:

        if line.startswith("*"):

            parts = line[1:].split()

            year, month, day, hour, minute = map(
                int,
                parts[:5]
            )

            second = float(parts[5])

            # GPS Time = TAI - 19 seconds.
            # Convert the GPS calendar timestamp
            # into an actual UTC instant.

            gps_label = datetime(
                year,
                month,
                day,
                hour,
                minute
            ) + timedelta(seconds=second)

            utc_time = (
                Time(gps_label, scale="tai")
                + 19 * u.s
            ).utc

            current = {
                "gpsLabel": gps_label,
                "utc": utc_time.to_datetime(
                    timezone=timezone.utc
                ),
                "positions": {}
            }

            frames.append(current)

        elif line.startswith("PG"):

            require(
                current is not None,
                "SP3 position before epoch"
            )

            prn = line[1:4]

            position = np.array([
                float(line[4:18]),
                float(line[18:32]),
                float(line[32:46])
            ])

            # SP3 orbit prediction flag: column 80.

            predicted = (
                len(line) >= 80
                and line[79] == "P"
            )

            valid = (
                np.isfinite(position).all()
                and not np.all(position == 0)
                and np.all(np.abs(position) < 100000)
                and not predicted
            )

            require(
                prn not in current["positions"],
                f"Duplicate SP3 position: {prn}"
            )

            current["positions"][prn] = (
                position if valid else None
            )

    require(
        declared_frames == len(frames),
        "SP3 header frame count mismatch"
    )

    require(
        len(frames) == EXPECTED_FRAMES,
        "Expected 96 SP3 epochs"
    )

    require(
        frames[0]["gpsLabel"]
        == datetime(2025, 1, 1),
        "Unexpected SP3 observation date"
    )

    start = frames[0]["utc"]

    for index, frame in enumerate(frames):

        offset = (
            frame["utc"] - start
        ).total_seconds()

        require(
            offset == index * STEP,
            "Irregular SP3 time interval"
        )

    return frames, frame_name, time_system


# ============================================
# 3. IGS satellite metadata parser
# ============================================

def parse_sinex_date(text):

    year, day, seconds = map(
        int,
        text.split(":")
    )

    if year == 0:
        return None

    return (
        datetime(
            year,
            1,
            1,
            tzinfo=timezone.utc
        )
        + timedelta(
            days=day - 1,
            seconds=seconds
        )
    )


def read_satellite_mapping(path, start, end):

    identifiers = {}

    assignments = []

    block = None

    with path.open(
        "r",
        encoding="utf-8-sig"
    ) as file:

        for raw_line in file:

            line = raw_line.strip()

            if not line or line.startswith("*"):
                continue

            if line.startswith("+"):

                block = line[1:]

                continue

            if line.startswith("-"):

                block = None

                continue

            parts = line.split()

            if block == "SATELLITE/IDENTIFIER":

                if (
                    len(parts) >= 3
                    and parts[0].startswith("G")
                    and parts[2].isdigit()
                ):

                    svn = parts[0]
                    norad = int(parts[2])

                    identifiers[norad] = svn

            elif block == "SATELLITE/PRN":

                if (
                    len(parts) >= 4
                    and parts[0].startswith("G")
                ):

                    assignments.append({
                        "svn": parts[0],
                        "from": parse_sinex_date(
                            parts[1]
                        ),
                        "to": parse_sinex_date(
                            parts[2]
                        ),
                        "prn": parts[3]
                    })

    mapping = {}

    for norad in NORAD_IDS:

        require(
            norad in identifiers,
            f"NORAD not found: {norad}"
        )

        svn = identifiers[norad]

        candidates = [

            item for item in assignments

            if item["svn"] == svn

            and (
                item["from"] is None
                or item["from"] <= start
            )

            and (
                item["to"] is None
                or item["to"] > end
            )
        ]

        require(
            len(candidates) == 1,
            f"Ambiguous PRN assignment: {norad}"
        )

        mapping[norad] = {
            "svn": svn,
            "prn": candidates[0]["prn"]
        }

    require(
        len({
            item["prn"]
            for item in mapping.values()
        }) == len(NORAD_IDS),
        "Duplicate PRN assignment"
    )

    return mapping


# ============================================
# 4. Select historical GP elements
# ============================================

def select_gp_records(path, start):

    rows = read_csv(path)

    require(
        len(rows) > 0,
        "Empty GP history"
    )

    required_fields = [
        "NORAD_CAT_ID",
        "EPOCH",
        "CREATION_DATE",
        "EPHEMERIS_TYPE",
        "CENTER_NAME",
        "REF_FRAME",
        "TIME_SYSTEM",
        "MEAN_ELEMENT_THEORY"
    ]

    for field in required_fields:

        require(
            field in rows[0],
            f"Missing GP field: {field}"
        )

    selected = []
    provenance = []

    for norad in NORAD_IDS:

        candidates = []

        for row in rows:

            if int(row["NORAD_CAT_ID"]) != norad:
                continue

            epoch = parse_utc(row["EPOCH"])

            created = parse_utc(
                row["CREATION_DATE"]
            )

            age = (start - epoch).total_seconds()

            if not (
                epoch <= start
                and created <= start
                and 0 <= age <= MAX_GP_AGE_SECONDS
            ):
                continue

            if (
                row["EPHEMERIS_TYPE"] != "0"
                or row["CENTER_NAME"] != "EARTH"
                or row["REF_FRAME"] != "TEME"
                or row["TIME_SYSTEM"] != "UTC"
                or row["MEAN_ELEMENT_THEORY"] != "SGP4"
            ):
                continue

            candidates.append((
                epoch,
                created,
                row
            ))

        require(
            len(candidates) > 0,
            f"No valid prior GP record: {norad}"
        )

        candidates.sort(
            key=lambda item: (
                item[0],
                item[1]
            ),
            reverse=True
        )

        epoch, created, row = candidates[0]

        row = dict(row)

        row["EPOCH"] = format_utc(epoch)

        selected.append(row)

        provenance.append({
            "noradId": norad,

            "epochUtc": format_utc(epoch),

            "creationUtc": format_utc(created),

            "epochAgeHoursAtStart": (
                start - epoch
            ).total_seconds() / 3600
        })

    return selected, provenance


# ============================================
# 5. Calculate precise orbit error
# ============================================

def statistics(values):

    values = np.asarray(
        values,
        dtype=np.float64
    )

    require(
        values.size > 0
        and np.isfinite(values).all(),
        "Invalid error samples"
    )

    return {
        "samples": int(values.size),

        "meanMeters": float(np.mean(values)),

        "rmseMeters": float(
            np.sqrt(np.mean(values ** 2))
        ),

        "p50Meters": float(
            np.percentile(values, 50)
        ),

        "p95Meters": float(
            np.percentile(values, 95)
        ),

        "maxMeters": float(np.max(values))
    }


def compare_orbits(
    cpp,
    frames,
    mapping,
    provenance
):

    offsets = np.arange(
        len(frames),
        dtype=np.uint32
    ) * STEP

    expected_ids = np.array(
        NORAD_IDS,
        dtype=np.int32
    )

    require(
        np.all(
            cpp["norad_id"]
            == expected_ids[:, None]
        ),
        "NORAD order mismatch"
    )

    require(
        np.all(
            cpp["offset"]
            == offsets[None, :]
        ),
        "C++ timestamp mismatch"
    )

    require(
        np.all(cpp["status"] == 0),
        "C++ propagation failure"
    )

    require(
        np.isfinite(cpp["position"]).all(),
        "Non-finite C++ position"
    )

    times = Time([
        frame["utc"]
        for frame in frames
    ])

    all_errors = []
    detailed_rows = []
    satellite_results = []

    for index, norad in enumerate(NORAD_IDS):

        prn = mapping[norad]["prn"]

        reference_positions = []

        for frame in frames:

            position = frame["positions"].get(prn)

            require(
                position is not None,
                f"Missing or invalid SP3 position: {prn}"
            )

            reference_positions.append(position)

        reference_positions = np.asarray(
            reference_positions
        )

        teme_positions = np.asarray(
            cpp["position"][index]
        )

        representation = CartesianRepresentation(
            teme_positions.T * u.km
        )

        teme = TEME(
            representation,
            obstime=times
        )

        itrs = teme.transform_to(
            ITRS(obstime=times)
        )

        predicted = (
            itrs.cartesian.xyz.to_value(u.km).T
        )

        differences = (
            predicted - reference_positions
        ) * 1000.0

        errors = np.linalg.norm(
            differences,
            axis=1
        )

        require(
            np.isfinite(errors).all(),
            "Invalid coordinate transformation"
        )

        all_errors.extend(errors.tolist())

        satellite_results.append({
            "noradId": norad,
            "svn": mapping[norad]["svn"],
            "prn": prn,

            "gp": provenance[index],

            "positionError":
                statistics(errors)
        })

        for frame_index, error in enumerate(errors):

            detailed_rows.append({
                "norad_id": norad,
                "prn": prn,

                "offset_seconds": int(
                    offsets[frame_index]
                ),

                "utc": format_utc(
                    frames[frame_index]["utc"]
                ),

                "prediction_age_hours": (
                    frames[frame_index]["utc"]
                    - parse_utc(
                        provenance[index]["epochUtc"]
                    )
                ).total_seconds() / 3600,

                "dx_m": float(
                    differences[frame_index, 0]
                ),

                "dy_m": float(
                    differences[frame_index, 1]
                ),

                "dz_m": float(
                    differences[frame_index, 2]
                ),

                "position_error_m": float(error)
            })

        print(
            f"[SATELLITE] {norad} / {prn} "
            f"RMSE = "
            f"{statistics(errors)['rmseMeters']:.3f} m"
        )

    return (
        statistics(all_errors),
        satellite_results,
        detailed_rows
    )


# ============================================
# 6. Main experiment
# ============================================

def main():

    print("========================================")
    print(" ORBIT-Lab Precise Orbit Validation")
    print("========================================")

    for path in [
        ENGINE,
        SP3,
        GP_HISTORY,
        METADATA
    ]:

        require(
            path.is_file(),
            f"Required file missing: {path}"
        )

    # Read the precise orbit data first.

    frames, frame_name, time_system = read_sp3(SP3)

    start = frames[0]["utc"]
    end = frames[-1]["utc"]

    duration = int(
        (end - start).total_seconds()
    )

    print(f"SP3 Reference Frame: {frame_name}")
    print(f"SP3 Time System: {time_system}")
    print(f"Frames: {len(frames)}")
    print(f"Start UTC: {format_utc(start)}")
    print(f"End UTC: {format_utc(end)}")

    # Match historical satellite identifiers.

    mapping = read_satellite_mapping(
        METADATA,
        start,
        end
    )

    print("[MAPPING]", mapping)

    # Select GP data without future information.

    selected, provenance = select_gp_records(
        GP_HISTORY,
        start
    )

    for item in provenance:

        print("[GP]", item)

    run_id = datetime.now(
        timezone.utc
    ).strftime("%Y%m%d-%H%M%S-%f")

    output = PROCESSED / f"step71b-{run_id}"

    output.mkdir(
        parents=True,
        exist_ok=False
    )

    selected_csv = output / "selected-gp.csv"

    cpp_binary = output / "cpp-states.bin"

    write_csv(selected_csv, selected)

    # Use the existing C++ accuracy engine.

    subprocess.run(
        [
            str(ENGINE),
            str(selected_csv),
            format_utc(start),
            str(duration),
            str(STEP),
            str(cpp_binary)
        ],
        cwd=ROOT,
        check=True
    )

    expected_samples = (
        len(NORAD_IDS) * len(frames)
    )

    require(
        cpp_binary.stat().st_size
        == expected_samples * STATE_DTYPE.itemsize,
        "Unexpected C++ binary size"
    )

    cpp = np.memmap(
        cpp_binary,
        dtype=STATE_DTYPE,
        mode="r",
        shape=(len(NORAD_IDS), len(frames))
    )

    # Use historical IERS Bulletin B data.

    iers_path = Path(iers.IERS_B_FILE)

    earth_orientation = iers.IERS_B.open(
        str(iers_path)
    )

    start_mjd = Time(start).utc.mjd
    end_mjd = Time(end).utc.mjd

    mjd_values = earth_orientation[
        "MJD"
    ].to_value(u.day)

    require(
        start_mjd >= np.min(mjd_values)
        and end_mjd <= np.max(mjd_values),
        "IERS Bulletin B does not cover observation date"
    )

    with iers.earth_orientation_table.set(
        earth_orientation
    ):

        overall, satellites, details = compare_orbits(
            cpp,
            frames,
            mapping,
            provenance
        )

    require(
        overall["samples"] == expected_samples,
        "Incomplete precise orbit comparison"
    )

    # Export detailed time-dependent errors.

    write_csv(
        output / "position-errors.csv",
        details
    )

    frame_statistics = []

    for offset in range(
        0,
        duration + 1,
        STEP
    ):

        errors = [
            row["position_error_m"]
            for row in details

            if row["offset_seconds"] == offset
        ]

        frame_statistics.append({
            "offset_seconds": offset,

            "elapsed_hours": offset / 3600,

            **statistics(errors)
        })

    write_csv(
        output / "frame-statistics.csv",
        frame_statistics
    )

    # Create the research report.

    report = {
        "project": "ORBIT-Lab",
        "step": "71-B",
        "schemaVersion": "1.0.0",

        "validationType":
            "SGP4 prediction vs IGS final precise orbit",

        "runId": run_id,

        "completedAtUtc": format_utc(
            datetime.now(timezone.utc)
        ),

        "referenceProvider": "IGS / NASA CDDIS",

        "referenceFile": SP3.name,

        "referenceUrl": (
            "https://cddis.nasa.gov/archive/"
            "gnss/products/2347/"
            + SP3.name
        ),

        "referenceSha256": sha256(SP3),

        "gpProvider": "Space-Track GP History",

        "gpHistorySha256": sha256(GP_HISTORY),

        "selectedGpSha256": sha256(selected_csv),

        "metadataSha256": sha256(METADATA),

        "engineSha256": sha256(ENGINE),

        "iersBulletinBSha256": sha256(iers_path),

        "astropyVersion": astropy.__version__,

        "numpyVersion": np.__version__,

        "iersDataVersion":
            astropy_iers_data.__version__,

        "sourceFrame": "TEME",

        "transformedFrame": "ITRS",

        "preciseOrbitFrame": frame_name,

        "frameComparisonAssumption": (
            "ITRS treated as coincident with IGS20 "
            "for engineering-level position comparison"
        ),

        "referenceTimeSystem": time_system,

        "comparisonTimeSystem": "UTC",

        "startUtc": format_utc(start),

        "endUtc": format_utc(end),

        "durationSeconds": duration,

        "stepSeconds": STEP,

        "objects": len(NORAD_IDS),

        "frames": len(frames),

        "comparedSamples": overall["samples"],

        "futureGpRecordsExcluded": True,

        "positionError": overall,

        "satellites": satellites,

        "scope": "Three GPS satellites, one day",

        "evaluationCompleted": True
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
    print(" PRECISE ORBIT VALIDATION SUMMARY")
    print("========================================")

    print(f"Satellites: {len(NORAD_IDS)}")

    print(f"Compared samples: {overall['samples']}")

    print(
        f"Mean position error: "
        f"{overall['meanMeters']:.6f} m"
    )

    print(
        f"Position RMSE: "
        f"{overall['rmseMeters']:.6f} m"
    )

    print(
        f"P95 position error: "
        f"{overall['p95Meters']:.6f} m"
    )

    print(
        f"Maximum position error: "
        f"{overall['maxMeters']:.6f} m"
    )

    print(f"Report: {REPORT}")

    print("RESULT: EVALUATION COMPLETED")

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