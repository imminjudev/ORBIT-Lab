
import { analysisApi } from "../api/orbitApi.js";

export async function loadResults(filters) {
    const query = {
        page: filters.page,
        size: filters.size
    };

    if (filters.analysisType) {
        query.analysisType = filters.analysisType;
    }

    return analysisApi.listResults(query);
}

export async function loadResult(jobId) {
    const response = await analysisApi.getResult(jobId);

    if (!response || response.jobId !== jobId) {
        throw new Error("요청한 작업과 분석 결과가 일치하지 않습니다.");
    }

    return response;
}

export function getReport(response) {
    return response?.result ?? null;
}

export function formatNumber(value, digits = 2) {
    if (!Number.isFinite(value)) {
        return "--";
    }

    return value.toLocaleString("ko-KR", {
        maximumFractionDigits: digits
    });
}

export function formatUnit(value, unit, digits = 2) {
    if (!Number.isFinite(value)) {
        return "--";
    }

    return `${formatNumber(value, digits)}${unit}`;
}

export function formatPercentage(value) {
    return formatUnit(value, "%");
}

export function formatSeconds(value) {
    return formatUnit(value, "초", 3);
}

export function formatMilliseconds(value) {
    return formatUnit(value, " ms", 6);
}

export function formatBoolean(value, yes = "예", no = "아니오") {
    if (value === true) return yes;
    if (value === false) return no;

    return "--";
}

export function formatUtc(value) {
    if (typeof value !== "string" || !value) {
        return "--";
    }

    const timestamp = Date.parse(value);

    if (!Number.isFinite(timestamp)) {
        return "--";
    }

    return new Date(timestamp)
        .toISOString()
        .replace("T", " ")
        .replace("Z", "");
}

export function downloadReport(response) {
    const report = getReport(response);

    if (report === null) {
        throw new Error("다운로드할 분석 보고서가 없습니다.");
    }

    const json = JSON.stringify(report, null, 2);
    const blob = new Blob([json], {
        type: "application/json;charset=utf-8"
    });

    const url = URL.createObjectURL(blob);
    const link = document.createElement("a");

    const safeJobId = String(response.jobId)
        .replace(/[^a-zA-Z0-9-]/g, "_");

    link.href = url;
    link.download = `orbitlab-report-${safeJobId}.json`;

    document.body.appendChild(link);
    link.click();
    link.remove();

    window.setTimeout(() => URL.revokeObjectURL(url), 1000);
}
