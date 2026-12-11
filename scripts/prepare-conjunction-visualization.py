import hashlib
import json
import math
import struct
import sys

from datetime import datetime, timezone
from pathlib import Path

import numpy as np


ROOT = Path(__file__).resolve().parent.parent

VALIDATION = ROOT / "docs/validation"

STEP73 = VALIDATION / "large-scale-step73.json"
STEP74 = VALIDATION / "large-scale-step74.json"

REPORT = VALIDATION / "large-scale-step75.json"

VISUALIZATION = ROOT / "data/processed/visualization"

SOURCE = VISUALIZATION / "step74"
OUTPUT = VISUALIZATION / "step75"

PAIR_DTYPE = np.dtype([
    ("a", "<i4"),
    ("b", "<i4"),
    ("distance", "<f8")
])

SOURCE_HEADER = struct.Struct("<IQ")
INDEX_RECORD = struct.Struct("<QQ")

TOLERANCE_KM = 1e-7
MAX_FRAME_PAIRS = 200000

assert PAIR_DTYPE.itemsize == 16


def require(condition, message):

    if not condition:
        raise RuntimeError(message)


def read_json(path):

    return json.loads(
        path.read_text(encoding="utf-8-sig")
    )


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


def main():

    previous = read_json(STEP73)
    visualization = read_json(STEP74)

    require(
        previous["passed"]
        and visualization["dataValidationPassed"],
        "Previous validation incomplete"
    )

    require(
        not OUTPUT.exists(),
        f"Output already exists: {OUTPUT}"
    )

    for key in [
        "datasetSha256",
        "startUtc",
        "objects",
        "frames",
        "durationSeconds",
        "stepSeconds"
    ]:

        require(
            previous[key] == visualization[key],
            f"Source mismatch: {key}"
        )

    count = previous["objects"]
    frames = previous["frames"]
    step = previous["stepSeconds"]
    threshold = previous["thresholdKm"]

    require(
        count == 32652
        and frames == 1441
        and step == 60
        and threshold == 100.0,
        "Unexpected simulation configuration"
    )

    require(
        previous["binaryFormat"]["frameHeaderBytes"] == 12
        and previous["binaryFormat"]["pairBytes"] == 16
        and previous["binaryFormat"]["byteOrder"] == "little-endian",
        "Unsupported pair encoding"
    )

    pair_source = ROOT / previous["canonicalBinary"]

    position_source = SOURCE / "positions.bin"
    catalog_source = SOURCE / "catalog.json"

    require(
        sha256(pair_source)
        == previous["referenceResult"]["pairSha256"],
        "Step 73 pair hash mismatch"
    )

    require(
        sha256(position_source)
        == visualization["positionSha256"],
        "Step 74 position hash mismatch"
    )

    require(
        sha256(catalog_source)
        == visualization["catalogSha256"],
        "Catalog hash mismatch"
    )

    catalog = read_json(catalog_source)

    require(
        catalog["datasetSha256"]
        == previous["datasetSha256"]
        and catalog["objectCount"] == count
        and catalog["frameCount"] == frames
        and catalog["startUtc"] == previous["startUtc"],
        "Catalog configuration mismatch"
    )

    ids = np.asarray(
        [item["id"] for item in catalog["objects"]],
        dtype=np.int64
    )

    require(
        len(ids) == count
        and len(np.unique(ids)) == count,
        "Invalid catalog IDs"
    )

    sorted_indices = np.argsort(ids)
    sorted_ids = ids[sorted_indices]

    def lookup(values):

        indices = np.searchsorted(
            sorted_ids,
            values
        )

        require(
            np.all(indices < count),
            "Unknown NORAD ID"
        )

        require(
            np.array_equal(
                sorted_ids[indices],
                values
            ),
            "Pair references unknown object"
        )

        return sorted_indices[indices]

    require(
        position_source.stat().st_size
        == frames * count * 24,
        "Position binary size mismatch"
    )

    positions = np.memmap(
        position_source,
        dtype="<f8",
        mode="r",
        shape=(frames, count, 3)
    )

    # Keep incomplete output separate.

    staging = OUTPUT.with_name("step75-building")

    require(
        not staging.exists(),
        f"Incomplete output exists: {staging}"
    )

    staging.mkdir(parents=True)

    timeline = []

    total_pairs = 0
    maximum_error_km = 0.0
    total_squared_error = 0.0

    output_pairs = staging / "pairs.bin"
    output_index = staging / "index.bin"

    with (
        pair_source.open("rb") as source,
        output_pairs.open("wb") as pairs_file,
        output_index.open("wb") as index_file
    ):

        for frame in range(frames):

            header = source.read(
                SOURCE_HEADER.size
            )

            require(
                len(header) == SOURCE_HEADER.size,
                "Incomplete frame header"
            )

            offset, pair_count = (
                SOURCE_HEADER.unpack(header)
            )

            require(
                offset == frame * step
                and pair_count <= MAX_FRAME_PAIRS,
                "Invalid frame metadata"
            )

            payload = source.read(
                pair_count * PAIR_DTYPE.itemsize
            )

            require(
                len(payload)
                == pair_count * PAIR_DTYPE.itemsize,
                "Incomplete pair frame"
            )

            pairs = np.frombuffer(
                payload,
                dtype=PAIR_DTYPE
            )

            require(
                np.all(pairs["a"] < pairs["b"])
                and np.isfinite(pairs["distance"]).all()
                and np.all(pairs["distance"] >= 0)
                and np.all(pairs["distance"] <= threshold),
                "Invalid proximity records"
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
                    "Duplicate or unordered source pairs"
                )

            a = lookup(pairs["a"])
            b = lookup(pairs["b"])

            first = positions[frame, a]
            second = positions[frame, b]

            require(
                np.isfinite(first).all()
                and np.isfinite(second).all(),
                "Pair references invalid position"
            )

            # Verify actual Euclidean distances.

            distances = np.linalg.norm(
                first - second,
                axis=1
            )

            error = np.abs(
                distances - pairs["distance"]
            )

            if pair_count:

                maximum_error_km = max(
                    maximum_error_km,
                    float(error.max())
                )

                total_squared_error += float(
                    np.sum(error ** 2)
                )

                require(
                    np.all(error <= TOLERANCE_KM),
                    f"Distance mismatch at frame {frame}"
                )

            # Sort by distance, then NORAD IDs.

            order = np.lexsort((
                pairs["b"],
                pairs["a"],
                pairs["distance"]
            ))

            sorted_pairs = pairs[order]

            byte_offset = pairs_file.tell()

            index_file.write(
                INDEX_RECORD.pack(
                    byte_offset,
                    pair_count
                )
            )

            pairs_file.write(
                sorted_pairs.tobytes()
            )

            total_pairs += pair_count

            timeline.append({

                "index": frame,

                "offsetSeconds": offset,

                "pairs": pair_count,

                "minimumDistanceKm": (
                    float(sorted_pairs["distance"][0])
                    if pair_count else None
                )

            })

            if frame % 100 == 0 or frame == frames - 1:

                print(
                    f"[FRAME] {frame + 1}/{frames} "
                    f"| Pairs: {pair_count:,} "
                    f"| Total: {total_pairs:,}",
                    flush=True
                )

        require(
            source.read(1) == b"",
            "Unexpected trailing data"
        )

    del positions

    require(
        total_pairs
        == previous["referenceResult"]["hits"]
        and total_pairs > 0,
        "Total pair count mismatch"
    )

    require(
        output_pairs.stat().st_size
        == total_pairs * PAIR_DTYPE.itemsize,
        "Output pair size mismatch"
    )

    require(
        output_index.stat().st_size
        == frames * INDEX_RECORD.size,
        "Index file size mismatch"
    )

    metadata = {

        "schemaVersion": "1.0.0",

        "datasetSha256": previous["datasetSha256"],

        "startUtc": previous["startUtc"],

        "objects": count,

        "frameCount": frames,

        "stepSeconds": step,

        "thresholdKm": threshold,

        "totalOccurrences": total_pairs,

        "recordBytes": 16,

        "encoding": "int32-int32-float64-le",

        "frames": timeline

    }

    write_json(
        staging / "timeline.json",
        metadata
    )

    report = {

        "project": "ORBIT-Lab",

        "step": 75,

        "schemaVersion": "1.0.0",

        "completedAtUtc":
            datetime.now(timezone.utc).isoformat(),

        "datasetSha256":
            previous["datasetSha256"],

        "sourcePairSha256":
            previous["referenceResult"]["pairSha256"],

        "sourcePositionSha256":
            visualization["positionSha256"],

        "objects": count,

        "frames": frames,

        "verifiedPairOccurrences": total_pairs,

        "maximumDistanceDifferenceMeters":
            maximum_error_km * 1000,

        "distanceRmseMeters":
            math.sqrt(
                total_squared_error / total_pairs
            ) * 1000,

        "distanceToleranceMeters":
            TOLERANCE_KM * 1000,

        "pairBytes":
            output_pairs.stat().st_size,

        "pairSha256":
            sha256(output_pairs),

        "indexSha256":
            sha256(output_index),

        "timelineSha256":
            sha256(staging / "timeline.json"),

        "dataValidationPassed": True,

        "collisionProbabilityEvaluated": False,

        "renderingPerformanceValidated": False

    }

    (staging / "dataset.properties").write_text(

        f"frames={frames}\n"
        f"pairs={total_pairs}\n",

        encoding="ascii"

    )

    staging.rename(OUTPUT)

    write_json(REPORT, report)

    print()
    print("========================================")
    print(" CONJUNCTION VISUALIZATION VALIDATION")
    print("========================================")

    print(f"Objects: {count:,}")
    print(f"Frames: {frames:,}")
    print(f"Verified pairs: {total_pairs:,}")

    print(
        f"Maximum distance difference: "
        f"{maximum_error_km * 1000:.12f} m"
    )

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