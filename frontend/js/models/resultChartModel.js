function validNumber(value) {
    return Number.isFinite(value) ? value : null;
}

export function createResultChartData(report) {
    const baseline = report?.baseline ?? {};
    const recommended = report?.recommended ?? {};
    const optimization = report?.optimization ?? {};
    const performance = report?.performance ?? {};

    return {
        geometric: {
            labels: ["기존 일정", "최적화 일정"],
            values: [
                validNumber(baseline.geometricInterferencePercentage),
                validNumber(recommended.geometricInterferencePercentage)
            ],
            unit: "%",
            max: 100,
            integer: false
        },

        brightness: {
            labels: ["기존 일정", "최적화 일정"],
            values: [
                validNumber(baseline.brightInterferencePercentage),
                validNumber(recommended.brightInterferencePercentage)
            ],
            unit: "%",
            max: 100,
            integer: false
        },

        candidates: {
            labels: ["평가 후보", "유효 후보", "제외 후보"],
            values: [
                validNumber(optimization.evaluatedCandidates),
                validNumber(optimization.eligibleCandidates),
                validNumber(optimization.rejectedCandidates)
            ],
            unit: "개",
            max: null,
            integer: true
        },

        performance: {
            labels: [
                "시야 교차 분석",
                "일정 최적화",
                "보고서 분석",
                "보고서 내부 실행"
            ],
            values: [
                validNumber(performance.crossingAnalysisMilliseconds),
                validNumber(performance.optimizationMilliseconds),
                validNumber(performance.reportAnalysisMilliseconds),
                validNumber(performance.executionMilliseconds)
            ],
            unit: "ms",
            max: null,
            integer: false
        }
    };
}

export function hasChartData(values) {
    return values.some(value => Number.isFinite(value));
}

export function formatChartValue(value, unit) {
    if (!Number.isFinite(value)) {
        return "--";
    }

    const formatted = value.toLocaleString("ko-KR", {
        maximumFractionDigits: unit === "ms" ? 6 : 3
    });

    return unit === "ms"
        ? `${formatted} ms`
        : `${formatted}${unit}`;
}