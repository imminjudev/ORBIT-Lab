// ============================================
// Status Translation
// ============================================

const STATUS_LABELS = Object.freeze({

    PENDING: "대기 중",

    RUNNING: "실행 중",

    COMPLETED: "완료",

    FAILED: "실패",

    CANCELLED: "취소"

});


const ANALYSIS_TYPE_LABELS = Object.freeze({

    ORBIT_PROPAGATION:
        "궤도 전파",

    SATELLITE_OBSERVATION:
        "위성 관측",

    COLLISION_ANALYSIS:
        "충돌 위험 분석",

    ASTRONOMY_INTERFERENCE:
        "천문 관측 간섭 분석"

});


const NUMBER_FORMAT =
    new Intl.NumberFormat("ko-KR");


// ============================================
// Dashboard View
// ============================================

export class DashboardView {

    // ========================================
    // DOM Helper
    // ========================================

    setText(id, value) {

        const element =
            document.getElementById(id);

        if (element) {

            element.textContent =
                value ?? "--";

        }

    }


    setHidden(id, hidden) {

        const element =
            document.getElementById(id);

        if (element) {

            element.hidden = hidden;

        }

    }


    // ========================================
    // Number Formatting
    // ========================================

    formatCount(value) {

        return Number.isFinite(value)

            ? NUMBER_FORMAT.format(value)

            : "--";

    }


    formatNumber(value, digits = 2, suffix = "") {

        return Number.isFinite(value)

            ? `${value.toFixed(digits)}${suffix}`

            : "--";

    }


    formatUtc(value) {

        if (!value) {

            return "--";

        }

        const date = new Date(value);

        if (Number.isNaN(date.getTime())) {

            return "--";

        }

        return date.toISOString()
            .slice(0, 19)
            .replace("T", " ");

    }


    // ========================================
    // Loading State
    // ========================================

    setLoading(loading) {

        const dashboard =
            document.getElementById("dashboard");

        dashboard?.setAttribute(
            "aria-busy",
            String(loading)
        );

        if (loading) {

            this.setText(

                "dashboard-updated",

                "대시보드 데이터를 불러오는 중입니다."

            );

        }

    }


    // ========================================
    // Error State
    // ========================================

    renderErrors(errors) {

        if (errors.length === 0) {

            this.setHidden(
                "dashboard-error",
                true
            );

            return;

        }

        const requestIds = errors

            .map(item => item.error?.requestId)

            .filter(Boolean);

        let message =
            `일부 데이터 조회에 실패했습니다. `
            + `(실패한 요청: ${errors.length}개) `
            + `새로고침 후 다시 확인해 주세요.`;

        if (requestIds.length > 0) {

            message +=
                ` 첫 번째 요청 ID: ${requestIds[0]}`;

        }

        this.setText(
            "dashboard-error",
            message
        );

        this.setHidden(
            "dashboard-error",
            false
        );

    }


    // ========================================
    // Resource Statistics
    // ========================================

    renderResources(resources) {

        this.setText(
            "satellite-count",
            this.formatCount(resources.satellites)
        );

        this.setText(
            "orbital-count",
            this.formatCount(resources.orbitalElements)
        );

        this.setText(
            "target-count",
            this.formatCount(resources.targets)
        );

        this.setText(
            "station-count",
            this.formatCount(resources.stations)
        );

    }


    // ========================================
    // Job Statistics
    // ========================================

    renderJobStatistics(jobs) {

        this.setText(
            "job-total",
            this.formatCount(jobs.total)
        );

        this.setText(
            "pending-count",
            this.formatCount(jobs.pending)
        );

        this.setText(
            "running-count",
            this.formatCount(jobs.running)
        );

        this.setText(
            "completed-count",
            this.formatCount(jobs.completed)
        );

        this.setText(
            "failed-count",
            this.formatCount(jobs.failed)
        );

        this.setText(
            "cancelled-count",
            this.formatCount(jobs.cancelled)
        );

    }


    // ========================================
    // Comparison Bar
    // ========================================

    renderBar(id, value) {

        const bar =
            document.getElementById(id);

        const valid =
            Number.isFinite(value)
            && value >= 0
            && value <= 100;

        bar.style.width =
            valid ? `${value}%` : "0%";

        bar.parentElement.style.visibility =
            valid ? "visible" : "hidden";

    }


    // ========================================
    // Latest Result
    // ========================================

    renderLatestResult(result, available) {

        if (!result) {

            this.setHidden(
                "latest-result",
                true
            );

            this.setHidden(
                "result-empty",
                false
            );

            this.setText(

                "result-empty",

                available

                    ? "저장된 천문 관측 분석 결과가 없습니다."

                    : "최근 분석 결과를 불러오지 못했습니다."

            );

            return;

        }

        const report =
            result.result ?? {};

        const comparison =
            report.comparison ?? {};

        const optimization =
            report.optimization ?? {};

        const baseline =
            report.baseline ?? {};

        const recommended =
            report.recommended ?? {};


        // ====================================
        // Result Metadata
        // ====================================

        this.setHidden(
            "result-empty",
            true
        );

        this.setHidden(
            "latest-result",
            false
        );

        this.setText(

            "result-target",

            report.target?.name
            ?? "천문 관측 분석"

        );

        this.setText(

            "result-created",

            `${this.formatUtc(result.createdAt)} UTC`

        );

        const solution =
            optimization.solutionFound;

        const solutionLabel =
            document.getElementById(
                "result-solution"
            );

        solutionLabel.textContent =

            solution === true

                ? "관측 일정 탐색 완료"

                : solution === false

                    ? "적합한 관측 일정 없음"

                    : "탐색 결과 확인 불가";

        solutionLabel.className =
            "status-tag";

        if (solution === true) {

            solutionLabel.classList.add(
                "completed"
            );

        }


        // ====================================
        // Result Metrics
        // ====================================

        this.setText(

            "geometric-reduction",

            this.formatNumber(

                solution === true

                    ? comparison.geometricReductionPercentage

                    : null,

                2,

                "%"

            )

        );

        this.setText(

            "objective-improvement",

            this.formatNumber(

                solution === true

                    ? comparison.objectiveImprovementPercentage

                    : null,

                2,

                "%"

            )

        );

        this.setText(

            "recommended-delay",

            this.formatNumber(

                solution === true

                    ? comparison.recommendedDelaySeconds

                    : null,

                2,

                "초"

            )

        );

        this.setText(

            "engine-time",

            this.formatNumber(

                report.performance?.executionMilliseconds

                    ?? result.executionTimeMs,

                4,

                " ms"

            )

        );


        // ====================================
        // Interference Comparison
        // ====================================

        const baselinePercentage =
            baseline.geometricInterferencePercentage;

        const recommendedPercentage =

            solution === true

                ? recommended.geometricInterferencePercentage

                : null;

        this.setText(

            "baseline-percentage",

            this.formatNumber(
                baselinePercentage,
                2,
                "%"
            )

        );

        this.setText(

            "recommended-percentage",

            this.formatNumber(
                recommendedPercentage,
                2,
                "%"
            )

        );

        this.renderBar(
            "baseline-bar",
            baselinePercentage
        );

        this.renderBar(
            "recommended-bar",
            recommendedPercentage
        );


        // ====================================
        // Korean Research Explanation
        // ====================================

        let explanation =
            "분석 결과의 세부 정보를 확인해 주세요.";

        if (solution === true) {

            if (
                Number.isFinite(baselinePercentage)
                && Number.isFinite(recommendedPercentage)
            ) {

                explanation =

                    `기존 관측 일정의 기하학적 간섭 비율은 `
                    + `${this.formatNumber(baselinePercentage, 2, "%")}이며, `
                    + `추천 관측 일정에서는 `
                    + `${this.formatNumber(recommendedPercentage, 2, "%")}입니다. `

                    + `기하학적 간섭 비율은 전체 노출 시간 중 `
                    + `위성이 관측 시야에 들어오는 것으로 `
                    + `예측된 시간의 비율을 의미합니다.`;

            } else {

                explanation =
                    "적합한 관측 일정을 찾았으나 "
                    + "일부 간섭 지표를 계산할 수 없습니다.";

            }

            if (comparison.improved === false) {

                explanation +=
                    " 기존 일정 대비 목적함수 개선은 확인되지 않았습니다.";

            }

        } else if (solution === false) {

            explanation =

                "분석은 정상적으로 완료되었지만 "
                + "설정된 관측 조건과 탐색 범위 내에서 "
                + "적합한 관측 일정을 찾지 못했습니다. "
                + "추천 일정 및 최적화 개선율은 표시하지 않습니다.";

        }

        this.setText(

            "result-explanation",

            explanation

        );

        this.setHidden(

            "result-warning",

            report.quality?.warningsPresent !== true

        );

    }


    // ========================================
    // Table Cell
    // ========================================

    createCell(text, className = "") {

        const cell =
            document.createElement("td");

        cell.textContent =
            text ?? "--";

        if (className) {

            cell.className = className;

        }

        return cell;

    }


    // ========================================
    // Status Tag
    // ========================================

    createStatusTag(status) {

        const tag =
            document.createElement("span");

        tag.className =
            "status-tag";

        tag.textContent =
            STATUS_LABELS[status]
            ?? "알 수 없음";

        if (status === "COMPLETED") {

            tag.classList.add("completed");

        } else if (status === "RUNNING") {

            tag.classList.add("running");

        } else if (status === "FAILED") {

            tag.classList.add("failed");

        }

        return tag;

    }


    // ========================================
    // Recent Jobs Table
    // ========================================

    renderRecentJobs(jobs) {

        const tbody =
            document.getElementById(
                "recent-jobs-body"
            );

        tbody.replaceChildren();

        if (!Array.isArray(jobs) || jobs.length === 0) {

            const row =
                document.createElement("tr");

            const cell = this.createCell(

                jobs === null

                    ? "분석 작업을 불러오지 못했습니다."

                    : "등록된 분석 작업이 없습니다.",

                "empty-table-message"

            );

            cell.colSpan = 4;

            row.appendChild(cell);

            tbody.appendChild(row);

            return;

        }

        const fragment =
            document.createDocumentFragment();

        jobs.forEach(job => {

            const row =
                document.createElement("tr");

            const fullId =
                String(job.id ?? "--");

            const idCell = this.createCell(

                fullId.length > 8

                    ? `${fullId.slice(0, 8)}...`

                    : fullId,

                "job-id"

            );

            idCell.title = fullId;

            row.appendChild(idCell);

            row.appendChild(

                this.createCell(

                    ANALYSIS_TYPE_LABELS[job.analysisType]
                    ?? job.analysisType

                )

            );

            const statusCell =
                document.createElement("td");

            statusCell.appendChild(

                this.createStatusTag(job.status)

            );

            row.appendChild(statusCell);

            row.appendChild(

                this.createCell(

                    this.formatUtc(job.createdAt)

                )

            );

            fragment.appendChild(row);

        });

        tbody.appendChild(fragment);

    }


    // ========================================
    // Complete Dashboard Rendering
    // ========================================

    render(snapshot) {

        this.renderResources(
            snapshot.resources
        );

        this.renderJobStatistics(
            snapshot.jobs
        );

        this.renderLatestResult(

            snapshot.latestResult,

            snapshot.latestResultAvailable

        );

        this.renderRecentJobs(
            snapshot.recentJobs
        );

        this.renderErrors(
            snapshot.errors
        );

        const label =
            snapshot.errors.length > 0

                ? "최근 조회 시도"

                : "마지막 업데이트";

        this.setText(

            "dashboard-updated",

            `${label}: ${this.formatUtc(snapshot.updatedAt)} UTC`

        );

    }

}