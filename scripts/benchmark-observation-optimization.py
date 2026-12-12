import csv
import hashlib
import json
import math
import statistics
import sys

from datetime import datetime, timedelta, timezone
from itertools import accumulate
from pathlib import Path
from time import perf_counter_ns


ROOT = Path(__file__).resolve().parent.parent

VALIDATION = ROOT / "docs/validation"

PREVIOUS = VALIDATION / "large-scale-step77.json"
TIMELINE = VALIDATION / "step77-interference-timeline.csv"

REPORT = VALIDATION / "large-scale-step78.json"
SCALING = VALIDATION / "step78-optimization-scaling.csv"
SCHEDULES = VALIDATION / "step78-recommended-schedules.csv"

OBJECTS = 32652

DURATION = 1800

EXPOSURE_SECONDS = 30
EXPOSURE_COUNT = 10
GAP_SECONDS = 10

SEARCH_STEP = 10

REPETITIONS = 31

CADENCE = EXPOSURE_SECONDS + GAP_SECONDS

SESSION_SECONDS = (
    EXPOSURE_COUNT * EXPOSURE_SECONDS
    + (EXPOSURE_COUNT - 1) * GAP_SECONDS
)

CANDIDATES = list(
    range(
        0,
        DURATION - SESSION_SECONDS + 1,
        SEARCH_STEP
    )
)

FOV_COLUMNS = {

    0.5: "hits_fov_0_5_deg",

    1.0: "hits_fov_1_deg",

    2.0: "hits_fov_2_deg",

    5.0: "hits_fov_5_deg"

}

SAMPLE_STEPS = [1, 5, 10]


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


def sha256(path):

    digest = hashlib.sha256()

    with path.open("rb") as file:

        while chunk := file.read(1024 * 1024):

            digest.update(chunk)

    return digest.hexdigest().upper()


def write_json(path, value):

    path.write_text(

        json.dumps(
            value,
            indent=2,
            ensure_ascii=False,
            allow_nan=False
        ) + "\n",

        encoding="utf-8"

    )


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


def parse_utc(value):

    return datetime.fromisoformat(
        value.replace("Z", "+00:00")
    )


def format_utc(value):

    return value.astimezone(
        timezone.utc
    ).isoformat().replace("+00:00", "Z")


def reduction(before, after):

    return (

        100.0 * (before - after) / before

        if before > 0 else None

    )


def score_dict(score):

    return {

        "affectedExposures": score[0],

        "affectedSamples": score[1],

        "hitOccurrences": score[2],

        "startOffsetSeconds": score[3]

    }


# ============================================
# 2. Validate Step 77 research data
# ============================================

def load_source():

    previous = read_json(PREVIOUS)

    require(

        previous["passed"] is True

        and previous["smokeTest"] is False

        and previous["durationSeconds"] == DURATION

        and previous["stepSeconds"] == 1

        and previous["engineSummary"]["objects"] == OBJECTS

        and previous["fovShape"] == "circular",

        "Invalid Step 77 report"

    )

    require(

        sha256(TIMELINE)
        == previous["timelineSha256"].upper(),

        "Timeline checksum mismatch"

    )

    with TIMELINE.open(
        encoding="utf-8-sig",
        newline=""
    ) as file:

        rows = list(csv.DictReader(file))

    require(

        len(rows) == DURATION + 1,

        "Timeline frame count mismatch"

    )

    start = parse_utc(previous["startUtc"])

    counts = {
        fov: []
        for fov in FOV_COLUMNS
    }

    invalid = []

    for offset, row in enumerate(rows):

        require(

            int(row["offset_seconds"]) == offset

            and parse_utc(row["utc"])
                == start + timedelta(seconds=offset),

            "Timeline identity mismatch"

        )

        valid = int(row["valid_objects"])
        failed = int(row["invalid_objects"])
        above = int(row["above_horizon"])

        target = float(row["target_altitude_deg"])
        solar = float(row["solar_altitude_deg"])

        require(

            0 <= above <= valid <= OBJECTS

            and failed == OBJECTS - valid,

            "Invalid object accounting"

        )

        require(

            row["eligible"] == "1"

            and math.isfinite(target)

            and math.isfinite(solar)

            and target >= 20

            and solar <= -18,

            "Ineligible observation timestamp"

        )

        values = []

        for fov, column in FOV_COLUMNS.items():

            hits = int(row[column])

            require(
                0 <= hits <= above,
                "Invalid FOV hit count"
            )

            counts[fov].append(hits)

            values.append(hits)

        require(

            values == sorted(values),

            "FOV monotonicity mismatch"

        )

        invalid.append(failed)

    require(

        sum(OBJECTS - value for value in invalid)
        == previous["engineSummary"]["validStates"],

        "Valid state count mismatch"

    )

    # Reproduce Step 77 exposure statistics.

    for fov, values in counts.items():

        reference = next(

            row for row in previous["results"]

            if row["objects"] == OBJECTS

            and row["fovDiameterDeg"] == fov

        )

        affected = sum(

            any(values[t:t + EXPOSURE_SECONDS])

            for t in range(
                0,
                DURATION,
                EXPOSURE_SECONDS
            )

        )

        require(

            sum(values)
                == reference["fovHitOccurrences"]

            and sum(v > 0 for v in values)
                == reference["affectedSamples"]

            and affected
                == reference["affectedExposures"],

            "Step 77 statistics mismatch"

        )

    return previous, start, counts, invalid


# ============================================
# 3. Prefix sum evaluator
# ============================================

class ScheduleEvaluator:

    def __init__(self, counts, sample_step):

        self.sample_step = sample_step

        sampled = [

            count if t % sample_step == 0 else 0

            for t, count in enumerate(counts)

        ]

        self.hit_prefix = list(

            accumulate(sampled, initial=0)

        )

        self.affected_prefix = list(

            accumulate(

                (int(value > 0) for value in sampled),

                initial=0

            )

        )


    def exposure(self, start):

        end = start + EXPOSURE_SECONDS

        affected = (

            self.affected_prefix[end]

            - self.affected_prefix[start]

        )

        hits = (

            self.hit_prefix[end]

            - self.hit_prefix[start]

        )

        return affected, hits


    def score(self, start):

        affected_exposures = 0

        affected_samples = 0

        hit_occurrences = 0

        for index in range(EXPOSURE_COUNT):

            exposure_start = start + index * CADENCE

            samples, hits = self.exposure(
                exposure_start
            )

            affected_exposures += int(samples > 0)

            affected_samples += samples

            hit_occurrences += hits

        # Lexicographic objective.

        return (

            affected_exposures,

            affected_samples,

            hit_occurrences,

            start

        )


# ============================================
# 4. Independent direct evaluator
# ============================================

def direct_score(counts, start, step):

    affected_exposures = 0

    affected_samples = 0

    hit_occurrences = 0

    for index in range(EXPOSURE_COUNT):

        begin = start + index * CADENCE

        end = begin + EXPOSURE_SECONDS

        values = [

            counts[t]

            for t in range(begin, end)

            if t % step == 0

        ]

        affected_exposures += int(any(values))

        affected_samples += sum(v > 0 for v in values)

        hit_occurrences += sum(values)

    return (

        affected_exposures,

        affected_samples,

        hit_occurrences,

        start

    )


# ============================================
# 5. Exhaustive Search
# ============================================

def exhaustive_search(evaluator):

    best = None

    evaluated = 0

    for start in CANDIDATES:

        score = evaluator.score(start)

        evaluated += 1

        if best is None or score < best:

            best = score

    return best, evaluated


# ============================================
# 6. Greedy Local Search
# ============================================

def greedy_search(evaluator):

    cache = {}

    def evaluate(start):

        if start not in cache:

            cache[start] = evaluator.score(start)

        return cache[start]

    current = 0

    best = evaluate(current)

    while True:

        neighbors = [

            value

            for value in (

                current - SEARCH_STEP,

                current + SEARCH_STEP

            )

            if 0 <= value <= CANDIDATES[-1]

        ]

        alternatives = [

            evaluate(value)

            for value in neighbors

        ]

        candidate = min(
            [best] + alternatives
        )

        if candidate >= best:

            break

        best = candidate

        current = candidate[3]

    return best, len(cache)


# ============================================
# 7. Repeated runtime measurement
# ============================================

def benchmark_search(evaluator):

    algorithms = {

        "exhaustive": exhaustive_search,

        "greedy": greedy_search

    }

    reference = {}

    timings = {

        name: []

        for name in algorithms

    }

    for repetition in range(REPETITIONS):

        names = list(algorithms)

        if repetition % 2 == 1:

            names.reverse()

        for name in names:

            started = perf_counter_ns()

            result = algorithms[name](evaluator)

            elapsed_ms = (

                perf_counter_ns() - started

            ) / 1_000_000

            if name in reference:

                require(

                    result == reference[name],

                    "Non-deterministic optimization result"

                )

            else:

                reference[name] = result

            timings[name].append(elapsed_ms)

    return {

        name: {

            "score": reference[name][0],

            "evaluatedCandidates": reference[name][1],

            "medianMs": statistics.median(
                timings[name]
            ),

            "minimumMs": min(timings[name]),

            "maximumMs": max(timings[name]),

            "samplesMs": timings[name]

        }

        for name in algorithms

    }


# ============================================
# 8. Recommended schedule export
# ============================================

def build_schedule(
    start_utc,
    fov,
    sample_step,
    algorithm,
    start,
    counts,
    invalid
):

    rows = []

    for index in range(EXPOSURE_COUNT):

        begin = start + index * CADENCE

        end = begin + EXPOSURE_SECONDS

        require(

            0 <= begin < end <= DURATION,

            "Invalid exposure interval"

        )

        values = counts[begin:end]

        missing = invalid[begin:end]

        predicted = [

            counts[t]

            for t in range(begin, end)

            if t % sample_step == 0

        ]

        reference_affected = any(values)

        predicted_affected = any(predicted)

        require(

            not predicted_affected
            or reference_affected,

            "Coarse sampling consistency failure"

        )

        rows.append({

            "fovDiameterDeg": fov,

            "optimizationSampleSeconds": sample_step,

            "algorithm": algorithm,

            "exposureNumber": index + 1,

            "startOffsetSeconds": begin,

            "endOffsetSeconds": end,

            "startUtc": format_utc(

                start_utc + timedelta(seconds=begin)

            ),

            "endUtc": format_utc(

                start_utc + timedelta(seconds=end)

            ),

            "exposureSeconds": EXPOSURE_SECONDS,

            "predictedAffected": int(
                predicted_affected
            ),

            "referenceAffected": int(
                reference_affected
            ),

            "referenceAffectedSamples": sum(
                value > 0 for value in values
            ),

            "referenceHitOccurrences": sum(values),

            "missedInterference": int(

                reference_affected

                and not predicted_affected

            ),

            "invalidStateOccurrences": sum(missing),

            "coverageComplete": not any(missing)

        })

    return rows


# ============================================
# 9. Evaluate one experiment
# ============================================

def evaluate_case(
    start_utc,
    fov,
    sample_step,
    counts,
    invalid
):

    evaluator = ScheduleEvaluator(

        counts,

        sample_step

    )

    # Independently verify every candidate.

    direct_results = [

        direct_score(
            counts,
            start,
            sample_step
        )

        for start in CANDIDATES

    ]

    for start, reference in zip(

        CANDIDATES,

        direct_results

    ):

        require(

            evaluator.score(start) == reference,

            "Prefix sum evaluation mismatch"

        )

    measured = benchmark_search(evaluator)

    exact = measured["exhaustive"]
    greedy = measured["greedy"]

    require(

        exact["score"] == min(direct_results)

        and exact["evaluatedCandidates"]
            == len(CANDIDATES),

        "Exhaustive optimality validation failed"

    )

    require(

        exact["score"] <= greedy["score"]

        <= evaluator.score(0),

        "Invalid greedy search result"

    )

    # Evaluate both recommendations on the same
    # 1-second reference grid.

    baseline = direct_score(
        counts,
        0,
        1
    )

    best_reference = min(

        direct_score(counts, start, 1)

        for start in CANDIDATES

    )

    results = []

    schedules = []

    for name, result in measured.items():

        predicted = result["score"]

        start = predicted[3]

        reference = direct_score(

            counts,

            start,

            1

        )

        require(

            best_reference <= reference,

            "Reference optimality mismatch"

        )

        schedule = build_schedule(

            start_utc,

            fov,

            sample_step,

            name,

            start,

            counts,

            invalid

        )

        require(

            sum(
                row["referenceAffected"]
                for row in schedule
            ) == reference[0],

            "Schedule exposure count mismatch"

        )

        incomplete = sum(

            not row["coverageComplete"]

            for row in schedule

        )

        false_clear = sum(

            row["missedInterference"]

            for row in schedule

        )

        results.append({

            "fovDiameterDeg": fov,

            "sampleStepSeconds": sample_step,

            "algorithm": name,

            "candidateCount": len(CANDIDATES),

            "evaluatedCandidates":
                result["evaluatedCandidates"],

            "startOffsetSeconds": start,

            "recommendedStartUtc": format_utc(

                start_utc + timedelta(seconds=start)

            ),

            "baselineAffectedExposures": baseline[0],

            "predictedAffectedExposures": predicted[0],

            "referenceAffectedExposures": reference[0],

            "referenceAffectedExposurePercent":

                100.0 * reference[0] / EXPOSURE_COUNT,

            "referenceOptimalAffectedExposures":
                best_reference[0],

            "affectedExposureReductionPercent":

                reduction(
                    baseline[0],
                    reference[0]
                ),

            "baselineAffectedSamples": baseline[1],

            "referenceAffectedSamples": reference[1],

            "affectedSampleReductionPercent":

                reduction(
                    baseline[1],
                    reference[1]
                ),

            "baselineHitOccurrences": baseline[2],

            "referenceHitOccurrences": reference[2],

            "hitOccurrenceReductionPercent":

                reduction(
                    baseline[2],
                    reference[2]
                ),

            "missedAffectedExposures": false_clear,

            "incompleteCoverageExposures": incomplete,

            "matchesSampleGridOptimum":

                predicted == exact["score"],

            "matchesReferenceGridOptimum":

                reference == best_reference,

            "referenceExposureRegret":

                reference[0] - best_reference[0],

            "medianSearchMs": result["medianMs"],

            "minimumSearchMs": result["minimumMs"],

            "maximumSearchMs": result["maximumMs"],

            "repetitions": REPETITIONS

        })

        schedules.extend(schedule)

    details = {

        "fovDiameterDeg": fov,

        "sampleStepSeconds": sample_step,

        "baselineReferenceScore": score_dict(
            baseline
        ),

        "optimalReferenceScore": score_dict(
            best_reference
        ),

        "searchResults": {

            name: {

                **value,

                "score": score_dict(value["score"])

            }

            for name, value in measured.items()

        },

        "greedyMatchesExhaustive":

            greedy["score"] == exact["score"],

        "allCandidateScoresValidated": True

    }

    return results, schedules, details


# ============================================
# 10. Main benchmark
# ============================================

def main():

    previous, start_utc, counts, invalid = (
        load_source()
    )

    require(

        SESSION_SECONDS == 390

        and len(CANDIDATES) == 142,

        "Unexpected optimization configuration"

    )

    results = []

    schedules = []

    experiments = []

    for fov, values in counts.items():

        for sample_step in SAMPLE_STEPS:

            print(

                f"[EXPERIMENT] FOV={fov} deg "

                f"| Sampling={sample_step}s",

                flush=True

            )

            rows, recommended, details = (
                evaluate_case(

                    start_utc,

                    fov,

                    sample_step,

                    values,

                    invalid

                )
            )

            results.extend(rows)

            schedules.extend(recommended)

            experiments.append(details)

    expected_experiments = (

        len(FOV_COLUMNS)

        * len(SAMPLE_STEPS)

    )

    require(

        len(experiments) == expected_experiments

        and len(results) == expected_experiments * 2

        and len(schedules)

            == expected_experiments * 2 * EXPOSURE_COUNT,

        "Experiment count mismatch"

    )

    write_csv(SCALING, results)

    write_csv(SCHEDULES, schedules)

    report = {

        "project": "ORBIT-Lab",

        "step": 78,

        "schemaVersion": "1.0.0",

        "completedAtUtc":
            format_utc(datetime.now(timezone.utc)),

        "datasetSha256":
            previous["datasetSha256"],

        "sourceTimelineSha256":
            sha256(TIMELINE),

        "sourceReportSha256":
            sha256(PREVIOUS),

        "scalingSha256":
            sha256(SCALING),

        "scheduleSha256":
            sha256(SCHEDULES),

        "observer":
            previous["observer"],

        "target":
            previous["target"],

        "objects": OBJECTS,

        "startUtc":
            previous["startUtc"],

        "durationSeconds": DURATION,

        "referenceSampleSeconds": 1,

        "optimizationSampleSeconds": SAMPLE_STEPS,

        "fovDiameterDegrees": list(FOV_COLUMNS),

        "exposureSeconds": EXPOSURE_SECONDS,

        "exposureCount": EXPOSURE_COUNT,

        "gapSeconds": GAP_SECONDS,

        "sessionSeconds": SESSION_SECONDS,

        "searchStepSeconds": SEARCH_STEP,

        "candidateCount": len(CANDIDATES),

        "repetitions": REPETITIONS,

        "objective": [

            "Minimize affected exposures",

            "Minimize affected samples",

            "Minimize hit occurrences",

            "Minimize start delay"

        ],

        "optimizationScope":
            "Fixed-cadence observation start optimization",

        "algorithms": [

            "Exhaustive Search",

            "Greedy Local Search"

        ],

        "timingScope":

            "Search only; prefix sum preparation "

            "and orbit propagation excluded",

        "experimentCount": len(experiments),

        "algorithmResultCount": len(results),

        "scheduleRowCount": len(schedules),

        "results": results,

        "experiments": experiments,

        "sourceStatisticsReproduced": True,

        "allCandidateScoresValidated": True,

        "exhaustiveOptimalityValidated": True,

        "brightnessEvaluated": False,

        "continuousTimeCoverageProven": False,

        "fullCatalogCoverageComplete":
            not any(invalid),

        "passed": True

    }

    write_json(REPORT, report)

    print()
    print("========================================")
    print(" ORBIT-Lab Schedule Optimization")
    print("========================================")

    print(f"Objects: {OBJECTS:,}")
    print(f"Candidates: {len(CANDIDATES)}")
    print(f"Experiments: {len(experiments)}")
    print(f"Algorithm results: {len(results)}")

    print()

    for row in results:

        if row["sampleStepSeconds"] != 1:

            continue

        print(

            f"FOV {row['fovDiameterDeg']:>3.1f} deg | "

            f"{row['algorithm']:>10} | "

            f"Exposures "

            f"{row['baselineAffectedExposures']} "

            f"-> {row['referenceAffectedExposures']} | "

            f"Delay {row['startOffsetSeconds']}s | "

            f"Search {row['medianSearchMs']:.6f}ms"

        )

    print()
    print(f"Report: {REPORT}")
    print("RESULT: OPTIMIZATION VALIDATION PASSED")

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