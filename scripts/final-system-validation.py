import argparse
import hashlib
import json
import os
import re
import struct
import subprocess
import sys

from datetime import datetime, timezone
from pathlib import Path
from urllib.request import urlopen
from urllib.error import HTTPError
from xml.etree import ElementTree as ET


ROOT = Path(__file__).resolve().parent.parent

VALIDATION = ROOT / "docs/validation"

WORK = ROOT / "engine/build/final-validation"

BUILD_REPORT = WORK / "build-validation.json"

FINAL_REPORT = VALIDATION / "final-release-validation.json"

VERSION = "1.0.0"

BASE = "http://127.0.0.1:8080"

REFERENCE_JOB = "a7d0f040-25f4-413c-8da0-49d8875709ea"

FLAGS = {
    "70": "allResultsConsistent",
    "71": "passed",
    "71b": "evaluationCompleted",
    "72": "allResultsMatched",
    "73": "passed",
    "74": "dataValidationPassed",
    "75": "dataValidationPassed",
    "76": "passed",
    "77": "passed",
    "78": "passed"
}

PAGES = [
    "/",
    "/pages/satellites.html",
    "/pages/orbital-elements.html",
    "/pages/astronomical-targets.html",
    "/pages/observation-stations.html",
    "/pages/orbit-visualization.html",
    "/pages/large-scale-visualization.html",
    "/pages/rendering-benchmark.html",
    "/pages/analysis.html",
    "/pages/jobs.html",
    "/pages/results.html",
    "/pages/research-dashboard.html"
]

BROWSER_CHECKS = [
    "Navigation and system information",
    "Satellite and orbital element management",
    "Target and observation station management",
    "Single satellite trajectory visualization",
    "Large-scale visualization and playback",
    "Object type and proximity distance filters",
    "Proximity lines, density and heatmap",
    "Astronomy analysis submission",
    "Analysis job and result pages",
    "Rendering benchmark page controls",
    "Research dashboard charts and filters",
    "README and Mermaid documentation"
]


# ============================================
# 1. Utilities
# ============================================

def require(condition, message):

    if not condition:
        raise RuntimeError(message)


def now():

    return datetime.now(
        timezone.utc
    ).isoformat()


def read_json(path):

    return json.loads(
        path.read_text(encoding="utf-8-sig")
    )


def write_json(path, data):

    path.parent.mkdir(
        parents=True,
        exist_ok=True
    )

    path.write_text(

        json.dumps(
            data,
            ensure_ascii=False,
            indent=2,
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


def verify_hash(path, expected):

    require(
        path.is_file(),
        f"Missing file: {path}"
    )

    actual = sha256(path)

    require(
        actual == expected.upper(),
        f"Checksum mismatch: {path}"
    )

    print(f"[PASS] SHA-256: {path.name}")

    return actual


def run_command(name, command, cwd=ROOT, env=None):

    WORK.mkdir(
        parents=True,
        exist_ok=True
    )

    log = WORK / f"{name}.log"

    print(
        f"[RUN] {name}",
        flush=True
    )

    with log.open("wb") as file:

        result = subprocess.run(

            command,

            cwd=cwd,

            env=env,

            stdout=file,

            stderr=subprocess.STDOUT

        )

    output = log.read_text(
        encoding="utf-8",
        errors="replace"
    )

    if result.returncode != 0:

        print(output[-10000:])

        raise RuntimeError(

            f"{name} failed: {result.returncode}. "

            f"Log: {log}"

        )

    print(f"[PASS] {name}")

    return output


# ============================================
# 2. Source snapshot
# ============================================

def repository_files():

    result = subprocess.check_output(

        [
            "git",
            "ls-files",
            "-z",
            "--cached",
            "--others",
            "--exclude-standard"
        ],

        cwd=ROOT

    )

    paths = set(
        result.decode("utf-8").split("\0")
    )

    paths.discard("")

    paths.discard(
        "docs/validation/final-release-validation.json"
    )

    return sorted(paths)


def source_fingerprint():

    digest = hashlib.sha256()

    paths = repository_files()

    for name in paths:

        path = ROOT / name

        require(
            path.is_file(),
            f"Repository file missing: {name}"
        )

        digest.update(name.encode("utf-8"))

        digest.update(b"\0")

        digest.update(
            bytes.fromhex(sha256(path))
        )

    return {

        "files": len(paths),

        "sha256": digest.hexdigest().upper()

    }


def verify_versions():

    checks = {

        "engine/CMakeLists.txt":
            "VERSION 1.0.0",

        "engine/large-scale/CMakeLists.txt":
            "VERSION 1.0.0",

        "backend/pom.xml":
            "<version>1.0.0</version>",

        (
            "backend/src/main/java/"
            "com/orbitlab/backend/service/impl/"
            "SystemServiceImpl.java"
        ):
            '"1.0.0"',

        "frontend/js/config.js":
            'FRONTEND_VERSION: "1.0.0"'

    }

    for name, value in checks.items():

        content = (ROOT / name).read_text(
            encoding="utf-8-sig"
        )

        require(

            value in content,

            f"Version mismatch: {name}"

        )

    print("[PASS] Project version consistency")


def verify_documentation():

    documents = [

        "README.md",

        "CHANGELOG.md",

        "docs/ARCHITECTURE.md",

        "docs/RESEARCH.md",

        "docs/GETTING_STARTED.md"

    ]

    for name in documents:

        path = ROOT / name

        require(

            path.is_file()
            and path.stat().st_size > 0,

            f"Missing documentation: {name}"

        )

    schema_files = [

        name

        for name in repository_files()

        if name.lower().endswith(".sql")

    ]

    require(
        bool(schema_files),
        "No SQL initialization file found"
    )

    print("[PASS] Documentation and SQL files")

    return schema_files


# ============================================
# 3. Build and automated tests
# ============================================

def build_validation():

    BUILD_REPORT.unlink(missing_ok=True)

    verify_versions()

    schema_files = verify_documentation()

    before = source_fingerprint()

    started = now()

    run_command(

        "cmake-configure",

        [
            "cmake",
            "-S", "engine",
            "-B", "engine/build"
        ]

    )

    run_command(

        "cmake-build",

        [
            "cmake",
            "--build", "engine/build",
            "--config", "Release",
            "--parallel", "12"
        ]

    )

    ctest_output = run_command(

        "ctest",

        [
            "ctest",
            "--test-dir", "engine/build",
            "-C", "Release",
            "--output-on-failure"
        ]

    )

    match = re.search(

        r"(\d+) tests failed out of (\d+)",

        ctest_output

    )

    require(
        match is not None,
        "CTest summary unavailable"
    )

    cpp_failed = int(match.group(1))
    cpp_total = int(match.group(2))

    require(

        cpp_total == 26
        and cpp_failed == 0,

        "C++ test count or result mismatch"

    )

    print(
        f"[PASS] C++ tests: {cpp_total - cpp_failed}/{cpp_total}"
    )

    run_command(

        "large-scale-configure",

        [
            "cmake",
            "-S", "engine/large-scale",
            "-B", "engine/build/large-scale"
        ]

    )

    run_command(

        "large-scale-build",

        [
            "cmake",
            "--build", "engine/build/large-scale",
            "--config", "Release",
            "--parallel", "12"
        ]

    )

    executables = [

        "engine/build/Release/astronomy_report_engine.exe",

        "engine/build/Release/trajectory_engine.exe"

    ]

    executables.extend(

        "engine/build/large-scale/Release/" + name

        for name in [

            "large_scale_engine.exe",

            "accuracy_engine.exe",

            "collision_benchmark_engine.exe",

            "parallel_collision_engine.exe",

            "astronomy_benchmark_engine.exe"

        ]

    )

    executable_hashes = {}

    for name in executables:

        path = ROOT / name

        require(
            path.is_file(),
            f"Executable missing: {name}"
        )

        executable_hashes[name] = sha256(path)

    # Remove only stale Maven test result XML files.

    surefire = ROOT / "backend/target/surefire-reports"

    for path in surefire.glob("TEST-*.xml"):

        path.unlink()

    env = os.environ.copy()

    env["ORBITLAB_JOBS_ENABLED"] = "false"

    run_command(

        "maven-test",

        [
            "cmd.exe",
            "/d",
            "/c",
            "mvnw.cmd",
            "test"
        ],

        cwd=ROOT / "backend",

        env=env

    )

    totals = {

        "tests": 0,

        "failures": 0,

        "errors": 0,

        "skipped": 0

    }

    files = list(
        surefire.glob("TEST-*.xml")
    )

    require(
        bool(files),
        "Maven test reports unavailable"
    )

    for path in files:

        suite = ET.parse(path).getroot()

        for key in totals:

            totals[key] += int(
                suite.attrib.get(key, 0)
            )

    require(

        totals["tests"] > totals["skipped"]

        and totals["failures"] == 0

        and totals["errors"] == 0,

        "Backend test validation failed"

    )

    after = source_fingerprint()

    require(
        before == after,
        "Source files changed during build validation"
    )

    report = {

        "project": "ORBIT-Lab",

        "version": VERSION,

        "startedAtUtc": started,

        "completedAtUtc": now(),

        "sourceSnapshot": after,

        "schemaFiles": schema_files,

        "cppTests": {

            "total": cpp_total,

            "passed": cpp_total - cpp_failed,

            "failed": cpp_failed

        },

        "backendTests": totals,

        "executables": executable_hashes,

        "passed": True

    }

    write_json(
        BUILD_REPORT,
        report
    )

    print()
    print("========================================")
    print(" ORBIT-Lab Build Validation")
    print("========================================")

    print(f"C++ tests: {cpp_total}/{cpp_total}")

    print(f"Backend tests: {totals}")

    print(f"Required executables: {len(executables)}")

    print(f"Report: {BUILD_REPORT}")

    print("RESULT: BUILD VALIDATION PASSED")


# ============================================
# 4. HTTP utilities
# ============================================

def get(path):

    with urlopen(

        BASE + path,

        timeout=30

    ) as response:

        require(

            response.status == 200,

            f"HTTP error: {path}"

        )

        return response.read()


def get_json(path):

    return json.loads(get(path))


def expect_status(path, expected):

    try:

        get(path)

    except HTTPError as error:

        require(

            error.code == expected,

            f"{path}: HTTP {error.code}, expected {expected}"

        )

        print(
            f"[PASS] HTTP {expected}: {path}"
        )

        return

    raise RuntimeError(
        f"Expected HTTP {expected}: {path}"
    )


# ============================================
# 5. Research report validation
# ============================================

def verify_reports():

    reports = {}

    hashes = {}

    for step, flag in FLAGS.items():

        path = (

            VALIDATION

            / f"large-scale-step{step}.json"

        )

        report = read_json(path)

        actual_step = (

            str(report["step"])

            .lower()

            .replace("-", "")

        )

        require(

            report["project"] == "ORBIT-Lab"

            and actual_step == step

            and report[flag] is True

            and report.get("smokeTest") is not True,

            f"Invalid Step {step} report"

        )

        response = get(
            f"/api/v1/research/reports/{step}"
        )

        require(

            response == path.read_bytes(),

            f"Research API data mismatch: {step}"

        )

        reports[step] = report

        hashes[step] = sha256(path)

        print(
            f"[PASS] Research report: Step {step}"
        )

    r = reports

    dataset_hash = r["70"]["datasetSha256"]

    manifest = read_json(

        ROOT / "docs/datasets/spacetrack-manifest.json"

    )

    objects = r["70"]["objects"]

    require(

        objects == manifest["validUniqueObjects"]

        and objects == 32652,

        "Dataset object count mismatch"

    )

    full = next(

        row for row in manifest["datasets"]

        if row["objects"] == objects

    )

    require(

        full["sha256"].upper() == dataset_hash.upper(),

        "Manifest dataset mismatch"

    )

    verify_hash(
        ROOT / full["file"],
        dataset_hash
    )

    for step in [

        "71", "73", "74",
        "75", "76", "77", "78"

    ]:

        require(

            r[step]["datasetSha256"] == dataset_hash,

            f"Dataset provenance mismatch: {step}"

        )

    largest = next(

        row for row in r["72"]["datasets"]

        if row["objects"] == objects

    )

    require(

        largest["datasetSha256"] == dataset_hash,

        "Step 72 dataset mismatch"

    )

    require(

        r["71"]["fullDataset"]["objects"] == objects

        and r["73"]["objects"] == objects

        and r["74"]["objects"] == objects

        and r["75"]["objects"] == objects

        and r["76"]["sourceObjectCount"] == objects

        and r["77"]["engineSummary"]["objects"] == objects

        and r["78"]["objects"] == objects,

        "Research object count mismatch"

    )

    require(

        r["73"]["frames"] == r["74"]["frames"]

        == r["75"]["frames"]

        and r["73"]["referenceResult"]["failedStates"]

        == r["74"]["invalidStates"],

        "Frame coverage mismatch"

    )

    require(

        r["75"]["sourcePairSha256"]

        == r["73"]["referenceResult"]["pairSha256"]

        and r["75"]["sourcePositionSha256"]

        == r["74"]["positionSha256"]

        and r["76"]["sourcePositionSha256"]

        == r["74"]["positionSha256"]

        and r["76"]["sourcePairSha256"]

        == r["75"]["pairSha256"],

        "Visualization source mismatch"

    )

    require(

        r["73"]["referenceResult"]["hits"]

        == r["75"]["verifiedPairOccurrences"]

        == r["76"]["sourcePairOccurrences"],

        "Proximity result count mismatch"

    )

    require(

        r["78"]["sourceTimelineSha256"]

        == r["77"]["timelineSha256"]

        and r["78"]["startUtc"]

        == r["77"]["startUtc"],

        "Optimization source mismatch"

    )

    verify_hash(

        VALIDATION / "step77-interference-timeline.csv",

        r["77"]["timelineSha256"]

    )

    verify_hash(

        VALIDATION / "large-scale-step77.json",

        r["78"]["sourceReportSha256"]

    )

    verify_hash(

        VALIDATION / "step78-optimization-scaling.csv",

        r["78"]["scalingSha256"]

    )

    verify_hash(

        VALIDATION / "step78-recommended-schedules.csv",

        r["78"]["scheduleSha256"]

    )

    verify_hash(

        ROOT / r["73"]["canonicalBinary"],

        r["73"]["referenceResult"]["pairSha256"]

    )

    print("[PASS] Research report provenance")

    return reports, hashes


# ============================================
# 6. Binary visualization validation
# ============================================

def verify_visualization(reports):

    data = ROOT / "data/processed/visualization"

    step74 = data / "step74"

    step75 = data / "step75"

    position_path = step74 / "positions.bin"

    catalog_path = step74 / "catalog.json"

    pair_path = step75 / "pairs.bin"

    index_path = step75 / "index.bin"

    timeline_path = step75 / "timeline.json"

    r74 = reports["74"]

    r75 = reports["75"]

    files = [

        (position_path, r74["positionSha256"]),

        (catalog_path, r74["catalogSha256"]),

        (pair_path, r75["pairSha256"]),

        (index_path, r75["indexSha256"]),

        (timeline_path, r75["timelineSha256"])

    ]

    hashes = {}

    for path, expected in files:

        hashes[path.relative_to(ROOT).as_posix()] = (

            verify_hash(path, expected)

        )

    position_api = (
        "/api/v1/visualization/large-scale"
    )

    pair_api = (
        "/api/v1/visualization/conjunction"
    )

    require(

        get(f"{position_api}/catalog")

        == catalog_path.read_bytes(),

        "Catalog API mismatch"

    )

    require(

        get(f"{pair_api}/timeline")

        == timeline_path.read_bytes(),

        "Timeline API mismatch"

    )

    catalog = read_json(catalog_path)

    timeline = read_json(timeline_path)

    frames = catalog["frameCount"]

    frame_bytes = catalog["frameBytes"]

    require(

        catalog["objectCount"] == r74["objects"]

        and frames == r74["frames"]

        and frame_bytes == r74["objects"] * 24

        and position_path.stat().st_size

        == frames * frame_bytes

        and index_path.stat().st_size == frames * 16

        and pair_path.stat().st_size == r75["pairBytes"],

        "Binary dimensions mismatch"

    )

    indices = [

        0,

        frames // 2,

        frames - 1

    ]

    with (

        position_path.open("rb") as positions,

        pair_path.open("rb") as pairs,

        index_path.open("rb") as index

    ):

        for frame in indices:

            positions.seek(
                frame * frame_bytes
            )

            expected_positions = positions.read(
                frame_bytes
            )

            actual_positions = get(

                f"{position_api}/frames/{frame}"

            )

            require(

                actual_positions == expected_positions

                and len(actual_positions) == frame_bytes,

                f"Position frame mismatch: {frame}"

            )

            index.seek(frame * 16)

            offset, count = struct.unpack(

                "<QQ",

                index.read(16)

            )

            require(

                count == timeline["frames"][frame]["pairs"]

                and offset + count * 16

                    <= pair_path.stat().st_size,

                "Pair index mismatch"

            )

            pairs.seek(offset)

            expected_pairs = pairs.read(count * 16)

            actual_pairs = get(

                f"{pair_api}/frames/{frame}"

            )

            require(

                actual_pairs == expected_pairs

                and len(actual_pairs) == count * 16,

                f"Proximity frame mismatch: {frame}"

            )

            print(
                f"[PASS] Visualization frame: {frame}"
            )

    for api in [position_api, pair_api]:

        expect_status(
            f"{api}/frames/-1",
            400
        )

        expect_status(
            f"{api}/frames/{frames}",
            400
        )

    return {

        "objects": catalog["objectCount"],

        "frames": frames,

        "verifiedFrameIndices": indices,

        "fileHashes": hashes,

        "passed": True

    }


# ============================================
# 7. Reuse Step 66 integration test
# ============================================

def verify_analysis_job(reference_job):

    original = VALIDATION / "system-integration.json"

    backup = original.read_bytes()

    # Preserve the historical Step 66 report.
    # The existing script writes to the same file.

    try:

        original.unlink()

        run_command(

            "system-integration",

            [

                "powershell.exe",

                "-NoProfile",

                "-ExecutionPolicy", "Bypass",

                "-File",

                str(ROOT / "scripts/system-integration-test.ps1"),

                "-BaseUrl", BASE,

                "-ReferenceJobId", reference_job

            ]

        )

        result = read_json(original)

        require(

            result["status"] == "PASSED"

            and result["failed"] == 0

            and result["passed"] == 15

            and result["backendVersion"] == VERSION,

            "Analysis integration validation failed"

        )

        write_json(

            WORK / "release-integration.json",

            result

        )

        return result

    finally:

        original.write_bytes(backup)


# ============================================
# 8. Final runtime validation
# ============================================

def final_validation(args):

    require(

        args.browser_checked,

        "Manual browser checks must be completed first"

    )

    FINAL_REPORT.unlink(missing_ok=True)

    started = now()

    verify_versions()

    schema_files = verify_documentation()

    build = read_json(BUILD_REPORT)

    require(

        build["passed"] is True

        and build["version"] == VERSION

        and build["sourceSnapshot"] == source_fingerprint(),

        "Source changed after build validation"

    )

    for name, expected in build["executables"].items():

        verify_hash(
            ROOT / name,
            expected
        )

    health = get_json("/actuator/health")

    require(

        health["status"] == "UP",

        "Backend health check failed"

    )

    system = get_json("/api/v1/system/info")

    require(

        system["applicationName"] == "ORBIT-Lab"

        and system["backendVersion"] == VERSION

        and system["status"] == "RUNNING",

        "Unexpected backend version or status"

    )

    print("[PASS] Backend health and version")

    endpoints = [

        "/api/v1/satellites",

        "/api/v1/orbital-elements",

        "/api/v1/astronomical-targets",

        "/api/v1/observation-stations",

        "/api/v1/analysis/jobs",

        "/api/v1/analysis/results"

    ]

    for path in endpoints:

        page = get_json(
            path + "?page=0&size=1"
        )

        require(

            isinstance(page["content"], list)

            and page["totalElements"] >= 0,

            f"Invalid paginated API: {path}"

        )

        print(f"[PASS] API: {path}")

    for page in PAGES:

        content = get(page)

        require(

            b"<html" in content.lower()

            and b"ORBIT-Lab" in content,

            f"Frontend page unavailable: {page}"

        )

        print(f"[PASS] Frontend: {page}")

    require(

        get("/js/config.js")

        == (ROOT / "frontend/js/config.js").read_bytes(),

        "Deployed frontend configuration mismatch"

    )

    expect_status(

        "/api/v1/research/reports/999",

        404

    )

    reports, report_hashes = verify_reports()

    visualization = verify_visualization(reports)

    integration = verify_analysis_job(
        args.reference_job
    )

    require(

        build["sourceSnapshot"] == source_fingerprint(),

        "Source files changed during final validation"

    )

    result = {

        "project": "ORBIT-Lab",

        "version": VERSION,

        "step": 81,

        "schemaVersion": "1.0.0",

        "startedAtUtc": started,

        "completedAtUtc": now(),

        "buildValidation": build,

        "runtime": {

            "health": health["status"],

            "backendVersion": system["backendVersion"],

            "javaVersion": system["javaVersion"],

            "databaseApiChecks": len(endpoints),

            "frontendHttpChecks": len(PAGES)

        },

        "researchReportCount": len(report_hashes),

        "researchReportHashes": report_hashes,

        "visualization": visualization,

        "analysisIntegration": integration,

        "schemaFiles": schema_files,

        "manualBrowserValidation": {

            "userConfirmed": True,

            "checks": BROWSER_CHECKS,

            "automatedBrowserTesting": False

        },

        "historicalBenchmarksRerun": False,

        "freshDatabaseInstallationValidated": False,

        "productionDeploymentValidated": False,

        "passed": True

    }

    write_json(
        FINAL_REPORT,
        result
    )

    print()
    print("========================================")
    print(" ORBIT-Lab v1.0.0 Final Validation")
    print("========================================")

    print(f"C++ tests: {build['cppTests']['passed']}")

    print(f"Backend tests: {build['backendTests']}")

    print(f"Database API checks: {len(endpoints)}")

    print(f"Frontend HTTP checks: {len(PAGES)}")

    print(f"Research reports: {len(report_hashes)}")

    print(f"Analysis integration checks: {integration['passed']}")

    print(f"Visualization objects: {visualization['objects']:,}")

    print("Manual browser validation: USER CONFIRMED")

    print(f"Report: {FINAL_REPORT}")

    print("RESULT: FINAL VALIDATION PASSED")


# ============================================
# 9. Entry point
# ============================================

def main():

    parser = argparse.ArgumentParser()

    parser.add_argument(

        "stage",

        choices=["build", "final"]

    )

    parser.add_argument(

        "--browser-checked",

        action="store_true"

    )

    parser.add_argument(

        "--reference-job",

        default=REFERENCE_JOB

    )

    args = parser.parse_args()

    if args.stage == "build":

        build_validation()

    else:

        final_validation(args)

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