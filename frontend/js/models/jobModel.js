
import { analysisApi } from "../api/orbitApi.js";

export const JOB_STATUSES = [
    "PENDING",
    "RUNNING",
    "COMPLETED",
    "FAILED",
    "CANCELLED"
];

export const STATUS_LABELS = {
    PENDING: "대기 중",
    RUNNING: "실행 중",
    COMPLETED: "완료",
    FAILED: "실패",
    CANCELLED: "취소"
};

export const ANALYSIS_TYPE_LABELS = {
    ORBIT_PROPAGATION: "궤도 전파",
    SATELLITE_OBSERVATION: "위성 관측",
    COLLISION_ANALYSIS: "충돌 분석",
    ASTRONOMY_INTERFERENCE: "천문 관측 간섭"
};

export async function loadJobs(filters) {
    const query = {
        page: filters.page,
        size: filters.size
    };

    if (filters.analysisType) {
        query.analysisType = filters.analysisType;
    }

    if (filters.status) {
        query.status = filters.status;
    }

    return analysisApi.listJobs(query);
}

export async function loadJob(jobId) {
    return analysisApi.getJob(jobId);
}

export async function loadJobStatistics() {
    const queries = [
        { page: 0, size: 1 },
        ...JOB_STATUSES.map(status => ({
            status,
            page: 0,
            size: 1
        }))
    ];

    const responses = await Promise.allSettled(
        queries.map(query => analysisApi.listJobs(query))
    );

    const failure = responses.find(
        response => response.status === "rejected"
    );

    if (failure) {
        throw failure.reason;
    }

    const counts = responses.map(
        response => response.value.totalElements
    );

    const statistics = { total: counts[0] };

    JOB_STATUSES.forEach((status, index) => {
        statistics[status.toLowerCase()] = counts[index + 1];
    });

    return statistics;
}

function parseTimestamp(value) {
    if (!value) return null;

    const timestamp = Date.parse(value);
    return Number.isFinite(timestamp) ? timestamp : null;
}

function elapsedMilliseconds(start, end) {
    if (start === null || end === null || end < start) {
        return null;
    }

    return end - start;
}

export function calculateJobDurations(job, now = Date.now()) {
    const created = parseTimestamp(job.createdAt);
    const started = parseTimestamp(job.startedAt);
    const completed = parseTimestamp(job.completedAt);

    const running = job.status === "RUNNING";

    const end = completed ?? (running ? now : null);

    return {
        waitingMs: elapsedMilliseconds(created, started),
        executionMs: elapsedMilliseconds(started, end),
        totalMs: elapsedMilliseconds(created, end),
        inProgress: running && completed === null
    };
}

export function formatDuration(milliseconds) {
    if (milliseconds === null ||
        milliseconds === undefined ||
        !Number.isFinite(milliseconds) ||
        milliseconds < 0) {
        return "--";
    }

    if (milliseconds < 1000) {
        return `${milliseconds} ms`;
    }

    const seconds = milliseconds / 1000;

    if (seconds < 60) {
        return `${seconds.toFixed(3)}초`;
    }

    const totalSeconds = Math.floor(seconds);
    const minutes = Math.floor(totalSeconds / 60);
    const remainingSeconds = totalSeconds % 60;

    if (minutes < 60) {
        return `${minutes}분 ${remainingSeconds}초`;
    }

    const hours = Math.floor(minutes / 60);
    const remainingMinutes = minutes % 60;

    return `${hours}시간 ${remainingMinutes}분 ${remainingSeconds}초`;
}

export function formatJobUtc(value) {
    const timestamp = parseTimestamp(value);

    if (timestamp === null) return "--";

    return new Date(timestamp)
        .toISOString()
        .replace("T", " ")
        .replace("Z", "");
}
