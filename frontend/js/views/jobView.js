
import {
    STATUS_LABELS,
    ANALYSIS_TYPE_LABELS,
    calculateJobDurations,
    formatDuration,
    formatJobUtc
} from "../models/jobModel.js";

const $ = id => document.getElementById(id);

function setText(id, value) {
    $(id).textContent = value ?? "--";
}

function createCell(value) {
    const cell = document.createElement("td");
    cell.textContent = value ?? "--";
    return cell;
}

function createStatusBadge(status) {
    const badge = document.createElement("span");
    badge.className = "job-status";

    if (Object.hasOwn(STATUS_LABELS, status)) {
        badge.classList.add(`job-status-${status.toLowerCase()}`);
    }

    badge.textContent = STATUS_LABELS[status] ?? status ?? "--";
    return badge;
}

function formatNumber(value) {
    return Number.isFinite(value)
        ? value.toLocaleString("ko-KR")
        : "--";
}

function formatProgressDuration(value, inProgress) {
    const duration = formatDuration(value);

    return inProgress && value !== null
        ? `${duration} (경과)`
        : duration;
}

export function renderStatistics(statistics) {
    const keys = [
        "total",
        "pending",
        "running",
        "completed",
        "failed",
        "cancelled"
    ];

    keys.forEach(key => {
        setText(`stat-${key}`, formatNumber(statistics[key]));
    });
}

export function renderJobs(response, onSelect) {
    const tbody = $("job-table-body");
    const fragment = document.createDocumentFragment();
    const jobs = response.content ?? [];

    if (jobs.length === 0) {
        const row = document.createElement("tr");
        const cell = createCell("조회된 분석 작업이 없습니다.");

        cell.colSpan = 6;
        row.appendChild(cell);
        fragment.appendChild(row);
    }

    jobs.forEach(job => {
        const row = document.createElement("tr");
        const durations = calculateJobDurations(job);

        const idCell = createCell(job.id);
        idCell.classList.add("job-id");

        row.appendChild(idCell);

        row.appendChild(createCell(
            ANALYSIS_TYPE_LABELS[job.analysisType]
                ?? job.analysisType
        ));

        const statusCell = document.createElement("td");
        statusCell.appendChild(createStatusBadge(job.status));
        row.appendChild(statusCell);

        row.appendChild(createCell(
            formatJobUtc(job.createdAt)
        ));

        row.appendChild(createCell(
            formatProgressDuration(
                durations.totalMs,
                durations.inProgress
            )
        ));

        const actionCell = document.createElement("td");
        const button = document.createElement("button");

        button.type = "button";
        button.className = "job-button";
        button.textContent = "상세 보기";

        button.addEventListener("click", () => {
            onSelect(job.id);
        });

        actionCell.appendChild(button);
        row.appendChild(actionCell);
        fragment.appendChild(row);
    });

    tbody.replaceChildren(fragment);

    setText(
        "job-count",
        `조회된 작업: ${formatNumber(response.totalElements)}개`
    );

    renderPagination(response);
}

export function renderPagination(response) {
    const totalPages = response.totalPages;
    const currentPage = totalPages === 0
        ? 0
        : response.page + 1;

    setText("page-information", `${currentPage} / ${totalPages}`);

    $("previous-page").disabled =
        response.first || totalPages === 0;

    $("next-page").disabled =
        response.last || totalPages === 0;
}

export function disablePagination() {
    $("previous-page").disabled = true;
    $("next-page").disabled = true;
}

export function renderLastRefresh() {
    const timestamp = new Date().toLocaleTimeString("ko-KR", {
        hour12: false
    });

    setText("last-refresh", `마지막 갱신: ${timestamp} (현지 시각)`);
}

export function renderJobDetail(job) {
    const durations = calculateJobDurations(job);

    $("job-detail-panel").hidden = false;

    setText("detail-id", job.id);

    setText(
        "detail-type",
        ANALYSIS_TYPE_LABELS[job.analysisType]
            ?? job.analysisType
    );

    $("detail-status").replaceChildren(
        createStatusBadge(job.status)
    );

    setText("detail-created", formatJobUtc(job.createdAt));
    setText("detail-started", formatJobUtc(job.startedAt));
    setText("detail-completed", formatJobUtc(job.completedAt));

    setText(
        "detail-waiting",
        formatDuration(durations.waitingMs)
    );

    setText(
        "detail-execution",
        formatProgressDuration(
            durations.executionMs,
            durations.inProgress
        )
    );

    setText(
        "detail-total",
        formatProgressDuration(
            durations.totalMs,
            durations.inProgress
        )
    );

    setText(
        "detail-request",
        job.request == null
            ? "--"
            : JSON.stringify(job.request, null, 2)
    );

    setText("detail-error-message", job.errorMessage || "--");

    const resultLink = $("result-link");

    if (job.status === "COMPLETED") {
        resultLink.href =
            `/pages/results.html?jobId=${encodeURIComponent(job.id)}`;

        resultLink.hidden = false;
    } else {
        resultLink.removeAttribute("href");
        resultLink.hidden = true;
    }

    showDetailError(null);
}

export function prepareJobDetail(jobId) {
    $("job-detail-panel").hidden = false;

    const fields = [
        "detail-type",
        "detail-status",
        "detail-created",
        "detail-started",
        "detail-completed",
        "detail-waiting",
        "detail-execution",
        "detail-total",
        "detail-request",
        "detail-error-message"
    ];

    fields.forEach(id => setText(id, "--"));

    setText("detail-id", jobId);
    setText("detail-status", "조회 중");

    $("result-link").hidden = true;
    $("result-link").removeAttribute("href");

    showDetailError(null);

    $("job-detail-panel").scrollIntoView({
        behavior: "smooth",
        block: "start"
    });
}

export function hideJobDetail() {
    $("job-detail-panel").hidden = true;
}

export function formatJobError(error) {
    const message = error?.message ?? "알 수 없는 오류입니다.";

    return error?.requestId
        ? `${message}\n요청 ID: ${error.requestId}`
        : message;
}

export function showJobError(message) {
    const element = $("job-error");

    element.textContent = message ?? "";
    element.hidden = !message;
}

export function showDetailError(message) {
    const element = $("detail-error");

    element.textContent = message ?? "";
    element.hidden = !message;
}

export function setRefreshing(refreshing) {
    const button = $("refresh-button");

    button.disabled = refreshing;
    button.textContent = refreshing
        ? "갱신 중..."
        : "새로고침";
}
