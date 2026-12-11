import { ANALYSIS_TYPE_LABELS } from "../models/jobModel.js";

import {
    getReport,
    formatNumber,
    formatUnit,
    formatPercentage,
    formatSeconds,
    formatMilliseconds,
    formatBoolean,
    formatUtc
} from "../models/resultModel.js";

import {
    renderResultCharts,
    destroyResultCharts
} from "../visualization/resultCharts.js";

const $ = id => document.getElementById(id);

function setText(id, value) {
    $(id).textContent = value ?? "--";
}

function createCell(value) {
    const cell = document.createElement("td");
    cell.textContent = value ?? "--";
    return cell;
}

function createRow(values) {
    const row = document.createElement("tr");

    values.forEach(value => {
        row.appendChild(createCell(value));
    });

    return row;
}

function typeLabel(type) {
    return ANALYSIS_TYPE_LABELS[type] ?? type ?? "--";
}

function renderDataGrid(id, items) {
    const fragment = document.createDocumentFragment();

    items.forEach(([label, value]) => {
        const container = document.createElement("div");
        const title = document.createElement("dt");
        const description = document.createElement("dd");

        title.textContent = label;
        description.textContent = value ?? "--";

        container.append(title, description);
        fragment.appendChild(container);
    });

    $(id).replaceChildren(fragment);
}

export function renderResultList(response, selectedJobId, onSelect) {
    const fragment = document.createDocumentFragment();
    const results = response.content ?? [];

    if (results.length === 0) {
        const row = document.createElement("tr");
        const cell = createCell("저장된 분석 결과가 없습니다.");

        cell.colSpan = 6;
        row.appendChild(cell);
        fragment.appendChild(row);
    }

    results.forEach(result => {
        const row = createRow([
            result.id,
            result.jobId,
            typeLabel(result.analysisType),
            formatMilliseconds(result.executionTimeMs),
            formatUtc(result.createdAt)
        ]);

        row.dataset.jobId = result.jobId;

        if (result.jobId === selectedJobId) {
            row.classList.add("result-selected");
        }

        const actionCell = document.createElement("td");
        const button = document.createElement("button");

        button.type = "button";
        button.className = "result-button";
        button.textContent = "결과 보기";

        button.addEventListener("click", () => {
            onSelect(result.jobId);
        });

        actionCell.appendChild(button);
        row.appendChild(actionCell);
        fragment.appendChild(row);
    });

    $("result-table-body").replaceChildren(fragment);

    setText(
        "result-count",
        `전체 결과: ${formatNumber(response.totalElements, 0)}개`
    );

    const totalPages = response.totalPages;
    const currentPage = totalPages === 0
        ? 0
        : response.page + 1;

    setText(
        "result-page-information",
        `${currentPage} / ${totalPages}`
    );

    $("result-previous").disabled =
        response.first || totalPages === 0;

    $("result-next").disabled =
        response.last || totalPages === 0;
}

export function highlightSelectedResult(jobId) {
    document.querySelectorAll("#result-table-body tr")
        .forEach(row => {
            row.classList.toggle(
                "result-selected",
                jobId !== null && row.dataset.jobId === jobId
            );
        });
}

function renderReportInformation(response, report) {
    renderDataGrid("report-information", [
        ["결과 ID", response.id],
        ["작업 ID", response.jobId],
        ["분석 유형", typeLabel(response.analysisType)],
        ["보고서 ID", report?.reportId],
        ["보고서 이름", report?.reportName],
        ["스키마 버전", response.schemaVersion ?? report?.schemaVersion],
        ["보고서 생성 시각 (UTC)", formatUtc(report?.generatedAtUtc)],
        ["결과 저장 시각 (UTC)", formatUtc(response.createdAt)],
        ["엔진 실행 시간", formatMilliseconds(response.executionTimeMs)]
    ]);

    $("result-job-link").href =
        `/pages/jobs.html?jobId=${encodeURIComponent(response.jobId)}`;
}

function renderMetrics(report) {
    const baseline = report.baseline ?? {};
    const recommended = report.recommended ?? {};
    const comparison = report.comparison ?? {};
    const optimization = report.optimization ?? {};

    setText(
        "baseline-interference",
        formatPercentage(baseline.geometricInterferencePercentage)
    );

    setText(
        "recommended-interference",
        formatPercentage(recommended.geometricInterferencePercentage)
    );

    setText(
        "interference-reduction",
        formatPercentage(comparison.geometricReductionPercentage)
    );

    setText(
        "objective-improvement",
        formatPercentage(comparison.objectiveImprovementPercentage)
    );

    setText(
        "eligible-candidates",
        formatUnit(optimization.eligibleCandidates, "개", 0)
    );

    setText(
        "recommended-delay",
        formatSeconds(comparison.recommendedDelaySeconds)
    );

    let notice = "최적화 결과를 확인할 수 없습니다.";

    if (optimization.solutionFound === false) {
        notice = "관측 조건을 만족하는 최적화 해를 찾지 못했습니다.";
    } else if (optimization.solutionFound === true) {
        if (optimization.improved === true) {
            notice = "유효한 관측 일정이 발견되었으며 목적함수가 개선되었습니다.";
        } else if (optimization.improved === false) {
            notice = "유효한 관측 일정은 발견되었으나 목적함수 개선은 확인되지 않았습니다.";
        } else {
            notice = "유효한 관측 일정이 발견되었습니다.";
        }
    }

    if (optimization.searchCompleted === false) {
        notice += " 전체 탐색이 완료되지 않았습니다.";
    }

    if (optimization.candidateLimitReached === true) {
        notice += " 후보 탐색 한도에 도달했습니다.";
    }

    setText("optimization-notice", notice);
}

function renderScheduleComparison(report) {
    const baseline = report.baseline ?? {};
    const recommended = report.recommended ?? {};

    const fields = [
        [
            "관측 시작 시각 (UTC)",
            "startUtc",
            formatUtc
        ],
        [
            "관측 종료 시각 (UTC)",
            "endUtc",
            formatUtc
        ],
        [
            "노출 횟수",
            "exposureCount",
            v => formatUnit(v, "회", 0)
        ],
        [
            "총 노출 시간",
            "totalExposureSeconds",
            formatSeconds
        ],
        [
            "기하학적 간섭 시간",
            "geometricOverlapSeconds",
            formatSeconds
        ],
        [
            "기하학적 간섭률",
            "geometricInterferencePercentage",
            formatPercentage
        ],
        [
            "밝기 간섭 시간",
            "brightOverlapSeconds",
            formatSeconds
        ],
        [
            "밝기 간섭률",
            "brightInterferencePercentage",
            formatPercentage
        ],
        [
            "판정 불가 중첩 시간",
            "unknownOverlapSeconds",
            formatSeconds
        ],
        [
            "관측 적합성",
            "observationEligible",
            v => formatBoolean(v, "적합", "부적합")
        ],
        [
            "분석 범위 충족 여부",
            "completeCoverage",
            v => formatBoolean(v, "충족", "미충족")
        ]
    ];

    const fragment = document.createDocumentFragment();

    fields.forEach(([label, key, formatter]) => {
        fragment.appendChild(createRow([
            label,
            formatter(baseline[key]),
            formatter(recommended[key])
        ]));
    });

    $("schedule-comparison-body").replaceChildren(fragment);
}

function renderComparison(report) {
    const data = report.comparison ?? {};

    renderDataGrid("comparison-information", [
        [
            "기하학적 간섭 감소 시간",
            formatSeconds(data.geometricReductionSeconds)
        ],
        [
            "기하학적 간섭 감소율",
            formatPercentage(data.geometricReductionPercentage)
        ],
        [
            "밝기 간섭 감소 시간",
            formatSeconds(data.brightReductionSeconds)
        ],
        [
            "목적함수 개선율",
            formatPercentage(data.objectiveImprovementPercentage)
        ],
        [
            "추천 관측 지연 시간",
            formatSeconds(data.recommendedDelaySeconds)
        ],
        [
            "목적함수 비용 감소량",
            formatNumber(data.objectiveCostReduction, 6)
        ],
        [
            "천체 고도 개선량",
            formatUnit(data.targetAltitudeImprovementDeg, "°", 4)
        ]
    ]);
}

function renderOptimization(report) {
    const data = report.optimization ?? {};

    renderDataGrid("optimization-information", [
        [
            "유효한 해 발견",
            formatBoolean(data.solutionFound)
        ],
        [
            "목적함수 개선",
            formatBoolean(data.improved)
        ],
        [
            "기존 일정 관측 적합성",
            formatBoolean(data.baselineEligible)
        ],
        [
            "전체 탐색 위치",
            formatUnit(data.totalSearchPositions, "개", 0)
        ],
        [
            "평가된 후보 일정",
            formatUnit(data.evaluatedCandidates, "개", 0)
        ],
        [
            "유효 후보 일정",
            formatUnit(data.eligibleCandidates, "개", 0)
        ],
        [
            "제외된 후보 일정",
            formatUnit(data.rejectedCandidates, "개", 0)
        ],
        [
            "탐색 완료",
            formatBoolean(data.searchCompleted)
        ],
        [
            "전수 탐색 완료",
            formatBoolean(data.exhaustiveSearchCompleted)
        ],
        [
            "후보 탐색 한도 도달",
            formatBoolean(data.candidateLimitReached)
        ],
        [
            "조기 종료",
            formatBoolean(data.stoppedEarly)
        ]
    ]);
}

function renderPerformance(response, report) {
    const data = report.performance ?? {};

    renderDataGrid("performance-information", [
        [
            "시야 교차 분석 시간",
            formatMilliseconds(data.crossingAnalysisMilliseconds)
        ],
        [
            "일정 최적화 시간",
            formatMilliseconds(data.optimizationMilliseconds)
        ],
        [
            "보고서 분석 시간",
            formatMilliseconds(data.reportAnalysisMilliseconds)
        ],
        [
            "보고서 내부 실행 시간",
            formatMilliseconds(data.executionMilliseconds)
        ],
        [
            "API 기록 엔진 실행 시간",
            formatMilliseconds(response.executionTimeMs)
        ]
    ]);
}

function renderQuality(report) {
    const quality = report.quality ?? {};
    const warnings = quality.warnings;

    renderDataGrid("quality-information", [
        [
            "분석 경고 존재",
            formatBoolean(quality.warningsPresent)
        ],
        [
            "경고 개수",
            Array.isArray(warnings)
                ? formatUnit(warnings.length, "개", 0)
                : "--"
        ]
    ]);

    const fragment = document.createDocumentFragment();

    if (Array.isArray(warnings) && warnings.length > 0) {
        warnings.forEach(warning => {
            const item = document.createElement("li");

            item.textContent = typeof warning === "string"
                ? warning
                : JSON.stringify(warning);

            fragment.appendChild(item);
        });
    } else {
        const item = document.createElement("li");

        item.textContent =
            Array.isArray(warnings) &&
            warnings.length === 0 &&
            quality.warningsPresent === false
                ? "보고된 분석 경고가 없습니다."
                : "경고 상세 정보가 없습니다.";

        fragment.appendChild(item);
    }

    $("quality-warnings").replaceChildren(fragment);
}

export function renderResultDashboard(response) {
    const report = getReport(response);

    renderReportInformation(response, report);

    const isAstronomy =
        response.analysisType === "ASTRONOMY_INTERFERENCE" &&
        report !== null;

    $("astronomy-dashboard").hidden = !isAstronomy;

    if (isAstronomy) {
        renderMetrics(report);
        renderScheduleComparison(report);
        renderComparison(report);
        renderOptimization(report);
        renderPerformance(response, report);
        renderQuality(report);
    }

    setText(
        "raw-report",
        report === null
            ? "--"
            : JSON.stringify(report, null, 2)
    );

    $("download-report").disabled = report === null;
    $("result-dashboard").hidden = false;

    renderResultCharts(isAstronomy ? report : null);
}

export function hideResultDashboard() {
    destroyResultCharts();
    $("result-dashboard").hidden = true;
}

export function setResultLoading(loading) {
    $("result-loading").hidden = !loading;
}

export function setListLoading(loading) {
    $("refresh-results").disabled = loading;
    $("result-type-filter").disabled = loading;
    $("result-page-size").disabled = loading;

    $("refresh-results").textContent = loading
        ? "조회 중..."
        : "새로고침";

    if (loading) {
        $("result-previous").disabled = true;
        $("result-next").disabled = true;
    }
}

export function showResultError(id, error) {
    const element = $(id);

    if (!error) {
        element.hidden = true;
        element.textContent = "";
        return;
    }

    const message =
        error.message ?? "분석 결과 조회에 실패했습니다.";

    element.textContent = error.requestId
        ? `${message}\n요청 ID: ${error.requestId}`
        : message;

    element.hidden = false;
}