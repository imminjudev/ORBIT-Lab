
import {
    loadJobs,
    loadJob,
    loadJobStatistics
} from "../models/jobModel.js";

import {
    renderStatistics,
    renderJobs,
    renderLastRefresh,
    renderJobDetail,
    prepareJobDetail,
    hideJobDetail,
    formatJobError,
    showJobError,
    showDetailError,
    setRefreshing,
    disablePagination
} from "../views/jobView.js";

const REFRESH_INTERVAL_MS = 3000;
const $ = id => document.getElementById(id);

const state = {
    page: 0,
    size: 20,
    analysisType: "",
    status: "",
    selectedJobId: null,
    listRevision: 0,
    detailRevision: 0,
    refreshing: false,
    refreshQueued: false,
    autoRefresh: true,
    timer: null
};

function updateJobUrl(jobId) {
    const url = new URL(window.location.href);

    if (jobId) {
        url.searchParams.set("jobId", jobId);
    } else {
        url.searchParams.delete("jobId");
    }

    history.replaceState(null, "", url);
}

function selectJob(jobId) {
    state.selectedJobId = jobId;
    state.detailRevision++;

    updateJobUrl(jobId);
    prepareJobDetail(jobId);
    refresh(true);
}

function closeJobDetail() {
    state.selectedJobId = null;
    state.detailRevision++;

    updateJobUrl(null);
    hideJobDetail();
}

async function refresh(queueIfBusy = false) {
    if (state.refreshing) {
        if (queueIfBusy) {
            state.refreshQueued = true;
        }

        return;
    }

    state.refreshing = true;
    setRefreshing(true);

    const listRevision = state.listRevision;
    const detailRevision = state.detailRevision;
    const selectedJobId = state.selectedJobId;

    const filters = {
        page: state.page,
        size: state.size,
        analysisType: state.analysisType,
        status: state.status
    };

    try {
        const [statisticsResult, jobsResult, detailResult] =
            await Promise.allSettled([
                loadJobStatistics(),
                loadJobs(filters),
                selectedJobId
                    ? loadJob(selectedJobId)
                    : Promise.resolve(null)
            ]);

        const errors = [];

        if (statisticsResult.status === "fulfilled") {
            renderStatistics(statisticsResult.value);
        } else {
            errors.push(
                `통계 조회 실패: ${formatJobError(statisticsResult.reason)}`
            );
        }

        if (listRevision === state.listRevision) {
            if (jobsResult.status === "fulfilled") {
                const response = jobsResult.value;

                if (response.totalPages > 0 &&
                    state.page >= response.totalPages) {

                    state.page = response.totalPages - 1;
                    state.listRevision++;
                    state.refreshQueued = true;
                } else {
                    if (response.totalPages === 0) {
                        state.page = 0;
                    } else {
                        state.page = response.page;
                    }

                    renderJobs(response, selectJob);
                    renderLastRefresh();
                }
            } else {
                errors.push(
                    `작업 목록 조회 실패: ${formatJobError(jobsResult.reason)}`
                );
            }
        }

        if (detailRevision === state.detailRevision && selectedJobId) {
            if (detailResult.status === "fulfilled") {
                renderJobDetail(detailResult.value);
            } else {
                showDetailError(
                    `상세 정보 조회 실패: ${formatJobError(detailResult.reason)}`
                );
            }
        }

        showJobError(errors.length > 0
            ? errors.join("\n")
            : null
        );
    } catch (error) {
        showJobError(formatJobError(error));
    } finally {
        state.refreshing = false;
        setRefreshing(false);

        if (state.refreshQueued) {
            state.refreshQueued = false;
            refresh();
        }
    }
}

function applyFilters() {
    state.analysisType = $("analysis-type-filter").value;
    state.status = $("status-filter").value;
    state.size = Number($("page-size").value);
    state.page = 0;
    state.listRevision++;

    disablePagination();
    refresh(true);
}

function changePage(offset) {
    const nextPage = state.page + offset;

    if (nextPage < 0) return;

    state.page = nextPage;
    state.listRevision++;

    disablePagination();
    refresh(true);
}

function startAutoRefresh() {
    stopAutoRefresh();

    state.timer = window.setInterval(() => {
        if (state.autoRefresh && !document.hidden) {
            refresh();
        }
    }, REFRESH_INTERVAL_MS);
}

function stopAutoRefresh() {
    if (state.timer !== null) {
        window.clearInterval(state.timer);
        state.timer = null;
    }
}

function bindEvents() {
    $("analysis-type-filter").addEventListener(
        "change", applyFilters
    );

    $("status-filter").addEventListener(
        "change", applyFilters
    );

    $("page-size").addEventListener(
        "change", applyFilters
    );

    $("refresh-button").addEventListener("click", () => {
        refresh(true);
    });

    $("previous-page").addEventListener("click", () => {
        changePage(-1);
    });

    $("next-page").addEventListener("click", () => {
        changePage(1);
    });

    $("close-detail").addEventListener(
        "click", closeJobDetail
    );

    $("auto-refresh").addEventListener("change", event => {
        state.autoRefresh = event.target.checked;

        if (state.autoRefresh) {
            startAutoRefresh();
            refresh(true);
        } else {
            stopAutoRefresh();
        }
    });

    document.addEventListener("visibilitychange", () => {
        if (!document.hidden && state.autoRefresh) {
            refresh();
        }
    });
}

function initialize() {
    bindEvents();

    const params = new URLSearchParams(window.location.search);
    const jobId = params.get("jobId");

    if (jobId) {
        state.selectedJobId = jobId;
        state.detailRevision++;
        prepareJobDetail(jobId);
    }

    startAutoRefresh();
    refresh();
}

initialize();
