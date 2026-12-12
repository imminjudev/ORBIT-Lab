import { CONFIG } from "../config.js";

const BASE = `${CONFIG.API_BASE_URL}/research/reports`;

export const REPORTS = [

    ["70", "궤도 전파 최적화", "allResultsConsistent"],

    ["71", "외부 SGP4 구현 비교", "passed"],

    ["71b", "IGS 정밀 궤도 비교", "evaluationCompleted"],

    ["72", "공간 탐색 알고리즘 비교", "allResultsMatched"],

    ["73", "병렬 근접 접근 분석", "passed"],

    ["74", "대규모 좌표 데이터 검증", "dataValidationPassed"],

    ["75", "근접 접근 거리 검증", "dataValidationPassed"],

    ["76", "렌더링 성능 평가", "passed"],

    ["77", "천문 관측 간섭 평가", "passed"],

    ["78", "관측 일정 최적화", "passed"]

].map(([id, title, flag]) => ({
    id,
    title,
    flag
}));


function require(condition, message) {

    if (!condition) {

        throw new Error(message);

    }

}


function normalizeStep(value) {

    return String(value)
        .toLowerCase()
        .replace(/-/g, "");

}


async function loadReport(definition) {

    const response = await fetch(

        `${BASE}/${definition.id}`,

        {
            cache: "no-store",
            signal: AbortSignal.timeout(15000)
        }

    );

    require(
        response.ok,
        `HTTP ${response.status}`
    );

    const report = await response.json();

    require(

        report.project === "ORBIT-Lab"

        && normalizeStep(report.step) === definition.id,

        "보고서 식별 정보 불일치"

    );

    require(

        report[definition.flag] === true

        && report.smokeTest !== true,

        "완료되지 않은 연구 보고서"

    );

    return report;

}


export async function loadResearchReports() {

    const results = await Promise.allSettled(

        REPORTS.map(loadReport)

    );

    const reports = {};

    const sources = results.map((result, index) => {

        const definition = REPORTS[index];

        if (result.status === "fulfilled") {

            reports[definition.id] = result.value;

            return {

                ...definition,

                available: true,

                status: definition.id === "71b"
                    ? "평가 완료"
                    : "검증 완료",

                url: `${BASE}/${definition.id}`

            };

        }

        return {

            ...definition,

            available: false,

            status: result.reason?.message
                ?? "보고서 조회 실패",

            url: null

        };

    });

    return {

        reports,

        sources,

        complete: sources.every(
            source => source.available
        )

    };

}


export function validateResearchLinks(reports) {

    const r = reports;

    const datasetHash = r["70"].datasetSha256;

    require(

        typeof datasetHash === "string"

        && /^[0-9a-f]{64}$/i.test(datasetHash),

        "데이터셋 체크섬이 올바르지 않습니다."

    );

    for (const id of [

        "71", "73", "74", "75",
        "76", "77", "78"

    ]) {

        require(

            r[id].datasetSha256 === datasetHash,

            `Step ${id} 데이터셋 불일치`

        );

    }

    const objects = r["70"].objects;

    const largest = r["72"].datasets.find(

        row => row.objects === objects

    );

    require(

        largest?.datasetSha256 === datasetHash,

        "Step 72 데이터셋 불일치"

    );

    require(

        r["71"].fullDataset.objects === objects

        && r["73"].objects === objects

        && r["74"].objects === objects

        && r["75"].objects === objects

        && r["76"].sourceObjectCount === objects

        && r["77"].engineSummary.objects === objects

        && r["78"].objects === objects,

        "연구 대상 규모 불일치"

    );

    require(

        r["73"].frames === r["74"].frames

        && r["74"].frames === r["75"].frames

        && r["73"].referenceResult.failedStates
            === r["74"].invalidStates,

        "좌표 데이터 검증 결과 불일치"

    );

    require(

        r["75"].sourcePairSha256
            === r["73"].referenceResult.pairSha256

        && r["75"].sourcePositionSha256
            === r["74"].positionSha256

        && r["76"].sourcePositionSha256
            === r["74"].positionSha256

        && r["76"].sourcePairSha256
            === r["75"].pairSha256,

        "시각화 연구 데이터 연결 불일치"

    );

    require(

        r["75"].verifiedPairOccurrences
            === r["73"].referenceResult.hits

        && r["76"].sourcePairOccurrences
            === r["75"].verifiedPairOccurrences,

        "근접 접근 탐지 횟수 불일치"

    );

    require(

        r["78"].sourceTimelineSha256
            === r["77"].timelineSha256

        && r["78"].startUtc === r["77"].startUtc,

        "관측 일정 최적화 데이터 불일치"

    );

    // Step 71-B uses an independent GPS dataset.
    // Its checksum is intentionally not compared
    // with the large-scale Space-Track dataset.

    return true;

}