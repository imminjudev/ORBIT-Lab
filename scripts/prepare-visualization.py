import csv
import hashlib
import json
import shutil
import subprocess
import sys

from datetime import datetime, timedelta
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parent.parent

ENGINE = (
    ROOT
    / "engine/build/large-scale/Release"
    / "large_scale_engine.exe"
)

MANIFEST = (
    ROOT
    / "docs/datasets/spacetrack-manifest.json"
)

PREVIOUS = (
    ROOT
    / "docs/validation/large-scale-step73.json"
)

OUT = (
    ROOT
    / "data/processed/visualization/step74"
)

REPORT = (
    ROOT
    / "docs/validation/large-scale-step74.json"
)

DURATION = 86400
STEP = 60
WORKERS = 12


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha256(path):

    digest = hashlib.sha256()

    with path.open("rb") as file:

        for chunk in iter(
            lambda: file.read(1024 * 1024),
            b""
        ):

            digest.update(chunk)

    return digest.hexdigest().upper()


def read_json(path):

    return json.loads(
        path.read_text(encoding="utf-8-sig")
    )


def read_csv(path):

    with path.open(
        encoding="utf-8-sig",
        newline=""
    ) as file:

        return list(csv.DictReader(file))


def write_json(path, data):

    path.write_text(
        json.dumps(
            data,
            ensure_ascii=False,
            indent=2,
            allow_nan=False
        ) + "\n",
        encoding="utf-8"
    )


def main():

    manifest = read_json(MANIFEST)
    previous = read_json(PREVIOUS)

    count = int(
        manifest["validUniqueObjects"]
    )

    dataset = next(
        d for d in manifest["datasets"]
        if int(d["objects"]) == count
    )

    source = ROOT / dataset["file"]

    source_hash = sha256(source)

    start = manifest["analysisStartUtc"]

    require(
        source_hash == dataset["sha256"].upper(),
        "Dataset hash mismatch"
    )

    require(
        previous["passed"]
        and previous["objects"] == count
        and previous["datasetSha256"].upper() == source_hash
        and previous["startUtc"] == start
        and previous["durationSeconds"] == DURATION
        and previous["stepSeconds"] == STEP,
        "Step 73 source mismatch"
    )

    require(
        ENGINE.is_file(),
        "Large-scale engine missing"
    )

    require(
        not OUT.exists(),
        f"Output already exists: {OUT}"
    )

    rows = read_csv(source)

    by_id = {
        int(row["NORAD_CAT_ID"]): row
        for row in rows
    }

    require(
        len(rows) == len(by_id) == count,
        "Object ID mismatch"
    )

    frames = DURATION // STEP + 1

    frame_bytes = count * 24

    expected_bytes = frames * frame_bytes

    OUT.parent.mkdir(
        parents=True,
        exist_ok=True
    )

    require(
        shutil.disk_usage(OUT.parent).free
        > expected_bytes + 100 * 1024**2,
        "Insufficient free disk space"
    )

    # 1. Execute C++ propagation engine.

    result = subprocess.run(
        [
            str(ENGINE),
            str(source),
            start,
            str(OUT),
            str(DURATION),
            str(STEP),
            str(WORKERS),
            "positions"
        ],
        cwd=ROOT
    )

    require(
        result.returncode in (0, 2),
        "Engine execution failed"
    )

    # 2. Read generated metadata.

    objects = read_csv(
        OUT / "objects.csv"
    )

    stats = read_csv(
        OUT / "frames.csv"
    )

    require(
        len(objects) == count
        and len(stats) == frames,
        "Export count mismatch"
    )

    catalog = []

    seen = set()

    for index, obj in enumerate(objects):

        norad = int(obj["norad_id"])

        require(
            int(obj["index"]) == index
            and norad in by_id
            and norad not in seen,
            "Invalid object order"
        )

        seen.add(norad)

        original = by_id[norad]

        kind = original[
            "OBJECT_TYPE"
        ].strip().upper()

        if kind not in (
            "PAYLOAD",
            "DEBRIS",
            "ROCKET BODY"
        ):

            kind = "UNKNOWN"

        catalog.append({
            "id": norad,
            "name": original["OBJECT_NAME"],
            "type": kind
        })

    # 3. Validate binary position data.

    path = OUT / "positions.bin"

    require(
        path.stat().st_size == expected_bytes,
        "Position binary size mismatch"
    )

    positions = np.memmap(
        path,
        dtype="<f8",
        mode="r",
        shape=(frames, count, 3)
    )

    total_valid = 0

    start_dt = datetime.fromisoformat(
        start.replace("Z", "+00:00")
    )

    for index, row in enumerate(stats):

        require(
            int(row["frame"]) == index
            and int(row["offset_seconds"]) == index * STEP,
            "Frame order mismatch"
        )

        timestamp = datetime.fromisoformat(
            row["utc"].replace("Z", "+00:00")
        )

        require(
            timestamp
            == start_dt + timedelta(
                seconds=index * STEP
            ),
            "Frame timestamp mismatch"
        )

        data = positions[index]

        valid = np.isfinite(data).all(axis=1)

        require(
            np.all(
                valid | np.isnan(data).all(axis=1)
            ),
            "Malformed position"
        )

        valid_count = int(valid.sum())

        require(
            valid_count == int(row["valid_objects"])
            and count - valid_count
            == int(row["failed_objects"])
            + int(row["uninitialized_objects"]),
            "Position coverage mismatch"
        )

        total_valid += valid_count

    del positions

    failed = count * frames - total_valid

    require(
        failed
        == previous["referenceResult"]["failedStates"],
        "Step 73 failed-state count mismatch"
    )

    # 4. Generate visualization catalog.

    metadata = {

        "schemaVersion": "1.0.0",

        "source": "Space-Track GP",

        "attribution": manifest["attribution"],

        "datasetSha256": source_hash,

        "startUtc": start,

        "durationSeconds": DURATION,

        "stepSeconds": STEP,

        "objectCount": count,

        "frameCount": frames,

        "frameBytes": frame_bytes,

        "referenceFrame": "TEME",

        "positionUnit": "km",

        "encoding": "float64-le-xyz",

        "objects": catalog
    }

    write_json(
        OUT / "catalog.json",
        metadata
    )

    # 5. Generate validation report.

    report = {

        "project": "ORBIT-Lab",

        "step": 74,

        "schemaVersion": "1.0.0",

        "datasetSha256": source_hash,

        "engineSha256": sha256(ENGINE),

        "positionSha256": sha256(path),

        "catalogSha256": sha256(
            OUT / "catalog.json"
        ),

        "startUtc": start,

        "objects": count,

        "frames": frames,

        "stepSeconds": STEP,

        "durationSeconds": DURATION,

        "frameBytes": frame_bytes,

        "positionBytes": expected_bytes,

        "validStates": total_valid,

        "invalidStates": failed,

        "previousFailureCountReproduced": True,

        "dataValidationPassed": True,

        "renderingPerformanceValidated": False
    }

    REPORT.parent.mkdir(
        parents=True,
        exist_ok=True
    )

    write_json(REPORT, report)

    # Publish the dataset only after validation.

    (OUT / "dataset.properties").write_text(
        f"objects={count}\nframes={frames}\n",
        encoding="ascii"
    )

    print()
    print("========================================")
    print(" ORBIT-Lab Visualization Dataset")
    print("========================================")

    print(f"Objects: {count:,}")
    print(f"Frames: {frames:,}")
    print(f"Valid states: {total_valid:,}")
    print(f"Invalid states: {failed:,}")
    print(f"Frame bytes: {frame_bytes:,}")
    print(f"Position bytes: {expected_bytes:,}")

    print("RESULT: DATA VALIDATION PASSED")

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